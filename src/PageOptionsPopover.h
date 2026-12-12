#pragma once

#include "NotionTheme.h"

#include <QFrame>
#include <QString>

class QEvent;
class QLabel;
class QPushButton;
class QToolButton;
class QWidget;

class NotionToggleSwitch;

class PageOptionsPopover final : public QFrame
{
    Q_OBJECT

public:
    struct State {
        bool isMarkdownPage{false};
        bool hasDocument{false};
        bool hasVault{false};
        bool canSave{false};

        NotionTheme::PageFontStyle fontStyle{NotionTheme::PageFontStyle::Default};
        bool smallText{false};
        bool fullWidth{false};
        bool pageLocked{false};

        bool previewVisible{false};
        bool backlinksVisible{false};
        bool autoSaveEnabled{false};
        bool menuBarVisible{false};
        NotionTheme::ThemeMode themeMode{NotionTheme::ThemeMode::System};

        int wordCount{0};
        int charCount{0};
        QString sheetSummary;
        QString lastEditedText;
        QString relativeFilePath;
        QString fullFilePath;
    };

    explicit PageOptionsPopover(QWidget* parent = nullptr);

    void setState(const State& state);
    void popupBelow(QWidget* anchor);

signals:
    void fontStyleSelected(NotionTheme::PageFontStyle style);
    void smallTextToggled(bool enabled);
    void fullWidthToggled(bool enabled);
    void pageLockedToggled(bool locked);
    void previewToggled(bool visible);
    void backlinksToggled(bool visible);
    void autoSaveToggled(bool enabled);
    void menuBarToggled(bool visible);
    void themeModeSelected(NotionTheme::ThemeMode mode);

    void saveRequested();
    void duplicateRequested();
    void exportHtmlRequested();
    void exportPdfRequested();
    void moveToTrashRequested();
    void openTrashRequested();
    void openVaultRequested();

protected:
    void changeEvent(QEvent* event) override;

private:
    void applyNotionStyle();
    void updateFontCardSelection(NotionTheme::PageFontStyle style);
    void updateThemeSelection(NotionTheme::ThemeMode mode);

    bool m_suppressSignals{false};
    bool m_inChangeEvent{false};
    NotionTheme::PageFontStyle m_fontStyle{NotionTheme::PageFontStyle::Default};
    NotionTheme::ThemeMode m_themeMode{NotionTheme::ThemeMode::System};

    QLabel* m_styleHeader{nullptr};
    QToolButton* m_fontDefaultBtn{nullptr};
    QToolButton* m_fontSerifBtn{nullptr};
    QToolButton* m_fontMonoBtn{nullptr};

    QWidget* m_smallTextRow{nullptr};
    NotionToggleSwitch* m_smallTextToggle{nullptr};
    QWidget* m_fullWidthRow{nullptr};
    NotionToggleSwitch* m_fullWidthToggle{nullptr};
    QWidget* m_lockPageRow{nullptr};
    NotionToggleSwitch* m_lockPageToggle{nullptr};

    QWidget* m_previewRow{nullptr};
    NotionToggleSwitch* m_previewToggle{nullptr};
    QWidget* m_backlinksRow{nullptr};
    NotionToggleSwitch* m_backlinksToggle{nullptr};
    QWidget* m_autoSaveRow{nullptr};
    NotionToggleSwitch* m_autoSaveToggle{nullptr};
    QWidget* m_menuBarRow{nullptr};
    NotionToggleSwitch* m_menuBarToggle{nullptr};

    QPushButton* m_themeSystemBtn{nullptr};
    QPushButton* m_themeLightBtn{nullptr};
    QPushButton* m_themeDarkBtn{nullptr};

    QPushButton* m_saveBtn{nullptr};
    QPushButton* m_duplicateBtn{nullptr};
    QPushButton* m_exportHtmlBtn{nullptr};
    QPushButton* m_exportPdfBtn{nullptr};
    QPushButton* m_trashBtn{nullptr};
    QPushButton* m_openTrashBtn{nullptr};
    QPushButton* m_openVaultBtn{nullptr};

    QLabel* m_wordCountLabel{nullptr};
    QLabel* m_editedLabel{nullptr};
    QLabel* m_pathLabel{nullptr};
};
