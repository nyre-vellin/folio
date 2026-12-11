#pragma once

#include "MarkdownRenderer.h"

#include <QMainWindow>
#include <QString>
#include <QStringList>

class BacklinksPanel;
class FindReplaceBar;
class MarkdownEditor;
class SheetWidget;
class VaultIndex;
class VaultSidebar;

class QAction;
class QCloseEvent;
class QEvent;
class QLabel;
class QSplitter;
class QStackedWidget;
class QTextBrowser;
class QTimer;
class QUrl;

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

private slots:
    void onVaultChanged(const QString& vaultPath);
    void onFileSelected(const QString& filePath);
    void onNoteCreatedInSidebar(const QString& filePath);
    void onEditorTextChanged();
    void onDocumentModificationChanged(bool modified);
    void onSheetModificationChanged(bool modified);
    void onCursorPositionChanged();
    void onSheetActiveCellChanged(const QString& summary);
    void onSheetReloadedFromDisk(const QString& filePath);
    void onSheetViewModeChanged(bool boardActive);
    void onPreviewToggled(bool visible);
    void onBacklinksToggled(bool visible);
    void onBacklinksDockVisibilityChanged(bool visible);
    void onBoardViewToggled(bool boardActive);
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
    void refreshBacklinksIfVisible();
    bool saveCurrentFile();

private:
    enum class ActiveDocumentKind {
        None,
        Markdown,
        Sheet,
    };

    void setupActionsAndToolbar();
    void setupCentralWorkspace();
    void setupBacklinksDock();
    void setupStatusBar();
    void restoreWindowState();
    void saveWindowState() const;
    void applyEditorZoom(int zoomDelta);
    void recordNavigation(const QString& canonicalPath);
    void updateMarkdownStatusLabel();
    void updateWindowTitle();
    void updateActionStates();
    bool createAndOpenNote(const QString& dirPath, const QString& noteTitle);
    bool createAndOpenSheet(const QString& dirPath, const QString& sheetFileName);
    [[nodiscard]] bool isActiveDocumentModified() const;
    [[nodiscard]] bool maybeSave();

    static constexpr int kPreviewDebounceMs = 180;
    static constexpr int kWordCountDebounceMs = 120;
    static constexpr int kMinZoomDelta = -4;
    static constexpr int kMaxZoomDelta = 14;
    static constexpr int kMaxNavHistory = 100;

    VaultIndex* m_vaultIndex{nullptr};
    VaultSidebar* m_sidebar{nullptr};
    QStackedWidget* m_workspaceStack{nullptr};
    MarkdownEditor* m_editor{nullptr};
    FindReplaceBar* m_findReplaceBar{nullptr};
    QTextBrowser* m_preview{nullptr};
    SheetWidget* m_sheetWidget{nullptr};
    BacklinksPanel* m_backlinksPanel{nullptr};
    QSplitter* m_mainSplitter{nullptr};
    QSplitter* m_editorPreviewSplitter{nullptr};
    QTimer* m_previewDebounceTimer{nullptr};
    QTimer* m_wordCountTimer{nullptr};

    QAction* m_openVaultAction{nullptr};
    QAction* m_navBackAction{nullptr};
    QAction* m_navForwardAction{nullptr};
    QAction* m_newNoteAction{nullptr};
    QAction* m_newFromTemplateAction{nullptr};
    QAction* m_newSheetFromTemplateAction{nullptr};
    QAction* m_newFolderAction{nullptr};
    QAction* m_saveAction{nullptr};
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

    QLabel* m_pathStatusLabel{nullptr};
    QLabel* m_cursorStatusLabel{nullptr};

    MarkdownRenderer m_renderer;
    QString m_currentFilePath;
    QStringList m_navHistory;
    int m_navIndex{-1};
    bool m_navigatingHistory{false};

    ActiveDocumentKind m_activeKind{ActiveDocumentKind::None};
    bool m_isLoadingFile{false};
    bool m_previewOpenedOnce{false};
    bool m_editorCanUndo{false};
    bool m_editorCanRedo{false};
    qreal m_editorBasePointSize{11.0};
    int m_editorZoomDelta{0};
    int m_cachedWordCount{0};
    int m_cachedCharCount{0};
};
