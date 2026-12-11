#include "QuickSwitcherDialog.h"

#include "NotionIcons.h"
#include "NotionTheme.h"
#include "SheetIO.h"
#include "VaultIndex.h"

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QPalette>
#include <QShowEvent>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kRoleKind = Qt::UserRole + 1;
constexpr int kRolePath = Qt::UserRole + 2;
constexpr int kRoleSubtitle = Qt::UserRole + 3;
constexpr int kRoleNewTitle = Qt::UserRole + 4;
constexpr int kRoleIcon = Qt::UserRole + 5;

enum ItemKind : int {
    KindExistingNote = 0,
    KindCreateNewNote = 1
};

class SearchResultDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override
    {
        QFont titleFont = option.font;
        titleFont.setWeight(QFont::DemiBold);
        QFont subFont = option.font;
        subFont.setPointSizeF(std::max(8.5, subFont.pointSizeF() - 1.0));

        const int titleH = QFontMetrics(titleFont).height();
        const int subH = QFontMetrics(subFont).height();
        const bool hasSub = !index.data(kRoleSubtitle).toString().isEmpty();
        const int totalH = hasSub ? (titleH + subH + 18) : (titleH + 18);
        return QSize(option.rect.width(), totalH);
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);

        const NotionPalette np = NotionTheme::paletteFor(opt.palette);
        const bool selected = opt.state.testFlag(QStyle::State_Selected);
        const bool hovered = opt.state.testFlag(QStyle::State_MouseOver);
        const bool isCreate = (index.data(kRoleKind).toInt() == KindCreateNewNote);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect pillRect = opt.rect.adjusted(6, 2, -6, -2);
        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(np.activeBg);
            painter->drawRoundedRect(pillRect, 6, 6);
        } else if (hovered) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(np.subtleBg);
            painter->drawRoundedRect(pillRect, 6, 6);
        }

        const QRect contentRect = pillRect.adjusted(10, 6, -10, -6);

        // Leading page emoji or crisp vector icon
        const int iconColWidth = 24;
        const QRect iconRect(contentRect.left(), contentRect.top() + (contentRect.height() - 18) / 2, 18, 18);
        const QString customEmoji = index.data(kRoleIcon).toString().trimmed();

        if (!customEmoji.isEmpty()) {
            painter->setPen(np.textPrimary);
            painter->drawText(iconRect, Qt::AlignCenter, customEmoji);
        } else if (isCreate) {
            const QIcon plusIcon = NotionIcons::icon(NotionIcons::Kind::Plus, np.accent, 15);
            plusIcon.paint(painter, iconRect, Qt::AlignCenter);
        } else {
            const QString path = index.data(kRolePath).toString();
            const NotionIcons::Kind kind = SheetIO::isSheetFile(path)
                ? NotionIcons::Kind::Database
                : NotionIcons::Kind::Page;
            const QIcon vecIcon = NotionIcons::icon(kind, np.textSecondary, 15);
            vecIcon.paint(painter, iconRect, Qt::AlignCenter);
        }

        const int textLeft = contentRect.left() + iconColWidth;
        const int textWidth = std::max(40, contentRect.width() - iconColWidth);

        QFont titleFont = opt.font;
        titleFont.setWeight(QFont::DemiBold);
        const QFontMetrics titleMetrics(titleFont);

        const QColor titleColor = isCreate ? np.accent : np.textPrimary;
        const QString titleText = titleMetrics.elidedText(
            index.data(Qt::DisplayRole).toString(),
            Qt::ElideRight,
            textWidth);

        painter->setFont(titleFont);
        painter->setPen(titleColor);
        const QRect titleRect(textLeft, contentRect.top(), textWidth, titleMetrics.height());
        painter->drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter, titleText);

        const QString subtitle = index.data(kRoleSubtitle).toString();
        if (!subtitle.isEmpty()) {
            QFont subFont = opt.font;
            subFont.setPointSizeF(std::max(8.5, subFont.pointSizeF() - 1.0));
            const QFontMetrics subMetrics(subFont);

            const QString elidedSub = subMetrics.elidedText(subtitle, Qt::ElideRight, textWidth);
            painter->setFont(subFont);
            painter->setPen(np.textTertiary);
            const QRect subRect(
                textLeft,
                titleRect.bottom() + 2,
                textWidth,
                subMetrics.height());
            painter->drawText(subRect, Qt::AlignLeft | Qt::AlignVCenter, elidedSub);
        }

        painter->restore();
    }
};

} // namespace

QuickSwitcherDialog::QuickSwitcherDialog(const VaultIndex* index, QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint)
    , m_index(index)
{
    setModal(true);
    setMinimumWidth(580);
    setMaximumHeight(490);

    const NotionPalette np = NotionTheme::paletteFor(palette());

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("NotionCommandPalette"));
    frame->setAttribute(Qt::WA_StyledBackground, true);
    frame->setStyleSheet(QStringLiteral(
        "#NotionCommandPalette { background-color: %1; border: 1px solid %2; border-radius: 10px; }"
        "QLineEdit#NotionPaletteInput { background: transparent; color: %3; border: none; "
        "padding: 10px 8px; font-size: 14px; }"
        "QListWidget#NotionPaletteList { background: transparent; border: none; outline: none; }")
                             .arg(np.elevatedBg.name(), np.strongBorder.name(), np.textPrimary.name()));
    outerLayout->addWidget(frame);

    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_searchInput = new QLineEdit(frame);
    m_searchInput->setObjectName(QStringLiteral("NotionPaletteInput"));
    m_searchInput->setPlaceholderText(tr("Search pages, databases, or content…"));
    m_searchInput->setClearButtonEnabled(true);
    m_searchInput->addAction(
        NotionIcons::icon(NotionIcons::Kind::Search, np.textTertiary, 16),
        QLineEdit::LeadingPosition);
    m_searchInput->installEventFilter(this);
    layout->addWidget(m_searchInput);

    auto* topDivider = new QFrame(frame);
    topDivider->setFixedHeight(1);
    topDivider->setStyleSheet(QStringLiteral("background-color: %1;").arg(np.border.name()));
    layout->addWidget(topDivider);

    m_resultsList = new QListWidget(frame);
    m_resultsList->setObjectName(QStringLiteral("NotionPaletteList"));
    m_resultsList->setFrameShape(QFrame::NoFrame);
    m_resultsList->setMouseTracking(true);
    m_resultsList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_resultsList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_resultsList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_resultsList->setUniformItemSizes(false);
    m_resultsList->setItemDelegate(new SearchResultDelegate(m_resultsList));
    layout->addWidget(m_resultsList, 1);

    auto* bottomDivider = new QFrame(frame);
    bottomDivider->setFixedHeight(1);
    bottomDivider->setStyleSheet(QStringLiteral("background-color: %1;").arg(np.border.name()));
    layout->addWidget(bottomDivider);

    m_hintLabel = new QLabel(tr("↑↓ Navigate   ·   ↵ Open   ·   Esc Close"), frame);
    m_hintLabel->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; padding: 7px 14px; font-size: 11px; }")
                                   .arg(np.textTertiary.name()));
    layout->addWidget(m_hintLabel);

    connect(m_searchInput, &QLineEdit::textChanged, this, &QuickSwitcherDialog::onQueryChanged);
    connect(m_resultsList, &QListWidget::itemClicked, this, &QuickSwitcherDialog::onItemClicked);
    connect(m_resultsList, &QListWidget::itemActivated, this, &QuickSwitcherDialog::onItemClicked);

    populateResults(QString{});
}

QuickSwitcherDialog::Action QuickSwitcherDialog::selectedAction() const noexcept
{
    return m_action;
}

QString QuickSwitcherDialog::selectedFilePath() const noexcept
{
    return m_selectedFilePath;
}

QString QuickSwitcherDialog::newNoteTitle() const noexcept
{
    return m_newNoteTitle;
}

bool QuickSwitcherDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_searchInput && event->type() == QEvent::KeyPress) {
        const auto* keyEvent = static_cast<QKeyEvent*>(event);
        switch (keyEvent->key()) {
        case Qt::Key_Down:
            moveSelection(1);
            return true;
        case Qt::Key_Up:
            moveSelection(-1);
            return true;
        case Qt::Key_PageDown:
            moveSelection(5);
            return true;
        case Qt::Key_PageUp:
            moveSelection(-5);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            activateCurrentItem();
            return true;
        case Qt::Key_Escape:
            reject();
            return true;
        default:
            break;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void QuickSwitcherDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);

    if (const QWidget* parentWin = parentWidget()) {
        const QRect parentGeo = parentWin->frameGeometry();
        const int targetWidth = std::clamp(parentGeo.width() / 2, 520, 680);
        const int targetHeight = std::clamp(parentGeo.height() / 2, 340, 460);
        resize(targetWidth, targetHeight);

        const int x = parentGeo.center().x() - width() / 2;
        const int y = parentGeo.top() + std::max(48, parentGeo.height() / 7);
        move(x, y);
    }

    m_searchInput->setFocus();
    m_searchInput->selectAll();
}

void QuickSwitcherDialog::onQueryChanged(const QString& query)
{
    populateResults(query);
}

void QuickSwitcherDialog::populateResults(const QString& query)
{
    m_resultsList->clear();

    if (!m_index || !m_index->isReady()) {
        return;
    }

    const QVector<VaultIndex::SearchResult> matches = m_index->search(query, 30);
    for (const VaultIndex::SearchResult& res : matches) {
        auto* item = new QListWidgetItem(res.title, m_resultsList);
        item->setData(kRoleKind, KindExistingNote);
        item->setData(kRolePath, res.absPath);
        item->setData(kRoleIcon, res.icon);

        if (!res.snippet.isEmpty()) {
            item->setData(kRoleSubtitle, QStringLiteral("%1  ·  %2").arg(res.relPath, res.snippet));
        } else {
            item->setData(kRoleSubtitle, res.relPath);
        }
    }

    QString cleanedQuery = query.trimmed();
    if (cleanedQuery.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        cleanedQuery.chop(3);
        cleanedQuery = cleanedQuery.trimmed();
    }

    if (!cleanedQuery.isEmpty()
        && isValidNewNoteTitle(cleanedQuery)
        && !m_index->hasExactTitleMatch(cleanedQuery)) {
        auto* createItem = new QListWidgetItem(
            tr("Create new page \"%1\"").arg(cleanedQuery),
            m_resultsList);
        createItem->setData(kRoleKind, KindCreateNewNote);
        createItem->setData(kRoleNewTitle, cleanedQuery);
        createItem->setData(kRoleSubtitle, tr("Create and open in workspace"));
    }

    if (m_resultsList->count() > 0) {
        m_resultsList->setCurrentRow(0);
    }
}

void QuickSwitcherDialog::moveSelection(int delta)
{
    const int count = m_resultsList->count();
    if (count == 0) {
        return;
    }

    int row = m_resultsList->currentRow();
    if (row < 0) {
        row = 0;
    } else {
        row = std::clamp(row + delta, 0, count - 1);
    }

    m_resultsList->setCurrentRow(row);
    m_resultsList->scrollToItem(m_resultsList->currentItem());
}

void QuickSwitcherDialog::activateCurrentItem()
{
    QListWidgetItem* current = m_resultsList->currentItem();
    if (!current && m_resultsList->count() > 0) {
        current = m_resultsList->item(0);
    }
    if (current) {
        onItemClicked(current);
    }
}

void QuickSwitcherDialog::onItemClicked(QListWidgetItem* item)
{
    if (!item) {
        return;
    }

    const int kind = item->data(kRoleKind).toInt();
    if (kind == KindCreateNewNote) {
        m_action = Action::CreateNew;
        m_newNoteTitle = item->data(kRoleNewTitle).toString();
        m_selectedFilePath.clear();
        accept();
        return;
    }

    m_action = Action::OpenExisting;
    m_selectedFilePath = item->data(kRolePath).toString();
    m_newNoteTitle.clear();
    accept();
}

bool QuickSwitcherDialog::isValidNewNoteTitle(const QString& title)
{
    if (title.isEmpty() || title == QStringLiteral(".") || title == QStringLiteral("..")) {
        return false;
    }
    return !title.contains(QLatin1Char('/')) && !title.contains(QLatin1Char('\\'));
}
