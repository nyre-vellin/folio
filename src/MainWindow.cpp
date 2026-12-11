#include "MainWindow.h"

#include "BacklinksPanel.h"
#include "MarkdownHighlighter.h"
#include "QuickSwitcherDialog.h"
#include "TemplateManager.h"
#include "VaultIndex.h"
#include "VaultSidebar.h"

#include <QAction>
#include <QCloseEvent>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSaveFile>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QStatusBar>
#include <QStyle>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace {
constexpr auto kSettingsGeometryKey = "window/geometry";
constexpr auto kSettingsMainSplitterKey = "window/mainSplitter";

bool isValidNoteTitle(const QString& title)
{
    if (title.isEmpty() || title == QStringLiteral(".") || title == QStringLiteral("..")) {
        return false;
    }
    return !title.contains(QLatin1Char('/')) && !title.contains(QLatin1Char('\\'));
}
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    resize(1220, 780);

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

    m_editorPreviewSplitter = new QSplitter(Qt::Horizontal, m_mainSplitter);
    m_editorPreviewSplitter->setChildrenCollapsible(false);

    m_editor = new MarkdownEditor(m_editorPreviewSplitter);
    m_editor->setReadOnly(true);
    connect(m_editor, &QPlainTextEdit::textChanged, this, &MainWindow::onEditorTextChanged);
    connect(m_editor->document(),
            &QTextDocument::modificationChanged,
            this,
            &MainWindow::onDocumentModificationChanged);
    connect(m_editor, &QPlainTextEdit::cursorPositionChanged, this, &MainWindow::onCursorPositionChanged);
    connect(m_editor->verticalScrollBar(),
            &QScrollBar::valueChanged,
            this,
            &MainWindow::syncPreviewScroll);
    connect(m_editor, &MarkdownEditor::wikilinkActivated, this, &MainWindow::openOrCreateWikilink);

    m_preview = new QTextBrowser(m_editorPreviewSplitter);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setOpenExternalLinks(false);
    m_preview->setOpenLinks(false);
    // Preview starts hidden by default for zero idle CPU and focused writing.
    m_preview->hide();
    connect(m_preview, &QTextBrowser::anchorClicked, this, &MainWindow::onPreviewAnchorClicked);

    m_editorPreviewSplitter->addWidget(m_editor);
    m_editorPreviewSplitter->addWidget(m_preview);
    m_editorPreviewSplitter->setStretchFactor(0, 1);
    m_editorPreviewSplitter->setStretchFactor(1, 1);

    m_mainSplitter->addWidget(m_sidebar);
    m_mainSplitter->addWidget(m_editorPreviewSplitter);
    m_mainSplitter->setStretchFactor(0, 0);
    m_mainSplitter->setStretchFactor(1, 1);
    m_mainSplitter->setSizes({240, 980});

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
    m_openVaultAction->setStatusTip(tr("Choose a local folder as your Markdown vault"));
    connect(m_openVaultAction, &QAction::triggered, m_sidebar, &VaultSidebar::openVaultDialog);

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
    m_saveAction->setStatusTip(tr("Save the active Markdown note to disk"));
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::saveCurrentFile);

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

    m_backlinksAction = new QAction(
        iconWithFallback(QStringLiteral("insert-link"), QStyle::SP_ArrowBack),
        tr("Backlinks"),
        this);
    m_backlinksAction->setCheckable(true);
    m_backlinksAction->setChecked(false);
    m_backlinksAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B));
    m_backlinksAction->setStatusTip(tr("Toggle incoming backlinks panel (Ctrl+Shift+B)"));
    connect(m_backlinksAction, &QAction::toggled, this, &MainWindow::onBacklinksToggled);

    auto* toolbar = addToolBar(tr("Vault Toolbar"));
    toolbar->setObjectName(QStringLiteral("MainToolBar"));
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    toolbar->addAction(m_openVaultAction);
    toolbar->addSeparator();
    toolbar->addAction(m_newNoteAction);
    toolbar->addAction(m_newFromTemplateAction);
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
    fileMenu->addAction(m_newFolderAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_saveAction);
    fileMenu->addSeparator();
    QAction* quitAction = fileMenu->addAction(tr("&Quit"), this, &QWidget::close);
    quitAction->setShortcut(QKeySequence::Quit);

    QMenu* searchMenu = menuBar()->addMenu(tr("&Search"));
    searchMenu->addAction(m_quickSwitcherAction);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_previewAction);
    viewMenu->addAction(m_backlinksAction);
}

void MainWindow::setupStatusBar()
{
    m_pathStatusLabel = new QLabel(tr("No note open"), this);
    m_cursorStatusLabel = new QLabel(QStringLiteral("Ln 1, Col 1"), this);

    statusBar()->addWidget(m_pathStatusLabel, 1);
    statusBar()->addPermanentWidget(m_cursorStatusLabel);
}

void MainWindow::openVaultPath(const QString& vaultPath)
{
    m_sidebar->setVaultPath(vaultPath);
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
        m_editor->setFocus();
        return;
    }

    if (!maybeSave()) {
        if (!m_currentFilePath.isEmpty()) {
            m_sidebar->selectFile(m_currentFilePath);
        }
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
    {
        const QSignalBlocker blocker(m_editor);
        m_editor->setReadOnly(false);
        m_editor->setPlainText(content);
        m_editor->document()->setModified(false);
    }
    m_isLoadingFile = false;

    m_currentFilePath = canonicalPath;
    m_sidebar->selectFile(m_currentFilePath);

    if (m_sidebar->hasOpenVault()) {
        const QString relative = QDir(m_sidebar->vaultPath()).relativeFilePath(m_currentFilePath);
        m_pathStatusLabel->setText(relative);
    } else {
        m_pathStatusLabel->setText(m_currentFilePath);
    }

    updateActionStates();
    updateWindowTitle();
    onCursorPositionChanged();

    // Only parse Markdown if the preview pane is currently visible.
    if (m_preview->isVisible()) {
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
        if (m_preview && m_preview->isVisible()) {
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
    if (m_isLoadingFile) {
        return;
    }

    // Zero idle overhead: do not schedule or parse Markdown while preview is hidden.
    if (!m_preview->isVisible()) {
        return;
    }

    m_previewDebounceTimer->start();
}

void MainWindow::onDocumentModificationChanged(bool modified)
{
    Q_UNUSED(modified);
    if (m_isLoadingFile) {
        return;
    }
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::onCursorPositionChanged()
{
    const QTextCursor cursor = m_editor->textCursor();
    const int line = cursor.blockNumber() + 1;
    const int col = cursor.positionInBlock() + 1;
    m_cursorStatusLabel->setText(QStringLiteral("Ln %1, Col %2").arg(line).arg(col));
}

void MainWindow::onPreviewToggled(bool visible)
{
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

void MainWindow::renderPreviewNow()
{
    const QString html = m_renderer.renderHtml(m_editor->toPlainText(), m_preview->palette());
    m_preview->setHtml(html);
    syncPreviewScroll();
}

void MainWindow::syncPreviewScroll()
{
    if (!m_preview || !m_preview->isVisible()) {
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
    // Handle [[wikilink]] vault://note/<encoded-target> clicks.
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

    // Resolve local relative Markdown links within the current note's directory / vault.
    if (url.isRelative() && !url.path().isEmpty() && !m_currentFilePath.isEmpty()) {
        const QDir noteDir(QFileInfo(m_currentFilePath).absolutePath());
        QString candidatePath = noteDir.filePath(url.path());
        if (!QFileInfo::exists(candidatePath)
            && !candidatePath.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
            candidatePath.append(QStringLiteral(".md"));
        }

        const QFileInfo targetInfo(candidatePath);
        if (targetInfo.exists()
            && targetInfo.isFile()
            && targetInfo.fileName().endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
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

    if (!isValidNoteTitle(target)) {
        statusBar()->showMessage(tr("Invalid wikilink target: %1").arg(target), 4000);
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
            tr("Open a local vault folder before searching notes."));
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
        createAndOpenNote(m_sidebar->vaultPath(), dialog.newNoteTitle());
        break;
    case QuickSwitcherDialog::Action::None:
        break;
    }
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

void MainWindow::refreshBacklinksIfVisible()
{
    if (!m_backlinksPanel || !m_backlinksPanel->isVisible()) {
        return;
    }

    if (m_currentFilePath.isEmpty() || !m_vaultIndex->isReady()) {
        m_backlinksPanel->clearBacklinks();
        return;
    }

    const QString noteTitle = QFileInfo(m_currentFilePath).completeBaseName();
    const QVector<VaultIndex::BacklinkItem> items = m_vaultIndex->backlinksForNote(m_currentFilePath);
    m_backlinksPanel->setBacklinks(noteTitle, items);
}

bool MainWindow::saveCurrentFile()
{
    if (m_currentFilePath.isEmpty()) {
        return false;
    }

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

bool MainWindow::createAndOpenNote(const QString& dirPath, const QString& noteTitle)
{
    QString cleanTitle = noteTitle.trimmed();
    if (cleanTitle.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        cleanTitle.chop(3);
        cleanTitle = cleanTitle.trimmed();
    }

    if (dirPath.isEmpty() || !isValidNoteTitle(cleanTitle)) {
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
}

void MainWindow::saveWindowState() const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kSettingsGeometryKey), saveGeometry());
    settings.setValue(QString::fromLatin1(kSettingsMainSplitterKey), m_mainSplitter->saveState());
}

void MainWindow::updateWindowTitle()
{
    if (m_currentFilePath.isEmpty()) {
        setWindowTitle(QStringLiteral("Folio"));
        return;
    }

    const QString fileName = QFileInfo(m_currentFilePath).fileName();
    const bool modified = m_editor->document()->isModified();
    setWindowTitle(
        QStringLiteral("%1%2 — Folio")
            .arg(modified ? QStringLiteral("*") : QString(), fileName));
}

void MainWindow::updateActionStates()
{
    const bool vaultOpen = m_sidebar->hasOpenVault();
    const bool noteOpen = !m_currentFilePath.isEmpty();
    const bool modified = noteOpen && m_editor->document()->isModified();

    m_newNoteAction->setEnabled(vaultOpen);
    m_newFromTemplateAction->setEnabled(vaultOpen);
    m_newFolderAction->setEnabled(vaultOpen);
    m_quickSwitcherAction->setEnabled(vaultOpen);
    m_saveAction->setEnabled(modified);
}

bool MainWindow::maybeSave()
{
    if (m_currentFilePath.isEmpty() || !m_editor->document()->isModified()) {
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
