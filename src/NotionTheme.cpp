#include "NotionTheme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QSettings>
#include <QStringList>
#include <QStyleHints>

#include <array>

namespace {

constexpr auto kSettingsThemeModeKey = "ui/themeMode";
NotionTheme::ThemeMode g_themeMode = NotionTheme::ThemeMode::System;

struct PillPair {
    const char* lightBg;
    const char* lightFg;
    const char* darkBg;
    const char* darkFg;
};

constexpr std::array<PillPair, 8> kNotionPills = {{
    {"#E8DEEE", "#492F64", "#3C2D4A", "#D3B9EC"}, // Purple
    {"#D3E5EF", "#183347", "#1D3547", "#9CD0EE"}, // Blue
    {"#DBEDDB", "#1C3829", "#1E382A", "#9AD4B4"}, // Green
    {"#FDECC8", "#402C1B", "#42341A", "#F2CE83"}, // Yellow / Amber
    {"#FADEC9", "#49290E", "#472C1A", "#F2B88C"}, // Orange
    {"#FFE2DD", "#5D1715", "#4A2221", "#F4A49E"}, // Red / Rose
    {"#F5E0E9", "#4C2337", "#472434", "#EDAAC8"}, // Pink
    {"#E3E2E0", "#32302C", "#333333", "#C7C6C2"}, // Warm Gray
}};

bool detectSystemDark(const QPalette& systemPalette)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (const auto* hints = QGuiApplication::styleHints()) {
        const Qt::ColorScheme scheme = hints->colorScheme();
        if (scheme == Qt::ColorScheme::Dark) {
            return true;
        }
        if (scheme == Qt::ColorScheme::Light) {
            return false;
        }
    }
#endif
    const QColor sysBase = systemPalette.color(QPalette::Base);
    const QColor sysWindow = systemPalette.color(QPalette::Window);
    return sysBase.lightness() < 128 || sysWindow.lightness() < 128;
}

} // namespace

void NotionTheme::loadSavedThemeMode()
{
    QSettings settings;
    const int saved = settings.value(QString::fromLatin1(kSettingsThemeModeKey), 0).toInt();
    if (saved == static_cast<int>(ThemeMode::Light)) {
        g_themeMode = ThemeMode::Light;
    } else if (saved == static_cast<int>(ThemeMode::Dark)) {
        g_themeMode = ThemeMode::Dark;
    } else {
        g_themeMode = ThemeMode::System;
    }
}

NotionTheme::ThemeMode NotionTheme::themeMode() noexcept
{
    return g_themeMode;
}

void NotionTheme::setThemeMode(ThemeMode mode)
{
    g_themeMode = mode;
    QSettings().setValue(QString::fromLatin1(kSettingsThemeModeKey), static_cast<int>(mode));
    if (auto* app = qobject_cast<QApplication*>(QCoreApplication::instance())) {
        applyToApplication(*app);
    }
}

NotionPalette NotionTheme::lightPalette()
{
    NotionPalette np;
    np.isDark = false;
    np.canvasBg = QColor(QStringLiteral("#FFFFFF"));
    np.sidebarBg = QColor(QStringLiteral("#F7F7F5"));
    np.elevatedBg = QColor(QStringLiteral("#FFFFFF"));
    np.subtleBg = QColor(QStringLiteral("#EFEFED"));
    np.activeBg = QColor(QStringLiteral("#E8E8E5"));
    np.border = QColor(QStringLiteral("#E9E9E7"));
    np.strongBorder = QColor(QStringLiteral("#DCDCD8"));

    np.textPrimary = QColor(QStringLiteral("#37352F"));
    np.textSecondary = QColor(QStringLiteral("#787774"));
    np.textTertiary = QColor(QStringLiteral("#A4A39F"));

    np.accent = QColor(QStringLiteral("#2383E2"));
    np.accentHover = QColor(QStringLiteral("#1A6DC4"));
    np.danger = QColor(QStringLiteral("#E03E3E"));
    np.starGold = QColor(QStringLiteral("#DFAB01"));
    return np;
}

NotionPalette NotionTheme::darkPalette()
{
    NotionPalette np;
    np.isDark = true;
    np.canvasBg = QColor(QStringLiteral("#191919"));
    np.sidebarBg = QColor(QStringLiteral("#202020"));
    np.elevatedBg = QColor(QStringLiteral("#252525"));
    np.subtleBg = QColor(QStringLiteral("#2C2C2C"));
    np.activeBg = QColor(QStringLiteral("#333333"));
    np.border = QColor(QStringLiteral("#2F2F2F"));
    np.strongBorder = QColor(QStringLiteral("#3D3D3D"));

    np.textPrimary = QColor(QStringLiteral("#D4D4D4"));
    np.textSecondary = QColor(QStringLiteral("#9B9A97"));
    np.textTertiary = QColor(QStringLiteral("#6E6D6A"));

    np.accent = QColor(QStringLiteral("#2EAADC"));
    np.accentHover = QColor(QStringLiteral("#2383E2"));
    np.danger = QColor(QStringLiteral("#EB5757"));
    np.starGold = QColor(QStringLiteral("#F2C94C"));
    return np;
}

NotionPalette NotionTheme::paletteFor(const QPalette& systemPalette)
{
    if (g_themeMode == ThemeMode::Light) {
        return lightPalette();
    }
    if (g_themeMode == ThemeMode::Dark) {
        return darkPalette();
    }
    return detectSystemDark(systemPalette) ? darkPalette() : lightPalette();
}

QPalette NotionTheme::buildQtPalette(const NotionPalette& np)
{
    QPalette pal;
    pal.setColor(QPalette::Window, np.canvasBg);
    pal.setColor(QPalette::WindowText, np.textPrimary);
    pal.setColor(QPalette::Base, np.canvasBg);
    pal.setColor(QPalette::AlternateBase, np.sidebarBg);
    pal.setColor(QPalette::ToolTipBase, np.elevatedBg);
    pal.setColor(QPalette::ToolTipText, np.textPrimary);
    pal.setColor(QPalette::Text, np.textPrimary);
    pal.setColor(QPalette::Button, np.elevatedBg);
    pal.setColor(QPalette::ButtonText, np.textPrimary);
    pal.setColor(QPalette::Highlight, np.accent);
    pal.setColor(QPalette::HighlightedText, QColor(Qt::white));
    pal.setColor(QPalette::Link, np.accent);
    pal.setColor(QPalette::PlaceholderText, np.textTertiary);
    pal.setColor(QPalette::Mid, np.border);
    pal.setColor(QPalette::Disabled, QPalette::Text, np.textTertiary);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, np.textTertiary);
    return pal;
}

NotionTagColors NotionTheme::tagColors(const QString& seed, bool isDark)
{
    const QString low = seed.trimmed().toLower();

    std::size_t idx = 7;
    if (low == QStringLiteral("done") || low == QStringLiteral("complete")
        || low == QStringLiteral("completed") || low == QStringLiteral("shipped")
        || low == QStringLiteral("approved")) {
        idx = 2; // Green
    } else if (low == QStringLiteral("in progress") || low == QStringLiteral("doing")
               || low == QStringLiteral("active") || low == QStringLiteral("review")) {
        idx = 1; // Blue
    } else if (low == QStringLiteral("blocked") || low == QStringLiteral("urgent")
               || low == QStringLiteral("high") || low == QStringLiteral("bug")) {
        idx = 5; // Red
    } else if (low == QStringLiteral("to do") || low == QStringLiteral("todo")
               || low == QStringLiteral("backlog") || low == QStringLiteral("not started")
               || low == QStringLiteral("uncategorized")) {
        idx = 7; // Warm Gray
    } else if (!low.isEmpty()) {
        std::size_t hash = 0;
        for (const QChar ch : low) {
            hash = hash * 31u + static_cast<std::size_t>(ch.unicode());
        }
        idx = hash % kNotionPills.size();
    }

    const PillPair& pair = kNotionPills[idx];
    return isDark
        ? NotionTagColors{QColor(QLatin1String(pair.darkBg)), QColor(QLatin1String(pair.darkFg))}
        : NotionTagColors{QColor(QLatin1String(pair.lightBg)), QColor(QLatin1String(pair.lightFg))};
}

QString NotionTheme::buildAppStyleSheet(const NotionPalette& np)
{
    const QString scrollThumb = np.isDark ? QStringLiteral("#424242") : QStringLiteral("#D3D1CB");
    const QString scrollHover = np.isDark ? QStringLiteral("#5A5A5A") : QStringLiteral("#AEACA6");

    QString css = QStringLiteral(R"(
QMainWindow {
    background-color: @CANVAS@;
    color: @TEXT@;
}
QSplitter::handle {
    background-color: @BORDER@;
}
QSplitter::handle:horizontal {
    width: 1px;
}
QSplitter::handle:vertical {
    height: 1px;
}
QScrollBar:vertical {
    background: transparent;
    width: 8px;
    margin: 2px 1px 2px 1px;
}
QScrollBar::handle:vertical {
    background: @SCROLL_THUMB@;
    border-radius: 3px;
    min-height: 28px;
}
QScrollBar::handle:vertical:hover {
    background: @SCROLL_HOVER@;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: transparent;
    height: 0px;
}
QScrollBar:horizontal {
    background: transparent;
    height: 8px;
    margin: 1px 2px 1px 2px;
}
QScrollBar::handle:horizontal {
    background: @SCROLL_THUMB@;
    border-radius: 3px;
    min-width: 28px;
}
QScrollBar::handle:horizontal:hover {
    background: @SCROLL_HOVER@;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: transparent;
    width: 0px;
}
QMenu {
    background-color: @ELEVATED@;
    color: @TEXT@;
    border: 1px solid @STRONG_BORDER@;
    border-radius: 8px;
    padding: 5px;
}
QMenu::item {
    padding: 6px 24px 6px 12px;
    border-radius: 5px;
}
QMenu::item:selected {
    background-color: @SUBTLE@;
    color: @TEXT@;
}
QMenu::item:disabled {
    color: @TERTIARY@;
}
QMenu::separator {
    height: 1px;
    background: @BORDER@;
    margin: 4px 8px;
}
QToolTip {
    background-color: @ELEVATED@;
    color: @TEXT@;
    border: 1px solid @STRONG_BORDER@;
    border-radius: 5px;
    padding: 4px 8px;
}
QStatusBar {
    background-color: @CANVAS@;
    color: @SECONDARY@;
    border-top: 1px solid @BORDER@;
    font-size: 11px;
}
QStatusBar::item {
    border: none;
}
QDockWidget {
    color: @TEXT@;
    background-color: @SIDEBAR@;
    titlebar-close-icon: none;
}
QDockWidget::title {
    background: @SIDEBAR@;
    border-bottom: 1px solid @BORDER@;
    padding: 8px 12px;
    font-weight: 600;
}
QToolButton {
    border: none;
    border-radius: 5px;
    padding: 4px 6px;
    color: @TEXT@;
    background: transparent;
}
QToolButton:hover {
    background-color: @SUBTLE@;
}
QToolButton:checked {
    background-color: @ACTIVE@;
}
QToolButton:disabled {
    color: @TERTIARY@;
}
QToolButton::menu-indicator {
    image: none;
    width: 0px;
}
QDialog {
    background-color: @ELEVATED@;
    color: @TEXT@;
}
)");

    css.replace(QStringLiteral("@CANVAS@"), np.canvasBg.name());
    css.replace(QStringLiteral("@SIDEBAR@"), np.sidebarBg.name());
    css.replace(QStringLiteral("@ELEVATED@"), np.elevatedBg.name());
    css.replace(QStringLiteral("@SUBTLE@"), np.subtleBg.name());
    css.replace(QStringLiteral("@ACTIVE@"), np.activeBg.name());
    css.replace(QStringLiteral("@BORDER@"), np.border.name());
    css.replace(QStringLiteral("@STRONG_BORDER@"), np.strongBorder.name());
    css.replace(QStringLiteral("@TEXT@"), np.textPrimary.name());
    css.replace(QStringLiteral("@SECONDARY@"), np.textSecondary.name());
    css.replace(QStringLiteral("@TERTIARY@"), np.textTertiary.name());
    css.replace(QStringLiteral("@SCROLL_THUMB@"), scrollThumb);
    css.replace(QStringLiteral("@SCROLL_HOVER@"), scrollHover);
    return css;
}

void NotionTheme::applyToApplication(QApplication& app)
{
    static bool s_applying = false;
    static bool s_hasSystemPalette = false;
    static QPalette s_systemPalette;

    if (!s_hasSystemPalette) {
        s_systemPalette = app.palette();
        s_hasSystemPalette = true;
    }

    if (s_applying) {
        return;
    }
    s_applying = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{s_applying};

    if (g_themeMode == ThemeMode::System) {
        app.setPalette(s_systemPalette);
        const NotionPalette np = paletteFor(s_systemPalette);
        app.setStyleSheet(buildAppStyleSheet(np));
    } else {
        const NotionPalette np = paletteFor(s_systemPalette);
        app.setPalette(buildQtPalette(np));
        app.setStyleSheet(buildAppStyleSheet(np));
    }
}

QString NotionTheme::preferredProseFontFamily()
{
    const QStringList families = QFontDatabase::families();
    static const QStringList kPreferred = {
        QStringLiteral("Inter"),
        QStringLiteral("Noto Sans"),
        QStringLiteral("Cantarell"),
        QStringLiteral("IBM Plex Sans"),
        QStringLiteral("DejaVu Sans"),
    };
    for (const QString& candidate : kPreferred) {
        if (families.contains(candidate, Qt::CaseInsensitive)) {
            return candidate;
        }
    }
    return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
}

QString NotionTheme::preferredSerifFontFamily()
{
    const QStringList families = QFontDatabase::families();
    static const QStringList kPreferred = {
        QStringLiteral("Newsreader"),
        QStringLiteral("Source Serif 4"),
        QStringLiteral("Noto Serif"),
        QStringLiteral("Georgia"),
        QStringLiteral("Liberation Serif"),
        QStringLiteral("DejaVu Serif"),
    };
    for (const QString& candidate : kPreferred) {
        if (families.contains(candidate, Qt::CaseInsensitive)) {
            return candidate;
        }
    }
    return QStringLiteral("Serif");
}

QString NotionTheme::preferredMonoFontFamily()
{
    const QStringList families = QFontDatabase::families();
    static const QStringList kPreferred = {
        QStringLiteral("JetBrains Mono"),
        QStringLiteral("IBM Plex Mono"),
        QStringLiteral("Fira Code"),
        QStringLiteral("Hack"),
        QStringLiteral("Noto Sans Mono"),
        QStringLiteral("DejaVu Sans Mono"),
    };
    for (const QString& candidate : kPreferred) {
        if (families.contains(candidate, Qt::CaseInsensitive)) {
            return candidate;
        }
    }
    return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
}

QString NotionTheme::fontFamilyForStyle(PageFontStyle style)
{
    switch (style) {
    case PageFontStyle::Serif:
        return preferredSerifFontFamily();
    case PageFontStyle::Mono:
        return preferredMonoFontFamily();
    case PageFontStyle::Default:
    default:
        return preferredProseFontFamily();
    }
}
