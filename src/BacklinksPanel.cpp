#include "BacklinksPanel.h"

#include "NotionTheme.h"

#include <QAbstractItemView>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QPalette>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace {

constexpr int kBacklinkPathRole = Qt::UserRole + 1;
constexpr int kBacklinkSnippetRole = Qt::UserRole + 2;

class BacklinkItemDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override
    {
        Q_UNUSED(index);
        QFont titleFont = option.font;
        titleFont.setBold(true);

        QFont snippetFont = option.font;
        snippetFont.setPointSizeF(std::max(8.5, snippetFont.pointSizeF() - 1.0));

        const int h = QFontMetrics(titleFont).height() + QFontMetrics(snippetFont).height() + 18;
        return QSize(option.rect.width(), h);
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

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect pillRect = opt.rect.adjusted(4, 2, -4, -2);
        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(np.activeBg);
            painter->drawRoundedRect(pillRect, 5, 5);
        } else if (hovered) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(np.subtleBg);
            painter->drawRoundedRect(pillRect, 5, 5);
        }

        const QRect rect = pillRect.adjusted(8, 5, -8, -5);

        QFont titleFont = opt.font;
        titleFont.setBold(true);
        const QFontMetrics titleMetrics(titleFont);

        painter->setFont(titleFont);
        painter->setPen(np.textPrimary);
        const QRect titleRect(rect.left(), rect.top(), rect.width(), titleMetrics.height());
        painter->drawText(
            titleRect,
            Qt::AlignLeft | Qt::AlignVCenter,
            titleMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, rect.width()));

        const QString snippet = index.data(kBacklinkSnippetRole).toString();
        if (!snippet.isEmpty()) {
            QFont snippetFont = opt.font;
            snippetFont.setPointSizeF(std::max(8.5, snippetFont.pointSizeF() - 1.0));
            const QFontMetrics snippetMetrics(snippetFont);

            painter->setFont(snippetFont);
            painter->setPen(np.textSecondary);
            const QRect snippetRect(rect.left(), titleRect.bottom() + 3, rect.width(), snippetMetrics.height());
            painter->drawText(
                snippetRect,
                Qt::AlignLeft | Qt::AlignVCenter,
                snippetMetrics.elidedText(snippet, Qt::ElideRight, rect.width()));
        }

        painter->restore();
    }
};

} // namespace

BacklinksPanel::BacklinksPanel(QWidget* parent)
    : QDockWidget(tr("Backlinks"), parent)
{
    setObjectName(QStringLiteral("BacklinksDockWidget"));
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);
    setMinimumWidth(240);

    auto* container = new QWidget(this);
    container->setObjectName(QStringLiteral("BacklinksContainer"));
    container->setAttribute(Qt::WA_StyledBackground, true);
    auto* layout = new QVBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_headerLabel = new QLabel(tr("No note open"), container);
    QFont headerFont = m_headerLabel->font();
    headerFont.setBold(true);
    headerFont.setPointSizeF(std::max(9.0, headerFont.pointSizeF() - 1.0));
    m_headerLabel->setFont(headerFont);
    m_headerLabel->setContentsMargins(12, 10, 12, 8);
    layout->addWidget(m_headerLabel);

    m_stack = new QStackedWidget(container);
    layout->addWidget(m_stack, 1);

    // Page 0: Empty state
    auto* emptyPage = new QWidget(m_stack);
    auto* emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(16, 24, 16, 16);
    m_emptyLabel = new QLabel(tr("Open a note to view incoming [[wikilinks]]."), emptyPage);
    m_emptyLabel->setWordWrap(true);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(m_emptyLabel);
    emptyLayout->addStretch(1);
    m_stack->addWidget(emptyPage);

    // Page 1: Backlinks list
    m_listWidget = new QListWidget(m_stack);
    m_listWidget->setFrameShape(QFrame::NoFrame);
    m_listWidget->setMouseTracking(true);
    m_listWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    m_listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_listWidget->setItemDelegate(new BacklinkItemDelegate(m_listWidget));
    connect(m_listWidget, &QListWidget::itemClicked, this, &BacklinksPanel::onItemClicked);
    connect(m_listWidget, &QListWidget::itemActivated, this, &BacklinksPanel::onItemClicked);

    m_stack->addWidget(m_listWidget);
    m_stack->setCurrentIndex(0);

    setWidget(container);
    applyNotionStyle();
}

void BacklinksPanel::setBacklinks(const QString& noteTitle,
                                  const QVector<VaultIndex::BacklinkItem>& items)
{
    m_listWidget->clear();

    if (noteTitle.isEmpty()) {
        clearBacklinks();
        return;
    }

    const qsizetype count = items.size();
    m_headerLabel->setText(
        count == 1
            ? tr("1 BACKLINK TO \"%1\"").arg(noteTitle)
            : tr("%1 BACKLINKS TO \"%2\"").arg(count).arg(noteTitle));

    if (items.isEmpty()) {
        m_emptyLabel->setText(tr("No notes link to [[%1]] yet.").arg(noteTitle));
        m_stack->setCurrentIndex(0);
        return;
    }

    for (const VaultIndex::BacklinkItem& entry : items) {
        auto* item = new QListWidgetItem(entry.sourceTitle, m_listWidget);
        item->setData(kBacklinkPathRole, entry.sourceAbsPath);
        item->setData(kBacklinkSnippetRole, entry.contextSnippet);
        item->setToolTip(QStringLiteral("%1\n%2").arg(entry.sourceRelPath, entry.contextSnippet));
    }

    m_stack->setCurrentIndex(1);
}

void BacklinksPanel::clearBacklinks()
{
    m_listWidget->clear();
    m_headerLabel->setText(tr("NO NOTE OPEN"));
    m_emptyLabel->setText(tr("Open a note to view incoming [[wikilinks]]."));
    m_stack->setCurrentIndex(0);
}

void BacklinksPanel::changeEvent(QEvent* event)
{
    if (m_inChangeEvent) {
        return;
    }
    m_inChangeEvent = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{m_inChangeEvent};

    QDockWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        applyNotionStyle();
    }
}

void BacklinksPanel::applyNotionStyle()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());
    if (QWidget* w = widget()) {
        w->setStyleSheet(QStringLiteral("#BacklinksContainer { background-color: %1; }").arg(np.sidebarBg.name()));
    }
    if (m_headerLabel) {
        m_headerLabel->setStyleSheet(QStringLiteral("color: %1;").arg(np.textSecondary.name()));
    }
    if (m_emptyLabel) {
        m_emptyLabel->setStyleSheet(QStringLiteral("color: %1;").arg(np.textTertiary.name()));
    }
    if (m_listWidget) {
        m_listWidget->setStyleSheet(QStringLiteral("QListWidget { background: transparent; border: none; outline: none; }"));
        m_listWidget->viewport()->update();
    }
}

void BacklinksPanel::onItemClicked(QListWidgetItem* item)
{
    if (!item) {
        return;
    }

    const QString absPath = item->data(kBacklinkPathRole).toString();
    if (!absPath.isEmpty()) {
        emit noteActivated(absPath);
    }
}
