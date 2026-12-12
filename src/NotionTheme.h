#pragma once

#include <QColor>
#include <QPalette>
#include <QString>

class QApplication;

struct NotionPalette {
    bool isDark{false};

    QColor canvasBg;      // Main page / topbar background (#FFFFFF / #191919)
    QColor sidebarBg;     // Warm sidebar background (#F7F7F5 / #202020)
    QColor elevatedBg;    // Popups, cards, command palette (#FFFFFF / #252525)
    QColor subtleBg;      // Hover pills, code inline bg (#EFEFED / #2C2C2C)
    QColor activeBg;      // Selected sidebar item (#EAEAE7 / #333333)
    QColor border;        // Subtle 1px dividers (#E9E9E7 / #2F2F2F)
    QColor strongBorder;  // Popup/card outlines (#DFDFDC / #3B3B3B)

    QColor textPrimary;   // Main Notion ink (#37352F / #D4D4D4)
    QColor textSecondary; // Muted labels (#787774 / #9B9A97)
    QColor textTertiary;  // Subtle placeholders & hints (#9B9A97 / #6E6D6A)

    QColor accent;        // Notion primary action blue (#2383E2 / #2EAADC)
    QColor accentHover;   // Primary button hover (#1B6EC2 / #2383E2)
    QColor danger;        // Destructive hover (#EB5757)
    QColor starGold;      // Favorite star (#DFAB01)
};

struct NotionTagColors {
    QColor bg;
    QColor fg;
};

class NotionTheme final
{
public:
    enum class ThemeMode : int {
        System = 0,
        Light = 1,
        Dark = 2,
    };

    enum class PageFontStyle : int {
        Default = 0,
        Serif = 1,
        Mono = 2,
    };

    static void loadSavedThemeMode();
    [[nodiscard]] static ThemeMode themeMode() noexcept;
    static void setThemeMode(ThemeMode mode);

    [[nodiscard]] static NotionPalette lightPalette();
    [[nodiscard]] static NotionPalette darkPalette();

    // Computes authentic Notion color tokens aligned with themeMode() and system palette.
    [[nodiscard]] static NotionPalette paletteFor(const QPalette& systemPalette);

    // Builds a Qt QPalette matching the Notion palette for dialogs and standard controls.
    [[nodiscard]] static QPalette buildQtPalette(const NotionPalette& np);

    // Deterministic Notion pastel pill colors (tags, status badges, Kanban headers).
    [[nodiscard]] static NotionTagColors tagColors(const QString& seed, bool isDark);

    // Generates a clean, Breeze-harmonized Notion stylesheet (thin scrollbars, flat splitters, rounded menus).
    [[nodiscard]] static QString buildAppStyleSheet(const NotionPalette& np);

    // Applies the global Notion palette and stylesheet cleanly to the running QApplication.
    static void applyToApplication(QApplication& app);

    // Returns the preferred proportional sans-serif, serif, and monospace fonts on Fedora KDE.
    [[nodiscard]] static QString preferredProseFontFamily();
    [[nodiscard]] static QString preferredSerifFontFamily();
    [[nodiscard]] static QString preferredMonoFontFamily();
    [[nodiscard]] static QString fontFamilyForStyle(PageFontStyle style);
};
