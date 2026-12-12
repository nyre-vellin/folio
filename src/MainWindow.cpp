#include "MainWindow.h"

#include "BacklinksPanel.h"
#include "FindReplaceBar.h"
#include "MarkdownHighlighter.h"
#include "NotionIcons.h"
#include "NotionTheme.h"
#include "PageHeaderWidget.h"
#include "PageMetadata.h"
#include "PageOptionsPopover.h"
#include "QuickSwitcherDialog.h"
#include "SheetIO.h"
#include "SheetWidget.h"
#include "TemplateManager.h"
#include "TrashDialog.h"
#include "UiUtils.h"
#include "VaultIndex.h"
#include "VaultSidebar.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFont>
#include <QFontMetricsF>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeySequence>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QMarginsF>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPageSize>
#include <QPalette>
#include <QPdfWriter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRect>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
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
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace {
constexpr auto kSettingsGeometryKey = "window/geometry";
constexpr auto kSettingsWindowStateKey = "window/dockState";
constexpr auto kSettingsMainSplitterKey = "window/mainSplitter";
constexpr auto kSettingsEditorZoomKey = "editor/zoomDelta";
constexpr auto kSettingsFullWidthKey = "editor/fullWidth";
constexpr auto kSettingsSmallTextKey = "editor/smallText";
constexpr auto kSettingsFontStyleKey = "editor/fontStyle";
constexpr auto kSettingsShowMenuBarKey = "window/showMenuBar";
constexpr auto kSettingsAutoSaveKey = "editor/autoSave";
constexpr auto kSettingsLastActiveFileKey = "session/lastActiveFile";

class ClickableCanvasSpacer final : public QWidget
{
public:
    ClickableCanvasSpacer(int heightPx, std::function<void()> onClicked, QWidget* parent = nullptr)
        : QWidget(parent)
        , m_onClicked(std::move(onClicked))
    {
        setFixedHeight(heightPx);
        setCursor(Qt::IBeamCursor);
    }

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_onClicked) {
            m_onClicked();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

private:
    std::function<void()> m_onClicked;
};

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
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    resize(1320, 840);

    m_vaultIndex = new VaultIndex(this);
    connect(m_vaultIndex, &VaultIndex::indexUpdated, this, &MainWindow::refreshBacklinks);

    setupCentralWorkspace();
    setupBacklinksDock();
    setupActionsAndMenus();
    setupPageOptionsPopover();
    setupToastNotification();
    if (statusBar()) {
        statusBar()->hide();
    }

    m_previewDebounceTimer = new QTimer(this);
    m_previewDebounceTimer->setSingleShot(true);
    m_previewDebounceTimer->setInterval(kPreviewDebounceMs);
    connect(m_previewDebounceTimer, &QTimer::timeout, this, &MainWindow::renderPreviewNow);

    m_wordCountTimer = new QTimer(this);
    m_wordCountTimer->setSingleShot(true);
    m_wordCountTimer->setInterval(kWordCountDebounceMs);
    connect(m_wordCountTimer, &QTimer::timeout, this, &MainWindow::updateMarkdownStatsNow);

    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setSingleShot(true);
    m_autoSaveTimer->setInterval(kAutoSaveDebounceMs);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &MainWindow::onAutoSaveTimeout);

    m_mdFileWatcher = new QFileSystemWatcher(this);
    connect(m_mdFileWatcher,
            &QFileSystemWatcher::fileChanged,
            this,
            &MainWindow::onWatchedMarkdownFileChanged);

    m_mdExternalChangeTimer = new QTimer(this);
    m_mdExternalChangeTimer->setSingleShot(true);
    m_mdExternalChangeTimer->setInterval(kExternalMdDebounceMs);
    connect(m_mdExternalChangeTimer,
            &QTimer::timeout,
            this,
            &MainWindow::handleExternalMarkdownChange);

    applyNotionChromeStyles();
    restoreWindowState();
    m_sidebar->restoreLastVault();

    updateBreadcrumbs();
    updateFavoriteButtonState();
    updateEditedDateLabel();
    updateLockedBadgeState();
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::setupTopBar(QWidget* parent)
{
    m_topBar = new QFrame(parent);
    m_topBar->setObjectName(QStringLiteral("NotionTopBar"));
    m_topBar->setAttribute(Qt::WA_StyledBackground, true);
    m_topBar->setFixedHeight(44);

    auto* barLayout = new QHBoxLayout(m_topBar);
    barLayout->setContentsMargins(10, 4, 12, 4);
    barLayout->setSpacing(3);

    m_sidebarToggleBtn = new QToolButton(m_topBar);
    m_sidebarToggleBtn->setObjectName(QStringLiteral("NotionTopBarBtn"));
    m_sidebarToggleBtn->setCheckable(true);
    m_sidebarToggleBtn->setChecked(true);
    m_sidebarToggleBtn->setAutoRaise(true);
    m_sidebarToggleBtn->setFixedSize(28, 28);
    m_sidebarToggleBtn->setIconSize(QSize(16, 16));
    m_sidebarToggleBtn->setCursor(Qt::PointingHandCursor);
    m_sidebarToggleBtn->setToolTip(tr("Toggle sidebar (Ctrl+\\)"));

    m_navBackBtn = new QToolButton(m_topBar);
    m_navBackBtn->setObjectName(QStringLiteral("NotionTopBarBtn"));
    m_navBackBtn->setAutoRaise(true);
    m_navBackBtn->setFixedSize(26, 28);
    m_navBackBtn->setIconSize(QSize(15, 15));
    m_navBackBtn->setCursor(Qt::PointingHandCursor);
    m_navBackBtn->setToolTip(tr("Back (Alt+Left)"));

    m_navForwardBtn = new QToolButton(m_topBar);
    m_navForwardBtn->setObjectName(QStringLiteral("NotionTopBarBtn"));
    m_navForwardBtn->setAutoRaise(true);
    m_navForwardBtn->setFixedSize(26, 28);
    m_navForwardBtn->setIconSize(QSize(15, 15));
    m_navForwardBtn->setCursor(Qt::PointingHandCursor);
    m_navForwardBtn->setToolTip(tr("Forward (Alt+Right)"));

    m_breadcrumbContainer = new QWidget(m_topBar);
    m_breadcrumbContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_breadcrumbLayout = new QHBoxLayout(m_breadcrumbContainer);
    m_breadcrumbLayout->setContentsMargins(6, 0, 6, 0);
    m_breadcrumbLayout->setSpacing(3);

    m_lockedBadgeBtn = new QToolButton(m_topBar);
    m_lockedBadgeBtn->setObjectName(QStringLiteral("NotionTopBarPill"));
    m_lockedBadgeBtn->setAutoRaise(true);
    m_lockedBadgeBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_lockedBadgeBtn->setIconSize(QSize(13, 13));
    m_lockedBadgeBtn->setText(tr("Locked"));
    m_lockedBadgeBtn->setCursor(Qt::PointingHandCursor);
    m_lockedBadgeBtn->setToolTip(tr("Page is read-only — click to unlock"));
    m_lockedBadgeBtn->hide();
    connect(m_lockedBadgeBtn, &QToolButton::clicked, this, [this]() {
        onPageLockedToggled(false);
    });

    m_editedDateLabel = new QLabel(m_topBar);
    m_editedDateLabel->setObjectName(QStringLiteral("NotionEditedLabel"));
    m_editedDateLabel->hide();

    m_favoriteBtn = new QToolButton(m_topBar);
    m_favoriteBtn->setObjectName(QStringLiteral("NotionTopBarBtn"));
    m_favoriteBtn->setAutoRaise(true);
    m_favoriteBtn->setFixedSize(28, 28);
    m_favoriteBtn->setIconSize(QSize(16, 16));
    m_favoriteBtn->setCursor(Qt::PointingHandCursor);
    m_favoriteBtn->setToolTip(tr("Add or remove this page from Favorites"));
    connect(m_favoriteBtn, &QToolButton::clicked, this, &MainWindow::onFavoriteButtonClicked);

    m_pageMenuBtn = new QToolButton(m_topBar);
    m_pageMenuBtn->setObjectName(QStringLiteral("NotionTopBarBtn"));
    m_pageMenuBtn->setAutoRaise(true);
    m_pageMenuBtn->setFixedSize(28, 28);
    m_pageMenuBtn->setIconSize(QSize(16, 16));
    m_pageMenuBtn->setCursor(Qt::PointingHandCursor);
    m_pageMenuBtn->setToolTip(tr("Style, export & page options"));
    connect(m_pageMenuBtn, &QToolButton::clicked, this, &MainWindow::onPageOptionsButtonClicked);

    barLayout->addWidget(m_sidebarToggleBtn);
    barLayout->addWidget(m_navBackBtn);
    barLayout->addWidget(m_navForwardBtn);
    barLayout->addWidget(m_breadcrumbContainer, 1);
    barLayout->addWidget(m_lockedBadgeBtn);
    barLayout->addWidget(m_editedDateLabel);
    barLayout->addWidget(m_favoriteBtn);
    barLayout->addWidget(m_pageMenuBtn);
}

void MainWindow::setupCentralWorkspace()
{
    m_mainSplitter = new QSplitter(Qt::Horizontal, this);
    m_mainSplitter->setChildrenCollapsible(false);

    m_sidebar = new VaultSidebar(m_mainSplitter);
    m_sidebar->setVaultIndex(m_vaultIndex);
    m_sidebar->setBeforeModifyPathCheck([this](const QString& targetPath) {
        if (m_currentFilePath.isEmpty() || targetPath.isEmpty()) {
            return true;
        }
        const bool affectsActive = (m_currentFilePath == targetPath)
            || m_currentFilePath.startsWith(targetPath + QLatin1Char('/'));
        return affectsActive ? maybeSave() : true;
    });
    connect(m_sidebar, &VaultSidebar::vaultChanged, this, &MainWindow::onVaultChanged);
    connect(m_sidebar, &VaultSidebar::fileSelected, this, &MainWindow::onFileSelected);
    connect(m_sidebar, &VaultSidebar::noteCreated, this, &MainWindow::onNoteCreatedInSidebar);
    connect(m_sidebar, &VaultSidebar::quickSearchRequested, this, &MainWindow::openQuickSwitcher);
    connect(m_sidebar, &VaultSidebar::newFromTemplateRequested, this, &MainWindow::createNoteFromTemplate);
    connect(m_sidebar,
            &VaultSidebar::newSheetFromTemplateRequested,
            this,
            &MainWindow::createSheetFromTemplate);
    connect(m_sidebar, &VaultSidebar::openTrashRequested, this, &MainWindow::openTrashDialog);
    connect(m_sidebar, &VaultSidebar::fileRenamed, this, &MainWindow::onFileRenamedInSidebar);
    connect(m_sidebar, &VaultSidebar::fileMovedToTrash, this, &MainWindow::onFileMovedToTrashInSidebar);
    connect(m_sidebar, &VaultSidebar::favoriteToggledOnDisk, this, &MainWindow::onFavoriteToggledOnDisk);

    // Right pane: Notion top breadcrumb bar + workspace stack
    auto* rightPane = new QWidget(m_mainSplitter);
    auto* rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);

    setupTopBar(rightPane);
    rightLayout->addWidget(m_topBar);

    // Multi-view workspace stack:
    // index 0 = Notion Markdown Page (PageHeader + Editor + Split Preview)
    // index 1 = Database / SheetWidget (Table | Board | Gallery)
    // index 2 = Clean Welcome / Empty Page State
    m_workspaceStack = new QStackedWidget(rightPane);
    rightLayout->addWidget(m_workspaceStack, 1);

    // -------------------------------------------------------------------------
    // Index 0: Notion Markdown Page + Optional Split Preview
    // -------------------------------------------------------------------------
    m_editorPreviewSplitter = new QSplitter(Qt::Horizontal, m_workspaceStack);
    m_editorPreviewSplitter->setChildrenCollapsible(false);

    m_editorCanvas = new QWidget(m_editorPreviewSplitter);
    m_editorCanvas->setObjectName(QStringLiteral("NotionEditorCanvas"));
    m_editorCanvas->setAttribute(Qt::WA_StyledBackground, true);

    auto* canvasOuterLayout = new QVBoxLayout(m_editorCanvas);
    canvasOuterLayout->setContentsMargins(0, 0, 0, 0);
    canvasOuterLayout->setSpacing(0);

    // Unified single-sheet QScrollArea: cover, floating icon, title, properties,
    // inline backlinks, document body, and 240px bottom breathing space scroll as one sheet.
    m_pageScrollArea = new QScrollArea(m_editorCanvas);
    m_pageScrollArea->setObjectName(QStringLiteral("NotionPageScrollArea"));
    m_pageScrollArea->setFrameShape(QFrame::NoFrame);
    m_pageScrollArea->setWidgetResizable(true);
    m_pageScrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    m_pageSheet = new QWidget(m_pageScrollArea);
    m_pageSheet->setObjectName(QStringLiteral("NotionPageSheet"));
    m_pageSheet->setAttribute(Qt::WA_StyledBackground, true);

    auto* sheetLayout = new QVBoxLayout(m_pageSheet);
    sheetLayout->setContentsMargins(0, 0, 0, 0);
    sheetLayout->setSpacing(0);

    // Full-bleed edge-to-edge Notion page header (cover stretches edge-to-edge;
    // floating 78x78 icon, title, unified properties, and inline backlinks align with m_pageColumn).
    m_pageHeader = new PageHeaderWidget(m_pageSheet);
    connect(m_pageHeader, &PageHeaderWidget::metadataChanged, this, &MainWindow::onPageMetadataChanged);
    connect(m_pageHeader, &PageHeaderWidget::backlinkActivated, this, &MainWindow::openNotePath);
    connect(m_pageHeader, &PageHeaderWidget::titleReturnPressed, this, [this]() {
        if (m_editor) {
            m_editor->setFocus();
        }
    });

    m_canvasRowLayout = new QHBoxLayout();
    m_canvasRowLayout->setContentsMargins(16, 0, 16, 0);
    m_canvasRowLayout->setSpacing(0);

    m_pageColumn = new QWidget(m_pageSheet);
    m_pageColumn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_pageColumn->setMaximumWidth(kCenteredPageMaxWidth);

    auto* pageColumnLayout = new QVBoxLayout(m_pageColumn);
    pageColumnLayout->setContentsMargins(0, 0, 0, 0);
    pageColumnLayout->setSpacing(0);

    m_editor = new MarkdownEditor(m_pageColumn);
    m_editor->setFrameShape(QFrame::NoFrame);
    m_editor->setReadOnly(true);
    m_editor->setEmbeddedInScrollArea(true);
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
    connect(m_editor, &MarkdownEditor::cursorViewportRectChanged, this, &MainWindow::onEditorCursorRectChanged);
    connect(m_editor, &MarkdownEditor::wikilinkActivated, this, &MainWindow::openOrCreateWikilink);
    connect(m_editor, &MarkdownEditor::markdownLinkActivated, this, [this](const QString& target) {
        onPreviewAnchorClicked(QUrl(target));
    });
    m_editor->setWikilinkProvider([this](const QString& query) {
        QVector<VaultIndex::PageSummary> pages = m_vaultIndex ? m_vaultIndex->allPages()
                                                              : QVector<VaultIndex::PageSummary>{};
        const QString trimmedQuery = query.trimmed();
        if (trimmedQuery.isEmpty()) {
            return pages;
        }
        QVector<VaultIndex::PageSummary> filtered;
        for (const VaultIndex::PageSummary& page : std::as_const(pages)) {
            if (page.displayTitle.contains(trimmedQuery, Qt::CaseInsensitive)
                || page.relPath.contains(trimmedQuery, Qt::CaseInsensitive)) {
                filtered.append(page);
            }
        }
        return filtered;
    });

    pageColumnLayout->addWidget(m_editor, 0);

    m_bottomBreathingSpace = new ClickableCanvasSpacer(
        kBottomBreathingHeight,
        [this]() {
            if (!m_editor) {
                return;
            }
            m_editor->setFocus();
            QTextCursor c = m_editor->textCursor();
            c.movePosition(QTextCursor::End);
            m_editor->setTextCursor(c);
        },
        m_pageColumn);
    pageColumnLayout->addWidget(m_bottomBreathingSpace, 0);

    m_canvasRowLayout->addStretch(1);
    m_canvasRowLayout->addWidget(m_pageColumn, 1000);
    m_canvasRowLayout->addStretch(1);

    sheetLayout->addWidget(m_pageHeader, 0);
    sheetLayout->addLayout(m_canvasRowLayout, 0);
    sheetLayout->addStretch(1);

    m_pageScrollArea->setWidget(m_pageSheet);
    connect(m_pageScrollArea->verticalScrollBar(), &QScrollBar::valueChanged, this, [this]() {
        if (m_editor) {
            m_editor->dismissFormatBar();
        }
        syncPreviewScroll();
    });

    m_findReplaceBar = new FindReplaceBar(m_editor, m_editorCanvas);

    canvasOuterLayout->addWidget(m_pageScrollArea, 1);
    canvasOuterLayout->addWidget(m_findReplaceBar, 0);

    m_preview = new QTextBrowser(m_editorPreviewSplitter);
    m_preview->setFrameShape(QFrame::NoFrame);
    m_preview->setOpenExternalLinks(false);
    m_preview->setOpenLinks(false);
    m_preview->hide();
    connect(m_preview, &QTextBrowser::anchorClicked, this, &MainWindow::onPreviewAnchorClicked);

    m_editorPreviewSplitter->addWidget(m_editorCanvas);
    m_editorPreviewSplitter->addWidget(m_preview);
    m_editorPreviewSplitter->setStretchFactor(0, 1);
    m_editorPreviewSplitter->setStretchFactor(1, 1);

    // -------------------------------------------------------------------------
    // Index 1: Database / SheetWidget (Table | Board | Gallery)
    // -------------------------------------------------------------------------
    m_sheetWidget = new SheetWidget(m_workspaceStack);
    connect(m_sheetWidget, &SheetWidget::modifiedChanged, this, &MainWindow::onSheetModificationChanged);
    connect(m_sheetWidget, &SheetWidget::wikilinkActivated, this, &MainWindow::openOrCreateWikilink);
    connect(m_sheetWidget, &SheetWidget::activeCellChanged, this, &MainWindow::onSheetActiveCellChanged);
    connect(m_sheetWidget, &SheetWidget::fileReloadedFromDisk, this, &MainWindow::onSheetReloadedFromDisk);
    connect(m_sheetWidget, &SheetWidget::viewModeChanged, this, &MainWindow::onSheetViewModeChanged);
    connect(m_sheetWidget, &SheetWidget::undoAvailabilityChanged, this, &MainWindow::updateActionStates);

    // -------------------------------------------------------------------------
    // Index 2: Clean Notion-Style Offline Welcome Page
    // -------------------------------------------------------------------------
    m_welcomePage = new QWidget(m_workspaceStack);
    m_welcomePage->setObjectName(QStringLiteral("NotionWelcomePage"));
    m_welcomePage->setAttribute(Qt::WA_StyledBackground, true);
    auto* welcomeLayout = new QVBoxLayout(m_welcomePage);
    welcomeLayout->setContentsMargins(48, 56, 48, 48);
    welcomeLayout->setSpacing(14);
    welcomeLayout->addStretch(1);

    auto* badgeRow = new QHBoxLayout();
    badgeRow->addStretch(1);
    m_welcomeBadge = new QLabel(QStringLiteral("F"), m_welcomePage);
    m_welcomeBadge->setAlignment(Qt::AlignCenter);
    m_welcomeBadge->setFixedSize(48, 48);
    QFont badgeFont = m_welcomeBadge->font();
    badgeFont.setBold(true);
    badgeFont.setPointSizeF(20.0);
    m_welcomeBadge->setFont(badgeFont);
    badgeRow->addWidget(m_welcomeBadge);
    badgeRow->addStretch(1);
    welcomeLayout->addLayout(badgeRow);

    m_welcomeTitle = new QLabel(tr("Your Private Offline Workspace"), m_welcomePage);
    m_welcomeTitle->setAlignment(Qt::AlignCenter);
    QFont welcomeTitleFont = m_welcomeTitle->font();
    welcomeTitleFont.setBold(true);
    welcomeTitleFont.setPointSizeF(22.0);
    m_welcomeTitle->setFont(welcomeTitleFont);
    welcomeLayout->addWidget(m_welcomeTitle);

    m_welcomeSubtitle = new QLabel(
        tr("Local Markdown pages, Kanban boards, galleries, and spreadsheets — no accounts, no cloud sync, no AI."),
        m_welcomePage);
    m_welcomeSubtitle->setAlignment(Qt::AlignCenter);
    m_welcomeSubtitle->setWordWrap(true);
    welcomeLayout->addWidget(m_welcomeSubtitle);

    welcomeLayout->addSpacing(6);

    auto* welcomeButtons = new QHBoxLayout();
    welcomeButtons->setSpacing(10);
    welcomeButtons->addStretch(1);

    m_welcomeNewPageBtn = new QPushButton(tr("New Page"), m_welcomePage);
    m_welcomeNewPageBtn->setCursor(Qt::PointingHandCursor);
    m_welcomeNewPageBtn->setIconSize(QSize(15, 15));
    connect(m_welcomeNewPageBtn, &QPushButton::clicked, m_sidebar, &VaultSidebar::createNewNote);

    m_welcomeNewDbBtn = new QPushButton(tr("New Database"), m_welcomePage);
    m_welcomeNewDbBtn->setCursor(Qt::PointingHandCursor);
    m_welcomeNewDbBtn->setIconSize(QSize(15, 15));
    connect(m_welcomeNewDbBtn, &QPushButton::clicked, this, &MainWindow::createSheetFromTemplate);

    m_welcomeSearchBtn = new QPushButton(tr("Quick Search (Ctrl+K)"), m_welcomePage);
    m_welcomeSearchBtn->setCursor(Qt::PointingHandCursor);
    m_welcomeSearchBtn->setIconSize(QSize(15, 15));
    connect(m_welcomeSearchBtn, &QPushButton::clicked, this, &MainWindow::openQuickSwitcher);

    welcomeButtons->addWidget(m_welcomeNewPageBtn);
    welcomeButtons->addWidget(m_welcomeNewDbBtn);
    welcomeButtons->addWidget(m_welcomeSearchBtn);
    welcomeButtons->addStretch(1);
    welcomeLayout->addLayout(welcomeButtons);

    m_welcomeTips = new QLabel(
        tr("Type  /  or click the  +  gutter to insert blocks  ·  Select text for floating formatting  ·  Link pages with [[Page Name]]"),
        m_welcomePage);
    m_welcomeTips->setAlignment(Qt::AlignCenter);
    m_welcomeTips->setWordWrap(true);
    welcomeLayout->addSpacing(14);
    welcomeLayout->addWidget(m_welcomeTips);
    welcomeLayout->addStretch(2);

    m_workspaceStack->addWidget(m_editorPreviewSplitter); // index 0
    m_workspaceStack->addWidget(m_sheetWidget);           // index 1
    m_workspaceStack->addWidget(m_welcomePage);           // index 2
    m_workspaceStack->setCurrentIndex(2);

    m_mainSplitter->addWidget(m_sidebar);
    m_mainSplitter->addWidget(rightPane);
    m_mainSplitter->setStretchFactor(0, 0);
    m_mainSplitter->setStretchFactor(1, 1);
    m_mainSplitter->setSizes({246, 1074});

    setCentralWidget(m_mainSplitter);
}

void MainWindow::setupBacklinksDock()
{
    m_backlinksPanel = new BacklinksPanel(this);
    addDockWidget(Qt::RightDockWidgetArea, m_backlinksPanel);
    m_backlinksPanel->hide();

    connect(m_backlinksPanel, &BacklinksPanel::noteActivated, this, &MainWindow::openNotePath);
    connect(m_backlinksPanel,
            &QDockWidget::visibilityChanged,
            this,
            &MainWindow::onBacklinksDockVisibilityChanged);
}

void MainWindow::setupActionsAndMenus()
{
    auto iconWithFallback = [this](const QString& themeName, QStyle::StandardPixmap fallback) {
        return QIcon::fromTheme(themeName, style()->standardIcon(fallback));
    };

    m_openVaultAction = new QAction(
        iconWithFallback(QStringLiteral("folder-open"), QStyle::SP_DirOpenIcon),
        tr("Open Workspace Folder…"),
        this);
    m_openVaultAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
    m_openVaultAction->setStatusTip(tr("Choose a local folder as your private workspace"));
    connect(m_openVaultAction, &QAction::triggered, m_sidebar, &VaultSidebar::openVaultDialog);

    m_toggleSidebarAction = new QAction(tr("Toggle Sidebar"), this);
    m_toggleSidebarAction->setCheckable(true);
    m_toggleSidebarAction->setChecked(true);
    m_toggleSidebarAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Backslash));
    m_toggleSidebarAction->setShortcutContext(Qt::WindowShortcut);
    m_toggleSidebarAction->setStatusTip(tr("Show or hide the workspace sidebar (Ctrl+\\)"));
    connect(m_toggleSidebarAction, &QAction::toggled, this, &MainWindow::onSidebarToggled);

    m_fullWidthAction = new QAction(tr("Full Width Page"), this);
    m_fullWidthAction->setCheckable(true);
    m_fullWidthAction->setChecked(false);
    m_fullWidthAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W));
    m_fullWidthAction->setShortcutContext(Qt::WindowShortcut);
    connect(m_fullWidthAction, &QAction::toggled, this, &MainWindow::onFullWidthToggled);

    m_smallTextAction = new QAction(tr("Small Text"), this);
    m_smallTextAction->setCheckable(true);
    m_smallTextAction->setChecked(false);
    connect(m_smallTextAction, &QAction::toggled, this, &MainWindow::onSmallTextToggled);

    m_lockPageAction = new QAction(tr("Lock Page"), this);
    m_lockPageAction->setCheckable(true);
    m_lockPageAction->setChecked(false);
    m_lockPageAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    m_lockPageAction->setShortcutContext(Qt::WindowShortcut);
    connect(m_lockPageAction, &QAction::toggled, this, &MainWindow::onPageLockedToggled);

    m_showMenuBarAction = new QAction(tr("Show Menu Bar"), this);
    m_showMenuBarAction->setCheckable(true);
    m_showMenuBarAction->setChecked(false);
    m_showMenuBarAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_M));
    m_showMenuBarAction->setShortcutContext(Qt::WindowShortcut);
    connect(m_showMenuBarAction, &QAction::toggled, this, &MainWindow::onShowMenuBarToggled);

    m_navBackAction = new QAction(
        iconWithFallback(QStringLiteral("go-previous"), QStyle::SP_ArrowBack),
        tr("Back"),
        this);
    m_navBackAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Left));
    m_navBackAction->setShortcutContext(Qt::WindowShortcut);
    m_navBackAction->setStatusTip(tr("Navigate back to the previously visited page (Alt+Left)"));
    connect(m_navBackAction, &QAction::triggered, this, &MainWindow::navigateBack);

    m_navForwardAction = new QAction(
        iconWithFallback(QStringLiteral("go-next"), QStyle::SP_ArrowForward),
        tr("Forward"),
        this);
    m_navForwardAction->setShortcut(QKeySequence(Qt::ALT | Qt::Key_Right));
    m_navForwardAction->setShortcutContext(Qt::WindowShortcut);
    m_navForwardAction->setStatusTip(tr("Navigate forward in page history (Alt+Right)"));
    connect(m_navForwardAction, &QAction::triggered, this, &MainWindow::navigateForward);

    m_newNoteAction = new QAction(
        iconWithFallback(QStringLiteral("document-new"), QStyle::SP_FileIcon),
        tr("New Page"),
        this);
    m_newNoteAction->setShortcut(QKeySequence::New);
    m_newNoteAction->setStatusTip(tr("Create a new Markdown page in the selected folder"));
    connect(m_newNoteAction, &QAction::triggered, m_sidebar, &VaultSidebar::createNewNote);

    m_newFromTemplateAction = new QAction(
        iconWithFallback(QStringLiteral("document-new-from-template"), QStyle::SP_FileDialogDetailedView),
        tr("New Page from Template…"),
        this);
    m_newFromTemplateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N));
    m_newFromTemplateAction->setStatusTip(tr("Create a new page from a template in _templates/ (Ctrl+Shift+N)"));
    connect(m_newFromTemplateAction, &QAction::triggered, this, &MainWindow::createNoteFromTemplate);

    m_newSheetFromTemplateAction = new QAction(
        iconWithFallback(QStringLiteral("x-office-spreadsheet"), QStyle::SP_FileDialogDetailedView),
        tr("New Database (Sheet)…"),
        this);
    m_newSheetFromTemplateAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    m_newSheetFromTemplateAction->setStatusTip(
        tr("Create a new .xlsx or .csv database from a template (Ctrl+Shift+T)"));
    connect(m_newSheetFromTemplateAction, &QAction::triggered, this, &MainWindow::createSheetFromTemplate);

    m_newFolderAction = new QAction(
        iconWithFallback(QStringLiteral("folder-new"), QStyle::SP_FileDialogNewFolder),
        tr("New Folder…"),
        this);
    m_newFolderAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_N));
    m_newFolderAction->setStatusTip(tr("Create a new subfolder inside the workspace"));
    connect(m_newFolderAction, &QAction::triggered, m_sidebar, &VaultSidebar::createNewFolder);

    m_saveAction = new QAction(
        iconWithFallback(QStringLiteral("document-save"), QStyle::SP_DialogSaveButton),
        tr("Save"),
        this);
    m_saveAction->setShortcut(QKeySequence::Save);
    m_saveAction->setStatusTip(tr("Save the active page or database to disk (Ctrl+S)"));
    connect(m_saveAction, &QAction::triggered, this, &MainWindow::saveCurrentFile);

    m_duplicatePageAction = new QAction(tr("Duplicate Page"), this);
    m_duplicatePageAction->setStatusTip(tr("Create a copy of the currently open page or database"));
    connect(m_duplicatePageAction, &QAction::triggered, this, &MainWindow::duplicateCurrentPage);

    m_moveToTrashAction = new QAction(tr("Move to Trash"), this);
    m_moveToTrashAction->setStatusTip(tr("Move the currently open page or database to local Trash (_trash/)"));
    connect(m_moveToTrashAction, &QAction::triggered, this, &MainWindow::moveCurrentPageToTrash);

    m_exportHtmlAction = new QAction(tr("Export Page to HTML…"), this);
    m_exportHtmlAction->setStatusTip(tr("Export the current Markdown page as a standalone offline HTML file"));
    connect(m_exportHtmlAction, &QAction::triggered, this, &MainWindow::exportCurrentPageToHtml);

    m_exportPdfAction = new QAction(tr("Export Page to PDF…"), this);
    m_exportPdfAction->setStatusTip(tr("Export the current Markdown page as an offline PDF document"));
    connect(m_exportPdfAction, &QAction::triggered, this, &MainWindow::exportCurrentPageToPdf);

    m_autoSaveAction = new QAction(tr("Auto-Save Changes"), this);
    m_autoSaveAction->setCheckable(true);
    m_autoSaveAction->setChecked(false);
    m_autoSaveAction->setStatusTip(tr("Automatically save edits after a brief pause"));
    connect(m_autoSaveAction, &QAction::toggled, this, &MainWindow::onAutoSaveToggled);

    m_themeActionGroup = new QActionGroup(this);
    m_themeActionGroup->setExclusive(true);

    m_themeSystemAction = new QAction(tr("System Default"), this);
    m_themeSystemAction->setCheckable(true);
    m_themeActionGroup->addAction(m_themeSystemAction);
    connect(m_themeSystemAction, &QAction::triggered, this, [this]() {
        onThemeModeSelected(NotionTheme::ThemeMode::System);
    });

    m_themeLightAction = new QAction(tr("Light"), this);
    m_themeLightAction->setCheckable(true);
    m_themeActionGroup->addAction(m_themeLightAction);
    connect(m_themeLightAction, &QAction::triggered, this, [this]() {
        onThemeModeSelected(NotionTheme::ThemeMode::Light);
    });

    m_themeDarkAction = new QAction(tr("Dark"), this);
    m_themeDarkAction->setCheckable(true);
    m_themeActionGroup->addAction(m_themeDarkAction);
    connect(m_themeDarkAction, &QAction::triggered, this, [this]() {
        onThemeModeSelected(NotionTheme::ThemeMode::Dark);
    });

    m_openTrashAction = new QAction(tr("Open Trash…"), this);
    m_openTrashAction->setStatusTip(tr("View, restore, or empty deleted local pages"));
    connect(m_openTrashAction, &QAction::triggered, this, &MainWindow::openTrashDialog);

    m_undoAction = new QAction(
        iconWithFallback(QStringLiteral("edit-undo"), QStyle::SP_ArrowBack),
        tr("&Undo"),
        this);
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setShortcutContext(Qt::WindowShortcut);
    m_undoAction->setStatusTip(tr("Undo the last edit in the active page or database (Ctrl+Z)"));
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
    m_findAction->setStatusTip(tr("Find text inside the active page (Ctrl+F)"));
    connect(m_findAction, &QAction::triggered, this, &MainWindow::openFindBar);

    m_replaceAction = new QAction(
        iconWithFallback(QStringLiteral("edit-find-replace"), QStyle::SP_FileDialogContentsView),
        tr("Find && &Replace…"),
        this);
    m_replaceAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_H));
    m_replaceAction->setShortcutContext(Qt::WindowShortcut);
    m_replaceAction->setStatusTip(tr("Find and replace text inside the active page (Ctrl+H)"));
    connect(m_replaceAction, &QAction::triggered, this, &MainWindow::openReplaceBar);

    m_quickSwitcherAction = new QAction(
        iconWithFallback(QStringLiteral("system-search"), QStyle::SP_FileDialogContentsView),
        tr("Quick Search"),
        this);
    m_quickSwitcherAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_K));
    m_quickSwitcherAction->setShortcutContext(Qt::WindowShortcut);
    m_quickSwitcherAction->setStatusTip(tr("Quick Switcher & full-text search (Ctrl+K)"));
    connect(m_quickSwitcherAction, &QAction::triggered, this, &MainWindow::openQuickSwitcher);

    m_previewAction = new QAction(tr("Preview"), this);
    m_previewAction->setCheckable(true);
    m_previewAction->setChecked(false);
    m_previewAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
    m_previewAction->setStatusTip(tr("Toggle side-by-side Markdown preview (Ctrl+Shift+P)"));
    connect(m_previewAction, &QAction::toggled, this, &MainWindow::onPreviewToggled);

    m_toggleBoardAction = new QAction(tr("Cycle Database View (Table / Board / Gallery)"), this);
    m_toggleBoardAction->setCheckable(true);
    m_toggleBoardAction->setChecked(false);
    m_toggleBoardAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K));
    m_toggleBoardAction->setShortcutContext(Qt::WindowShortcut);
    m_toggleBoardAction->setStatusTip(tr("Switch between Table, Board, and Gallery views (Ctrl+Shift+K)"));
    connect(m_toggleBoardAction, &QAction::triggered, this, [this]() {
        if (m_activeKind == ActiveDocumentKind::Sheet) {
            m_sheetWidget->toggleViewMode();
        }
    });

    m_backlinksAction = new QAction(tr("Backlinks"), this);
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
    m_zoomInAction->setStatusTip(tr("Increase editor font size (Ctrl+=)"));
    connect(m_zoomInAction, &QAction::triggered, this, &MainWindow::zoomInEditor);

    m_zoomOutAction = new QAction(tr("Zoom &Out"), this);
    m_zoomOutAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus));
    m_zoomOutAction->setShortcutContext(Qt::WindowShortcut);
    m_zoomOutAction->setStatusTip(tr("Decrease editor font size (Ctrl+-)"));
    connect(m_zoomOutAction, &QAction::triggered, this, &MainWindow::zoomOutEditor);

    m_zoomResetAction = new QAction(tr("&Reset Zoom"), this);
    m_zoomResetAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    m_zoomResetAction->setShortcutContext(Qt::WindowShortcut);
    m_zoomResetAction->setStatusTip(tr("Reset editor font size to default (Ctrl+0)"));
    connect(m_zoomResetAction, &QAction::triggered, this, &MainWindow::resetEditorZoom);

    // Wire Notion top bar buttons to actions
    connect(m_sidebarToggleBtn, &QToolButton::toggled, m_toggleSidebarAction, &QAction::setChecked);
    connect(m_toggleSidebarAction, &QAction::toggled, m_sidebarToggleBtn, &QToolButton::setChecked);
    connect(m_navBackBtn, &QToolButton::clicked, m_navBackAction, &QAction::trigger);
    connect(m_navForwardBtn, &QToolButton::clicked, m_navForwardAction, &QAction::trigger);

    // Classic desktop menu bar (hidden by default for clean Notion chrome,
    // toggleable anytime via ••• -> Menu bar or Ctrl+Alt+M).
    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(m_openVaultAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_newNoteAction);
    fileMenu->addAction(m_newFromTemplateAction);
    fileMenu->addAction(m_newSheetFromTemplateAction);
    fileMenu->addAction(m_newFolderAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_saveAction);
    fileMenu->addAction(m_autoSaveAction);
    fileMenu->addAction(m_exportHtmlAction);
    fileMenu->addAction(m_exportPdfAction);
    fileMenu->addSeparator();
    fileMenu->addAction(m_duplicatePageAction);
    fileMenu->addAction(m_moveToTrashAction);
    fileMenu->addAction(m_openTrashAction);
    fileMenu->addSeparator();
    QAction* quitAction = fileMenu->addAction(tr("&Quit"), this, &QWidget::close);
    quitAction->setShortcut(QKeySequence::Quit);
    quitAction->setShortcutContext(Qt::WindowShortcut);

    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    editMenu->addAction(m_undoAction);
    editMenu->addAction(m_redoAction);
    editMenu->addSeparator();
    editMenu->addAction(m_findAction);
    editMenu->addAction(m_replaceAction);

    QMenu* searchMenu = menuBar()->addMenu(tr("&Search"));
    searchMenu->addAction(m_quickSwitcherAction);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(m_toggleSidebarAction);
    viewMenu->addAction(m_fullWidthAction);
    viewMenu->addAction(m_smallTextAction);
    viewMenu->addAction(m_lockPageAction);
    viewMenu->addAction(m_showMenuBarAction);
    QMenu* themeMenuView = viewMenu->addMenu(tr("Appearance"));
    themeMenuView->addAction(m_themeSystemAction);
    themeMenuView->addAction(m_themeLightAction);
    themeMenuView->addAction(m_themeDarkAction);
    viewMenu->addSeparator();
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

    // Register every shortcut-bearing action directly on MainWindow so ALL
    // keyboard shortcuts continue working cleanly when menuBar() is hidden.
    const QList<QAction*> globalShortcutActions = {
        m_openVaultAction,
        m_toggleSidebarAction,
        m_fullWidthAction,
        m_lockPageAction,
        m_showMenuBarAction,
        m_navBackAction,
        m_navForwardAction,
        m_newNoteAction,
        m_newFromTemplateAction,
        m_newSheetFromTemplateAction,
        m_newFolderAction,
        m_saveAction,
        m_undoAction,
        m_redoAction,
        m_findAction,
        m_replaceAction,
        m_quickSwitcherAction,
        m_previewAction,
        m_toggleBoardAction,
        m_backlinksAction,
        m_zoomInAction,
        m_zoomOutAction,
        m_zoomResetAction,
        quitAction,
    };
    for (QAction* act : globalShortcutActions) {
        if (act) {
            act->setShortcutContext(Qt::WindowShortcut);
            addAction(act);
        }
    }

    menuBar()->setVisible(false);
}

void MainWindow::setupPageOptionsPopover()
{
    m_pageOptionsPopover = new PageOptionsPopover(this);
    connect(m_pageOptionsPopover, &PageOptionsPopover::fontStyleSelected, this, &MainWindow::onPageFontStyleSelected);
    connect(m_pageOptionsPopover, &PageOptionsPopover::smallTextToggled, this, &MainWindow::onSmallTextToggled);
    connect(m_pageOptionsPopover, &PageOptionsPopover::fullWidthToggled, this, &MainWindow::onFullWidthToggled);
    connect(m_pageOptionsPopover, &PageOptionsPopover::pageLockedToggled, this, &MainWindow::onPageLockedToggled);
    connect(m_pageOptionsPopover, &PageOptionsPopover::previewToggled, m_previewAction, &QAction::setChecked);
    connect(m_pageOptionsPopover, &PageOptionsPopover::backlinksToggled, m_backlinksAction, &QAction::setChecked);
    connect(m_pageOptionsPopover, &PageOptionsPopover::autoSaveToggled, m_autoSaveAction, &QAction::setChecked);
    connect(m_pageOptionsPopover, &PageOptionsPopover::menuBarToggled, m_showMenuBarAction, &QAction::setChecked);
    connect(m_pageOptionsPopover, &PageOptionsPopover::themeModeSelected, this, &MainWindow::onThemeModeSelected);

    connect(m_pageOptionsPopover, &PageOptionsPopover::saveRequested, this, &MainWindow::saveCurrentFile);
    connect(m_pageOptionsPopover, &PageOptionsPopover::duplicateRequested, this, &MainWindow::duplicateCurrentPage);
    connect(m_pageOptionsPopover, &PageOptionsPopover::exportHtmlRequested, this, &MainWindow::exportCurrentPageToHtml);
    connect(m_pageOptionsPopover, &PageOptionsPopover::exportPdfRequested, this, &MainWindow::exportCurrentPageToPdf);
    connect(m_pageOptionsPopover, &PageOptionsPopover::moveToTrashRequested, this, &MainWindow::moveCurrentPageToTrash);
    connect(m_pageOptionsPopover, &PageOptionsPopover::openTrashRequested, this, &MainWindow::openTrashDialog);
    connect(m_pageOptionsPopover, &PageOptionsPopover::openVaultRequested, m_sidebar, &VaultSidebar::openVaultDialog);
}

void MainWindow::setupToastNotification()
{
    m_toastLabel = new QLabel(this);
    m_toastLabel->setObjectName(QStringLiteral("NotionFloatingToast"));
    m_toastLabel->setAlignment(Qt::AlignCenter);
    m_toastLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_toastLabel->hide();

    m_toastTimer = new QTimer(this);
    m_toastTimer->setSingleShot(true);
    connect(m_toastTimer, &QTimer::timeout, m_toastLabel, &QWidget::hide);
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
    if (!info.exists() || !info.isFile() || !UiUtils::isSupportedDocumentFile(info.fileName())) {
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
    if (!info.exists() || !info.isFile() || !UiUtils::isSupportedDocumentFile(info.fileName())) {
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
        m_autoSaveTimer->stop();
        m_mdExternalChangeTimer->stop();
        if (m_mdFileWatcher && !m_mdFileWatcher->files().isEmpty()) {
            m_mdFileWatcher->removePaths(m_mdFileWatcher->files());
        }
        m_currentMdMtimeMs = 0;
        m_findReplaceBar->closeBar();

        QString err;
        const bool loaded = m_sheetWidget->loadFile(canonicalPath, &err);
        m_isLoadingFile = false;

        if (!loaded) {
            QMessageBox::critical(this, tr("Could Not Open Database"), err);
            return;
        }

        if (m_editor->document()->isModified()) {
            const QSignalBlocker docBlocker(m_editor->document());
            m_editor->document()->setModified(false);
        }
        m_metadataDirty = false;
        m_pageHeader->clear();

        m_currentFilePath = canonicalPath;
        m_activeKind = ActiveDocumentKind::Sheet;
        m_workspaceStack->setCurrentIndex(1);
        m_sidebar->selectFile(m_currentFilePath);

        {
            const QSignalBlocker boardBlocker(m_toggleBoardAction);
            m_toggleBoardAction->setChecked(m_sheetWidget->isBoardViewActive());
        }

        recordNavigation(m_currentFilePath);
        QSettings().setValue(QString::fromLatin1(kSettingsLastActiveFileKey), m_currentFilePath);

        m_lastSheetSummary = m_sheetWidget->activeCellSummary();
        updateBreadcrumbs();
        updateFavoriteButtonState();
        updateEditedDateLabel();
        updateLockedBadgeState();
        updateActionStates();
        updateWindowTitle();
        refreshBacklinks();
        m_sheetWidget->setFocus();
        return;
    }

    QFile file(canonicalPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::critical(
            this,
            tr("Could Not Open Page"),
            tr("Failed to read \"%1\": %2").arg(canonicalPath, file.errorString()));
        return;
    }

    const QString rawContent = QString::fromUtf8(file.readAll());
    file.close();

    PageMetadata meta;
    QString body;
    PageMetadataIO::parseDocument(rawContent, meta, body);

    m_isLoadingFile = true;
    m_previewDebounceTimer->stop();
    m_wordCountTimer->stop();
    m_autoSaveTimer->stop();
    m_mdExternalChangeTimer->stop();
    if (m_mdFileWatcher && !m_mdFileWatcher->files().isEmpty()) {
        m_mdFileWatcher->removePaths(m_mdFileWatcher->files());
    }
    m_findReplaceBar->closeBar();
    if (m_activeKind == ActiveDocumentKind::Sheet) {
        m_sheetWidget->clear();
    }

    m_pageHeader->setVaultPath(m_sidebar ? m_sidebar->vaultPath() : QString{});
    m_pageHeader->setMetadata(meta, info.completeBaseName());
    {
        const QSignalBlocker blocker(m_editor);
        m_editor->setReadOnly(meta.locked);
        m_editor->setDocumentContext(
            m_sidebar ? m_sidebar->vaultPath() : QString{},
            info.absolutePath());
        m_editor->setPlainText(body);
        m_editor->document()->setModified(false);
    }
    m_editor->updateEmbeddedHeight();
    if (m_pageScrollArea && m_pageScrollArea->verticalScrollBar()) {
        m_pageScrollArea->verticalScrollBar()->setValue(0);
    }
    if (m_preview) {
        QStringList searchPaths{info.absolutePath()};
        if (m_sidebar && !m_sidebar->vaultPath().isEmpty()) {
            searchPaths.append(m_sidebar->vaultPath());
        }
        m_preview->setSearchPaths(searchPaths);
        m_preview->document()->setBaseUrl(QUrl::fromLocalFile(info.absolutePath() + QLatin1Char('/')));
    }
    m_currentMdMtimeMs = info.lastModified().toMSecsSinceEpoch();
    if (m_mdFileWatcher) {
        m_mdFileWatcher->addPath(canonicalPath);
    }
    m_metadataDirty = false;
    m_editorCanUndo = false;
    m_editorCanRedo = false;
    m_isLoadingFile = false;

    m_currentFilePath = canonicalPath;
    m_activeKind = ActiveDocumentKind::Markdown;
    m_lastSheetSummary.clear();
    m_workspaceStack->setCurrentIndex(0);
    m_sidebar->selectFile(m_currentFilePath);

    {
        const QSignalBlocker boardBlocker(m_toggleBoardAction);
        m_toggleBoardAction->setChecked(false);
    }

    recordNavigation(m_currentFilePath);
    QSettings().setValue(QString::fromLatin1(kSettingsLastActiveFileKey), m_currentFilePath);

    m_cachedWordCount = countWords(body);
    m_cachedCharCount = static_cast<int>(body.size());

    updateBreadcrumbs();
    updateFavoriteButtonState();
    updateEditedDateLabel();
    updateLockedBadgeState();
    updateActionStates();
    updateWindowTitle();

    if (m_previewAction->isChecked()) {
        renderPreviewNow();
    }

    refreshBacklinks();
    m_editor->setFocus();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!maybeSave()) {
        event->ignore();
        return;
    }

    if (m_autoSaveTimer) {
        m_autoSaveTimer->stop();
    }
    if (m_mdExternalChangeTimer) {
        m_mdExternalChangeTimer->stop();
    }
    saveWindowState();
    event->accept();
}

void MainWindow::changeEvent(QEvent* event)
{
    if (m_inChangeEvent) {
        QMainWindow::changeEvent(event);
        return;
    }
    struct Guard {
        bool& flag;
        ~Guard() { flag = false; }
    } guard{m_inChangeEvent};
    m_inChangeEvent = true;

    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::ApplicationPaletteChange
        || event->type() == QEvent::ThemeChange) {
        applyNotionChromeStyles();
        if (m_activeKind == ActiveDocumentKind::Markdown && m_preview && m_preview->isVisible()) {
            renderPreviewNow();
        }
    }
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    repositionToast();
}

void MainWindow::onVaultChanged(const QString& vaultPath)
{
    m_vaultIndex->setVaultPath(vaultPath);
    if (m_pageHeader) {
        m_pageHeader->setVaultPath(vaultPath);
    }
    if (m_editor) {
        const QString noteDir = m_currentFilePath.isEmpty()
            ? vaultPath
            : QFileInfo(m_currentFilePath).absolutePath();
        m_editor->setDocumentContext(vaultPath, noteDir);
    }

    updateBreadcrumbs();
    updateActionStates();
    refreshBacklinks();
}

void MainWindow::onFileSelected(const QString& filePath)
{
    openNotePath(filePath);
}

void MainWindow::onNoteCreatedInSidebar(const QString& filePath)
{
    m_vaultIndex->indexSingleFile(filePath);
}

void MainWindow::onFileRenamedInSidebar(const QString& oldPath, const QString& newPath)
{
    const QFileInfo newInfo(newPath);
    if (newInfo.isDir()) {
        m_vaultIndex->removeDirectoryPrefix(oldPath);
    } else {
        m_vaultIndex->removeSingleFile(oldPath);
        m_vaultIndex->indexSingleFile(newPath);
    }
    m_vaultIndex->scheduleIncrementalRescan();

    const QString oldDirPrefix = oldPath + QLatin1Char('/');
    for (QString& entry : m_navHistory) {
        if (entry == oldPath) {
            entry = newPath;
        } else if (entry.startsWith(oldDirPrefix)) {
            entry = newPath + entry.mid(oldPath.size());
        }
    }

    if (!m_currentFilePath.isEmpty()) {
        const QString previousFilePath = m_currentFilePath;
        if (m_currentFilePath == oldPath) {
            m_currentFilePath = newPath;
        } else if (m_currentFilePath.startsWith(oldDirPrefix)) {
            m_currentFilePath = newPath + m_currentFilePath.mid(oldPath.size());
        }

        if (m_currentFilePath != previousFilePath) {
            if (m_activeKind == ActiveDocumentKind::Sheet && m_sheetWidget) {
                m_sheetWidget->updateFilePath(m_currentFilePath);
            } else if (m_activeKind == ActiveDocumentKind::Markdown) {
                const QFileInfo curInfo(m_currentFilePath);
                if (m_mdFileWatcher) {
                    if (!m_mdFileWatcher->files().isEmpty()) {
                        m_mdFileWatcher->removePaths(m_mdFileWatcher->files());
                    }
                    m_mdFileWatcher->addPath(m_currentFilePath);
                }
                if (m_editor) {
                    m_editor->setDocumentContext(
                        m_sidebar ? m_sidebar->vaultPath() : QString{},
                        curInfo.absolutePath());
                }
                if (m_preview) {
                    QStringList searchPaths{curInfo.absolutePath()};
                    if (m_sidebar && !m_sidebar->vaultPath().isEmpty()) {
                        searchPaths.append(m_sidebar->vaultPath());
                    }
                    m_preview->setSearchPaths(searchPaths);
                    m_preview->document()->setBaseUrl(
                        QUrl::fromLocalFile(curInfo.absolutePath() + QLatin1Char('/')));
                }
            }
        }

        QSettings().setValue(QString::fromLatin1(kSettingsLastActiveFileKey), m_currentFilePath);
        updateBreadcrumbs();
        updateEditedDateLabel();
        updateWindowTitle();
        refreshBacklinks();
    }
}

void MainWindow::onFileMovedToTrashInSidebar(const QString& oldPath, bool wasDirectory)
{
    if (wasDirectory) {
        m_vaultIndex->removeDirectoryPrefix(oldPath);
        m_vaultIndex->scheduleIncrementalRescan();
        if (m_currentFilePath == oldPath
            || m_currentFilePath.startsWith(oldPath + QLatin1Char('/'))) {
            clearActiveDocument();
        }
    } else {
        m_vaultIndex->removeSingleFile(oldPath);
        if (m_currentFilePath == oldPath) {
            clearActiveDocument();
        }
    }
    showToast(tr("Moved \"%1\" to Trash").arg(QFileInfo(oldPath).fileName()), 3000);
}

void MainWindow::onFavoriteToggledOnDisk(const QString& filePath, bool isFavorite)
{
    if (filePath == m_currentFilePath && m_activeKind == ActiveDocumentKind::Markdown) {
        const QSignalBlocker blocker(m_pageHeader);
        m_pageHeader->setFavorite(isFavorite);
        updateFavoriteButtonState();
    }
}

void MainWindow::onEditorTextChanged()
{
    if (m_isLoadingFile || m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }

    m_wordCountTimer->start();
    scheduleAutoSave();

    if (!m_preview->isVisible()) {
        return;
    }

    m_previewDebounceTimer->start();
}

void MainWindow::onPageMetadataChanged()
{
    if (m_isLoadingFile || m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }

    m_metadataDirty = true;
    updateBreadcrumbs();
    updateFavoriteButtonState();
    updateActionStates();
    updateWindowTitle();
    scheduleAutoSave();

    if (m_preview && m_preview->isVisible()) {
        m_previewDebounceTimer->start();
    }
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
    if (m_isLoadingFile || m_activeKind != ActiveDocumentKind::Sheet) {
        return;
    }
    if (modified) {
        scheduleAutoSave();
    }
    updateActionStates();
    updateWindowTitle();
}

void MainWindow::onCursorPositionChanged()
{
}

void MainWindow::onEditorCursorRectChanged(const QRect& rectInEditor)
{
    if (m_isLoadingFile || !m_pageScrollArea || !m_pageSheet || !m_editor) {
        return;
    }

    const QPoint mappedCenter = m_editor->mapTo(m_pageSheet, rectInEditor.center());
    m_pageScrollArea->ensureVisible(mappedCenter.x(), mappedCenter.y(), 24, 72);
}

void MainWindow::onSheetActiveCellChanged(const QString& summary)
{
    if (m_activeKind != ActiveDocumentKind::Sheet) {
        return;
    }
    m_lastSheetSummary = summary;
}

void MainWindow::onSheetReloadedFromDisk(const QString& filePath)
{
    m_vaultIndex->indexSingleFile(filePath);
    updateEditedDateLabel();
    updateActionStates();
    updateWindowTitle();
    refreshBacklinks();
    showToast(tr("Reloaded %1 from disk").arg(QFileInfo(filePath).fileName()), 3000);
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
        refreshBacklinks();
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
        refreshBacklinks();
    }
}

void MainWindow::onBoardViewToggled(bool boardActive)
{
    if (m_activeKind != ActiveDocumentKind::Sheet) {
        return;
    }
    m_sheetWidget->setBoardViewActive(boardActive);
}

void MainWindow::onSidebarToggled(bool visible)
{
    if (m_sidebar) {
        m_sidebar->setVisible(visible);
    }
}

void MainWindow::onFullWidthToggled(bool fullWidth)
{
    if (m_fullWidthAction && m_fullWidthAction->isChecked() != fullWidth) {
        const QSignalBlocker blocker(m_fullWidthAction);
        m_fullWidthAction->setChecked(fullWidth);
    }
    applyPageWidthMode(fullWidth);
    QSettings().setValue(QString::fromLatin1(kSettingsFullWidthKey), fullWidth);
}

void MainWindow::onSmallTextToggled(bool smallText)
{
    m_smallTextPage = smallText;
    if (m_smallTextAction && m_smallTextAction->isChecked() != smallText) {
        const QSignalBlocker blocker(m_smallTextAction);
        m_smallTextAction->setChecked(smallText);
    }
    applyEditorTypography();
    QSettings().setValue(QString::fromLatin1(kSettingsSmallTextKey), smallText);
}

void MainWindow::onPageFontStyleSelected(NotionTheme::PageFontStyle style)
{
    if (m_pageFontStyle == style) {
        return;
    }
    m_pageFontStyle = style;
    applyEditorTypography();
    QSettings().setValue(QString::fromLatin1(kSettingsFontStyleKey), static_cast<int>(style));
}

void MainWindow::onPageLockedToggled(bool locked)
{
    if (m_activeKind != ActiveDocumentKind::Markdown || m_currentFilePath.isEmpty() || !m_pageHeader) {
        if (m_lockPageAction) {
            const QSignalBlocker blocker(m_lockPageAction);
            m_lockPageAction->setChecked(false);
        }
        return;
    }

    if (m_pageHeader->isLocked() == locked) {
        updateLockedBadgeState();
        return;
    }

    const bool hadUnsavedChanges = isActiveDocumentModified();

    m_pageHeader->setLocked(locked);
    m_editor->setReadOnly(locked);
    updateLockedBadgeState();

    if (!hadUnsavedChanges) {
        saveCurrentFile();
    } else {
        m_metadataDirty = true;
        updateActionStates();
        updateWindowTitle();
    }

    showToast(locked ? tr("Page locked") : tr("Page unlocked"), 2200);
}

void MainWindow::onShowMenuBarToggled(bool visible)
{
    m_showMenuBar = visible;
    menuBar()->setVisible(visible);
    QSettings().setValue(QString::fromLatin1(kSettingsShowMenuBarKey), visible);
}

void MainWindow::onThemeModeSelected(NotionTheme::ThemeMode mode)
{
    NotionTheme::setThemeMode(mode);
    if (m_themeSystemAction && m_themeLightAction && m_themeDarkAction) {
        const QSignalBlocker b1(m_themeSystemAction);
        const QSignalBlocker b2(m_themeLightAction);
        const QSignalBlocker b3(m_themeDarkAction);
        m_themeSystemAction->setChecked(mode == NotionTheme::ThemeMode::System);
        m_themeLightAction->setChecked(mode == NotionTheme::ThemeMode::Light);
        m_themeDarkAction->setChecked(mode == NotionTheme::ThemeMode::Dark);
    }
    applyNotionChromeStyles();
    if (m_activeKind == ActiveDocumentKind::Markdown && m_preview && m_preview->isVisible()) {
        renderPreviewNow();
    }
}

void MainWindow::onAutoSaveToggled(bool enabled)
{
    m_autoSaveEnabled = enabled;
    QSettings().setValue(QString::fromLatin1(kSettingsAutoSaveKey), enabled);
    if (!enabled && m_autoSaveTimer) {
        m_autoSaveTimer->stop();
    } else if (enabled && isActiveDocumentModified()) {
        scheduleAutoSave();
    }
}

void MainWindow::scheduleAutoSave()
{
    if (m_autoSaveEnabled && m_autoSaveTimer && !m_isLoadingFile && !m_currentFilePath.isEmpty()) {
        m_autoSaveTimer->start();
    }
}

void MainWindow::onAutoSaveTimeout()
{
    if (!m_autoSaveEnabled || m_promptingMdReload || m_currentFilePath.isEmpty() || !isActiveDocumentModified()) {
        return;
    }
    saveCurrentFile();
}

void MainWindow::onWatchedMarkdownFileChanged(const QString& path)
{
    if (m_activeKind != ActiveDocumentKind::Markdown || m_currentFilePath.isEmpty() || path != m_currentFilePath) {
        return;
    }
    m_mdExternalChangeTimer->start();
}

void MainWindow::handleExternalMarkdownChange()
{
    if (m_activeKind != ActiveDocumentKind::Markdown || m_currentFilePath.isEmpty() || m_promptingMdReload) {
        return;
    }

    const QFileInfo info(m_currentFilePath);
    if (!info.exists()) {
        return;
    }

    if (m_mdFileWatcher && !m_mdFileWatcher->files().contains(m_currentFilePath)) {
        m_mdFileWatcher->addPath(m_currentFilePath);
    }

    const qint64 diskMtime = info.lastModified().toMSecsSinceEpoch();
    if (diskMtime == m_currentMdMtimeMs) {
        return;
    }

    const bool hasUnsavedLocal = isActiveDocumentModified();
    if (hasUnsavedLocal) {
        m_promptingMdReload = true;
        const QMessageBox::StandardButton choice = QMessageBox::question(
            this,
            tr("External File Change Detected"),
            tr("\"%1\" was modified on disk outside Folio.\n\n"
               "Reload from disk and discard local edits, or keep your current changes?")
                .arg(info.fileName()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        m_promptingMdReload = false;

        if (choice != QMessageBox::Yes) {
            m_currentMdMtimeMs = diskMtime;
            return;
        }
    }

    QFile file(m_currentFilePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }
    const QString rawContent = QString::fromUtf8(file.readAll());
    file.close();

    PageMetadata meta;
    QString body;
    PageMetadataIO::parseDocument(rawContent, meta, body);

    m_isLoadingFile = true;
    m_autoSaveTimer->stop();
    m_pageHeader->setMetadata(meta, info.completeBaseName());
    {
        const QSignalBlocker blocker(m_editor);
        m_editor->setReadOnly(meta.locked);
        m_editor->setPlainText(body);
        m_editor->document()->setModified(false);
    }
    m_editor->updateEmbeddedHeight();
    m_metadataDirty = false;
    m_editorCanUndo = false;
    m_editorCanRedo = false;
    m_currentMdMtimeMs = diskMtime;
    m_isLoadingFile = false;

    m_cachedWordCount = countWords(body);
    m_cachedCharCount = static_cast<int>(body.size());
    updateBreadcrumbs();
    updateFavoriteButtonState();
    updateEditedDateLabel();
    updateLockedBadgeState();
    updateActionStates();
    updateWindowTitle();
    if (m_preview && m_preview->isVisible()) {
        renderPreviewNow();
    }
    m_vaultIndex->indexSingleFile(m_currentFilePath);
    refreshBacklinks();
    showToast(tr("Reloaded %1 from disk").arg(info.fileName()), 3000);
}

void MainWindow::onFavoriteButtonClicked()
{
    if (m_activeKind != ActiveDocumentKind::Markdown || m_currentFilePath.isEmpty()) {
        return;
    }

    const bool nextFav = !m_pageHeader->isFavorite();
    const bool hadUnsavedChanges = isActiveDocumentModified();

    m_pageHeader->setFavorite(nextFav);
    updateFavoriteButtonState();

    // If the page had no other unsaved edits, save immediately so Favorites updates in real time.
    if (!hadUnsavedChanges) {
        saveCurrentFile();
    } else {
        m_metadataDirty = true;
        updateActionStates();
        updateWindowTitle();
    }
}

void MainWindow::onPageOptionsButtonClicked()
{
    if (!m_pageOptionsPopover || !m_pageMenuBtn) {
        return;
    }

    PageOptionsPopover::State state;
    state.isMarkdownPage = (m_activeKind == ActiveDocumentKind::Markdown && !m_currentFilePath.isEmpty());
    state.hasDocument = !m_currentFilePath.isEmpty();
    state.hasVault = (m_sidebar && m_sidebar->hasOpenVault());
    state.canSave = state.hasDocument && isActiveDocumentModified();

    state.fontStyle = m_pageFontStyle;
    state.smallText = m_smallTextPage;
    state.fullWidth = m_fullWidthPage;
    state.pageLocked = state.isMarkdownPage && m_pageHeader && m_pageHeader->isLocked();

    state.previewVisible = m_previewAction && m_previewAction->isChecked();
    state.backlinksVisible = m_backlinksAction && m_backlinksAction->isChecked();
    state.autoSaveEnabled = m_autoSaveEnabled;
    state.menuBarVisible = m_showMenuBar;
    state.themeMode = NotionTheme::themeMode();

    state.wordCount = m_cachedWordCount;
    state.charCount = m_cachedCharCount;
    state.sheetSummary = m_lastSheetSummary;
    state.lastEditedText = formattedEditedDateText();
    state.fullFilePath = m_currentFilePath;
    if (!m_currentFilePath.isEmpty()) {
        state.relativeFilePath = (m_sidebar && m_sidebar->hasOpenVault())
            ? QDir(m_sidebar->vaultPath()).relativeFilePath(m_currentFilePath)
            : QFileInfo(m_currentFilePath).fileName();
    }

    m_pageOptionsPopover->setState(state);
    m_pageOptionsPopover->popupBelow(m_pageMenuBtn);
}

void MainWindow::duplicateCurrentPage()
{
    if (m_currentFilePath.isEmpty()) {
        return;
    }
    if (!maybeSave()) {
        return;
    }

    const QFileInfo info(m_currentFilePath);
    const QDir dir = info.absoluteDir();
    const QString base = info.completeBaseName();
    const QString ext = info.suffix();

    QString destPath;
    for (int i = 1; i < 1000; ++i) {
        const QString suffix = (i == 1)
            ? QStringLiteral(" (Copy)")
            : QStringLiteral(" (Copy %1)").arg(i);
        const QString candidate = ext.isEmpty()
            ? dir.filePath(base + suffix)
            : dir.filePath(base + suffix + QLatin1Char('.') + ext);
        if (!QFileInfo::exists(candidate)) {
            destPath = candidate;
            break;
        }
    }

    if (destPath.isEmpty() || !QFile::copy(m_currentFilePath, destPath)) {
        QMessageBox::critical(
            this,
            tr("Duplicate Failed"),
            tr("Could not duplicate \"%1\".").arg(info.fileName()));
        return;
    }

    const QString canonicalCopy = QFileInfo(destPath).canonicalFilePath();
    m_vaultIndex->indexSingleFile(canonicalCopy);
    m_sidebar->refreshFavorites();
    m_sidebar->selectFile(canonicalCopy);
    openNotePath(canonicalCopy);
}

void MainWindow::moveCurrentPageToTrash()
{
    if (m_currentFilePath.isEmpty() || !m_sidebar->hasOpenVault()) {
        return;
    }

    const QFileInfo info(m_currentFilePath);
    const QMessageBox::StandardButton choice = QMessageBox::question(
        this,
        tr("Move to Trash"),
        tr("Move \"%1\" to local Trash? You can restore it anytime from Trash.").arg(info.fileName()),
        QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Yes);

    if (choice != QMessageBox::Yes) {
        return;
    }

    const QString oldPath = m_currentFilePath;
    QString err;
    if (!TrashDialog::moveFileToTrash(m_sidebar->vaultPath(), oldPath, nullptr, &err)) {
        QMessageBox::critical(this, tr("Move to Trash Failed"), err);
        return;
    }

    m_vaultIndex->removeSingleFile(oldPath);
    clearActiveDocument();
    m_sidebar->refreshFavorites();
    m_sidebar->refreshTrashCount();
    showToast(tr("Moved \"%1\" to Trash").arg(info.fileName()), 3000);
}

void MainWindow::exportCurrentPageToHtml()
{
    if (m_activeKind != ActiveDocumentKind::Markdown || m_currentFilePath.isEmpty()) {
        return;
    }

    const QFileInfo info(m_currentFilePath);
    const QString suggested = info.absoluteDir().filePath(info.completeBaseName() + QStringLiteral(".html"));
    const QString outPath = QFileDialog::getSaveFileName(
        this,
        tr("Export Page to Offline HTML"),
        suggested,
        tr("HTML Files (*.html *.htm)"));

    if (outPath.isEmpty()) {
        return;
    }

    const QString html = m_renderer.renderHtml(buildPreviewMarkdown(), palette(), true);
    QSaveFile out(outPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(
            this,
            tr("Export Failed"),
            tr("Could not open \"%1\" for writing: %2").arg(outPath, out.errorString()));
        return;
    }

    const QByteArray utf8 = html.toUtf8();
    if (out.write(utf8) != utf8.size() || !out.commit()) {
        QMessageBox::critical(
            this,
            tr("Export Failed"),
            tr("Failed to write \"%1\": %2").arg(outPath, out.errorString()));
        return;
    }

    showToast(tr("Exported HTML to %1").arg(QFileInfo(outPath).fileName()), 3200);
}

void MainWindow::exportCurrentPageToPdf()
{
    if (m_activeKind != ActiveDocumentKind::Markdown || m_currentFilePath.isEmpty()) {
        return;
    }

    const QFileInfo info(m_currentFilePath);
    const QString suggested = info.absoluteDir().filePath(info.completeBaseName() + QStringLiteral(".pdf"));
    const QString outPath = QFileDialog::getSaveFileName(
        this,
        tr("Export Page to PDF"),
        suggested,
        tr("PDF Documents (*.pdf)"));

    if (outPath.isEmpty()) {
        return;
    }

    QPdfWriter writer(outPath);
    writer.setCreator(QStringLiteral("Folio"));
    writer.setTitle(m_pageHeader ? m_pageHeader->displayTitle() : info.completeBaseName());
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(16.0, 16.0, 16.0, 16.0), QPageLayout::Millimeter);
    writer.setResolution(96);

    QTextDocument doc;
    doc.setBaseUrl(QUrl::fromLocalFile(info.absolutePath() + QLatin1Char('/')));
    doc.setHtml(m_renderer.renderHtml(buildPreviewMarkdown(), palette(), true));
    doc.print(&writer);

    showToast(tr("Exported PDF to %1").arg(QFileInfo(outPath).fileName()), 3200);
}

void MainWindow::openTrashDialog()
{
    if (!m_sidebar->hasOpenVault()) {
        QMessageBox::information(
            this,
            tr("No Workspace Open"),
            tr("Open a local workspace folder first to view its Trash."));
        return;
    }

    TrashDialog dialog(m_sidebar->vaultPath(), this);
    connect(&dialog, &TrashDialog::trashChanged, m_sidebar, &VaultSidebar::refreshTrashCount);
    connect(&dialog, &TrashDialog::fileRestored, this, [this](const QString& restoredPath) {
        m_vaultIndex->indexSingleFile(restoredPath);
        m_sidebar->refreshFavorites();
        m_sidebar->refreshTrashCount();
        showToast(tr("Restored \"%1\"").arg(QFileInfo(restoredPath).fileName()), 3200);
    });
    dialog.exec();
    m_sidebar->refreshTrashCount();
}

QString MainWindow::buildPreviewMarkdown() const
{
    const PageMetadata meta = m_pageHeader ? m_pageHeader->metadata() : PageMetadata{};
    const QString body = m_editor ? m_editor->toPlainText() : QString{};

    QString headerBlock;
    const QString title = m_pageHeader ? m_pageHeader->displayTitle() : QString{};
    if (!title.isEmpty() && !body.trimmed().startsWith(QStringLiteral("# "))) {
        const QString iconPrefix = meta.icon.isEmpty() ? QString{} : (meta.icon + QLatin1Char(' '));
        headerBlock.append(QStringLiteral("# %1%2\n\n").arg(iconPrefix, title));
    }

    if (!meta.tags.isEmpty()) {
        QStringList formattedTags;
        formattedTags.reserve(meta.tags.size());
        for (const QString& tag : meta.tags) {
            formattedTags.append(QStringLiteral("`#%1`").arg(tag));
        }
        headerBlock.append(formattedTags.join(QLatin1Char(' ')) + QStringLiteral("\n\n"));
    }

    return headerBlock + body;
}

void MainWindow::renderPreviewNow()
{
    if (m_activeKind != ActiveDocumentKind::Markdown) {
        return;
    }
    if (m_preview && !m_currentFilePath.isEmpty()) {
        m_preview->document()->setBaseUrl(
            QUrl::fromLocalFile(QFileInfo(m_currentFilePath).absolutePath() + QLatin1Char('/')));
    }
    const QString html = m_renderer.renderHtml(buildPreviewMarkdown(), m_preview->palette());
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
}

void MainWindow::syncPreviewScroll()
{
    if (m_activeKind != ActiveDocumentKind::Markdown || !m_preview || !m_preview->isVisible()) {
        return;
    }

    QScrollBar* editorBar = m_pageScrollArea ? m_pageScrollArea->verticalScrollBar() : nullptr;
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
    if (url.scheme() == QStringLiteral("vault") && url.host() == QStringLiteral("note")) {
        QString target = url.path(QUrl::FullyDecoded);
        if (target.startsWith(QLatin1Char('/'))) {
            target.remove(0, 1);
        }
        openOrCreateWikilink(target);
        return;
    }

    if (url.isRelative() && url.path().isEmpty() && !url.fragment().isEmpty()) {
        m_preview->scrollToAnchor(url.fragment());
        return;
    }

    if (url.isRelative() && !url.path().isEmpty() && !m_currentFilePath.isEmpty()) {
        const QDir noteDir(QFileInfo(m_currentFilePath).absolutePath());
        QString candidatePath = noteDir.filePath(url.path());
        if (!QFileInfo::exists(candidatePath)
            && !candidatePath.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)
            && !SheetIO::isSheetFile(candidatePath)) {
            candidatePath.append(QStringLiteral(".md"));
        }

        const QFileInfo targetInfo(candidatePath);
        const bool supportedFile = UiUtils::isSupportedDocumentFile(targetInfo.fileName());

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

    showToast(tr("External link blocked (offline mode)"), 3200);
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

    if (!UiUtils::isValidEntryName(target)) {
        showToast(tr("Invalid wikilink target: %1").arg(target), 3200);
        return;
    }

    if (SheetIO::isSheetFile(target)) {
        const QMessageBox::StandardButton choice = QMessageBox::question(
            this,
            tr("Create Linked Database"),
            tr("Database \"%1\" does not exist in this workspace.\nCreate \"%1\" in the workspace root and open it?")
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
        tr("Create Linked Page"),
        tr("Page \"%1\" does not exist in this workspace.\nCreate \"%1.md\" in the workspace root and open it?")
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
            tr("No Workspace Open"),
            tr("Open a local workspace folder before searching pages and databases."));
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

void MainWindow::applyEditorTypography()
{
    if (m_editor) {
        m_editor->applyPageTypography(m_pageFontStyle, m_smallTextPage, m_editorZoomDelta);
    }
    if (m_pageHeader) {
        m_pageHeader->setPageTypography(m_pageFontStyle, m_smallTextPage);
    }
}

void MainWindow::applyEditorZoom(int zoomDelta)
{
    const int clamped = std::clamp(zoomDelta, kMinZoomDelta, kMaxZoomDelta);
    m_editorZoomDelta = clamped;
    applyEditorTypography();
    QSettings().setValue(QString::fromLatin1(kSettingsEditorZoomKey), m_editorZoomDelta);
}

void MainWindow::applyPageWidthMode(bool fullWidth)
{
    m_fullWidthPage = fullWidth;
    if (m_pageHeader) {
        m_pageHeader->setFullWidthMode(fullWidth);
    }
    if (!m_pageColumn || !m_canvasRowLayout) {
        return;
    }

    m_pageColumn->setMaximumWidth(fullWidth ? QWIDGETSIZE_MAX : kCenteredPageMaxWidth);
    m_canvasRowLayout->setStretch(0, fullWidth ? 0 : 1);
    m_canvasRowLayout->setStretch(1, 1000);
    m_canvasRowLayout->setStretch(2, fullWidth ? 0 : 1);
    if (m_editor) {
        QTimer::singleShot(0, m_editor, &MarkdownEditor::updateEmbeddedHeight);
    }
}

void MainWindow::applyNotionChromeStyles()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());
    const NotionTheme::ThemeMode activeMode = NotionTheme::themeMode();

    // Sync global Breeze-harmonized Notion stylesheet only when Light/Dark mode or theme override changes
    // (prevents recursive QEvent::PaletteChange loops on KDE Plasma).
    if (!m_hasAppliedAppTheme || m_lastAppliedDark != np.isDark || m_lastAppliedThemeMode != activeMode) {
        m_hasAppliedAppTheme = true;
        m_lastAppliedDark = np.isDark;
        m_lastAppliedThemeMode = activeMode;
        if (qApp) {
            NotionTheme::applyToApplication(*qApp);
        }
    }

    if (m_topBar) {
        m_topBar->setStyleSheet(QStringLiteral(
            "#NotionTopBar { background-color: %1; border-bottom: 1px solid %2; }"
            "QToolButton#NotionTopBarBtn { background: transparent; color: %3; border: none; "
            "border-radius: 5px; padding: 3px 6px; font-size: 12.5px; }"
            "QToolButton#NotionTopBarBtn:hover { background-color: %4; }"
            "QToolButton#NotionTopBarBtn:checked { background-color: %5; color: %6; }"
            "QToolButton#NotionTopBarBtn::menu-indicator { image: none; width: 0px; }"
            "QToolButton#NotionTopBarPill { background-color: %4; color: %3; border: 1px solid %2; "
            "border-radius: 5px; padding: 2px 8px; font-size: 12px; font-weight: 500; }"
            "QToolButton#NotionTopBarPill:hover { background-color: %5; color: %6; }"
            "QLabel#NotionEditedLabel { color: %7; font-size: 12px; padding: 0 4px; }")
                                    .arg(np.canvasBg.name(),
                                         np.border.name(),
                                         np.textSecondary.name(),
                                         np.subtleBg.name(),
                                         np.activeBg.name(),
                                         np.textPrimary.name(),
                                         np.textTertiary.name()));
    }

    if (m_sidebarToggleBtn) {
        m_sidebarToggleBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Sidebar, np.textSecondary, 16));
    }
    if (m_navBackBtn) {
        m_navBackBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Back, np.textSecondary, 15));
    }
    if (m_navForwardBtn) {
        m_navForwardBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Forward, np.textSecondary, 15));
    }
    if (m_lockedBadgeBtn) {
        m_lockedBadgeBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Lock, np.textSecondary, 13));
    }
    if (m_previewAction) {
        m_previewAction->setIcon(NotionIcons::icon(NotionIcons::Kind::Preview, np.textSecondary, 15));
    }
    if (m_backlinksAction) {
        m_backlinksAction->setIcon(NotionIcons::icon(NotionIcons::Kind::Backlinks, np.textSecondary, 15));
    }
    if (m_pageMenuBtn) {
        m_pageMenuBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::More, np.textSecondary, 16));
    }

    if (m_editorCanvas) {
        m_editorCanvas->setStyleSheet(QStringLiteral(
            "#NotionEditorCanvas { background-color: %1; }")
                                          .arg(np.canvasBg.name()));
    }
    if (m_pageScrollArea) {
        m_pageScrollArea->setStyleSheet(QStringLiteral(
            "QScrollArea#NotionPageScrollArea { background-color: %1; border: none; }"
            "QWidget#NotionPageSheet { background-color: %1; }")
                                            .arg(np.canvasBg.name()));
    }

    if (m_welcomePage) {
        m_welcomePage->setStyleSheet(QStringLiteral(
            "#NotionWelcomePage { background-color: %1; }")
                                         .arg(np.canvasBg.name()));
    }
    if (m_welcomeBadge) {
        m_welcomeBadge->setStyleSheet(QStringLiteral(
            "QLabel { background-color: %1; color: %2; border-radius: 10px; }")
                                          .arg(np.textPrimary.name(), np.canvasBg.name()));
    }
    if (m_welcomeTitle) {
        m_welcomeTitle->setStyleSheet(QStringLiteral("QLabel { color: %1; }").arg(np.textPrimary.name()));
    }
    if (m_welcomeSubtitle) {
        m_welcomeSubtitle->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 13.5px; }")
                                             .arg(np.textSecondary.name()));
    }
    if (m_welcomeTips) {
        m_welcomeTips->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 12px; }")
                                         .arg(np.textTertiary.name()));
    }
    if (m_welcomeNewPageBtn) {
        m_welcomeNewPageBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Plus, QColor(Qt::white), 15));
        m_welcomeNewPageBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; color: #FFFFFF; border: none; "
            "border-radius: 6px; padding: 8px 16px; font-weight: 600; font-size: 13px; }"
            "QPushButton:hover { background-color: %2; }")
                                               .arg(np.accent.name(), np.accentHover.name()));
    }
    const QString secondaryBtnStyle = QStringLiteral(
        "QPushButton { background-color: %1; color: %2; border: 1px solid %3; "
        "border-radius: 6px; padding: 8px 14px; font-weight: 500; font-size: 13px; }"
        "QPushButton:hover { background-color: %4; }")
                                          .arg(np.elevatedBg.name(),
                                               np.textPrimary.name(),
                                               np.strongBorder.name(),
                                               np.subtleBg.name());
    if (m_welcomeNewDbBtn) {
        m_welcomeNewDbBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Database, np.textSecondary, 15));
        m_welcomeNewDbBtn->setStyleSheet(secondaryBtnStyle);
    }
    if (m_welcomeSearchBtn) {
        m_welcomeSearchBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Search, np.textSecondary, 15));
        m_welcomeSearchBtn->setStyleSheet(secondaryBtnStyle);
    }

    if (m_toastLabel) {
        const QString toastBg = np.isDark ? QStringLiteral("#F0EFEA") : QStringLiteral("#2F3437");
        const QString toastFg = np.isDark ? QStringLiteral("#191919") : QStringLiteral("#FFFFFF");
        m_toastLabel->setStyleSheet(QStringLiteral(
            "QLabel#NotionFloatingToast { background-color: %1; color: %2; "
            "border-radius: 8px; padding: 6px 14px; font-size: 12.5px; font-weight: 500; }")
                                        .arg(toastBg, toastFg));
    }

    updateFavoriteButtonState();
    updateLockedBadgeState();
    updateEditedDateLabel();
    updateBreadcrumbs();
}

void MainWindow::clearActiveDocument()
{
    m_isLoadingFile = true;
    m_previewDebounceTimer->stop();
    m_wordCountTimer->stop();
    m_autoSaveTimer->stop();
    m_mdExternalChangeTimer->stop();
    if (m_mdFileWatcher && !m_mdFileWatcher->files().isEmpty()) {
        m_mdFileWatcher->removePaths(m_mdFileWatcher->files());
    }
    m_currentMdMtimeMs = 0;
    m_findReplaceBar->closeBar();

    m_pageHeader->clear();
    {
        const QSignalBlocker blocker(m_editor);
        m_editor->clear();
        m_editor->setReadOnly(true);
        m_editor->document()->setModified(false);
    }
    m_editor->updateEmbeddedHeight();
    m_sheetWidget->clear();
    m_preview->clear();

    m_currentFilePath.clear();
    m_lastSheetSummary.clear();
    m_activeKind = ActiveDocumentKind::None;
    m_metadataDirty = false;
    m_editorCanUndo = false;
    m_editorCanRedo = false;
    m_cachedWordCount = 0;
    m_cachedCharCount = 0;
    m_isLoadingFile = false;

    m_workspaceStack->setCurrentIndex(2);

    updateBreadcrumbs();
    updateFavoriteButtonState();
    updateEditedDateLabel();
    updateLockedBadgeState();
    updateActionStates();
    updateWindowTitle();
    refreshBacklinks();
}

void MainWindow::updateBreadcrumbs()
{
    if (!m_breadcrumbLayout) {
        return;
    }

    while (QLayoutItem* item = m_breadcrumbLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    const NotionPalette np = NotionTheme::paletteFor(palette());
    const QString sepStyle = QStringLiteral("QLabel { color: %1; }").arg(np.textTertiary.name());
    const QString crumbBtnStyle = QStringLiteral(
        "QToolButton { background: transparent; color: %1; border: none; border-radius: 4px; "
        "padding: 2px 6px; font-size: 13px; }"
        "QToolButton:hover { background-color: %2; color: %3; }")
                                      .arg(np.textSecondary.name(), np.subtleBg.name(), np.textPrimary.name());

    if (!m_sidebar->hasOpenVault()) {
        auto* lbl = new QLabel(tr("Folio — Offline Workspace"), m_breadcrumbContainer);
        lbl->setStyleSheet(sepStyle);
        m_breadcrumbLayout->addWidget(lbl);
        m_breadcrumbLayout->addStretch(1);
        return;
    }

    const QString vaultName = QDir(m_sidebar->vaultPath()).dirName();
    auto* rootBtn = new QToolButton(m_breadcrumbContainer);
    rootBtn->setText(vaultName.isEmpty() ? m_sidebar->vaultPath() : vaultName);
    rootBtn->setAutoRaise(true);
    rootBtn->setStyleSheet(crumbBtnStyle);
    rootBtn->setCursor(Qt::PointingHandCursor);
    rootBtn->setToolTip(tr("Quick Search across workspace (Ctrl+K)"));
    connect(rootBtn, &QToolButton::clicked, this, &MainWindow::openQuickSwitcher);
    m_breadcrumbLayout->addWidget(rootBtn);

    if (m_currentFilePath.isEmpty()) {
        m_breadcrumbLayout->addStretch(1);
        return;
    }

    const QString relPath = QDir(m_sidebar->vaultPath()).relativeFilePath(m_currentFilePath);
    QStringList parts = relPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty() || relPath.startsWith(QStringLiteral(".."))) {
        parts = QStringList{QFileInfo(m_currentFilePath).fileName()};
    }

    QString cumulativePath = m_sidebar->vaultPath();
    for (qsizetype i = 0; i < parts.size(); ++i) {
        auto* slash = new QLabel(QStringLiteral("/"), m_breadcrumbContainer);
        slash->setStyleSheet(sepStyle);
        m_breadcrumbLayout->addWidget(slash);

        const bool isLast = (i + 1 == parts.size());
        cumulativePath = QDir(cumulativePath).filePath(parts.at(i));

        if (!isLast) {
            auto* folderBtn = new QToolButton(m_breadcrumbContainer);
            folderBtn->setText(parts.at(i));
            folderBtn->setAutoRaise(true);
            folderBtn->setStyleSheet(crumbBtnStyle);
            folderBtn->setCursor(Qt::PointingHandCursor);
            const QString folderPath = cumulativePath;
            connect(folderBtn, &QToolButton::clicked, this, [this, folderPath]() {
                m_sidebar->selectFile(folderPath);
            });
            m_breadcrumbLayout->addWidget(folderBtn);
        } else {
            if (m_activeKind == ActiveDocumentKind::Markdown && m_pageHeader) {
                const PageMetadata meta = m_pageHeader->metadata();
                const QString title = m_pageHeader->displayTitle();
                if (!meta.icon.isEmpty()) {
                    auto* emojiLbl = new QLabel(meta.icon, m_breadcrumbContainer);
                    m_breadcrumbLayout->addWidget(emojiLbl);
                } else {
                    auto* iconLbl = new QLabel(m_breadcrumbContainer);
                    iconLbl->setPixmap(NotionIcons::icon(NotionIcons::Kind::Page, np.textSecondary, 14).pixmap(14, 14));
                    m_breadcrumbLayout->addWidget(iconLbl);
                }
                auto* pageLbl = new QLabel(title, m_breadcrumbContainer);
                pageLbl->setStyleSheet(QStringLiteral("QLabel { color: %1; font-weight: 500; font-size: 13px; }")
                                           .arg(np.textPrimary.name()));
                m_breadcrumbLayout->addWidget(pageLbl);
            } else {
                auto* iconLbl = new QLabel(m_breadcrumbContainer);
                iconLbl->setPixmap(NotionIcons::icon(NotionIcons::Kind::Database, np.textSecondary, 14).pixmap(14, 14));
                m_breadcrumbLayout->addWidget(iconLbl);

                auto* pageLbl = new QLabel(QFileInfo(parts.at(i)).completeBaseName(), m_breadcrumbContainer);
                pageLbl->setStyleSheet(QStringLiteral("QLabel { color: %1; font-weight: 500; font-size: 13px; }")
                                           .arg(np.textPrimary.name()));
                m_breadcrumbLayout->addWidget(pageLbl);
            }
        }
    }

    m_breadcrumbLayout->addStretch(1);
}

void MainWindow::updateFavoriteButtonState()
{
    if (!m_favoriteBtn) {
        return;
    }

    const bool isMarkdown = (m_activeKind == ActiveDocumentKind::Markdown && !m_currentFilePath.isEmpty());
    m_favoriteBtn->setVisible(isMarkdown);
    if (!isMarkdown) {
        return;
    }

    const NotionPalette np = NotionTheme::paletteFor(palette());
    const bool fav = m_pageHeader && m_pageHeader->isFavorite();
    m_favoriteBtn->setIcon(NotionIcons::icon(
        fav ? NotionIcons::Kind::StarFilled : NotionIcons::Kind::StarOutline,
        fav ? np.starGold : np.textSecondary,
        16));
    m_favoriteBtn->setToolTip(fav ? tr("Remove from Favorites") : tr("Add to Favorites"));
}

QString MainWindow::formattedEditedDateText() const
{
    if (m_currentFilePath.isEmpty()) {
        return {};
    }

    const QFileInfo info(m_currentFilePath);
    if (!info.exists()) {
        return {};
    }

    const QDateTime modified = info.lastModified();
    if (!modified.isValid()) {
        return {};
    }

    const QDate today = QDate::currentDate();
    if (modified.date() == today) {
        return tr("Edited %1").arg(modified.toString(QStringLiteral("HH:mm")));
    }
    if (modified.date() == today.addDays(-1)) {
        return tr("Edited yesterday");
    }
    if (modified.date().year() == today.year()) {
        return tr("Edited %1").arg(modified.toString(QStringLiteral("MMM d")));
    }
    return tr("Edited %1").arg(modified.toString(QStringLiteral("MMM d, yyyy")));
}

void MainWindow::updateEditedDateLabel()
{
    if (!m_editedDateLabel) {
        return;
    }

    const QString text = formattedEditedDateText();
    m_editedDateLabel->setText(text);
    m_editedDateLabel->setVisible(!text.isEmpty());
}

void MainWindow::updateLockedBadgeState()
{
    const bool locked = (m_activeKind == ActiveDocumentKind::Markdown
                         && !m_currentFilePath.isEmpty()
                         && m_pageHeader
                         && m_pageHeader->isLocked());
    if (m_lockedBadgeBtn) {
        m_lockedBadgeBtn->setVisible(locked);
    }
    if (m_lockPageAction) {
        const QSignalBlocker blocker(m_lockPageAction);
        m_lockPageAction->setChecked(locked);
    }
}

void MainWindow::showToast(const QString& message, int durationMs)
{
    if (!m_toastLabel || !m_toastTimer || message.isEmpty()) {
        return;
    }

    m_toastLabel->setText(message);
    m_toastLabel->adjustSize();
    repositionToast();
    m_toastLabel->raise();
    m_toastLabel->show();
    m_toastTimer->start(std::max(1000, durationMs));
}

void MainWindow::repositionToast()
{
    if (!m_toastLabel || m_toastLabel->text().isEmpty()) {
        return;
    }

    const QSize sz = m_toastLabel->sizeHint();
    m_toastLabel->resize(sz);
    const int x = std::max(16, (width() - sz.width()) / 2);
    const int y = std::max(56, height() - sz.height() - 22);
    m_toastLabel->move(x, y);
}

void MainWindow::createNoteFromTemplate()
{
    if (!m_sidebar->hasOpenVault()) {
        QMessageBox::information(
            this,
            tr("No Workspace Open"),
            tr("Please open a local workspace folder before creating a page from a template."));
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
            tr("No Workspace Open"),
            tr("Please open a local workspace folder before creating a database from a template."));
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

void MainWindow::refreshBacklinks()
{
    if (m_currentFilePath.isEmpty() || !m_vaultIndex || !m_vaultIndex->isReady()) {
        if (m_pageHeader) {
            m_pageHeader->setBacklinks({});
        }
        if (m_backlinksPanel) {
            m_backlinksPanel->clearBacklinks();
        }
        return;
    }

    const QFileInfo info(m_currentFilePath);
    const QString displayTitle = SheetIO::isSheetFile(info.fileName())
        ? info.fileName()
        : info.completeBaseName();

    const QVector<VaultIndex::BacklinkItem> items = m_vaultIndex->backlinksForNote(m_currentFilePath);

    if (m_pageHeader) {
        if (m_activeKind == ActiveDocumentKind::Markdown) {
            m_pageHeader->setBacklinks(items);
        } else {
            m_pageHeader->setBacklinks({});
        }
    }

    if (m_backlinksPanel && m_backlinksPanel->isVisible()) {
        m_backlinksPanel->setBacklinks(displayTitle, items);
    }
}

bool MainWindow::saveCurrentFile()
{
    if (m_currentFilePath.isEmpty()) {
        return false;
    }

    if (m_activeKind == ActiveDocumentKind::Sheet) {
        m_autoSaveTimer->stop();
        QString err;
        if (!m_sheetWidget->saveFile(&err)) {
            QMessageBox::critical(this, tr("Could Not Save Database"), err);
            return false;
        }
        m_vaultIndex->indexSingleFile(m_currentFilePath);
        updateEditedDateLabel();
        updateActionStates();
        updateWindowTitle();
        showToast(tr("Saved %1").arg(QFileInfo(m_currentFilePath).fileName()), 2400);
        return true;
    }

    if (m_activeKind == ActiveDocumentKind::Markdown) {
        m_autoSaveTimer->stop();
        if (m_mdFileWatcher) {
            m_mdFileWatcher->removePath(m_currentFilePath);
        }

        QSaveFile file(m_currentFilePath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            if (m_mdFileWatcher && QFileInfo::exists(m_currentFilePath)) {
                m_mdFileWatcher->addPath(m_currentFilePath);
            }
            QMessageBox::critical(
                this,
                tr("Could Not Save Page"),
                tr("Failed to open \"%1\" for writing: %2").arg(m_currentFilePath, file.errorString()));
            return false;
        }

        const QString serialized = PageMetadataIO::serializeDocument(
            m_pageHeader->metadata(),
            m_editor->toPlainText());
        const QByteArray utf8 = serialized.toUtf8();
        if (file.write(utf8) != utf8.size() || !file.commit()) {
            if (m_mdFileWatcher && QFileInfo::exists(m_currentFilePath)) {
                m_mdFileWatcher->addPath(m_currentFilePath);
            }
            QMessageBox::critical(
                this,
                tr("Could Not Save Page"),
                tr("Failed to save \"%1\": %2").arg(m_currentFilePath, file.errorString()));
            return false;
        }

        m_currentMdMtimeMs = QFileInfo(m_currentFilePath).lastModified().toMSecsSinceEpoch();
        if (m_mdFileWatcher && QFileInfo::exists(m_currentFilePath)) {
            m_mdFileWatcher->addPath(m_currentFilePath);
        }
        m_metadataDirty = false;
        m_editor->document()->setModified(false);
        m_vaultIndex->indexSingleFile(m_currentFilePath);
        m_sidebar->refreshFavorites();
        updateEditedDateLabel();
        updateActionStates();
        updateWindowTitle();
        showToast(tr("Saved %1").arg(QFileInfo(m_currentFilePath).fileName()), 2400);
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

    if (dirPath.isEmpty() || !UiUtils::isValidEntryName(cleanTitle)) {
        return false;
    }

    const QString fullPath = QDir(dirPath).filePath(cleanTitle + QStringLiteral(".md"));
    if (QFileInfo::exists(fullPath)) {
        openNotePath(fullPath);
        return true;
    }

    PageMetadata meta;
    meta.title = cleanTitle;
    const QString initialContent = PageMetadataIO::serializeDocument(meta, QString{});

    QSaveFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(
            this,
            tr("Could Not Create Page"),
            tr("Failed to create \"%1\": %2").arg(fullPath, file.errorString()));
        return false;
    }

    const QByteArray utf8 = initialContent.toUtf8();
    if (file.write(utf8) != utf8.size() || !file.commit()) {
        QMessageBox::critical(
            this,
            tr("Could Not Create Page"),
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
    if (dirPath.isEmpty() || !UiUtils::isValidEntryName(cleanName) || !SheetIO::isSheetFile(cleanName)) {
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
        QMessageBox::critical(this, tr("Could Not Create Database"), err);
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

    const QByteArray dockState = settings.value(QString::fromLatin1(kSettingsWindowStateKey)).toByteArray();
    if (!dockState.isEmpty()) {
        restoreState(dockState);
    }

    const QByteArray splitterState = settings.value(QString::fromLatin1(kSettingsMainSplitterKey)).toByteArray();
    if (!splitterState.isEmpty()) {
        m_mainSplitter->restoreState(splitterState);
    }

    const int savedZoom = settings.value(QString::fromLatin1(kSettingsEditorZoomKey), 0).toInt();
    m_editorZoomDelta = std::clamp(savedZoom, kMinZoomDelta, kMaxZoomDelta);

    const bool savedSmallText = settings.value(QString::fromLatin1(kSettingsSmallTextKey), false).toBool();
    m_smallTextPage = savedSmallText;
    if (m_smallTextAction) {
        const QSignalBlocker blocker(m_smallTextAction);
        m_smallTextAction->setChecked(savedSmallText);
    }

    const int savedFontInt = settings.value(QString::fromLatin1(kSettingsFontStyleKey), 0).toInt();
    if (savedFontInt == static_cast<int>(NotionTheme::PageFontStyle::Serif)) {
        m_pageFontStyle = NotionTheme::PageFontStyle::Serif;
    } else if (savedFontInt == static_cast<int>(NotionTheme::PageFontStyle::Mono)) {
        m_pageFontStyle = NotionTheme::PageFontStyle::Mono;
    } else {
        m_pageFontStyle = NotionTheme::PageFontStyle::Default;
    }
    applyEditorTypography();

    const bool savedFullWidth = settings.value(QString::fromLatin1(kSettingsFullWidthKey), false).toBool();
    {
        const QSignalBlocker blocker(m_fullWidthAction);
        m_fullWidthAction->setChecked(savedFullWidth);
    }
    applyPageWidthMode(savedFullWidth);

    const bool savedShowMenuBar = settings.value(QString::fromLatin1(kSettingsShowMenuBarKey), false).toBool();
    m_showMenuBar = savedShowMenuBar;
    {
        const QSignalBlocker blocker(m_showMenuBarAction);
        m_showMenuBarAction->setChecked(savedShowMenuBar);
    }
    menuBar()->setVisible(savedShowMenuBar);

    const bool savedAutoSave = settings.value(QString::fromLatin1(kSettingsAutoSaveKey), false).toBool();
    m_autoSaveEnabled = savedAutoSave;
    {
        const QSignalBlocker blocker(m_autoSaveAction);
        m_autoSaveAction->setChecked(savedAutoSave);
    }

    const NotionTheme::ThemeMode mode = NotionTheme::themeMode();
    if (m_themeSystemAction && m_themeLightAction && m_themeDarkAction) {
        const QSignalBlocker b1(m_themeSystemAction);
        const QSignalBlocker b2(m_themeLightAction);
        const QSignalBlocker b3(m_themeDarkAction);
        m_themeSystemAction->setChecked(mode == NotionTheme::ThemeMode::System);
        m_themeLightAction->setChecked(mode == NotionTheme::ThemeMode::Light);
        m_themeDarkAction->setChecked(mode == NotionTheme::ThemeMode::Dark);
    }
}

void MainWindow::saveWindowState() const
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kSettingsGeometryKey), saveGeometry());
    settings.setValue(QString::fromLatin1(kSettingsWindowStateKey), saveState());
    settings.setValue(QString::fromLatin1(kSettingsMainSplitterKey), m_mainSplitter->saveState());
    settings.setValue(QString::fromLatin1(kSettingsEditorZoomKey), m_editorZoomDelta);
    settings.setValue(QString::fromLatin1(kSettingsFullWidthKey), m_fullWidthPage);
    settings.setValue(QString::fromLatin1(kSettingsSmallTextKey), m_smallTextPage);
    settings.setValue(QString::fromLatin1(kSettingsFontStyleKey), static_cast<int>(m_pageFontStyle));
    settings.setValue(QString::fromLatin1(kSettingsShowMenuBarKey), m_showMenuBar);
    settings.setValue(QString::fromLatin1(kSettingsAutoSaveKey), m_autoSaveEnabled);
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

    const QString displayName = (m_activeKind == ActiveDocumentKind::Markdown && m_pageHeader)
        ? m_pageHeader->displayTitle()
        : QFileInfo(m_currentFilePath).fileName();
    const bool modified = isActiveDocumentModified();
    setWindowTitle(
        QStringLiteral("%1%2 — Folio")
            .arg(modified ? QStringLiteral("*") : QString(), displayName));
}

void MainWindow::updateActionStates()
{
    const bool vaultOpen = m_sidebar->hasOpenVault();
    const bool docOpen = !m_currentFilePath.isEmpty();
    const bool modified = docOpen && isActiveDocumentModified();
    const bool sheetActive = (m_activeKind == ActiveDocumentKind::Sheet);
    const bool markdownActive = (m_activeKind == ActiveDocumentKind::Markdown);
    const bool pageLocked = markdownActive && m_pageHeader && m_pageHeader->isLocked();

    m_navBackAction->setEnabled(m_navIndex > 0);
    m_navForwardAction->setEnabled(m_navIndex >= 0 && m_navIndex + 1 < m_navHistory.size());
    m_navBackBtn->setEnabled(m_navBackAction->isEnabled());
    m_navForwardBtn->setEnabled(m_navForwardAction->isEnabled());

    m_newNoteAction->setEnabled(vaultOpen);
    m_newFromTemplateAction->setEnabled(vaultOpen);
    m_newSheetFromTemplateAction->setEnabled(vaultOpen);
    m_newFolderAction->setEnabled(vaultOpen);
    m_quickSwitcherAction->setEnabled(vaultOpen);
    m_openTrashAction->setEnabled(vaultOpen);

    m_saveAction->setEnabled(modified);
    m_duplicatePageAction->setEnabled(docOpen);
    m_moveToTrashAction->setEnabled(docOpen && vaultOpen);
    m_exportHtmlAction->setEnabled(markdownActive);
    m_exportPdfAction->setEnabled(markdownActive);
    m_fullWidthAction->setEnabled(markdownActive);
    if (m_smallTextAction) {
        m_smallTextAction->setEnabled(markdownActive);
    }
    if (m_lockPageAction) {
        m_lockPageAction->setEnabled(markdownActive);
        const QSignalBlocker blocker(m_lockPageAction);
        m_lockPageAction->setChecked(pageLocked);
    }

    m_findAction->setEnabled(markdownActive);
    m_replaceAction->setEnabled(markdownActive && !pageLocked);
    m_previewAction->setEnabled(markdownActive);
    m_toggleBoardAction->setEnabled(sheetActive);

    const bool canUndo = (markdownActive && !pageLocked && m_editorCanUndo) || (sheetActive && m_sheetWidget->canUndo());
    const bool canRedo = (markdownActive && !pageLocked && m_editorCanRedo) || (sheetActive && m_sheetWidget->canRedo());
    m_undoAction->setEnabled(canUndo);
    m_redoAction->setEnabled(canRedo);
}

bool MainWindow::isActiveDocumentModified() const
{
    if (m_activeKind == ActiveDocumentKind::Sheet) {
        return m_sheetWidget && m_sheetWidget->isModified();
    }
    if (m_activeKind == ActiveDocumentKind::Markdown) {
        return (m_editor && m_editor->document()->isModified()) || m_metadataDirty;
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
