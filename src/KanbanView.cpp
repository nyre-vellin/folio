#include "KanbanView.h"

#include "CardDetailDialog.h"
#include "FormulaEvaluator.h"
#include "NotionTheme.h"
#include "SheetModel.h"
#include "UiUtils.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHash>
#include <QInputDialog>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPalette>
#include <QPoint>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizePolicy>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace {

constexpr auto kKanbanRowMimeType = "application/x-folio-kanban-row";
constexpr auto kUncategorizedLabel = "Uncategorized";

class KanbanCardWidget final : public QFrame
{
public:
    struct CardActionCallbacks {
        std::function<void(int, const QString&)> moveToGroup;
        std::function<void(int)> editDetails;
        std::function<void(int)> editTitle;
        std::function<void(int)> deleteCard;
    };

    KanbanCardWidget(int sourceRow,
                     const QString& currentGroup,
                     const QStringList& allGroups,
                     CardActionCallbacks callbacks,
                     QWidget* parent = nullptr)
        : QFrame(parent)
        , m_sourceRow(sourceRow)
        , m_currentGroup(currentGroup)
        , m_allGroups(allGroups)
        , m_callbacks(std::move(callbacks))
    {
        setObjectName(QStringLiteral("KanbanCard"));
        setFrameShape(QFrame::StyledPanel);
        setContextMenuPolicy(Qt::CustomContextMenu);
        setCursor(Qt::OpenHandCursor);
        applyCardPalette();

        connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            showContextMenu(pos);
        });
    }

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_callbacks.editDetails) {
            m_callbacks.editDetails(m_sourceRow);
            event->accept();
            return;
        }
        QFrame::mouseDoubleClickEvent(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_dragStartPos = event->position().toPoint();
            m_dragging = false;
        }
        QFrame::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!(event->buttons() & Qt::LeftButton)) {
            QFrame::mouseMoveEvent(event);
            return;
        }

        const QPoint currentPos = event->position().toPoint();
        if ((currentPos - m_dragStartPos).manhattanLength() < QApplication::startDragDistance()) {
            QFrame::mouseMoveEvent(event);
            return;
        }

        if (m_dragging) {
            return;
        }
        m_dragging = true;

        auto* mimeData = new QMimeData();
        mimeData->setData(QString::fromLatin1(kKanbanRowMimeType), QByteArray::number(m_sourceRow));

        auto* drag = new QDrag(this);
        drag->setMimeData(mimeData);
        drag->setPixmap(grab());
        drag->setHotSpot(m_dragStartPos);
        drag->exec(Qt::MoveAction);

        m_dragging = false;
    }

    void changeEvent(QEvent* event) override
    {
        if (m_inChangeEvent) {
            return;
        }
        m_inChangeEvent = true;
        struct Guard {
            bool& f;
            ~Guard() { f = false; }
        } guard{m_inChangeEvent};

        QFrame::changeEvent(event);
        if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
            applyCardPalette();
        }
    }

private:
    void applyCardPalette()
    {
        const NotionPalette np = NotionTheme::paletteFor(palette());
        setStyleSheet(QStringLiteral(
                          "QFrame#KanbanCard { background-color: %1; border: 1px solid %2; border-radius: 7px; }"
                          "QFrame#KanbanCard:hover { border: 1px solid %3; }")
                          .arg(UiUtils::toCssHex(np.elevatedBg),
                               UiUtils::toCssHex(np.border),
                               UiUtils::toCssHex(np.strongBorder)));
    }

    void showContextMenu(const QPoint& pos)
    {
        QMenu menu(this);
        if (m_allGroups.size() > 1) {
            QMenu* moveMenu = menu.addMenu(tr("Move to Column"));
            for (const QString& grp : m_allGroups) {
                QAction* act = moveMenu->addAction(grp);
                act->setEnabled(grp != m_currentGroup);
                connect(act, &QAction::triggered, this, [this, grp]() {
                    if (m_callbacks.moveToGroup) {
                        m_callbacks.moveToGroup(m_sourceRow, grp);
                    }
                });
            }
            menu.addSeparator();
        }

        QAction* detailsAct = menu.addAction(tr("Edit Card Details…"));
        connect(detailsAct, &QAction::triggered, this, [this]() {
            if (m_callbacks.editDetails) {
                m_callbacks.editDetails(m_sourceRow);
            }
        });

        QAction* editAct = menu.addAction(tr("Rename Card Title…"));
        connect(editAct, &QAction::triggered, this, [this]() {
            if (m_callbacks.editTitle) {
                m_callbacks.editTitle(m_sourceRow);
            }
        });

        menu.addSeparator();
        QAction* deleteAct = menu.addAction(tr("Delete Card Row"));
        connect(deleteAct, &QAction::triggered, this, [this]() {
            if (m_callbacks.deleteCard) {
                m_callbacks.deleteCard(m_sourceRow);
            }
        });

        menu.exec(mapToGlobal(pos));
    }

    int m_sourceRow{0};
    QString m_currentGroup;
    QStringList m_allGroups;
    CardActionCallbacks m_callbacks;
    QPoint m_dragStartPos;
    bool m_dragging{false};
    bool m_inChangeEvent{false};
};

class KanbanColumnWidget final : public QFrame
{
public:
    KanbanColumnWidget(QString groupName,
                       std::function<void(int, const QString&)> onCardDropped,
                       QWidget* parent = nullptr)
        : QFrame(parent)
        , m_groupName(std::move(groupName))
        , m_onCardDropped(std::move(onCardDropped))
    {
        setObjectName(QStringLiteral("KanbanColumn"));
        setAcceptDrops(true);
        setFixedWidth(285);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        applyColumnStyle(false);
    }

    void setCardScrollArea(QScrollArea* scrollArea) noexcept { m_cardScroll = scrollArea; }
    [[nodiscard]] QScrollArea* cardScrollArea() const noexcept { return m_cardScroll; }
    [[nodiscard]] QString groupName() const noexcept { return m_groupName; }

protected:
    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (event->mimeData() && event->mimeData()->hasFormat(QString::fromLatin1(kKanbanRowMimeType))) {
            event->acceptProposedAction();
            applyColumnStyle(true);
        } else {
            event->ignore();
        }
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override
    {
        applyColumnStyle(false);
        QFrame::dragLeaveEvent(event);
    }

    void dropEvent(QDropEvent* event) override
    {
        applyColumnStyle(false);
        if (!event->mimeData() || !event->mimeData()->hasFormat(QString::fromLatin1(kKanbanRowMimeType))) {
            event->ignore();
            return;
        }

        bool ok = false;
        const int sourceRow = event->mimeData()->data(QString::fromLatin1(kKanbanRowMimeType)).toInt(&ok);
        if (ok && m_onCardDropped) {
            event->acceptProposedAction();
            m_onCardDropped(sourceRow, m_groupName);
        } else {
            event->ignore();
        }
    }

    void changeEvent(QEvent* event) override
    {
        if (m_inChangeEvent) {
            return;
        }
        m_inChangeEvent = true;
        struct Guard {
            bool& f;
            ~Guard() { f = false; }
        } guard{m_inChangeEvent};

        QFrame::changeEvent(event);
        if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
            applyColumnStyle(false);
        }
    }

private:
    void applyColumnStyle(bool dragHighlight)
    {
        const NotionPalette np = NotionTheme::paletteFor(palette());
        const QColor border = dragHighlight ? np.accent : np.border;

        setStyleSheet(QStringLiteral(
                          "QFrame#KanbanColumn { background-color: %1; border: %2px solid %3; border-radius: 8px; }")
                          .arg(UiUtils::toCssHex(np.sidebarBg),
                               dragHighlight ? QStringLiteral("2") : QStringLiteral("1"),
                               UiUtils::toCssHex(border)));
    }

    QString m_groupName;
    std::function<void(int, const QString&)> m_onCardDropped;
    QScrollArea* m_cardScroll{nullptr};
    bool m_inChangeEvent{false};
};

} // namespace

KanbanView::KanbanView(SheetModel* model, QWidget* parent)
    : QWidget(parent)
    , m_model(model)
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    m_boardCanvas = new QWidget(m_scrollArea);
    m_columnsLayout = new QHBoxLayout(m_boardCanvas);
    m_columnsLayout->setContentsMargins(12, 10, 12, 12);
    m_columnsLayout->setSpacing(12);
    m_columnsLayout->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    m_scrollArea->setWidget(m_boardCanvas);
    rootLayout->addWidget(m_scrollArea, 1);

    if (m_model) {
        connect(m_model, &QAbstractItemModel::dataChanged, this, &KanbanView::onModelChanged);
        connect(m_model, &QAbstractItemModel::rowsInserted, this, &KanbanView::onModelChanged);
        connect(m_model, &QAbstractItemModel::rowsRemoved, this, &KanbanView::onModelChanged);
        connect(m_model, &QAbstractItemModel::columnsInserted, this, &KanbanView::onModelStructureChanged);
        connect(m_model, &QAbstractItemModel::columnsRemoved, this, &KanbanView::onModelStructureChanged);
        connect(m_model, &QAbstractItemModel::modelReset, this, &KanbanView::onModelStructureChanged);
    }
}

void KanbanView::setBoardActive(bool active)
{
    if (m_boardActive == active) {
        return;
    }
    m_boardActive = active;
    if (m_boardActive && m_dirty) {
        rebuildBoard();
    }
}

bool KanbanView::isBoardActive() const noexcept
{
    return m_boardActive;
}

void KanbanView::setFilterText(const QString& text)
{
    if (m_filterText == text) {
        return;
    }
    m_filterText = text;
    m_dirty = true;
    if (m_boardActive) {
        scheduleRebuild();
    }
}

void KanbanView::setGroupColumn(int column)
{
    if (!m_model || m_model->columnCount() <= 0) {
        m_groupColumn = -1;
        return;
    }

    const int clamped = std::clamp(column, 0, m_model->columnCount() - 1);
    if (m_groupColumn == clamped) {
        return;
    }
    m_groupColumn = clamped;
    m_dirty = true;
    if (m_boardActive) {
        scheduleRebuild();
    }
}

int KanbanView::groupColumn() const noexcept
{
    return m_groupColumn;
}

int KanbanView::recommendedGroupColumn() const
{
    if (!m_model || m_model->columnCount() <= 0) {
        return -1;
    }

    const int cols = m_model->columnCount();
    if (m_model->rowCount() > 0) {
        for (int c = 0; c < cols; ++c) {
            const QString header = m_model->rawValue(0, c).trimmed();
            if (header.compare(QStringLiteral("Status"), Qt::CaseInsensitive) == 0
                || header.compare(QStringLiteral("Stage"), Qt::CaseInsensitive) == 0
                || header.compare(QStringLiteral("Category"), Qt::CaseInsensitive) == 0) {
                return c;
            }
        }
    }

    return cols >= 2 ? 1 : 0;
}

QStringList KanbanView::headerColumnNames() const
{
    QStringList names;
    if (!m_model || m_model->columnCount() <= 0) {
        return names;
    }

    const int cols = m_model->columnCount();
    names.reserve(cols);
    for (int c = 0; c < cols; ++c) {
        QString header = (m_model->rowCount() > 0) ? m_model->rawValue(0, c).trimmed() : QString{};
        if (header.isEmpty()) {
            header = tr("Column %1").arg(FormulaEvaluator::columnIndexToLetters(c));
        }
        names.append(header);
    }
    return names;
}

void KanbanView::changeEvent(QEvent* event)
{
    if (m_inChangeEvent) {
        return;
    }
    m_inChangeEvent = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{m_inChangeEvent};

    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        m_dirty = true;
        if (m_boardActive) {
            scheduleRebuild();
        }
    }
}

void KanbanView::onModelChanged()
{
    m_dirty = true;
    if (m_boardActive) {
        scheduleRebuild();
    }
}

void KanbanView::onModelStructureChanged()
{
    if (!m_model || m_model->columnCount() <= 0) {
        m_groupColumn = -1;
    } else if (m_groupColumn < 0 || m_groupColumn >= m_model->columnCount()) {
        m_groupColumn = recommendedGroupColumn();
    }

    m_dirty = true;
    emit columnsSchemaChanged();
    if (m_boardActive) {
        scheduleRebuild();
    }
}

void KanbanView::scheduleRebuild()
{
    if (m_rebuildScheduled) {
        return;
    }
    m_rebuildScheduled = true;
    QTimer::singleShot(0, this, &KanbanView::rebuildIfNeeded);
}

void KanbanView::rebuildIfNeeded()
{
    m_rebuildScheduled = false;
    if (m_boardActive && m_dirty) {
        rebuildBoard();
    }
}

void KanbanView::clearBoardWidgets()
{
    while (QLayoutItem* item = m_columnsLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }
}

bool KanbanView::rowMatchesFilter(int row) const
{
    const QString query = m_filterText.trimmed();
    if (query.isEmpty()) {
        return true;
    }

    const int cols = m_model->columnCount();
    for (int c = 0; c < cols; ++c) {
        const QString display = m_model->data(m_model->index(row, c), Qt::DisplayRole).toString();
        if (display.contains(query, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

void KanbanView::rebuildBoard()
{
    const int savedHorizScroll = m_scrollArea->horizontalScrollBar()->value();
    QHash<QString, int> savedColumnScrolls;
    for (int i = 0; i < m_columnsLayout->count(); ++i) {
        if (auto* col = dynamic_cast<KanbanColumnWidget*>(m_columnsLayout->itemAt(i)->widget())) {
            if (col->cardScrollArea()) {
                savedColumnScrolls.insert(col->groupName(), col->cardScrollArea()->verticalScrollBar()->value());
            }
        }
    }

    m_dirty = false;
    clearBoardWidgets();

    if (!m_model || m_model->columnCount() <= 0) {
        auto* emptyLabel = new QLabel(tr("No sheet data to display."), m_boardCanvas);
        m_columnsLayout->addWidget(emptyLabel);
        m_columnsLayout->addStretch(1);
        return;
    }

    const int cols = m_model->columnCount();
    const int rows = m_model->rowCount();

    if (m_groupColumn < 0 || m_groupColumn >= cols) {
        m_groupColumn = recommendedGroupColumn();
    }

    const QStringList headers = headerColumnNames();

    QStringList orderedGroups;
    QVector<QVector<int>> groupRows;

    auto findOrAddGroup = [&](const QString& groupName) -> qsizetype {
        for (qsizetype i = 0; i < orderedGroups.size(); ++i) {
            if (orderedGroups.at(i).compare(groupName, Qt::CaseInsensitive) == 0) {
                return i;
            }
        }
        orderedGroups.append(groupName);
        groupRows.append(QVector<int>{});
        return orderedGroups.size() - 1;
    };

    for (int r = 1; r < rows; ++r) {
        bool rowHasAnyContent = false;
        for (int c = 0; c < cols; ++c) {
            if (!m_model->rawValue(r, c).trimmed().isEmpty()) {
                rowHasAnyContent = true;
                break;
            }
        }
        if (!rowHasAnyContent) {
            continue;
        }

        const QString rawGroup = m_model->data(m_model->index(r, m_groupColumn), Qt::DisplayRole).toString().trimmed();
        const QString groupKey = rawGroup.isEmpty() ? QString::fromLatin1(kUncategorizedLabel) : rawGroup;
        const qsizetype grpIdx = findOrAddGroup(groupKey);

        if (rowMatchesFilter(r)) {
            groupRows[grpIdx].append(r);
        }
    }

    if (orderedGroups.isEmpty()) {
        orderedGroups.append(QString::fromLatin1(kUncategorizedLabel));
        groupRows.append(QVector<int>{});
    }

    const NotionPalette np = NotionTheme::paletteFor(palette());
    m_boardCanvas->setStyleSheet(QStringLiteral("background-color: %1;").arg(UiUtils::toCssHex(np.canvasBg)));
    const QColor mutedText = np.textSecondary;
    const QColor badgeBg = np.subtleBg;
    const QColor linkColor = np.accent;

    auto dropHandler = [this](int sourceRow, const QString& targetGroup) {
        moveCardToGroup(sourceRow, targetGroup);
    };

    QVector<QPair<QScrollArea*, int>> scrollRestores;

    for (qsizetype g = 0; g < orderedGroups.size(); ++g) {
        const QString& groupName = orderedGroups.at(g);
        const QVector<int>& cardRowIndices = groupRows.at(g);

        auto* colFrame = new KanbanColumnWidget(groupName, dropHandler, m_boardCanvas);
        auto* colLayout = new QVBoxLayout(colFrame);
        colLayout->setContentsMargins(9, 9, 9, 9);
        colLayout->setSpacing(8);

        auto* headerRow = new QHBoxLayout();
        headerRow->setContentsMargins(2, 0, 2, 2);
        headerRow->setSpacing(7);

        const NotionTagColors pill = NotionTheme::tagColors(groupName, np.isDark);
        auto* colTitle = new QLabel(groupName, colFrame);
        colTitle->setStyleSheet(
            QStringLiteral("background-color: %1; color: %2; border-radius: 4px; "
                           "padding: 2px 8px; font-size: 12px; font-weight: 600;")
                .arg(UiUtils::toCssHex(pill.bg), UiUtils::toCssHex(pill.fg)));
        headerRow->addWidget(colTitle, 0);

        auto* countLabel = new QLabel(QString::number(cardRowIndices.size()), colFrame);
        countLabel->setStyleSheet(
            QStringLiteral("color: %1; font-size: 12px; font-weight: 500;")
                .arg(UiUtils::toCssHex(np.textTertiary)));
        headerRow->addWidget(countLabel, 0);
        headerRow->addStretch(1);
        colLayout->addLayout(headerRow);

        auto* cardScroll = new QScrollArea(colFrame);
        cardScroll->setFrameShape(QFrame::NoFrame);
        cardScroll->setWidgetResizable(true);
        cardScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        cardScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));
        colFrame->setCardScrollArea(cardScroll);

        auto* cardsContainer = new QWidget(cardScroll);
        cardsContainer->setStyleSheet(QStringLiteral("background: transparent;"));
        auto* cardsLayout = new QVBoxLayout(cardsContainer);
        cardsLayout->setContentsMargins(0, 0, 2, 0);
        cardsLayout->setSpacing(8);

        for (const int rowIdx : cardRowIndices) {
            KanbanCardWidget::CardActionCallbacks callbacks;
            callbacks.moveToGroup = [this](int r, const QString& target) { moveCardToGroup(r, target); };
            callbacks.editDetails = [this](int r) { editCardDetails(r); };
            callbacks.editTitle = [this](int r) { editCardTitle(r); };
            callbacks.deleteCard = [this](int r) { deleteCardRow(r); };

            auto* card = new KanbanCardWidget(rowIdx, groupName, orderedGroups, std::move(callbacks), cardsContainer);
            auto* cardLayout = new QVBoxLayout(card);
            cardLayout->setContentsMargins(10, 8, 10, 8);
            cardLayout->setSpacing(6);

            int checkboxCol = -1;
            bool checkboxChecked = false;
            for (int c = 0; c < cols; ++c) {
                if (SheetModel::parseCheckboxCell(m_model->rawValue(rowIdx, c), checkboxChecked)) {
                    checkboxCol = c;
                    break;
                }
            }

            auto* topRow = new QHBoxLayout();
            topRow->setContentsMargins(0, 0, 0, 0);
            topRow->setSpacing(6);

            if (checkboxCol >= 0) {
                auto* cb = new QCheckBox(card);
                cb->setChecked(checkboxChecked);
                cb->setToolTip(tr("Toggle %1").arg(headers.at(checkboxCol)));
                connect(cb, &QCheckBox::toggled, this, [this, rowIdx, checkboxCol](bool checked) {
                    const QString val = checked ? QStringLiteral("[x]") : QStringLiteral("[ ]");
                    m_model->setData(m_model->index(rowIdx, checkboxCol), val, Qt::EditRole);
                });
                topRow->addWidget(cb, 0, Qt::AlignTop);
            }

            QString titleText = m_model->data(m_model->index(rowIdx, 0), Qt::DisplayRole).toString().trimmed();
            if (titleText.isEmpty()) {
                titleText = tr("Row %1").arg(rowIdx + 1);
            }

            auto* cardTitle = new QLabel(titleText, card);
            QFont cardTitleFont = cardTitle->font();
            cardTitleFont.setBold(true);
            if (checkboxCol >= 0 && checkboxChecked) {
                cardTitleFont.setStrikeOut(true);
                cardTitle->setStyleSheet(QStringLiteral("color: %1;").arg(UiUtils::toCssHex(mutedText)));
            }
            cardTitle->setFont(cardTitleFont);
            cardTitle->setWordWrap(true);
            topRow->addWidget(cardTitle, 1);

            if (orderedGroups.size() > 1) {
                if (g > 0) {
                    const QString prevGroup = orderedGroups.at(g - 1);
                    auto* leftBtn = new QToolButton(card);
                    leftBtn->setText(QStringLiteral("◀"));
                    leftBtn->setAutoRaise(true);
                    leftBtn->setFixedSize(20, 20);
                    leftBtn->setToolTip(tr("Move to \"%1\"").arg(prevGroup));
                    connect(leftBtn, &QToolButton::clicked, this, [this, rowIdx, prevGroup]() {
                        moveCardToGroup(rowIdx, prevGroup);
                    });
                    topRow->addWidget(leftBtn, 0, Qt::AlignTop);
                }
                if (g + 1 < orderedGroups.size()) {
                    const QString nextGroup = orderedGroups.at(g + 1);
                    auto* rightBtn = new QToolButton(card);
                    rightBtn->setText(QStringLiteral("▶"));
                    rightBtn->setAutoRaise(true);
                    rightBtn->setFixedSize(20, 20);
                    rightBtn->setToolTip(tr("Move to \"%1\"").arg(nextGroup));
                    connect(rightBtn, &QToolButton::clicked, this, [this, rowIdx, nextGroup]() {
                        moveCardToGroup(rowIdx, nextGroup);
                    });
                    topRow->addWidget(rightBtn, 0, Qt::AlignTop);
                }
            }

            cardLayout->addLayout(topRow);

            for (int c = 0; c < cols; ++c) {
                if (c == 0 || c == m_groupColumn || c == checkboxCol) {
                    continue;
                }

                const QString raw = m_model->rawValue(rowIdx, c).trimmed();
                if (raw.isEmpty()) {
                    continue;
                }

                QString wikiTarget;
                QString wikiLabel;
                if (SheetModel::parseWikilinkCell(raw, wikiTarget, wikiLabel)) {
                    auto* linkBtn = new QPushButton(QStringLiteral("↗ %1").arg(wikiLabel), card);
                    linkBtn->setFlat(true);
                    linkBtn->setCursor(Qt::PointingHandCursor);
                    linkBtn->setToolTip(tr("Open linked note \"%1\"").arg(wikiTarget));
                    linkBtn->setStyleSheet(
                        QStringLiteral(
                            "QPushButton { color: %1; text-align: left; padding: 1px 0px; "
                            "border: none; text-decoration: underline; font-size: 11px; }")
                            .arg(UiUtils::toCssHex(linkColor)));
                    connect(linkBtn, &QPushButton::clicked, this, [this, wikiTarget]() {
                        emit wikilinkActivated(wikiTarget);
                    });
                    cardLayout->addWidget(linkBtn, 0, Qt::AlignLeft);
                    continue;
                }

                const QString displayVal = m_model->data(m_model->index(rowIdx, c), Qt::DisplayRole).toString().trimmed();
                if (displayVal.isEmpty()) {
                    continue;
                }

                auto* badge = new QLabel(
                    QStringLiteral("%1: %2").arg(headers.at(c), displayVal),
                    card);
                badge->setWordWrap(true);
                badge->setStyleSheet(
                    QStringLiteral(
                        "background-color: %1; color: %2; border-radius: 4px; "
                        "padding: 2px 6px; font-size: 11px;")
                        .arg(UiUtils::toCssHex(badgeBg), UiUtils::toCssHex(mutedText)));
                cardLayout->addWidget(badge);
            }

            cardsLayout->addWidget(card);
        }

        cardsLayout->addStretch(1);
        cardScroll->setWidget(cardsContainer);
        colLayout->addWidget(cardScroll, 1);

        if (const auto it = savedColumnScrolls.constFind(groupName); it != savedColumnScrolls.constEnd()) {
            scrollRestores.append(qMakePair(cardScroll, it.value()));
        }

        auto* addCardBtn = new QPushButton(tr("+ New"), colFrame);
        addCardBtn->setFlat(true);
        addCardBtn->setCursor(Qt::PointingHandCursor);
        addCardBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; color: %1; border: none; border-radius: 5px; "
            "padding: 5px 8px; text-align: left; font-size: 12.5px; }"
            "QPushButton:hover { background-color: %2; color: %3; }")
                                      .arg(UiUtils::toCssHex(np.textSecondary),
                                           UiUtils::toCssHex(np.subtleBg),
                                           UiUtils::toCssHex(np.textPrimary)));
        connect(addCardBtn, &QPushButton::clicked, this, [this, groupName]() {
            addCardInGroup(groupName);
        });
        colLayout->addWidget(addCardBtn);

        m_columnsLayout->addWidget(colFrame);
    }

    // "+ Add Group" column button
    auto* addColBtn = new QPushButton(tr("+ Add Column"), m_boardCanvas);
    addColBtn->setFlat(true);
    addColBtn->setCursor(Qt::PointingHandCursor);
    addColBtn->setFixedWidth(160);
    addColBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; color: %1; border: 1px dashed %2; "
        "border-radius: 8px; padding: 10px 12px; font-size: 12.5px; }"
        "QPushButton:hover { background-color: %3; color: %4; }")
                                 .arg(UiUtils::toCssHex(np.textSecondary),
                                      UiUtils::toCssHex(np.border),
                                      UiUtils::toCssHex(np.subtleBg),
                                      UiUtils::toCssHex(np.textPrimary)));
    connect(addColBtn, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        const QString colGroup = QInputDialog::getText(
            this,
            tr("New Kanban Column"),
            tr("New status / group name (creates a card in that column):"),
            QLineEdit::Normal,
            QString{},
            &ok);
        if (ok && !colGroup.trimmed().isEmpty()) {
            addCardInGroup(colGroup.trimmed());
        }
    });
    m_columnsLayout->addWidget(addColBtn, 0, Qt::AlignTop);
    m_columnsLayout->addStretch(1);

    QTimer::singleShot(0, this, [this, savedHorizScroll, scrollRestores]() {
        if (m_scrollArea) {
            m_scrollArea->horizontalScrollBar()->setValue(savedHorizScroll);
        }
        for (const auto& pair : scrollRestores) {
            if (pair.first) {
                pair.first->verticalScrollBar()->setValue(pair.second);
            }
        }
    });
}

void KanbanView::moveCardToGroup(int sourceRow, const QString& targetGroupName)
{
    if (!m_model || sourceRow < 1 || sourceRow >= m_model->rowCount()
        || m_groupColumn < 0 || m_groupColumn >= m_model->columnCount()) {
        return;
    }

    const QString newGroupValue = (targetGroupName == QString::fromLatin1(kUncategorizedLabel))
        ? QString{}
        : targetGroupName;

    m_model->setData(m_model->index(sourceRow, m_groupColumn), newGroupValue, Qt::EditRole);
}

void KanbanView::addCardInGroup(const QString& targetGroupName)
{
    if (!m_model || m_model->columnCount() <= 0) {
        return;
    }

    bool ok = false;
    const QString title = QInputDialog::getText(
        this,
        tr("Add Card"),
        tr("Card title (%1):").arg(targetGroupName),
        QLineEdit::Normal,
        QString{},
        &ok);

    if (!ok || title.trimmed().isEmpty()) {
        return;
    }

    QVector<QString> newRow(m_model->columnCount());
    newRow[0] = title.trimmed();
    if (m_groupColumn >= 0 && m_groupColumn < newRow.size()
        && targetGroupName != QString::fromLatin1(kUncategorizedLabel)) {
        newRow[m_groupColumn] = targetGroupName;
    }

    m_model->appendRowWithValues(newRow, tr("Add Kanban Card"));
}

void KanbanView::editCardDetails(int sourceRow)
{
    if (!m_model || sourceRow < 1 || sourceRow >= m_model->rowCount()) {
        return;
    }
    CardDetailDialog dlg(m_model, sourceRow, this);
    dlg.exec();
}

void KanbanView::editCardTitle(int sourceRow)
{
    if (!m_model || sourceRow < 1 || sourceRow >= m_model->rowCount() || m_model->columnCount() <= 0) {
        return;
    }

    bool ok = false;
    const QString updated = QInputDialog::getText(
        this,
        tr("Edit Card Title"),
        tr("Title:"),
        QLineEdit::Normal,
        m_model->rawValue(sourceRow, 0),
        &ok);

    if (ok) {
        m_model->setData(m_model->index(sourceRow, 0), updated.trimmed(), Qt::EditRole);
    }
}

void KanbanView::deleteCardRow(int sourceRow)
{
    if (!m_model || sourceRow < 1 || sourceRow >= m_model->rowCount()) {
        return;
    }
    m_model->removeRowAt(sourceRow);
}
