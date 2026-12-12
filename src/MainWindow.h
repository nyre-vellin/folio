#pragma once

#include "MarkdownRenderer.h"
#include "NotionTheme.h"

#include <QMainWindow>
#include <QString>
#include <QStringList>

class BacklinksPanel;
class FindReplaceBar;
class MarkdownEditor;
class PageHeaderWidget;
class PageOptionsPopover;
class SheetWidget;
class VaultIndex;
class VaultSidebar;

class QAction;
class QActionGroup;
class QCloseEvent;
class QEvent;
class QFileSystemWatcher;
class QFrame;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QRect;
class QResizeEvent;
class QScrollArea;
class QSplitter;
class QStackedWidget;
class QTextBrowser;
class QTimer;
class QToolButton;
class QUrl;
class QWidget;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

public slots:
    void openVaultPath(const QString& vaultPath);
    void openNotePath(const QString& filePath);
    void restoreLastSessionIfIdle();

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onVaultChanged(const QString& vaultPath);
    void onFileSelected(const QString& filePath);
    void onNoteCreatedInSidebar(const QString& filePath);
    void onFileRenamedInSidebar(const QString& oldPath, const QString& newPath);
    void onFileMovedToTrashInSidebar(const QString& oldPath, bool wasDirectory);
    void onFavoriteToggledOnDisk(const QString& filePath, bool isFavorite);
    void onEditorTextChanged();
    void onPageMetadataChanged();
    void onDocumentModificationChanged(bool modified);
    void onSheetModificationChanged(bool modified);
    void onCursorPositionChanged();
    void onEditorCursorRectChanged(const QRect& rectInEditor);
    void onSheetActiveCellChanged(const QString& summary);
    void onSheetReloadedFromDisk(const QString& filePath);
    void onSheetViewModeChanged(bool boardActive);
    void onPreviewToggled(bool visible);
    void onBacklinksToggled(bool visible);
    void onBacklinksDockVisibilityChanged(bool visible);
    void onBoardViewToggled(bool boardActive);
    void onSidebarToggled(bool visible);
    void onFullWidthToggled(bool fullWidth);
    void onSmallTextToggled(bool smallText);
    void onPageFontStyleSelected(NotionTheme::PageFontStyle style);
    void onPageLockedToggled(bool locked);
    void onShowMenuBarToggled(bool visible);
    void onThemeModeSelected(NotionTheme::ThemeMode mode);
    void onAutoSaveToggled(bool enabled);
    void scheduleAutoSave();
    void onAutoSaveTimeout();
    void onWatchedMarkdownFileChanged(const QString& path);
    void handleExternalMarkdownChange();
    void onFavoriteButtonClicked();
    void onPageOptionsButtonClicked();
    void duplicateCurrentPage();
    void moveCurrentPageToTrash();
    void exportCurrentPageToHtml();
    void exportCurrentPageToPdf();
    void openTrashDialog();
    void renderPreviewNow();
    void updateMarkdownStatsNow();
    void syncPreviewScroll();
    void onPreviewAnchorClicked(const QUrl& url);
    void openOrCreateWikilink(const QString& rawTarget);
    void openQuickSwitcher();
    void openFindBar();
    void openReplaceBar();
    void triggerUndo();
    void triggerRedo();
    void navigateBack();
    void navigateForward();
    void zoomInEditor();
    void zoomOutEditor();
    void resetEditorZoom();
    void createNoteFromTemplate();
    void createSheetFromTemplate();
    void refreshBacklinks();
    bool saveCurrentFile();

private:
    enum class ActiveDocumentKind {
        None,
        Markdown,
        Sheet,
    };

    void setupActionsAndMenus();
    void setupCentralWorkspace();
    void setupTopBar(QWidget* parent);
    void setupBacklinksDock();
    void setupPageOptionsPopover();
    void setupToastNotification();
    void restoreWindowState();
    void saveWindowState() const;
    void applyEditorTypography();
    void applyEditorZoom(int zoomDelta);
    void applyPageWidthMode(bool fullWidth);
    void applyNotionChromeStyles();
    void clearActiveDocument();
    void recordNavigation(const QString& canonicalPath);
    void updateBreadcrumbs();
    void updateFavoriteButtonState();
    void updateEditedDateLabel();
    void updateLockedBadgeState();
    void updateWindowTitle();
    void updateActionStates();
    void showToast(const QString& message, int durationMs = 2600);
    void repositionToast();
    [[nodiscard]] QString buildPreviewMarkdown() const;
    [[nodiscard]] QString formattedEditedDateText() const;
    bool createAndOpenNote(const QString& dirPath, const QString& noteTitle);
    bool createAndOpenSheet(const QString& dirPath, const QString& sheetFileName);
    [[nodiscard]] bool isActiveDocumentModified() const;
    [[nodiscard]] bool maybeSave();

    static constexpr int kPreviewDebounceMs = 180;
    static constexpr int kWordCountDebounceMs = 120;
    static constexpr int kAutoSaveDebounceMs = 1800;
    static constexpr int kExternalMdDebounceMs = 300;
    static constexpr int kMinZoomDelta = -4;
    static constexpr int kMaxZoomDelta = 14;
    static constexpr int kMaxNavHistory = 100;
    static constexpr int kCenteredPageMaxWidth = 860;
    static constexpr int kBottomBreathingHeight = 240;

    VaultIndex* m_vaultIndex{nullptr};
    VaultSidebar* m_sidebar{nullptr};

    QFrame* m_topBar{nullptr};
    QToolButton* m_sidebarToggleBtn{nullptr};
    QToolButton* m_navBackBtn{nullptr};
    QToolButton* m_navForwardBtn{nullptr};
    QWidget* m_breadcrumbContainer{nullptr};
    QHBoxLayout* m_breadcrumbLayout{nullptr};
    QToolButton* m_lockedBadgeBtn{nullptr};
    QLabel* m_editedDateLabel{nullptr};
    QToolButton* m_favoriteBtn{nullptr};
    QToolButton* m_pageMenuBtn{nullptr};
    PageOptionsPopover* m_pageOptionsPopover{nullptr};

    QStackedWidget* m_workspaceStack{nullptr};
    QWidget* m_editorCanvas{nullptr};
    QScrollArea* m_pageScrollArea{nullptr};
    QWidget* m_pageSheet{nullptr};
    QHBoxLayout* m_canvasRowLayout{nullptr};
    QWidget* m_pageColumn{nullptr};
    PageHeaderWidget* m_pageHeader{nullptr};
    MarkdownEditor* m_editor{nullptr};
    QWidget* m_bottomBreathingSpace{nullptr};
    FindReplaceBar* m_findReplaceBar{nullptr};
    QTextBrowser* m_preview{nullptr};
    SheetWidget* m_sheetWidget{nullptr};
    BacklinksPanel* m_backlinksPanel{nullptr};
    QSplitter* m_mainSplitter{nullptr};
    QSplitter* m_editorPreviewSplitter{nullptr};
    QTimer* m_previewDebounceTimer{nullptr};
    QTimer* m_wordCountTimer{nullptr};
    QTimer* m_autoSaveTimer{nullptr};
    QFileSystemWatcher* m_mdFileWatcher{nullptr};
    QTimer* m_mdExternalChangeTimer{nullptr};

    QLabel* m_toastLabel{nullptr};
    QTimer* m_toastTimer{nullptr};

    QAction* m_openVaultAction{nullptr};
    QAction* m_toggleSidebarAction{nullptr};
    QAction* m_fullWidthAction{nullptr};
    QAction* m_smallTextAction{nullptr};
    QAction* m_lockPageAction{nullptr};
    QAction* m_showMenuBarAction{nullptr};
    QAction* m_autoSaveAction{nullptr};
    QActionGroup* m_themeActionGroup{nullptr};
    QAction* m_themeSystemAction{nullptr};
    QAction* m_themeLightAction{nullptr};
    QAction* m_themeDarkAction{nullptr};
    QAction* m_navBackAction{nullptr};
    QAction* m_navForwardAction{nullptr};
    QAction* m_newNoteAction{nullptr};
    QAction* m_newFromTemplateAction{nullptr};
    QAction* m_newSheetFromTemplateAction{nullptr};
    QAction* m_newFolderAction{nullptr};
    QAction* m_saveAction{nullptr};
    QAction* m_duplicatePageAction{nullptr};
    QAction* m_moveToTrashAction{nullptr};
    QAction* m_exportHtmlAction{nullptr};
    QAction* m_exportPdfAction{nullptr};
    QAction* m_openTrashAction{nullptr};
    QAction* m_undoAction{nullptr};
    QAction* m_redoAction{nullptr};
    QAction* m_findAction{nullptr};
    QAction* m_replaceAction{nullptr};
    QAction* m_quickSwitcherAction{nullptr};
    QAction* m_previewAction{nullptr};
    QAction* m_toggleBoardAction{nullptr};
    QAction* m_backlinksAction{nullptr};
    QAction* m_zoomInAction{nullptr};
    QAction* m_zoomOutAction{nullptr};
    QAction* m_zoomResetAction{nullptr};

    QWidget* m_welcomePage{nullptr};
    QLabel* m_welcomeBadge{nullptr};
    QLabel* m_welcomeTitle{nullptr};
    QLabel* m_welcomeSubtitle{nullptr};
    QLabel* m_welcomeTips{nullptr};
    QPushButton* m_welcomeNewPageBtn{nullptr};
    QPushButton* m_welcomeNewDbBtn{nullptr};
    QPushButton* m_welcomeSearchBtn{nullptr};

    MarkdownRenderer m_renderer;
    QString m_currentFilePath;
    QString m_lastSheetSummary;
    QStringList m_navHistory;
    int m_navIndex{-1};
    bool m_navigatingHistory{false};

    ActiveDocumentKind m_activeKind{ActiveDocumentKind::None};
    bool m_isLoadingFile{false};
    bool m_metadataDirty{false};
    bool m_fullWidthPage{false};
    bool m_smallTextPage{false};
    NotionTheme::PageFontStyle m_pageFontStyle{NotionTheme::PageFontStyle::Default};
    bool m_showMenuBar{false};
    bool m_autoSaveEnabled{false};
    bool m_promptingMdReload{false};
    bool m_inChangeEvent{false};
    bool m_hasAppliedAppTheme{false};
    bool m_lastAppliedDark{false};
    qint64 m_currentMdMtimeMs{0};
    NotionTheme::ThemeMode m_lastAppliedThemeMode{NotionTheme::ThemeMode::System};
    bool m_previewOpenedOnce{false};
    bool m_editorCanUndo{false};
    bool m_editorCanRedo{false};
    int m_editorZoomDelta{0};
    int m_cachedWordCount{0};
    int m_cachedCharCount{0};
};
