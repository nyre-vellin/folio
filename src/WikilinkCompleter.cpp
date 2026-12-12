#include "WikilinkCompleter.h"

#include "NotionTheme.h"
#include "SheetIO.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPainter>
#include <QRect>
#include <QScreen>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kTargetTitleRole = Qt::UserRole + 1;
constexpr int kSubtitleRole = Qt::UserRole + 2;
constexpr int kBadgeRole = Qt::UserRole + 3;

class WikilinkItemDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override
    {
        Q_UNUSED(option);
        Q_UNUSED(index);
        return QSize(316, 40);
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

        if (selected || hovered) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(selected ? np.selectedBg : np.hoverBg);
            painter->drawRoundedRect(opt.rect.adjusted(4, 2, -4, -2), 6, 6);
        }

        const QRect badgeRect(opt.rect.left() + 10, opt.rect.top() + 8, 24, 24);
        painter->setPen(Qt::NoPen);
        painter->setBrush(np.subtleBg);
        painter->drawRoundedRect(badgeRect, 5, 5);

        painter->setPen(np.textPrimary);
        QFont badgeFont = opt.font;
        badgeFont.setPointSizeF(10.0);
        painter->setFont(badgeFont);
        painter->drawText(badgeRect, Qt::AlignCenter, index.data(kBadgeRole).toString());

        const int textLeft = badgeRect.right() + 9;
        const int textWidth = std::max(40, opt.rect.right() - textLeft - 10);

        QFont titleFont = opt.font;
        titleFont.setBold(true);
        titleFont.setPointSizeF(9.5);
        const QFontMetrics titleFm(titleFont);
        painter->setFont(titleFont);
        painter->setPen(np.textPrimary);
        painter->drawText(
            QRect(textLeft, opt.rect.top() + 5, textWidth, titleFm.height()),
            Qt::AlignLeft | Qt::AlignVCenter,
            titleFm.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textWidth));

        const QString subtitle = index.data(kSubtitleRole).toString();
        if (!subtitle.isEmpty()) {
            QFont subFont = opt.font;
            subFont.setPointSizeF(8.3);
            const QFontMetrics subFm(subFont);
            painter->setFont(subFont);
            painter->setPen(np.textSecondary);
            painter->drawText(
                QRect(textLeft, opt.rect.top() + 21, textWidth, subFm.height()),
                Qt::AlignLeft | Qt::AlignVCenter,
                subFm.elidedText(subtitle, Qt::ElideRight, textWidth));
        }

        painter->restore();
    }
};

} // namespace

WikilinkCompleter::WikilinkCompleter(QWidget* parent)
    : QFrame(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
{
    setObjectName(QStringLiteral("WikilinkCompleterPopup"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(328);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 6, 4, 6);
    layout->setSpacing(4);

    m_headerLabel = new QLabel(tr("LINK TO PAGE"), this);
    m_headerLabel->setContentsMargins(10, 2, 10, 2);
    QFont headerFont = m_headerLabel->font();
    headerFont.setBold(true);
    headerFont.setPointSizeF(8.0);
    m_headerLabel->setFont(headerFont);
    layout->addWidget(m_headerLabel);

    m_listWidget = new QListWidget(this);
    m_listWidget->setFrameShape(QFrame::NoFrame);
    m_listWidget->setFocusPolicy(Qt::NoFocus);
    m_listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_listWidget->setMouseTracking(true);
    m_listWidget->setItemDelegate(new WikilinkItemDelegate(m_listWidget));
    connect(m_listWidget, &QListWidget::itemClicked, this, &WikilinkCompleter::onItemClicked);
    layout->addWidget(m_listWidget, 1);

    applyPaletteStyles();
    hide();
}

void WikilinkCompleter::setVaultIndex(VaultIndex* index)
{
    m_vaultIndex = index;
}

void WikilinkCompleter::openAt(const QPoint& globalPos, const QString& initialQuery)
{
    populateList(initialQuery);
    if (!hasMatches()) {
        hide();
        return;
    }

    const int visibleRows = std::min<int>(static_cast<int>(m_results.size()), kMaxResults);
    const int targetHeight = std::min(344, visibleRows * 40 + 34);
    resize(width(), targetHeight);

    QPoint pos = globalPos;
    if (const QScreen* screen = QGuiApplication::screenAt(globalPos)) {
        const QRect avail = screen->availableGeometry();
        if (pos.x() + width() > avail.right()) {
            pos.setX(std::max(avail.left(), avail.right() - width() - 8));
        }
        if (pos.y() + height() > avail.bottom()) {
            pos.setY(std::max(avail.top(), globalPos.y() - height() - 28));
        }
    }

    move(pos);
    show();
    raise();
}

void WikilinkCompleter::updateFilter(const QString& query)
{
    populateList(query);
    if (!hasMatches()) {
        hide();
        return;
    }

    const int visibleRows = std::min<int>(static_cast<int>(m_results.size()), kMaxResults);
    const int targetHeight = std::min(344, visibleRows * 40 + 34);
    resize(width(), targetHeight);
}

void WikilinkCompleter::moveSelection(int delta)
{
    const int count = m_listWidget->count();
    if (count <= 0) {
        return;
    }
    int next = m_listWidget->currentRow() + delta;
    if (next < 0) {
        next = count - 1;
    } else if (next >= count) {
        next = 0;
    }
    m_listWidget->setCurrentRow(next);
}

bool WikilinkCompleter::acceptCurrentSelection()
{
    const QListWidgetItem* item = m_listWidget->currentItem();
    if (!item) {
        hide();
        return false;
    }

    const QString target = item->data(kTargetTitleRole).toString();
    hide();
    if (target.isEmpty()) {
        return false;
    }

    emit linkChosen(target);
    return true;
}

bool WikilinkCompleter::hasMatches() const
{
    return !m_results.isEmpty();
}

void WikilinkCompleter::changeEvent(QEvent* event)
{
    QFrame::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        applyPaletteStyles();
    }
}

void WikilinkCompleter::onItemClicked(QListWidgetItem* item)
{
    if (!item) {
        return;
    }
    m_listWidget->setCurrentItem(item);
    static_cast<void>(acceptCurrentSelection());
}

void WikilinkCompleter::applyPaletteStyles()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());

    setStyleSheet(QStringLiteral(
        "QFrame#WikilinkCompleterPopup {"
        "  background-color: %1;"
        "  border: 1px solid %2;"
        "  border-radius: 8px;"
        "}"
        "QListWidget {"
        "  background: transparent;"
        "  border: none;"
        "  outline: none;"
        "}")
                      .arg(np.elevatedBg.name(), np.strongBorder.name()));

    if (m_headerLabel) {
        m_headerLabel->setStyleSheet(QStringLiteral("QLabel { color: %1; }").arg(np.textTertiary.name()));
    }
}

void WikilinkCompleter::populateList(const QString& query)
{
    m_listWidget->clear();
    m_results.clear();

    if (!m_vaultIndex || !m_vaultIndex->isReady()) {
        return;
    }

    m_results = m_vaultIndex->search(query, kMaxResults);
    for (const VaultIndex::SearchResult& res : m_results) {
        const bool isSheet = SheetIO::isSheetFile(res.relPath);
        const QString displayTitle = res.title;
        const QString insertTarget = isSheet
            ? QFileInfo(res.relPath).fileName()
            : res.title;
        const QString badge = !res.icon.trimmed().isEmpty()
            ? res.icon.trimmed()
            : (isSheet ? QStringLiteral("📊") : QStringLiteral("📄"));

        auto* item = new QListWidgetItem(displayTitle, m_listWidget);
        item->setData(kTargetTitleRole, insertTarget);
        item->setData(kSubtitleRole, res.relPath);
        item->setData(kBadgeRole, badge);
    }

    if (m_listWidget->count() > 0) {
        m_listWidget->setCurrentRow(0);
    }
}
