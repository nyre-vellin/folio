#include "GalleryView.h"

#include "CardDetailDialog.h"
#include "FormulaEvaluator.h"
#include "NotionTheme.h"
#include "SheetModel.h"
#include "UiUtils.h"

#include <QAction>
#include <QCheckBox>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPalette>
#include <QPoint>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizePolicy>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {

class GalleryCardFrame final : public QFrame
{
public:
    explicit GalleryCardFrame(std::function<void()> onDoubleClick, QWidget* parent = nullptr)
        : QFrame(parent)
        , m_onDoubleClick(std::move(onDoubleClick))
    {
    }

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_onDoubleClick) {
            m_onDoubleClick();
            event->accept();
            return;
        }
        QFrame::mouseDoubleClickEvent(event);
    }

private:
    std::function<void()> m_onDoubleClick;
};

} // namespace

GalleryView::GalleryView(SheetModel* model, QWidget* parent)
    : QWidget(parent)
    , m_model(model)
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_scrollArea = new QScrollArea(this);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_gridCanvas = new QWidget(m_scrollArea);
    m_gridLayout = new QGridLayout(m_gridCanvas);
    m_gridLayout->setContentsMargins(16, 14, 16, 16);
    m_gridLayout->setHorizontalSpacing(14);
    m_gridLayout->setVerticalSpacing(14);
    m_gridLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    m_scrollArea->setWidget(m_gridCanvas);
    rootLayout->addWidget(m_scrollArea, 1);

    if (m_model) {
        connect(m_model, &QAbstractItemModel::dataChanged, this, &GalleryView::onModelChanged);
        connect(m_model, &QAbstractItemModel::rowsInserted, this, &GalleryView::onModelChanged);
        connect(m_model, &QAbstractItemModel::rowsRemoved, this, &GalleryView::onModelChanged);
        connect(m_model, &QAbstractItemModel::columnsInserted, this, &GalleryView::onModelChanged);
        connect(m_model, &QAbstractItemModel::columnsRemoved, this, &GalleryView::onModelChanged);
        connect(m_model, &QAbstractItemModel::modelReset, this, &GalleryView::onModelChanged);
    }
}

void GalleryView::setGalleryActive(bool active)
{
    if (m_galleryActive == active) {
        return;
    }
    m_galleryActive = active;
    if (m_galleryActive && m_dirty) {
        rebuildGrid();
    }
}

bool GalleryView::isGalleryActive() const noexcept
{
    return m_galleryActive;
}

void GalleryView::setFilterText(const QString& text)
{
    if (m_filterText == text) {
        return;
    }
    m_filterText = text;
    m_dirty = true;
    if (m_galleryActive) {
        scheduleRebuild();
    }
}

void GalleryView::changeEvent(QEvent* event)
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
        if (m_galleryActive) {
            scheduleRebuild();
        }
    }
}

void GalleryView::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (!m_galleryActive) {
        return;
    }
    const int desiredCols = computeColumnCount();
    if (desiredCols != m_lastColumnCount) {
        m_dirty = true;
        scheduleRebuild();
    }
}

void GalleryView::onModelChanged()
{
    m_dirty = true;
    if (m_galleryActive) {
        scheduleRebuild();
    }
}

void GalleryView::scheduleRebuild()
{
    if (m_rebuildScheduled) {
        return;
    }
    m_rebuildScheduled = true;
    QTimer::singleShot(0, this, &GalleryView::rebuildIfNeeded);
}

void GalleryView::rebuildIfNeeded()
{
    m_rebuildScheduled = false;
    if (m_galleryActive && m_dirty) {
        rebuildGrid();
    }
}

void GalleryView::clearGridWidgets()
{
    while (QLayoutItem* item = m_gridLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }
}

int GalleryView::computeColumnCount() const
{
    const int availWidth = std::max(260, m_scrollArea->viewport()->width() - 32);
    return std::clamp(availWidth / 250, 1, 5);
}

bool GalleryView::rowMatchesFilter(int row) const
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

void GalleryView::rebuildGrid()
{
    const int savedScroll = m_scrollArea->verticalScrollBar()->value();

    m_dirty = false;
    clearGridWidgets();

    if (!m_model || m_model->columnCount() <= 0) {
        auto* emptyLabel = new QLabel(tr("No database records to display."), m_gridCanvas);
        m_gridLayout->addWidget(emptyLabel, 0, 0);
        return;
    }

    const int cols = m_model->columnCount();
    const int rows = m_model->rowCount();
    const int gridCols = computeColumnCount();
    m_lastColumnCount = gridCols;

    QStringList headers;
    headers.reserve(cols);
    int accentCol = (cols >= 2) ? 1 : 0;
    for (int c = 0; c < cols; ++c) {
        QString h = (rows > 0) ? m_model->rawValue(0, c).trimmed() : QString{};
        if (h.compare(QStringLiteral("Status"), Qt::CaseInsensitive) == 0
            || h.compare(QStringLiteral("Category"), Qt::CaseInsensitive) == 0
            || h.compare(QStringLiteral("Stage"), Qt::CaseInsensitive) == 0) {
            accentCol = c;
        }
        if (h.isEmpty()) {
            h = tr("Column %1").arg(FormulaEvaluator::columnIndexToLetters(c));
        }
        headers.append(h);
    }

    const NotionPalette np = NotionTheme::paletteFor(palette());
    m_gridCanvas->setStyleSheet(QStringLiteral("background-color: %1;").arg(UiUtils::toCssHex(np.canvasBg)));
    const QColor cardBg = np.elevatedBg;
    const QColor border = np.border;
    const QColor mutedText = np.textSecondary;
    const QColor badgeBg = np.subtleBg;
    const QColor linkColor = np.accent;

    int cardIndex = 0;
    for (int r = 1; r < rows; ++r) {
        bool hasAny = false;
        for (int c = 0; c < cols; ++c) {
            if (!m_model->rawValue(r, c).trimmed().isEmpty()) {
                hasAny = true;
                break;
            }
        }
        if (!hasAny || !rowMatchesFilter(r)) {
            continue;
        }

        auto* card = new GalleryCardFrame([this, r]() { editCardDetails(r); }, m_gridCanvas);
        card->setObjectName(QStringLiteral("GalleryCard"));
        card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        card->setMinimumWidth(220);
        card->setCursor(Qt::PointingHandCursor);
        card->setContextMenuPolicy(Qt::CustomContextMenu);
        card->setStyleSheet(
            QStringLiteral("QFrame#GalleryCard { background-color: %1; border: 1px solid %2; border-radius: 8px; }"
                           "QFrame#GalleryCard:hover { border: 1px solid %3; }")
                .arg(UiUtils::toCssHex(cardBg), UiUtils::toCssHex(border), UiUtils::toCssHex(np.strongBorder)));

        connect(card, &QWidget::customContextMenuRequested, this, [this, card, r](const QPoint& pos) {
            QMenu menu(card);
            QAction* detailsAct = menu.addAction(tr("Edit Item Details…"));
            QAction* editAct = menu.addAction(tr("Rename Title…"));
            menu.addSeparator();
            QAction* delAct = menu.addAction(tr("Delete Item"));
            connect(detailsAct, &QAction::triggered, this, [this, r]() { editCardDetails(r); });
            connect(editAct, &QAction::triggered, this, [this, r]() { editCardTitle(r); });
            connect(delAct, &QAction::triggered, this, [this, r]() { deleteCardRow(r); });
            menu.exec(card->mapToGlobal(pos));
        });

        auto* cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(0, 0, 0, 10);
        cardLayout->setSpacing(6);

        const QString seedText = m_model->data(m_model->index(r, accentCol), Qt::DisplayRole).toString().trimmed();
        const NotionTagColors coverTone = NotionTheme::tagColors(seedText, np.isDark);
        auto* accentStrip = new QFrame(card);
        accentStrip->setFixedHeight(26);
        accentStrip->setStyleSheet(
            QStringLiteral("background-color: %1; border-top-left-radius: 7px; border-top-right-radius: 7px; "
                           "border-bottom: 1px solid %2;")
                .arg(UiUtils::toCssHex(coverTone.bg), UiUtils::toCssHex(border)));
        cardLayout->addWidget(accentStrip);

        auto* bodyLayout = new QVBoxLayout();
        bodyLayout->setContentsMargins(12, 4, 12, 0);
        bodyLayout->setSpacing(6);

        int checkboxCol = -1;
        bool checkboxChecked = false;
        for (int c = 0; c < cols; ++c) {
            if (SheetModel::parseCheckboxCell(m_model->rawValue(r, c), checkboxChecked)) {
                checkboxCol = c;
                break;
            }
        }

        auto* titleRow = new QHBoxLayout();
        titleRow->setContentsMargins(0, 0, 0, 0);
        titleRow->setSpacing(6);

        if (checkboxCol >= 0) {
            auto* cb = new QCheckBox(card);
            cb->setChecked(checkboxChecked);
            connect(cb, &QCheckBox::toggled, this, [this, r, checkboxCol](bool checked) {
                m_model->setData(
                    m_model->index(r, checkboxCol),
                    checked ? QStringLiteral("[x]") : QStringLiteral("[ ]"),
                    Qt::EditRole);
            });
            titleRow->addWidget(cb, 0, Qt::AlignTop);
        }

        QString titleText = m_model->data(m_model->index(r, 0), Qt::DisplayRole).toString().trimmed();
        if (titleText.isEmpty()) {
            titleText = tr("Untitled Item");
        }
        auto* titleLabel = new QLabel(titleText, card);
        QFont titleFont = titleLabel->font();
        titleFont.setBold(true);
        if (checkboxCol >= 0 && checkboxChecked) {
            titleFont.setStrikeOut(true);
            titleLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiUtils::toCssHex(mutedText)));
        }
        titleLabel->setFont(titleFont);
        titleLabel->setWordWrap(true);
        titleRow->addWidget(titleLabel, 1);
        bodyLayout->addLayout(titleRow);

        int shownProps = 0;
        for (int c = 1; c < cols && shownProps < 5; ++c) {
            if (c == checkboxCol) {
                continue;
            }
            const QString raw = m_model->rawValue(r, c).trimmed();
            if (raw.isEmpty()) {
                continue;
            }

            QString wikiTarget;
            QString wikiLabel;
            if (SheetModel::parseWikilinkCell(raw, wikiTarget, wikiLabel)) {
                auto* linkBtn = new QPushButton(QStringLiteral("↗ %1").arg(wikiLabel), card);
                linkBtn->setFlat(true);
                linkBtn->setCursor(Qt::PointingHandCursor);
                linkBtn->setStyleSheet(
                    QStringLiteral(
                        "QPushButton { color: %1; text-align: left; padding: 1px 0px; "
                        "border: none; text-decoration: underline; font-size: 11px; }")
                        .arg(UiUtils::toCssHex(linkColor)));
                connect(linkBtn, &QPushButton::clicked, this, [this, wikiTarget]() {
                    emit wikilinkActivated(wikiTarget);
                });
                bodyLayout->addWidget(linkBtn, 0, Qt::AlignLeft);
                ++shownProps;
                continue;
            }

            const QString displayVal = m_model->data(m_model->index(r, c), Qt::DisplayRole).toString().trimmed();
            if (displayVal.isEmpty()) {
                continue;
            }

            if (c == accentCol) {
                const NotionTagColors pill = NotionTheme::tagColors(displayVal, np.isDark);
                auto* statusPill = new QLabel(displayVal, card);
                statusPill->setStyleSheet(
                    QStringLiteral(
                        "background-color: %1; color: %2; border-radius: 4px; "
                        "padding: 2px 7px; font-size: 11px; font-weight: 500;")
                        .arg(UiUtils::toCssHex(pill.bg), UiUtils::toCssHex(pill.fg)));
                bodyLayout->addWidget(statusPill, 0, Qt::AlignLeft);
            } else {
                auto* propBadge = new QLabel(QStringLiteral("%1: %2").arg(headers.at(c), displayVal), card);
                propBadge->setWordWrap(true);
                propBadge->setStyleSheet(
                    QStringLiteral(
                        "background-color: %1; color: %2; border-radius: 4px; "
                        "padding: 2px 6px; font-size: 11px;")
                        .arg(UiUtils::toCssHex(badgeBg), UiUtils::toCssHex(mutedText)));
                bodyLayout->addWidget(propBadge);
            }
            ++shownProps;
        }

        bodyLayout->addStretch(1);
        cardLayout->addLayout(bodyLayout, 1);

        m_gridLayout->addWidget(card, cardIndex / gridCols, cardIndex % gridCols);
        ++cardIndex;
    }

    auto* addCardBtn = new QPushButton(tr("+ New Item"), m_gridCanvas);
    addCardBtn->setMinimumHeight(88);
    addCardBtn->setCursor(Qt::PointingHandCursor);
    addCardBtn->setStyleSheet(
        QStringLiteral(
            "QPushButton { background-color: transparent; color: %1; "
            "border: 1px dashed %2; border-radius: 8px; padding: 12px; font-weight: 600; }"
            "QPushButton:hover { background-color: %3; }")
            .arg(UiUtils::toCssHex(mutedText), UiUtils::toCssHex(border), UiUtils::toCssHex(badgeBg)));
    connect(addCardBtn, &QPushButton::clicked, this, &GalleryView::addNewCardItem);
    m_gridLayout->addWidget(addCardBtn, cardIndex / gridCols, cardIndex % gridCols);

    for (int c = 0; c < 5; ++c) {
        m_gridLayout->setColumnStretch(c, c < gridCols ? 1 : 0);
    }

    QTimer::singleShot(0, this, [this, savedScroll]() {
        if (m_scrollArea) {
            m_scrollArea->verticalScrollBar()->setValue(savedScroll);
        }
    });
}

void GalleryView::addNewCardItem()
{
    if (!m_model || m_model->columnCount() <= 0) {
        return;
    }

    bool ok = false;
    const QString title = QInputDialog::getText(
        this,
        tr("New Gallery Item"),
        tr("Item title:"),
        QLineEdit::Normal,
        QString{},
        &ok);
    if (!ok || title.trimmed().isEmpty()) {
        return;
    }

    QVector<QString> newRow(m_model->columnCount());
    newRow[0] = title.trimmed();
    m_model->appendRowWithValues(newRow, tr("Add Gallery Item"));
}

void GalleryView::editCardDetails(int sourceRow)
{
    if (!m_model || sourceRow < 1 || sourceRow >= m_model->rowCount()) {
        return;
    }
    CardDetailDialog dlg(m_model, sourceRow, this);
    dlg.exec();
}

void GalleryView::editCardTitle(int sourceRow)
{
    if (!m_model || sourceRow < 1 || sourceRow >= m_model->rowCount() || m_model->columnCount() <= 0) {
        return;
    }

    bool ok = false;
    const QString updated = QInputDialog::getText(
        this,
        tr("Edit Item Title"),
        tr("Title:"),
        QLineEdit::Normal,
        m_model->rawValue(sourceRow, 0),
        &ok);
    if (ok) {
        m_model->setData(m_model->index(sourceRow, 0), updated.trimmed(), Qt::EditRole);
    }
}

void GalleryView::deleteCardRow(int sourceRow)
{
    if (!m_model || sourceRow < 1 || sourceRow >= m_model->rowCount()) {
        return;
    }
    m_model->removeRowAt(sourceRow);
}
