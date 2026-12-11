#include "MainWindow.h"

#include "BacklinksPanel.h"
#include "FindReplaceBar.h"
#include "MarkdownHighlighter.h"
#include "QuickSwitcherDialog.h"
#include "SheetIO.h"
#include "SheetWidget.h"
#include "TemplateManager.h"
#include "VaultIndex.h"
#include "VaultSidebar.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace {
constexpr auto kSettingsGeometryKey = "window/geometry";
constexpr auto kSettingsMainSplitterKey = "window/mainSplitter";
constexpr auto kSettingsEditorZoomKey = "editor/zoomDelta";
constexpr auto kSettingsLastActiveFileKey = "session/lastActiveFile";
constexpr int kEditorTabSpaces = 4;

bool isValidFileName(const QString& name)
{
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        return false;
    }
    return !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\'));
}

int countWords(const QString& text)
{
    int words = 0;
    bool inWord = false;
    for (const QChar ch : text) {
        if (ch.isSpace()) {
            inWord = false;
        } else if (!inWord) {
            inWord = true;
            ++words;
        }
    }
    return words;
}

bool isSupportedDocumentFile(const QString& filePath)
{
    return filePath.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)
        || SheetIO::isSheetFile(filePath);
}
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    resize(1260, 800);

    m_vaultIndex = new VaultIndex(this);
    connect(m_vaultIndex, &VaultIndex::indexUpdated, this, &MainWindow::refreshBacklinksIfVisible);

    setupCentralWorkspace();
    setupBacklinksDock();
    setupActionsAndToolbar();
    setupStatusBar();

    m_previewDebounceTimer = new QTimer(this);
    m_previewDebounceTimer->setSingleShot(true);
    m_previewDebounceTimer->setInterval(kPreviewDebounceMs);
    connect(m_previewDebounceTimer, &QTimer::timeout, this, &MainWindow::renderPreviewNow);

    m_wordCountTimer = new QTimer(this);
    m_wordCountTimer->setSingleShot(true);
    m_wordCountTimer->setInterval(kWordCountDebounceMs);
    connect(m_wordCountTimer, &QTimer::timeout, this, &MainWindow::updateMarkdownStatsNow);

    restoreWindowState();
    m_sidebar->restoreLastVault();

    updateActionStates();
    updateWindowTitle();
}

void MainWindow::setupCentralWorkspace()
{
    m_mainSplitter = new QSplitter(Qt::Horizontal, this);
    m_mainSplitter->setChildrenCollapsible(false);

    m_sidebar = new VaultSidebar(m_mainSplitter);
    connect(m_sidebar, &VaultSidebar::vaultChanged, this, &MainWindow::onVaultChanged);
    connect(m_sidebar, &VaultSidebar::fileSelected, this, &MainWindow::onFileSelected);
    connect(m_sidebar, &VaultSidebar::noteCreated, this, &MainWindow::onNoteCreatedInSidebar);
    connect(m_sidebar, &VaultSidebar::newFromTemplateRequested, this, &MainWindow::createNoteFromTemplate);
    connect(m_sidebar,
            &VaultSidebar::newSheetFromTemplateRequested,
            this,
            &MainWindow::createSheetFromTemplate);

    // Multi-view workspace stack: index 0 = Markdown editor/preview, index 1 = SheetWidget.
    m_workspaceStack = new QStackedWidget(m_mainSplitter);

    m_editorPreviewSplitter = new QSplitter(Qt::Horizontal, m_workspaceStack);
    m_editorPreviewSplitter->setChildrenCollapsible(false);

    auto* editorContainer = new QWidget(m_editorPreviewSplitter);
    auto* editorLayout = new QVBoxLayout(editorContainer);
    editorLayout->setContentsMargins(0, 0, 0, 0);
    editorLayout->setSpacing(0);

    m_editor = new MarkdownEditor(editorContainer);
    m_editor->setReadOnly(true);
    m_editorBasePointSize = m_editor->font().pointSizeF() > 0.0 ? m_editor->font().pointSizeF() : 11.0;
    connect(m_editor, &QPlainTextEdit::textChanged, this, &MainWindow::onEditorTextChanged);
    connect(m_editor->document(),
            &QTextDocument::modificationChanged,
            this,
            &MainWindow::onDocumentModificationChanged);
    connect(m_editor, &QPlainTextEdit::undoAvailable, this, [this](bool available) {
        m_editorCanUndo = available;
        updateActionStates();
    });
    connect(m_editor, &QPlainTextEdit::redoAvailable, this, [this](bool available) {
        m_editorCanRedo = available;
        updateActionStates();
    });
    connect(m_editor, &QPlainTextEdit::cursorPositionChanged, this, &MainWindow::onCursorPositionChanged);
    connect(m_editor->verticalScrollBar(),
            &QScrollBar::valueChanged,
            this,
            &MainWindow::syncPreviewScroll);
    connect(m_editor, &MarkdownEditor::wikilinkActivated, this, &MainWindow::openOrCreateWikilink);

    m_findReplaceBar = new FindReplaceBar(m_editor, editorContainer);

    editorLayout->addWidget(m_editor, 1);
    editorLayout->addWidget(m_findReplaceBar, 0);

    m_preview = new QTextBrowser(m_editorPreviewSplitter);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setOpenExternalLinks(false);
    m_preview->setOpenLinks(false);
    // Preview starts hidden by default for zero idle CPU and focused writing.
    m_preview->hide();
    connect(m_preview, &QTextBrowser::anchorClicked, this, &MainWindow::onPreviewAnchorClicked);

    m_editorPreviewSplitter->addWidget(editorContainer);
    m_editorPreviewSplitter->addWidget(m_preview);
    m_editorPreviewSplitter->setStretchFactor(0, 1);
    m_editorPreviewSplitter->setStretchFactor(1, 1);

    m_sheetWidget = new SheetWidget(m_workspaceStack);
    connect(m_sheetWidget, &SheetWidget::modifiedChanged, this, &MainWindow::onSheetModificationChanged);
    connect(m_sheetWidget, &SheetWidget::wikilinkActivated, this, &MainWindow::openOrCreateWikilink);
    connect(m_sheetWidget, &SheetWidget::activeCellChanged, this, &MainWindow::onSheetActiveCellChanged);
    connect(m_sheetWidget, &SheetWidget::fileReloadedFromDisk, this, &MainWindow::onSheetReloadedFromDisk);
    connect(m_sheetWidget, &SheetWidget::viewModeChanged, this, &MainWindow::onSheetViewModeChanged);
    connect(m_sheetWidget, &SheetWidget::undoAvailabilityChanged, this, &MainWindow::updateActionStates);

    m_workspaceStack->addWidget(m_editorPreviewSplitter); // index 0
    m_workspaceStack->addWidget(m_sheetWidget);           // index 1
    m_workspaceStack->setCurrentIndex(0);

    m_mainSplitter->addWidget(m_sidebar);
    m_mainSplitter->addWidget(m_workspaceStack);
    m_mainSplitter->setStretchFactor(0, 0);
    m_mainSplitter->setStretchFactor(1, 1);
    m_mainSplitter->setSizes({240, 1020});

    setCentralWidget(m_mainSplitter);
}

void MainWindow::setupBacklinksDock()
{
    m_backlinksPanel = new BacklinksPanel(this);
    addDockWidget(Qt::RightDockWidgetArea, m_backlinksPanel);
    // Hidden by default on startup; toggled via toolbar button or Ctrl+Shift+B.
    m_backlinksPanel->hide();

    connect(m_backlinksPanel, &BacklinksPanel::noteActivated, this, &MainWindow::openNotePath);
    connect(m_backlinksPanel,
            &QDockWidget::visibilityChanged,
            this,
            &MainWindow::onBacklinksDockVisibilityChanged);
}

void MainWindow::setupActionsAndToolbar()
{
    auto iconWithFallback = [this](const QString& themeName, QStyle::StandardPixmap fallback) {
        return QIcon::fromTheme(themeName, style()->standardIcon(fallback));
    };

    m_openVaultAction = new QAction(
        iconWithFallback(QStringLiteral("folder-open"), QStyle::SP_DirOpenIcon),
        tr("Open Vault"),
        this);
    m_openVaultAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    m_openVaultAction->setStatusTip(tr("Choose a local folder as your knowledge vault"));
    connect(m_openVaultAction, &QAction::triggered, m_sidebar, &VaultSidebar::openVaultDialog);

    m_navBackAction = new QAction(
        iconWithFallback(QStringLiteral("go-previous"), QStyle::SP_ArrowBack),
        tr("Back"),
        this);
    m_navBackAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Left));
    m_navBackAction->setShortcutContext(Qt::WindowShortcut);
    m_navBackAction->setStatusTip(tr("Navigate back to the previously visited document (Alt+Left)"));
    connect(m_navBackAction, &QAction::triggered, this, &MainWindow::navigateBack);

    m_navForwardAction = new QAction(
        iconWithFallback(QStringLiteral("go-next"), QStyle::SP_ArrowForward),
        tr("Forward"),
        this);
    m_navForwardAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Right));
    m_navForwardAction->setShortcutContext(Qt::WindowShortcut);
    m_navForwardAction->setStatusTip(tr("Navigate forward in document history (Alt+Right)"));
    connect(m_navForwardAction, &QAction::triggered, this, &MainWindow::navigateForward);

    m_newNoteAction = new QAction(
        iconWithFallback(QStringLiteral("document-new"), QStyle::SP_FileIcon),
        tr("New Note"),
        this);
    m_newNoteAction->setShortcut(QKeySequence::New);
    m_newNoteAction->setStatusTip(tr("Create a new Markdown note in the selected folder"));
    connect(m_newNoteAction, &QAction::triggered, m_sidebar, &VaultSidebar::createNewNote);

    m_newFromTemplateAction = new QAction(
        iconWithFallback(QStringLiteral("document-new-from-template"), QStyle::SP_FileDialogDetailedView),
        tr("New from Template"),
        this);
    m_newFromTemplateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));
    m_newFromTemplateAction->setStatusTip(tr("Create a new note from a template in _templates/ (Ctrl+Shift+N)"));
    connect(m_newFromTemplateAction, &QAction::triggered, this, &MainWindow::createNoteFromTemplate);

    m_newSheetFromTemplateAction = new QAction(
        iconWithFallback(QStringLiteral("x-office-spreadsheet"), QStyle::SP_FileDialogDetailedView),
        tr("New Sheet"),
        this);
    m_newSheetFromTemplateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    m_newSheetFromTemplateAction->setStatusTip(
        tr("Create a new .xlsx or .csv sheet from a template in _templates/ (Ctrl+Shift+T)"));
    connect(m_newSheetFromTemplateAction, &QAction::triggered, this, &MainWindow::createSheetFromTemplate);

    m_newFolderAction = new QAction(
        iconWithFallback(QStringLiteral("folder-new"), QStyle::SP_FileDialogNewFolder),
        tr("New Folder"),
        this);
    m_newFolderAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_N));
    m_newFolderAction->setStatusTip(tr("Create a new subfolder inside the vault"));
    connect(m_newFolderAction, &QAction::triggered, m_sidebar, &VaultSidebar::createNewFolder);

    m_saveAction = new QAction(
        iconWithFallback(QStringLiteral("document-save"), QStyle::SP_DialogSaveButton),
        tr("Save"),
        this);
    m_saveAction->setShortcut(QKeySequence::Save);
    m_saveAction->setStatusTip(tr("Save the active note or spreadsheet to disk (Ctrl+S)"));
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::saveCurrentFile);

    m_undoAction = new QAction(
        iconWithFallback(QStringLiteral("edit-undo"), QStyle::SP_ArrowBack),
        tr("&Undo"),
        this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setShortcutContext(Qt::WindowShortcut);
    m_undoAction->setStatusTip(tr("Undo the last edit in the active note or sheet (Ctrl+Z)"));
    connect(m_undoAction, &QAction::triggered, this, &MainWindow::triggerUndo);

    m_redoAction = new QAction(
        iconWithFallback(QStringLiteral("edit-redo"), QStyle::SP_ArrowForward),
        tr("&Redo"),
        this);
    m_redoAction->setShortcuts({
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z),
        QKeySequence(Qt::CTRL | Qt::Key_Y),
    });
    m_redoAction->setShortcutContext(Qt::WindowShortcut);
    m_redoAction->setStatusTip(tr("Redo the previously undone edit (Ctrl+Shift+Z / Ctrl+Y)"));
    connect(m_redoAction, &QAction::triggered, this, &MainWindow::triggerRedo);

    m_findAction = new QAction(
        iconWithFallback(QStringLiteral("edit-find"), QStyle::SP_FileDialogContentsView),
        tr("&Find…"),
        this);
    m_findAction->setShortcut(QKeySequence::Find);
    m_findAction->setShortcutContext(Qt::WindowShortcut);
    m_findAction->setStatusTip(tr("Find text inside the active Markdown note (Ctrl+F)"));
    connect(m_findAction, &QAction::triggered, this, &MainWindow::openFindBar);

    m_replaceAction = new QAction(
        iconWithFallback(QStringLiteral("edit-find-replace"), QStyle::SP_FileDialogContentsView),
        tr("Find && &Replace…"),
        this);
    m_replaceAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    m_replaceAction->setShortcutContext(Qt::WindowShortcut);
    m_replaceAction->setStatusTip(tr("Find and replace text inside the active Markdown note (Ctrl+H)"));
    connect(m_replaceAction, &QAction::triggered, this, &MainWindow::openReplaceBar);

    m_quickSwitcherAction = new QAction(
        iconWithFallback(QStringLiteral("system-search"), QStyle::SP_FileDialogContentsView),
        tr("Search"),
        this);
    m_quickSwitcherAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    m_quickSwitcherAction->setShortcutContext(Qt::WindowShortcut);
    m_quickSwitcherAction->setStatusTip(tr("Quick Switcher & full-text search (Ctrl+K)"));
    connect(m_quickSwitcherAction, &QAction::triggered, this, &MainWindow::openQuickSwitcher);

    m_previewAction = new QAction(
        iconWithFallback(QStringLiteral("view-split-left-right"), QStyle::SP_FileDialogListView),
        tr("Preview"),
        this);
    m_previewAction->setCheckable(true);
    m_previewAction->setChecked(false);
    m_previewAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
    m_previewAction->setStatusTip(tr("Toggle side-by-side Markdown preview (Ctrl+Shift+P)"));
    connect(m_previewAction, &QAction::toggled, this, &MainWindow::onPreviewToggled);

    m_toggleBoardAction = new QAction(
        iconWithFallback(QStringLiteral("view-grid"), QStyle::SP_FileDialogDetailedView),
        tr("Kanban Board View"),
        this);
    m_toggleBoardAction->setCheckable(true);
    m_toggleBoardAction->setChecked(false);
    m_toggleBoardAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K));
    m_toggleBoardAction->setShortcutContext(Qt::WindowShortcut);
    m_toggleBoardAction->setStatusTip(tr("Toggle Table / Kanban Board view for the active sheet (Ctrl+Shift+K)"));
    connect(m_toggleBoardAction, &QAction::toggled, this, &MainWindow::onBoardViewToggled);

    m_backlinksAction = new QAction(
        iconWithFallback(QStringLiteral("insert-link"), QStyle::SP_ArrowBack),
        tr("Backlinks"),
        this);
    m_backlinksAction->setCheckable(true);
    m_backlinksAction->setChecked(false);
    m_backlinksAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B));
    m_backlinksAction->setStatusTip(tr("Toggle incoming backlinks panel (Ctrl+Shift+B)"));
    connect(m_backlinksAction, &QAction::toggled, this, &MainWindow::onBacklinksToggled);

    m_zoomInAction = new QAction(tr("Zoom &In"), this);
    m_zoomInAction->setShortcuts({
        QKeySequence(Qt::CTRL | Qt::Key_Equal),
        QKeySequence(Qt::CTRL | Qt::Key_Plus),
    });
    m_zoomInAction->setShortcutContext(Qt::WindowShortcut);
    m_zoomInAction->setStatusTip(tr("Increase Markdown editor font size (Ctrl+=)"));
    connect(m_zoomInAction, &QAction::triggered, this, &MainWindow::zoomInEditor);

    m_zoomOutAction = new QAction(tr("Zoom &Out"), this);
    m_zoomOutAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus));
    m_zoomOutAction->setShortcutContext(Qt::WindowShortcut);
    m_zoomOutAction->setStatusTip(tr("Decrease Markdown editor font size (Ctrl+-)"));
    connect(m_zoomOutAction, &QAction::triggered, this, &MainWindow::zoomOutEditor);

    m_zoomResetAction = new QAction(tr("&Reset Zoom"), this);
    m_zoomResetAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    m_zoomResetAction->setShortcutContext(Qt::WindowShortcut);
    m_zoomResetAction->setStatusTip(tr("Reset Markdown editor font size to default (Ctrl+0)"));
    connect(m_zoomResetAction, &QAction::triggered, this, &MainWindow::resetEditorZoom);

    auto* toolbar = addToolBar(tr("Vault Toolbar"));
    toolbar->setObjectName(QStringLiteral("MainToolBar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    toolbar->addAction(m_navBackAction);
    toolbar->addAction(m_navForwardAction);
    toolbar->addSeparator();
    toolbar->addAction(m_openVaultAction);
    toolbar->addSeparator();
    toolbar->addAction(m_newNoteAction);
    toolbar->addAction(m_newFromTemplateAction);
    toolbar->addAction(m_newSheetFromTemplateAction);
    toolbar->addAction(m_newFolderAction);
    toolbar->addSeparator();
    toolbar->addAction(m_saveAction);
    toolbar->addSeparator();
    toolbar->addAction(m_quickSwitcherAction);

    auto* spacer = new QWidget(toolbar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    toolbar->addWidget(spacer);

    toolbar->addAction(m_previewAction);
    toolbar->addAction(m_backlinksAction);

    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(m_openVaultAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_newNoteAction);
    fileMenu->addAction(m_newFromTemplateAction);
    fileMenu->addAction(m_newSheetFromTemplateAction);
    fileMenu->addAction(m_newFolderAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_saveAction);
    fileMenu->addSeparator();
    QAction* quitAction = fileMenu->addAction(tr("&Quit"), this, &QWidget::close);
    quitAction->setShortcut(QKeySequence::Quit);

    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);
    editMenu->addSeparator();
    editMenu->addAction(m_findAction);
    editMenu->addAction(m_replaceAction);

    QMenu* searchMenu = menuBar()->addMenu(tr("&Search"));
    searchMenu->addAction(m_quickSwitcherAction);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_navBackAction);
    viewMenu->addAction(m_navForwardAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_previewAction);
    viewMenu->addAction(m_toggleBoardAction);
    viewMenu->addAction(m_backlinksAction);
    viewMenu->addSeparator();
    viewMenu->addAction(m_zoomInAction);
    viewMenu->addAction(m_zoomOutAction);
    viewMenu->addAction(m_zoomResetAction);
}

void MainWindow::setupStatusBar()
{
    m_pathStatusLabel = new QLabel(tr("No document open"), this);
    m_cursorStatusLabel = new QLabel(QStringLiteral("Ln 1, Col 1"), this);

    statusBar()->addWidget(m_pathStatusLabel, 1);
    statusBar()->addPermanentWidget(m_cursorStatusLabel);
}

void MainWindow::openVaultPath(const QString& vaultPath)
{
    m_sidebar->setVaultPath(vaultPath);
}

void MainWindow::restoreLastSessionIfIdle()
{
    if (!m_currentFilePath.isEmpty()) {
        return;
    }

    QSettings settings;
    const QString lastFile = settings.value(QString::fromLatin1(kSettingsLastActiveFileKey)).toString();
    if (lastFile.isEmpty()) {
        return;
    }

    const QFileInfo info(lastFile);
    if (!info.exists() || !info.isFile() || !isSupportedDocumentFile(info.fileName())) {
        return;
    }

    openNotePath(info.canonicalFilePath());
}

void MainWindow::openNotePath(const QString& filePath)
{
    if (filePath.isEmpty()) {
        return;
    }

    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        return;
    }

    const QString canonicalPath = info.canonicalFilePath();
    if (canonicalPath == m_currentFilePath) {
        if (m_activeKind == ActiveDocumentKind::Sheet) {
            m_sheetWidget->setFocus();
        } else {
            m_editor->setFocus();
        }
        return;
    }

    if (!maybeSave()) {
        if (!m_currentFilePath.isEmpty()) {
            m_sidebar->selectFile(m_currentFilePath);
        }
        return;
    }

    if (SheetIO::isSheetFile(canonicalPath)) {
        m_isLoadingFile = true;
        m_previewDebounceTimer->stop();
        m_wordCountTimer->stop();
        m_findReplaceBar->closeBar();

        QString err;
        const bool loaded = m_sheetWidget->loadFile(canonicalPath, &err);
        m_isLoadingFile = false;

        if (!loaded) {
            QMessageBox::critical(this, tr("Could Not Open Sheet"), err);
            return;
        }

        // Clear any discarded dirty flag on the inactive Markdown document.
        if (m_editor->document()->isModified()) {
            const QSignalBlocker docBlocker(m_editor->document());
            m_editor->document()->setModified(false);
        }

        m_currentFilePath = canonicalPath;
        m_activeKind = ActiveDocumentKind::Sheet;
        m_workspaceStack->setCurrentIndex(1);
        m_sidebar->selectFile(m_currentFilePath);

        if (m_sidebar->hasOpenVault()) {
            const QString relative = QDir(m_sidebar->vaultPath()).relativeFilePath(m_currentFilePath);
            m_pathStatusLabel->setText(relative);
        } else {
            m_pathStatusLabel->setText(m_currentFilePath);
        }

        {
            const QSignalBlocker boardBlocker(m_toggleBoardAction);
            m_toggleBoardAction->setChecked(m_sheetWidget->isBoardViewActive());
        }

        recordNavigation(m_currentFilePath);
        QSettings().setValue(QString::fromLatin1(kSettingsLastActiveFileKey), m_currentFilePath);

        m_cursorStatusLabel->setText(m_sheetWidget->activeCellSummary());
        updateActionStates();
        updateWindowTitle();
        refreshBacklinksIfVisible();
        m_sheetWidget->setFocus();
        return;
    }

    QFile file(canonicalPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::critical(
            this,
            tr("Could Not Open Note"),
            tr("Failed to read \"%1\": %2").arg(canonicalPath, file.errorString()));
        return;
    }

    const QString content = QString::fromUtf8(file.readAll());
    file.close();

    m_isLoadingFile = true;
    m_previewDebounceTimer->stop();
    m_wordCountTimer->stop();
    m_findReplaceBar->closeBar();
    if (m_activeKind == ActiveDocumentKind::Sheet) {
        m_sheetWidget->clear();
    }
    {
        const QSignalBlocker blocker(m_editor);
        m_editor->setReadOnly(false);
        m_editor->setPlainText(content);
        m_editor->document()->setModified(false);
    }
    m_editorCanUndo = false;
    m_editorCanRedo = false;
    m_isLoadingFile = false;

    m_currentFilePath = canonicalPath;
    m_activeKind = ActiveDocumentKind::Markdown;
    m_workspaceStack->setCurrentIndex(0);
    m_sidebar->selectFile(m_currentFilePath);

    if (m_sidebar->hasOpenVault()) {
        const QString relative = QDir(m_sidebar->vaultPath()).relativeFilePath(m_currentFilePath);
        m_pathStatusLabel->setText(relative);
    } else {
        m_pathStatusLabel->setText(m_currentFilePath);
    }

    {
        const QSignalBlocker boardBlocker(m_toggleBoardAction);
        m_toggleBoardAction->setChecked(false);
    }

    recordNavigation(m_currentFilePath);
    QSettings().setValue(QString::fromLatin1(kSettingsLastActiveFileKey), m_currentFilePath);

    m_cachedWordCount = countWords(content);
    m_cachedCharCount = static_cast<int>(content.size());

    updateActionStates();
    updateWindowTitle();
    updateMarkdownStatusLabel();

    // Only parse Markdown if the preview pane is currently enabled.
    if (m_previewAction->isChecked()) {
        renderPreviewNow();
    }

    refreshBacklinksIfVisible();
    m_editor->setFocus();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!maybeSave()) {
        event->ignore();
        return;
    }

    saveWindowState();
    event->accept();
}

void MainWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        if (m_activeKind == ActiveDocumentKind::Markdown && m_preview && m_preview->isVisible()) {
            renderPreviewNow();
        }
    }
}

void MainWindow::onVaultChanged(const QString& vaultPath)
{
    m_vaultIndex->setVaultPath(vaultPath);

    if (!m_currentFilePath.isEmpty() && !vaultPath.isEmpty()) {
        const QString relative = QDir(vaultPath).relativeFilePath(m_currentFilePath);
        if (!relative.startsWith(QStringLiteral(".."))) {
            m_pathStatusLabel->setText(relative);
        }
    }

    updateActionStates();
    refreshBacklinksIfVisible();
}

void MainWindow::onFileSelected(const QString& filePath)
{
    openNotePath(filePath);
}

void MainWindow::onNoteCreatedInSidebar(const QString& filePath)
{
    m_vaultIndex->indexSingleFile(filePath);
}

void MainWindow::onEditorTextChanged()
{
    if (m_isLoadingFile || m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }

    m_wordCountTimer->start();

    // Zero idle overhead: do not schedule or parse Markdown while preview is hidden.
    if (!m_preview->isVisible()) {
        return;
    }

    m_previewDebounceTimer->start();
}

void MainWindow::onDocumentModificationChanged(bool modified)
{
    Q_UNUSED(modified);
    if (m_isLoadingFile || m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::onSheetModificationChanged(bool modified)
{
    Q_UNUSED(modified);
    if (m_isLoadingFile || m_activeKind != ActiveDocumentKind::Sheet) {
        return;
    }
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::onCursorPositionChanged()
{
    if (m_activeKind == ActiveDocumentKind::Sheet) {
        return;
    }
    updateMarkdownStatusLabel();
}

void MainWindow::onSheetActiveCellChanged(const QString& summary)
{
    if (m_activeKind != ActiveDocumentKind::Sheet) {
        return;
    }
    m_cursorStatusLabel->setText(summary);
}

void MainWindow::onSheetReloadedFromDisk(const QString& filePath)
{
    m_vaultIndex->indexSingleFile(filePath);
    updateActionStates();
    updateWindowTitle();
    refreshBacklinksIfVisible();
    statusBar()->showMessage(tr("Reloaded %1 from disk").arg(QFileInfo(filePath).fileName()), 3000);
}

void MainWindow::onSheetViewModeChanged(bool boardActive)
{
    const QSignalBlocker blocker(m_toggleBoardAction);
    m_toggleBoardAction->setChecked(boardActive);
}

void MainWindow::onPreviewToggled(bool visible)
{
    if (m_activeKind == ActiveDocumentKind::Sheet) {
        return;
    }

    if (visible) {
        m_previewDebounceTimer->stop();
        renderPreviewNow();
        m_preview->show();

        if (!m_previewOpenedOnce) {
            const int totalWidth = std::max(200, m_editorPreviewSplitter->width());
            m_editorPreviewSplitter->setSizes({totalWidth / 2, totalWidth / 2});
            m_previewOpenedOnce = true;
        }

        syncPreviewScroll();
        QTimer::singleShot(0, this, &MainWindow::syncPreviewScroll);
    } else {
        m_previewDebounceTimer->stop();
        m_preview->hide();
    }
}

void MainWindow::onBacklinksToggled(bool visible)
{
    if (!m_backlinksPanel) {
        return;
    }

    m_backlinksPanel->setVisible(visible);
    if (visible) {
        refreshBacklinksIfVisible();
    }
}

void MainWindow::onBacklinksDockVisibilityChanged(bool visible)
{
    if (!m_backlinksAction) {
        return;
    }
    const QSignalBlocker blocker(m_backlinksAction);
    m_backlinksAction->setChecked(visible);
    if (visible) {
        refreshBacklinksIfVisible();
    }
}

void MainWindow::onBoardViewToggled(bool boardActive)
{
    if (m_activeKind != ActiveDocumentKind::Sheet) {
        return;
    }
    m_sheetWidget->setBoardViewActive(boardActive);
}

void MainWindow::renderPreviewNow()
{
    if (m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }
    const QString html = m_renderer.renderHtml(m_editor->toPlainText(), m_preview->palette());
    m_preview->setHtml(html);
    syncPreviewScroll();
}

void MainWindow::updateMarkdownStatsNow()
{
    if (m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }
    const QString text = m_editor->toPlainText();
    m_cachedWordCount = countWords(text);
    m_cachedCharCount = static_cast<int>(text.size());
    updateMarkdownStatusLabel();
}

void MainWindow::updateMarkdownStatusLabel()
{
    const QTextCursor cursor = m_editor->textCursor();
    const int line = cursor.blockNumber() + 1;
    const int col = cursor.positionInBlock() + 1;

    if (m_activeKind != ActiveDocumentKind::Markdown) {
        m_cursorStatusLabel->setText(QStringLiteral("Ln %1, Col %2").arg(line).arg(col));
        return;
    }

    m_cursorStatusLabel->setText(
        QStringLiteral("%1 words · %2 chars · Ln %3, Col %4")
            .arg(m_cachedWordCount)
            .arg(m_cachedCharCount)
            .arg(line)
            .arg(col));
}

void MainWindow::syncPreviewScroll()
{
    if (m_activeKind != ActiveDocumentKind::Markdown || !m_preview || !m_preview->isVisible()) {
        return;
    }

    QScrollBar* editorBar = m_editor->verticalScrollBar();
    QScrollBar* previewBar = m_preview->verticalScrollBar();
    if (!editorBar || !previewBar) {
        return;
    }

    const int editorMax = editorBar->maximum();
    const int previewMax = previewBar->maximum();
    if (editorMax <= 0 || previewMax <= 0) {
        previewBar->setValue(0);
        return;
    }

    const double ratio = static_cast<double>(editorBar->value()) / static_cast<double>(editorMax);
    const int target = static_cast<int>(std::lround(ratio * static_cast<double>(previewMax)));
    previewBar->setValue(target);
}

void MainWindow::onPreviewAnchorClicked(const QUrl& url)
{
    // Handle [[wikilink]] vault://note/<encoded-target> clicks (notes and sheets).
    if (url.scheme() == QStringLiteral("vault") && url.host() == QStringLiteral("note")) {
        QString target = url.path(QUrl::FullyDecoded);
        if (target.startsWith(QLatin1Char('/'))) {
            target.remove(0, 1);
        }
        openOrCreateWikilink(target);
        return;
    }

    // Handle in-document anchor links (#section).
    if (url.isRelative() && url.path().isEmpty() && !url.fragment().isEmpty()) {
        m_preview->scrollToAnchor(url.fragment());
        return;
    }

    // Resolve local relative links (.md, .csv, .xlsx) within the current note's directory / vault.
    if (url.isRelative() && !url.path().isEmpty() && !m_currentFilePath.isEmpty()) {
        const QDir noteDir(QFileInfo(m_currentFilePath).absolutePath());
        QString candidatePath = noteDir.filePath(url.path());
        if (!QFileInfo::exists(candidatePath)
            && !candidatePath.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)
            && !SheetIO::isSheetFile(candidatePath)) {
            candidatePath.append(QStringLiteral(".md"));
        }

        const QFileInfo targetInfo(candidatePath);
        const bool supportedFile = isSupportedDocumentFile(targetInfo.fileName());

        if (targetInfo.exists() && targetInfo.isFile() && supportedFile) {
            const QString canonicalTarget = targetInfo.canonicalFilePath();
            const bool insideVault = !m_sidebar->hasOpenVault()
                || canonicalTarget.startsWith(m_sidebar->vaultPath() + QLatin1Char('/'));
            if (insideVault) {
                openNotePath(canonicalTarget);
                return;
            }
        }
    }

    // External URLs are intercepted without launching an external browser or network call.
    statusBar()->showMessage(tr("External link intercepted: %1").arg(url.toString()), 4000);
}

void MainWindow::openOrCreateWikilink(const QString& rawTarget)
{
    if (!m_sidebar->hasOpenVault()) {
        return;
    }

    QString target = rawTarget.trimmed();
    const qsizetype hashIdx = target.indexOf(QLatin1Char('#'));
    if (hashIdx >= 0) {
        target = target.left(hashIdx).trimmed();
    }
    if (target.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        target.chop(3);
        target = target.trimmed();
    }
    if (target.isEmpty()) {
        return;
    }

    const QString resolvedPath = m_vaultIndex->resolveWikilinkTarget(target);
    if (!resolvedPath.isEmpty() && QFileInfo::exists(resolvedPath)) {
        openNotePath(resolvedPath);
        return;
    }

    if (!isValidFileName(target)) {
        statusBar()->showMessage(tr("Invalid wikilink target: %1").arg(target), 4000);
        return;
    }

    if (SheetIO::isSheetFile(target)) {
        const QMessageBox::StandardButton choice = QMessageBox::question(
            this,
            tr("Create Linked Sheet"),
            tr("Spreadsheet \"%1\" does not exist in this vault.\nCreate \"%1\" in the vault root and open it?")
                .arg(target),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes);

        if (choice == QMessageBox::Yes) {
            createAndOpenSheet(m_sidebar->vaultPath(), target);
        }
        return;
    }

    const QMessageBox::StandardButton choice = QMessageBox::question(
        this,
        tr("Create Linked Note"),
        tr("Note \"%1\" does not exist in this vault.\nCreate \"%1.md\" in the vault root and open it?")
            .arg(target),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::Yes);

    if (choice == QMessageBox::Yes) {
        createAndOpenNote(m_sidebar->vaultPath(), target);
    }
}

void MainWindow::openQuickSwitcher()
{
    if (!m_sidebar->hasOpenVault()) {
        QMessageBox::information(
            this,
            tr("No Vault Open"),
            tr("Open a local vault folder before searching notes and sheets."));
        return;
    }

    QuickSwitcherDialog dialog(m_vaultIndex, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    switch (dialog.selectedAction()) {
    case QuickSwitcherDialog::Action::OpenExisting:
        openNotePath(dialog.selectedFilePath());
        break;
    case QuickSwitcherDialog::Action::CreateNew:
        if (SheetIO::isSheetFile(dialog.newNoteTitle())) {
            createAndOpenSheet(m_sidebar->vaultPath(), dialog.newNoteTitle());
        } else {
            createAndOpenNote(m_sidebar->vaultPath(), dialog.newNoteTitle());
        }
        break;
    case QuickSwitcherDialog::Action::None:
        break;
    }
}

void MainWindow::openFindBar()
{
    if (m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }
    m_findReplaceBar->showFind();
}

void MainWindow::openReplaceBar()
{
    if (m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }
    m_findReplaceBar->showReplace();
}

void MainWindow::triggerUndo()
{
    // If typing inside any inline input (Find/Replace, Formula Bar, Filter, or cell editor),
    // let that QLineEdit handle undo natively.
    if (auto* lineEdit = qobject_cast<QLineEdit*>(QApplication::focusWidget())) {
        if (!lineEdit->isReadOnly() && lineEdit->isUndoAvailable()) {
            lineEdit->undo();
            return;
        }
    }

    if (m_activeKind == ActiveDocumentKind::Markdown) {
        m_editor->undo();
    } else if (m_activeKind == ActiveDocumentKind::Sheet) {
        m_sheetWidget->undo();
    }
}

void MainWindow::triggerRedo()
{
    if (auto* lineEdit = qobject_cast<QLineEdit*>(QApplication::focusWidget())) {
        if (!lineEdit->isReadOnly() && lineEdit->isRedoAvailable()) {
            lineEdit->redo();
            return;
        }
    }

    if (m_activeKind == ActiveDocumentKind::Markdown) {
        m_editor->redo();
    } else if (m_activeKind == ActiveDocumentKind::Sheet) {
        m_sheetWidget->redo();
    }
}

void MainWindow::recordNavigation(const QString& canonicalPath)
{
    if (m_navigatingHistory || canonicalPath.isEmpty()) {
        return;
    }

    if (m_navIndex >= 0 && m_navIndex < m_navHistory.size() && m_navHistory.at(m_navIndex) == canonicalPath) {
        return;
    }

    if (m_navIndex + 1 < m_navHistory.size()) {
        m_navHistory.erase(m_navHistory.begin() + m_navIndex + 1, m_navHistory.end());
    }

    m_navHistory.append(canonicalPath);
    if (m_navHistory.size() > kMaxNavHistory) {
        m_navHistory.removeFirst();
    }
    m_navIndex = static_cast<int>(m_navHistory.size()) - 1;
}

void MainWindow::navigateBack()
{
    int targetIndex = m_navIndex - 1;
    while (targetIndex >= 0 && !QFileInfo::exists(m_navHistory.at(targetIndex))) {
        m_navHistory.removeAt(targetIndex);
        --m_navIndex;
        --targetIndex;
    }

    if (targetIndex < 0) {
        updateActionStates();
        return;
    }

    const QString targetPath = m_navHistory.at(targetIndex);
    const QString previousPath = m_currentFilePath;
    m_navigatingHistory = true;
    openNotePath(targetPath);
    m_navigatingHistory = false;

    if (m_currentFilePath != previousPath && m_currentFilePath == targetPath) {
        m_navIndex = targetIndex;
    }
    updateActionStates();
}

void MainWindow::navigateForward()
{
    int targetIndex = m_navIndex + 1;
    while (targetIndex < m_navHistory.size() && !QFileInfo::exists(m_navHistory.at(targetIndex))) {
        m_navHistory.removeAt(targetIndex);
    }

    if (targetIndex >= m_navHistory.size()) {
        updateActionStates();
        return;
    }

    const QString targetPath = m_navHistory.at(targetIndex);
    const QString previousPath = m_currentFilePath;
    m_navigatingHistory = true;
    openNotePath(targetPath);
    m_navigatingHistory = false;

    if (m_currentFilePath != previousPath && m_currentFilePath == targetPath) {
        m_navIndex = targetIndex;
    }
    updateActionStates();
}

void MainWindow::zoomInEditor()
{
    applyEditorZoom(m_editorZoomDelta + 1);
}

void MainWindow::zoomOutEditor()
{
    applyEditorZoom(m_editorZoomDelta - 1);
}

void MainWindow::resetEditorZoom()
{
    applyEditorZoom(0);
}

void MainWindow::applyEditorZoom(int zoomDelta)
{
    const int clamped = std::clamp(zoomDelta, kMinZoomDelta, kMaxZoomDelta);
    m_editorZoomDelta = clamped;

    QFont font = m_editor->font();
    const qreal newSize = std::max(7.0, m_editorBasePointSize + static_cast<qreal>(m_editorZoomDelta));
    font.setPointSizeF(newSize);
    m_editor->setFont(font);
    m_editor->document()->setDefaultFont(font);

    const qreal spaceWidth = QFontMetricsF(font).horizontalAdvance(QLatin1Char(' '));
    m_editor->setTabStopDistance(spaceWidth * static_cast<qreal>(kEditorTabSpaces));

    if (m_editor->highlighter()) {
        m_editor->highlighter()->refreshPalette(m_editor->palette());
    }

    QSettings().setValue(QString::fromLatin1(kSettingsEditorZoomKey), m_editorZoomDelta);
}

void MainWindow::createNoteFromTemplate()
{
    if (!m_sidebar->hasOpenVault()) {
        QMessageBox::information(
            this,
            tr("No Vault Open"),
            tr("Please open a vault folder before creating a note from a template."));
        return;
    }

    const QString createdPath = TemplateManager::createNoteFromTemplateDialog(
        this,
        m_sidebar->vaultPath(),
        m_sidebar->targetDirectory());

    if (createdPath.isEmpty()) {
        return;
    }

    m_vaultIndex->indexSingleFile(createdPath);
    m_vaultIndex->scheduleIncrementalRescan();
    m_sidebar->selectFile(createdPath);
    openNotePath(createdPath);
}

void MainWindow::createSheetFromTemplate()
{
    if (!m_sidebar->hasOpenVault()) {
        QMessageBox::information(
            this,
            tr("No Vault Open"),
            tr("Please open a vault folder before creating a sheet from a template."));
        return;
    }

    const QString createdPath = TemplateManager::createSheetFromTemplateDialog(
        this,
        m_sidebar->vaultPath(),
        m_sidebar->targetDirectory());

    if (createdPath.isEmpty()) {
        return;
    }

    m_vaultIndex->indexSingleFile(createdPath);
    m_vaultIndex->scheduleIncrementalRescan();
    m_sidebar->selectFile(createdPath);
    openNotePath(createdPath);
}

void MainWindow::refreshBacklinksIfVisible()
{
    if (!m_backlinksPanel || !m_backlinksPanel->isVisible()) {
        return;
    }

    if (m_currentFilePath.isEmpty() || !m_vaultIndex->isReady()) {
        m_backlinksPanel->clearBacklinks();
        return;
    }

    const QFileInfo info(m_currentFilePath);
    const QString displayTitle = SheetIO::isSheetFile(info.fileName())
        ? info.fileName()
        : info.completeBaseName();

    const QVector<VaultIndex::BacklinkItem> items = m_vaultIndex->backlinksForNote(m_currentFilePath);
    m_backlinksPanel->setBacklinks(displayTitle, items);
}

bool MainWindow::saveCurrentFile()
{
    if (m_currentFilePath.isEmpty()) {
        return false;
    }

    if (m_activeKind == ActiveDocumentKind::Sheet) {
        QString err;
        if (!m_sheetWidget->saveFile(&err)) {
            QMessageBox::critical(this, tr("Could Not Save Sheet"), err);
            return false;
        }
        m_vaultIndex->indexSingleFile(m_currentFilePath);
        updateActionStates();
        updateWindowTitle();
        statusBar()->showMessage(tr("Saved %1").arg(QFileInfo(m_currentFilePath).fileName()), 2500);
        return true;
    }

    if (m_activeKind == ActiveDocumentKind::Markdown) {
        QSaveFile file(m_currentFilePath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QMessageBox::critical(
                this,
                tr("Could Not Save Note"),
                tr("Failed to open \"%1\" for writing: %2").arg(m_currentFilePath, file.errorString()));
            return false;
        }

        const QByteArray utf8 = m_editor->toPlainText().toUtf8();
        if (file.write(utf8) != utf8.size() || !file.commit()) {
            QMessageBox::critical(
                this,
                tr("Could Not Save Note"),
                tr("Failed to save \"%1\": %2").arg(m_currentFilePath, file.errorString()));
            return false;
        }

        m_editor->document()->setModified(false);
        m_vaultIndex->indexSingleFile(m_currentFilePath);
        statusBar()->showMessage(tr("Saved %1").arg(QFileInfo(m_currentFilePath).fileName()), 2500);
        return true;
    }

    return false;
}

bool MainWindow::createAndOpenNote(const QString& dirPath, const QString& noteTitle)
{
    QString cleanTitle = noteTitle.trimmed();
    if (cleanTitle.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        cleanTitle.chop(3);
        cleanTitle = cleanTitle.trimmed();
    }

    if (dirPath.isEmpty() || !isValidFileName(cleanTitle)) {
        return false;
    }

    const QString fullPath = QDir(dirPath).filePath(cleanTitle + QStringLiteral(".md"));
    if (QFileInfo::exists(fullPath)) {
        openNotePath(fullPath);
        return true;
    }

    const QString initialContent = QStringLiteral("# %1\n\n").arg(cleanTitle);
    QSaveFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(
            this,
            tr("Could Not Create Note"),
            tr("Failed to create \"%1\": %2").arg(fullPath, file.errorString()));
        return false;
    }

    const QByteArray utf8 = initialContent.toUtf8();
    if (file.write(utf8) != utf8.size() || !file.commit()) {
        QMessageBox::critical(
            this,
            tr("Could Not Create Note"),
            tr("Failed to write \"%1\": %2").arg(fullPath, file.errorString()));
        return false;
    }

    const QString canonical = QFileInfo(fullPath).canonicalFilePath();
    m_vaultIndex->indexSingleFile(canonical);
    m_sidebar->selectFile(canonical);
    openNotePath(canonical);
    return true;
}

bool MainWindow::createAndOpenSheet(const QString& dirPath, const QString& sheetFileName)
{
    const QString cleanName = sheetFileName.trimmed();
    if (dirPath.isEmpty() || !isValidFileName(cleanName) || !SheetIO::isSheetFile(cleanName)) {
        return false;
    }

    const QString fullPath = QDir(dirPath).filePath(cleanName);
    if (QFileInfo::exists(fullPath)) {
        openNotePath(fullPath);
        return true;
    }

    SheetData starter;
    starter.sheetName = QStringLiteral("Sheet1");
    starter.columnCount = 4;
    starter.rows = {
        {QStringLiteral("Item"), QStringLiteral("Status"), QStringLiteral("Done"), QStringLiteral("Notes")},
        {QString(), QStringLiteral("To Do"), QStringLiteral("[ ]"), QString()},
    };

    QString err;
    if (!SheetIO::saveSheet(fullPath, starter, &err)) {
        QMessageBox::critical(this, tr("Could Not Create Sheet"), err);
        return false;
    }

    const QString canonical = QFileInfo(fullPath).canonicalFilePath();
    m_vaultIndex->indexSingleFile(canonical);
    m_sidebar->selectFile(canonical);
    openNotePath(canonical);
    return true;
}

void MainWindow::restoreWindowState()
{
    QSettings settings;
    const QByteArray geometry = settings.value(QString::fromLatin1(kSettingsGeometryKey)).toByteArray();
    if (!geometry.isEmpty()) {
        restoreGeometry(geometry);
    }

    const QByteArray splitterState = settings.value(QString::fromLatin1(kSettingsMainSplitterKey)).toByteArray();
    if (!splitterState.isEmpty()) {
        m_mainSplitter->restoreState(splitterState);
    }

    const int savedZoom = settings.value(QString::fromLatin1(kSettingsEditorZoomKey), 0).toInt();
    if (savedZoom != 0) {
        applyEditorZoom(savedZoom);
    }
}

void MainWindow::saveWindowState() const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kSettingsGeometryKey), saveGeometry());
    settings.setValue(QString::fromLatin1(kSettingsMainSplitterKey), m_mainSplitter->saveState());
    settings.setValue(QString::fromLatin1(kSettingsEditorZoomKey), m_editorZoomDelta);
    if (!m_currentFilePath.isEmpty()) {
        settings.setValue(QString::fromLatin1(kSettingsLastActiveFileKey), m_currentFilePath);
    }
}

void MainWindow::updateWindowTitle()
{
    if (m_currentFilePath.isEmpty()) {
        setWindowTitle(QStringLiteral("Folio"));
        return;
    }

    const QString fileName = QFileInfo(m_currentFilePath).fileName();
    const bool modified = isActiveDocumentModified();
    setWindowTitle(
        QStringLiteral("%1%2 — Folio")
            .arg(modified ? QStringLiteral("*") : QString(), fileName));
}

void MainWindow::updateActionStates()
{
    const bool vaultOpen = m_sidebar->hasOpenVault();
    const bool docOpen = !m_currentFilePath.isEmpty();
    const bool modified = docOpen && isActiveDocumentModified();
    const bool sheetActive = (m_activeKind == ActiveDocumentKind::Sheet);
    const bool markdownActive = (m_activeKind == ActiveDocumentKind::Markdown);

    m_navBackAction->setEnabled(m_navIndex > 0);
    m_navForwardAction->setEnabled(m_navIndex >= 0 && m_navIndex + 1 < m_navHistory.size());

    m_newNoteAction->setEnabled(vaultOpen);
    m_newFromTemplateAction->setEnabled(vaultOpen);
    m_newSheetFromTemplateAction->setEnabled(vaultOpen);
    m_newFolderAction->setEnabled(vaultOpen);
    m_quickSwitcherAction->setEnabled(vaultOpen);
    m_saveAction->setEnabled(modified);

    m_findAction->setEnabled(markdownActive);
    m_replaceAction->setEnabled(markdownActive);
    m_previewAction->setEnabled(!sheetActive);
    m_toggleBoardAction->setEnabled(sheetActive);

    const bool canUndo = (markdownActive && m_editorCanUndo) || (sheetActive && m_sheetWidget->canUndo());
    const bool canRedo = (markdownActive && m_editorCanRedo) || (sheetActive && m_sheetWidget->canRedo());
    m_undoAction->setEnabled(canUndo);
    m_redoAction->setEnabled(canRedo);
}

bool MainWindow::isActiveDocumentModified() const
{
    if (m_activeKind == ActiveDocumentKind::Sheet) {
        return m_sheetWidget && m_sheetWidget->isModified();
    }
    if (m_activeKind == ActiveDocumentKind::Markdown) {
        return m_editor && m_editor->document()->isModified();
    }
    return false;
}

bool MainWindow::maybeSave()
{
    if (m_currentFilePath.isEmpty() || !isActiveDocumentModified()) {
        return true;
    }

    const QString fileName = QFileInfo(m_currentFilePath).fileName();
    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("Unsaved Changes"),
        tr("\"%1\" has unsaved changes. Do you want to save before continuing?").arg(fileName),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);

    if (choice == QMessageBox::Save) {
        return saveCurrentFile();
    }
    return choice == QMessageBox::Discard;
}
