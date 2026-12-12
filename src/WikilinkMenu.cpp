#include "WikilinkMenu.h"

#include "NotionTheme.h"
#include "SheetIO.h"
#include "UiUtils.h"

#include <QEvent>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QRect>
#include <QScreen>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString targetTextForSummary(const VaultIndex::PageSummary& summary)
{
    if (SheetIO::isSheetFile(summary.relPath)) {
        return QFileInfo(summary.relPath).fileName();
    }
    if (!summary.displayTitle.trimmed().isEmpty()) {
        return summary.displayTitle.trimmed();
    }
    return QFileInfo(summary.relPath).completeBaseName();
}

} // namespace

WikilinkMenu::WikilinkMenu(QWidget* parent)
    : QFrame(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
{
    setObjectName(QStringLiteral("WikilinkMenu"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(320);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(4);

    m_headerLabel = new QLabel(tr("LINK TO PAGE"), this);
    QFont headerFont = m_headerLabel->font();
    headerFont.setBold(true);
    headerFont.setPointSizeF(std::max(8.0, headerFont.pointSizeF() - 2.0));
    m_headerLabel->setFont(headerFont);
    m_headerLabel->setContentsMargins(6, 2, 6, 2);
    layout->addWidget(m_headerLabel);

    m_listWidget = new QListWidget(this);
    m_listWidget->setFocusPolicy(Qt::NoFocus);
    m_listWidget->setFrameShape(QFrame::NoFrame);
    m_listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_listWidget->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_listWidget->setMaximumHeight(250);
    connect(m_listWidget, &QListWidget::itemClicked, this, &WikilinkMenu::onItemClicked);
    layout->addWidget(m_listWidget);

    applyPaletteStyle();
    hide();
}

void WikilinkMenu::openAt(const QPoint& globalPos, const QVector<VaultIndex::PageSummary>& candidates)
{
    rebuildList(candidates);
    if (m_items.isEmpty()) {
        hide();
        return;
    }

    adjustSize();

    QPoint targetPos = globalPos;
    if (const QScreen* screen = QGuiApplication::screenAt(globalPos)) {
        const QRect avail = screen->availableGeometry();
        if (targetPos.x() + width() > avail.right()) {
            targetPos.setX(std::max(avail.left(), avail.right() - width()));
        }
        if (targetPos.y() + height() > avail.bottom()) {
            targetPos.setY(std::max(avail.top(), globalPos.y() - height() - 24));
        }
    }

    move(targetPos);
    show();
    raise();
}

void WikilinkMenu::updateCandidates(const QVector<VaultIndex::PageSummary>& candidates)
{
    rebuildList(candidates);
    if (m_items.isEmpty()) {
        hide();
        return;
    }
    adjustSize();
}

void WikilinkMenu::moveSelection(int delta)
{
    const int count = m_listWidget->count();
    if (count <= 0) {
        return;
    }
    int row = m_listWidget->currentRow();
    if (row < 0) {
        row = 0;
    } else {
        row = (row + delta) % count;
        if (row < 0) {
            row += count;
        }
    }
    m_listWidget->setCurrentRow(row);
}

bool WikilinkMenu::acceptCurrentSelection()
{
    const int row = m_listWidget->currentRow();
    if (row < 0 || row >= m_items.size()) {
        hide();
        return false;
    }

    const QString target = targetTextForSummary(m_items.at(row));
    hide();
    emit pageChosen(target);
    return true;
}

bool WikilinkMenu::hasMatches() const
{
    return !m_items.isEmpty();
}

void WikilinkMenu::changeEvent(QEvent* event)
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
        applyPaletteStyle();
    }
}

void WikilinkMenu::onItemClicked(QListWidgetItem* item)
{
    if (!item) {
        return;
    }
    const int row = m_listWidget->row(item);
    if (row >= 0 && row < m_items.size()) {
        m_listWidget->setCurrentRow(row);
        if (!acceptCurrentSelection()) {
            hide();
        }
    }
}

void WikilinkMenu::rebuildList(const QVector<VaultIndex::PageSummary>& candidates)
{
    m_listWidget->clear();
    m_items = candidates;

    for (const VaultIndex::PageSummary& entry : m_items) {
        const QString iconPrefix = !entry.icon.isEmpty()
            ? entry.icon
            : (SheetIO::isSheetFile(entry.relPath) ? QStringLiteral("▦") : QStringLiteral("📄"));
        const QString title = entry.displayTitle.isEmpty()
            ? QFileInfo(entry.relPath).completeBaseName()
            : entry.displayTitle;
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  %2   ·   %3").arg(iconPrefix, title, entry.relPath),
            m_listWidget);
        item->setSizeHint(QSize(296, 28));
    }

    if (m_listWidget->count() > 0) {
        m_listWidget->setCurrentRow(0);
    }

    const int visibleRows = std::min(8, m_listWidget->count());
    m_listWidget->setFixedHeight(std::max(32, visibleRows * 29 + 4));
}

void WikilinkMenu::applyPaletteStyle()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());

    setStyleSheet(
        QStringLiteral(
            "QFrame#WikilinkMenu { background-color: %1; border: 1px solid %2; border-radius: 8px; }"
            "QListWidget { background: transparent; color: %3; outline: none; }"
            "QListWidget::item { padding: 4px 8px; border-radius: 4px; }"
            "QListWidget::item:hover { background-color: %4; }"
            "QListWidget::item:selected { background-color: %5; color: %3; }")
            .arg(UiUtils::toCssHex(np.elevatedBg),
                 UiUtils::toCssHex(np.strongBorder),
                 UiUtils::toCssHex(np.textPrimary),
                 UiUtils::toCssHex(np.subtleBg),
                 UiUtils::toCssHex(np.activeBg)));

    m_headerLabel->setStyleSheet(QStringLiteral("color: %1;").arg(UiUtils::toCssHex(np.textTertiary)));
}
