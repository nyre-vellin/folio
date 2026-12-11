#include "QuickSwitcherDialog.h"

#include "VaultIndex.h"

#include <QAbstractItemView>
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
        titleFont.setBold(true);
        QFont subFont = option.font;
        subFont.setPointSizeF(std::max(8.5, subFont.pointSizeF() - 1.0));

        const int titleH = QFontMetrics(titleFont).height();
        const int subH = QFontMetrics(subFont).height();
        const bool hasSub = !index.data(kRoleSubtitle).toString().isEmpty();
        const int totalH = hasSub ? (titleH + subH + 16) : (titleH + 16);
        return QSize(option.rect.width(), totalH);
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);

        painter->save();
        opt.text.clear();
        opt.icon = QIcon();
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const bool selected = opt.state.testFlag(QStyle::State_Selected);
        const bool isCreate = (index.data(kRoleKind).toInt() == KindCreateNewNote);

        const QRect contentRect = opt.rect.adjusted(12, 7, -12, -7);

        QFont titleFont = opt.font;
        titleFont.setBold(true);
        const QFontMetrics titleMetrics(titleFont);

        QColor titleColor = selected
            ? opt.palette.color(QPalette::HighlightedText)
            : (isCreate ? opt.palette.color(QPalette::Link) : opt.palette.color(QPalette::Text));

        const QString titleText = titleMetrics.elidedText(
            index.data(Qt::DisplayRole).toString(),
            Qt::ElideRight,
            contentRect.width());

        painter->setFont(titleFont);
        painter->setPen(titleColor);
        const QRect titleRect(contentRect.left(), contentRect.top(), contentRect.width(), titleMetrics.height());
        painter->drawText(titleRect, Qt::AlignLeft | Qt::AlignVCenter, titleText);

        const QString subtitle = index.data(kRoleSubtitle).toString();
        if (!subtitle.isEmpty()) {
            QFont subFont = opt.font;
            subFont.setPointSizeF(std::max(8.5, subFont.pointSizeF() - 1.0));
            const QFontMetrics subMetrics(subFont);

            QColor subColor = selected
                ? opt.palette.color(QPalette::HighlightedText)
                : opt.palette.color(QPalette::PlaceholderText);
            if (!subColor.isValid()) {
                subColor = opt.palette.color(QPalette::Mid);
            }
            if (selected) {
                subColor.setAlphaF(0.85);
            }

            const QString elidedSub = subMetrics.elidedText(subtitle, Qt::ElideRight, contentRect.width());
            painter->setFont(subFont);
            painter->setPen(subColor);
            const QRect subRect(
                contentRect.left(),
                titleRect.bottom() + 2,
                contentRect.width(),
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
    setMinimumWidth(560);
    setMaximumHeight(480);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* frame = new QFrame(this);
    frame->setFrameShape(QFrame::StyledPanel);
    frame->setFrameShadow(QFrame::Plain);
    outerLayout->addWidget(frame);

    auto* layout = new QVBoxLayout(frame);
    layout->setContentsMargins(10, 10, 10, 8);
    layout->setSpacing(8);

    m_searchInput = new QLineEdit(frame);
    m_searchInput->setPlaceholderText(tr("Jump to note or search content..."));
    m_searchInput->setClearButtonEnabled(true);
    QFont inputFont = m_searchInput->font();
    inputFont.setPointSizeF(std::max(11.0, inputFont.pointSizeF() + 1.0));
    m_searchInput->setFont(inputFont);
    m_searchInput->installEventFilter(this);
    layout->addWidget(m_searchInput);

    m_resultsList = new QListWidget(frame);
    m_resultsList->setFrameShape(QFrame::NoFrame);
    m_resultsList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_resultsList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_resultsList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_resultsList->setUniformItemSizes(false);
    m_resultsList->setItemDelegate(new SearchResultDelegate(m_resultsList));
    layout->addWidget(m_resultsList, 1);

    m_hintLabel = new QLabel(tr("Up/Down: Navigate   Enter: Open   Esc: Close"), frame);
    QFont hintFont = m_hintLabel->font();
    hintFont.setPointSizeF(std::max(8.5, hintFont.pointSizeF() - 1.0));
    m_hintLabel->setFont(hintFont);
    QPalette hintPal = m_hintLabel->palette();
    hintPal.setColor(QPalette::WindowText, palette().color(QPalette::PlaceholderText));
    m_hintLabel->setPalette(hintPal);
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
            tr("Create new note \"%1.md\"").arg(cleanedQuery),
            m_resultsList);
        createItem->setData(kRoleKind, KindCreateNewNote);
        createItem->setData(kRoleNewTitle, cleanedQuery);
        createItem->setData(kRoleSubtitle, tr("Create and open in vault"));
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
