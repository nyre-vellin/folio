#pragma once

#include "MarkdownRenderer.h"

#include <QMainWindow>
#include <QString>

class MarkdownEditor;
class VaultSidebar;

class QAction;
class QCloseEvent;
class QEvent;
class QLabel;
class QSplitter;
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

protected:
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;

private slots:
    void onVaultChanged(const QString& vaultPath);
    void onFileSelected(const QString& filePath);
    void onEditorTextChanged();
    void onDocumentModificationChanged(bool modified);
    void onCursorPositionChanged();
    void onPreviewToggled(bool visible);
    void renderPreviewNow();
    void syncPreviewScroll();
    void onPreviewAnchorClicked(const QUrl& url);
    bool saveCurrentFile();

private:
    void setupActionsAndToolbar();
    void setupCentralWorkspace();
    void setupStatusBar();
    void restoreWindowState();
    void saveWindowState() const;
    void updateWindowTitle();
    void updateActionStates();
    [[nodiscard]] bool maybeSave();

    static constexpr int kPreviewDebounceMs = 180;

    VaultSidebar* m_sidebar{nullptr};
    MarkdownEditor* m_editor{nullptr};
    QTextBrowser* m_preview{nullptr};
    QSplitter* m_mainSplitter{nullptr};
    QSplitter* m_editorPreviewSplitter{nullptr};
    QTimer* m_previewDebounceTimer{nullptr};

    QAction* m_openVaultAction{nullptr};
    QAction* m_newNoteAction{nullptr};
    QAction* m_newFolderAction{nullptr};
    QAction* m_saveAction{nullptr};
    QAction* m_previewAction{nullptr};

    QLabel* m_pathStatusLabel{nullptr};
    QLabel* m_cursorStatusLabel{nullptr};

    MarkdownRenderer m_renderer;
    QString m_currentFilePath;
    bool m_isLoadingFile{false};
    bool m_previewOpenedOnce{false};
};
