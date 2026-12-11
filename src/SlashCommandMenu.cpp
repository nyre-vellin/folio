#include "SlashCommandMenu.h"

#include <QApplication>
#include <QColor>
#include <QDate>
#include <QEvent>
#include <QFont>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPalette>
#include <QRect>
#include <QScreen>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QColor blendColor(const QColor& a, const QColor& b, qreal t)
{
    const qreal clamped = std::clamp(t, 0.0, 1.0);
    return QColor::fromRgbF(
        a.redF() * (1.0 - clamped) + b.redF() * clamped,
        a.greenF() * (1.0 - clamped) + b.greenF() * clamped,
        a.blueF() * (1.0 - clamped) + b.blueF() * clamped,
        1.0);
}

QString toCssHex(const QColor& c)
{
    return c.name(QColor::HexRgb);
}

} // namespace

SlashCommandMenu::SlashCommandMenu(QWidget* parent)
    : QFrame(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
{
    setObjectName(QStringLiteral("SlashCommandMenu"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    setFixedWidth(300);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(4);

    m_headerLabel = new QLabel(tr("BASIC BLOCKS"), this);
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
    m_listWidget->setMaximumHeight(280);
    connect(m_listWidget, &QListWidget::itemClicked, this, &SlashCommandMenu::onItemClicked);
    layout->addWidget(m_listWidget);

    populateCommands();
    applyPaletteStyle();
    hide();
}

void SlashCommandMenu::populateCommands()
{
    m_allCommands = {
        {QStringLiteral("h1"), QStringLiteral("H1"), tr("Heading 1"), tr("Large section heading"),
         QStringLiteral("h1 heading title large"), QStringLiteral("# "), 0},
        {QStringLiteral("h2"), QStringLiteral("H2"), tr("Heading 2"), tr("Medium section heading"),
         QStringLiteral("h2 heading medium"), QStringLiteral("## "), 0},
        {QStringLiteral("h3"), QStringLiteral("H3"), tr("Heading 3"), tr("Small subsection heading"),
         QStringLiteral("h3 heading small"), QStringLiteral("### "), 0},
        {QStringLiteral("todo"), QStringLiteral("☑"), tr("To-do list"), tr("Track tasks with a checkbox"),
         QStringLiteral("todo task checkbox check"), QStringLiteral("- [ ] "), 0},
        {QStringLiteral("bullet"), QStringLiteral("•"), tr("Bulleted list"), tr("Create a simple bulleted list"),
         QStringLiteral("bullet list ul"), QStringLiteral("- "), 0},
        {QStringLiteral("number"), QStringLiteral("1."), tr("Numbered list"), tr("Create a list with numbering"),
         QStringLiteral("number numbered ordered list ol"), QStringLiteral("1. "), 0},
        {QStringLiteral("toggle"), QStringLiteral("▸"), tr("Toggle list"), tr("Collapsible details block"),
         QStringLiteral("toggle collapse details summary accordion"),
         QStringLiteral("<details>\n<summary>Toggle title</summary>\n\nDetails here\n</details>\n"), 27},
        {QStringLiteral("quote"), QStringLiteral("❝"), tr("Quote"), tr("Capture a quotation"),
         QStringLiteral("quote blockquote"), QStringLiteral("> "), 0},
        {QStringLiteral("callout_note"), QStringLiteral("💡"), tr("Callout — Note"), tr("Highlighted note callout box"),
         QStringLiteral("callout note info box highlight"), QStringLiteral("> [!NOTE] "), 0},
        {QStringLiteral("callout_tip"), QStringLiteral("✅"), tr("Callout — Tip"), tr("Helpful tip callout box"),
         QStringLiteral("callout tip hint green"), QStringLiteral("> [!TIP] "), 0},
        {QStringLiteral("callout_warn"), QStringLiteral("⚠️"), tr("Callout — Warning"), tr("Warning or caution box"),
         QStringLiteral("callout warning alert caution"), QStringLiteral("> [!WARNING] "), 0},
        {QStringLiteral("code"), QStringLiteral("</>"), tr("Code block"), tr("Fenced code snippet"),
         QStringLiteral("code fence snippet programming"), QStringLiteral("```\n\n```"), 4},
        {QStringLiteral("table"), QStringLiteral("▦"), tr("Table"), tr("Simple 3-column Markdown table"),
         QStringLiteral("table grid columns markdown"),
         QStringLiteral("| Column 1 | Column 2 | Column 3 |\n| --- | --- | --- |\n|  |  |  |\n"), 0},
        {QStringLiteral("divider"), QStringLiteral("―"), tr("Divider"), tr("Visual horizontal separator"),
         QStringLiteral("divider hr line separator rule"), QStringLiteral("---\n"), 0},
        {QStringLiteral("link"), QStringLiteral("↗"), tr("Link to page"), tr("Insert a [[wikilink]] to another page"),
         QStringLiteral("link page wikilink reference"), QStringLiteral("[[]]"), 2},
        {QStringLiteral("date"), QStringLiteral("📅"), tr("Today's date"), tr("Insert current ISO date"),
         QStringLiteral("date today calendar time"), QStringLiteral("__TODAY__"), 0},
    };
}

void SlashCommandMenu::openAt(const QPoint& globalPos, const QString& initialFilter)
{
    rebuildList(initialFilter);
    if (m_filteredCommands.isEmpty()) {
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

void SlashCommandMenu::updateFilter(const QString& filterText)
{
    rebuildList(filterText);
    if (m_filteredCommands.isEmpty()) {
        hide();
        return;
    }
    adjustSize();
}

void SlashCommandMenu::moveSelection(int delta)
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

bool SlashCommandMenu::acceptCurrentSelection()
{
    const int row = m_listWidget->currentRow();
    if (row < 0 || row >= m_filteredCommands.size()) {
        hide();
        return false;
    }

    SlashCommandItem chosen = m_filteredCommands.at(row);
    if (chosen.insertText == QStringLiteral("__TODAY__")) {
        chosen.insertText = QDate::currentDate().toString(Qt::ISODate);
    }

    hide();
    emit commandChosen(chosen);
    return true;
}

bool SlashCommandMenu::hasMatches() const
{
    return !m_filteredCommands.isEmpty();
}

void SlashCommandMenu::changeEvent(QEvent* event)
{
    static const void* inCall = nullptr;
    if (inCall == this) return;
    struct Guard { const void*& p; const void* prev; ~Guard() { p = prev; } } guard{inCall, inCall};
    inCall = this;

    QFrame::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        applyPaletteStyle();
    }
}

void SlashCommandMenu::onItemClicked(QListWidgetItem* item)
{
    if (!item) {
        return;
    }
    const int row = m_listWidget->row(item);
    if (row >= 0 && row < m_filteredCommands.size()) {
        m_listWidget->setCurrentRow(row);
        acceptCurrentSelection();
    }
}

void SlashCommandMenu::rebuildList(const QString& filterText)
{
    m_listWidget->clear();
    m_filteredCommands.clear();

    const QString query = filterText.trimmed();
    for (const SlashCommandItem& cmd : m_allCommands) {
        const bool match = query.isEmpty()
            || cmd.title.contains(query, Qt::CaseInsensitive)
            || cmd.keywords.contains(query, Qt::CaseInsensitive)
            || cmd.description.contains(query, Qt::CaseInsensitive);
        if (!match) {
            continue;
        }

        m_filteredCommands.append(cmd);
        auto* item = new QListWidgetItem(
            QStringLiteral("%1   %2  —  %3").arg(cmd.icon, cmd.title, cmd.description),
            m_listWidget);
        item->setSizeHint(QSize(276, 30));
    }

    if (m_listWidget->count() > 0) {
        m_listWidget->setCurrentRow(0);
    }

    const int visibleRows = std::min(8, m_listWidget->count());
    m_listWidget->setFixedHeight(std::max(34, visibleRows * 31 + 4));
}

void SlashCommandMenu::applyPaletteStyle()
{
    const QPalette pal = palette();
    const QColor base = pal.color(QPalette::Base);
    const QColor text = pal.color(QPalette::Text);
    const QColor highlight = pal.color(QPalette::Highlight);
    const QColor highlightText = pal.color(QPalette::HighlightedText);
    const bool dark = base.lightnessF() < 0.5;

    const QColor popupBg = dark ? blendColor(base, QColor(255, 255, 255), 0.05) : base;
    const QColor border = blendColor(text, base, dark ? 0.76 : 0.80);
    const QColor muted = blendColor(text, base, dark ? 0.42 : 0.46);

    setStyleSheet(
        QStringLiteral(
            "QFrame#SlashCommandMenu { background-color: %1; border: 1px solid %2; border-radius: 8px; }"
            "QListWidget { background: transparent; color: %3; outline: none; }"
            "QListWidget::item { padding: 4px 8px; border-radius: 4px; }"
            "QListWidget::item:selected { background-color: %4; color: %5; }")
            .arg(toCssHex(popupBg), toCssHex(border), toCssHex(text), toCssHex(highlight), toCssHex(highlightText)));

    m_headerLabel->setStyleSheet(QStringLiteral("color: %1;").arg(toCssHex(muted)));
}
