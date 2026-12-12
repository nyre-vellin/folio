#include "VaultSidebar.h"

#include "NotionIcons.h"
#include "NotionTheme.h"
#include "PageMetadata.h"
#include "SheetIO.h"
#include "TrashDialog.h"
#include "UiUtils.h"

#include <QAbstractItemView>
#include <QAction>
#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {
constexpr auto kSettingsVaultPathKey = "vault/lastPath";
constexpr int kFavoritePathRole = Qt::UserRole + 1;

QString expandedSettingsKeyForVault(const QString& vaultPath)
{
    const QByteArray hash = QCryptographicHash::hash(vaultPath.toUtf8(), QCryptographicHash::Sha256)
                                .toHex()
                                .left(16);
    return QStringLiteral("vault/expanded_%1").arg(QString::fromLatin1(hash));
}

// Filters out internal vault folders (_trash, _templates, assets) and dotfiles strictly inside the vault root,
// while sorting folders first and pages by YAML displayTitle.
class VaultTreeFilterProxy final : public QSortFilterProxyModel
{
public:
    VaultTreeFilterProxy(QFileSystemModel* fsModel,
                         const QHash<QString, VaultIndex::PageSummary>* metaCache,
                         QObject* parent = nullptr)
        : QSortFilterProxyModel(parent)
        , m_fsModel(fsModel)
        , m_metaCache(metaCache)
    {
    }

    void setVaultRoot(const QString& canonicalVaultRoot)
    {
        const QString nextPrefix = canonicalVaultRoot.isEmpty()
            ? QString{}
            : (canonicalVaultRoot.endsWith(QLatin1Char('/'))
                   ? canonicalVaultRoot
                   : canonicalVaultRoot + QLatin1Char('/'));

#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        beginFilterChange();
        m_vaultPrefix = nextPrefix;
        endFilterChange();
#else
        m_vaultPrefix = nextPrefix;
        invalidateFilter();
#endif
    }

    void resortByMetadata()
    {
        invalidate();
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override
    {
        if (!m_fsModel || m_vaultPrefix.isEmpty()) {
            return true;
        }

        const QModelIndex idx = m_fsModel->index(sourceRow, 0, sourceParent);
        if (!idx.isValid()) {
            return false;
        }

        const QString path = m_fsModel->filePath(idx);
        if (!path.startsWith(m_vaultPrefix)) {
            return true;
        }

        const QString name = m_fsModel->fileName(idx);
        if (name.startsWith(QLatin1Char('.'))) {
            return false;
        }
        if (name == QStringLiteral("_trash") || name == QStringLiteral("_templates")) {
            return false;
        }
        if (m_fsModel->isDir(idx) && name == QStringLiteral("assets")
            && QFileInfo(path).absolutePath() + QLatin1Char('/') == m_vaultPrefix) {
            return false;
        }

        return true;
    }

    bool lessThan(const QModelIndex& sourceLeft, const QModelIndex& sourceRight) const override
    {
        if (!m_fsModel) {
            return QSortFilterProxyModel::lessThan(sourceLeft, sourceRight);
        }

        const bool leftIsDir = m_fsModel->isDir(sourceLeft);
        const bool rightIsDir = m_fsModel->isDir(sourceRight);
        if (leftIsDir != rightIsDir) {
            return leftIsDir;
        }

        auto labelFor = [this](const QModelIndex& idx, bool isDir) -> QString {
            QString name = m_fsModel->fileName(idx);
            if (!isDir) {
                if (m_metaCache) {
                    const auto it = m_metaCache->constFind(m_fsModel->filePath(idx));
                    if (it != m_metaCache->constEnd() && !it->displayTitle.isEmpty()) {
                        return it->displayTitle;
                    }
                }
                if (name.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
                    name.chop(3);
                }
            }
            return name;
        };

        return labelFor(sourceLeft, leftIsDir).compare(labelFor(sourceRight, rightIsDir), Qt::CaseInsensitive) < 0;
    }

private:
    QFileSystemModel* m_fsModel{nullptr};
    const QHash<QString, VaultIndex::PageSummary>* m_metaCache{nullptr};
    QString m_vaultPrefix;
};

// QTreeView subclass supporting drag-and-drop moving of pages/folders within the workspace.
class VaultTreeView final : public QTreeView
{
public:
    explicit VaultTreeView(QWidget* parent = nullptr)
        : QTreeView(parent)
    {
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setDragDropMode(QAbstractItemView::DragDrop);
        setDefaultDropAction(Qt::MoveAction);
    }

    void setDropHandler(std::function<void(const QList<QUrl>&, const QModelIndex&)> handler)
    {
        m_dropHandler = std::move(handler);
    }

protected:
    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (event->mimeData() && event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
            return;
        }
        QTreeView::dragEnterEvent(event);
    }

    void dragMoveEvent(QDragMoveEvent* event) override
    {
        if (event->mimeData() && event->mimeData()->hasUrls()) {
            event->acceptProposedAction();
            return;
        }
        QTreeView::dragMoveEvent(event);
    }

    void dropEvent(QDropEvent* event) override
    {
        if (event->mimeData() && event->mimeData()->hasUrls() && m_dropHandler) {
            const QModelIndex dropTarget = indexAt(event->position().toPoint());
            const QList<QUrl> urls = event->mimeData()->urls();
            event->acceptProposedAction();
            m_dropHandler(urls, dropTarget);
            return;
        }
        QTreeView::dropEvent(event);
    }

private:
    std::function<void(const QList<QUrl>&, const QModelIndex&)> m_dropHandler;
};

// Custom Notion-style tree row renderer.
class NotionTreeDelegate final : public QStyledItemDelegate
{
public:
    NotionTreeDelegate(QFileSystemModel* fsModel,
                       QSortFilterProxyModel* proxy,
                       const QHash<QString, VaultIndex::PageSummary>* metaCache,
                       QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
        , m_fsModel(fsModel)
        , m_proxy(proxy)
        , m_metaCache(metaCache)
    {
    }

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option,
                                 const QModelIndex& index) const override
    {
        QSize sz = QStyledItemDelegate::sizeHint(option, index);
        sz.setHeight(28);
        return sz;
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        if (!m_fsModel || !m_proxy) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        const QModelIndex srcIdx = m_proxy->mapToSource(index);
        if (!srcIdx.isValid()) {
            return;
        }

        const NotionPalette np = NotionTheme::paletteFor(option.palette);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hovered = option.state.testFlag(QStyle::State_MouseOver);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect pillRect = option.rect.adjusted(2, 1, -2, -1);
        if (selected) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(np.activeBg);
            painter->drawRoundedRect(pillRect, 5, 5);
        } else if (hovered) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(np.subtleBg);
            painter->drawRoundedRect(pillRect, 5, 5);
        }

        const QString filePath = m_fsModel->filePath(srcIdx);
        const bool isDir = m_fsModel->isDir(srcIdx);
        QString displayName = m_fsModel->fileName(srcIdx);
        QString customEmoji;

        if (!isDir) {
            if (m_metaCache) {
                const auto it = m_metaCache->constFind(filePath);
                if (it != m_metaCache->constEnd()) {
                    if (!it->displayTitle.isEmpty()) {
                        displayName = it->displayTitle;
                    }
                    customEmoji = it->icon;
                }
            }
            if (displayName.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
                displayName.chop(3);
            }
        }

        const int iconSize = 15;
        const int iconX = pillRect.left() + 6;
        const int iconY = pillRect.top() + (pillRect.height() - iconSize) / 2;
        const QRect iconRect(iconX, iconY, iconSize, iconSize);

        if (!customEmoji.isEmpty()) {
            QFont emojiFont = option.font;
            emojiFont.setPointSizeF(10.5);
            painter->setFont(emojiFont);
            painter->setPen(np.textPrimary);
            painter->drawText(iconRect.adjusted(-1, -1, 3, 1), Qt::AlignCenter, customEmoji);
        } else {
            NotionIcons::Kind kind = NotionIcons::Kind::Page;
            if (isDir) {
                kind = NotionIcons::Kind::Folder;
            } else if (SheetIO::isSheetFile(filePath)) {
                kind = NotionIcons::Kind::Database;
            }
            const QIcon vecIcon = NotionIcons::icon(kind, selected ? np.textPrimary : np.textSecondary, iconSize);
            vecIcon.paint(painter, iconRect, Qt::AlignCenter);
        }

        const int textLeft = iconRect.right() + 8;
        const QRect textRect(textLeft, pillRect.top(), std::max(0, pillRect.right() - textLeft - 6), pillRect.height());

        QFont textFont = option.font;
        textFont.setWeight(selected ? QFont::DemiBold : QFont::Normal);
        painter->setFont(textFont);
        painter->setPen(selected ? np.textPrimary : np.textSecondary);

        const QString elided = QFontMetrics(textFont).elidedText(displayName, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, elided);

        painter->restore();
    }

private:
    QFileSystemModel* m_fsModel{nullptr};
    QSortFilterProxyModel* m_proxy{nullptr};
    const QHash<QString, VaultIndex::PageSummary>* m_metaCache{nullptr};
};

QPushButton* makeSidebarNavButton(const QString& text, const QString& tooltip, QWidget* parent)
{
    auto* btn = new QPushButton(text, parent);
    btn->setFlat(true);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setToolTip(tooltip);
    btn->setIconSize(QSize(15, 15));
    btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    btn->setFixedHeight(28);
    return btn;
}

QString nextDefaultNoteTitle(const QString& dirPath)
{
    const QDir dir(dirPath);
    if (!QFileInfo::exists(dir.filePath(QStringLiteral("Untitled.md")))) {
        return QStringLiteral("Untitled");
    }
    for (int i = 2; i < 1000; ++i) {
        const QString candidate = QStringLiteral("Untitled %1").arg(i);
        if (!QFileInfo::exists(dir.filePath(candidate + QStringLiteral(".md")))) {
            return candidate;
        }
    }
    return QStringLiteral("Untitled");
}

} // namespace

VaultSidebar::VaultSidebar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("VaultSidebar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setMinimumWidth(220);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto* headerWidget = new QWidget(this);
    auto* headerLayout = new QHBoxLayout(headerWidget);
    headerLayout->setContentsMargins(12, 10, 8, 8);
    headerLayout->setSpacing(8);

    m_workspaceBadge = new QLabel(QStringLiteral("F"), headerWidget);
    m_workspaceBadge->setAlignment(Qt::AlignCenter);
    m_workspaceBadge->setFixedSize(22, 22);
    QFont badgeFont = m_workspaceBadge->font();
    badgeFont.setBold(true);
    badgeFont.setPointSizeF(9.5);
    m_workspaceBadge->setFont(badgeFont);

    m_vaultTitleLabel = new QLabel(tr("Folio"), headerWidget);
    QFont headerFont = m_vaultTitleLabel->font();
    headerFont.setBold(true);
    headerFont.setPointSizeF(10.0);
    m_vaultTitleLabel->setFont(headerFont);
    m_vaultTitleLabel->setWordWrap(false);
    m_vaultTitleLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    m_switchVaultButton = new QToolButton(headerWidget);
    m_switchVaultButton->setAutoRaise(true);
    m_switchVaultButton->setCursor(Qt::PointingHandCursor);
    m_switchVaultButton->setIconSize(QSize(14, 14));
    m_switchVaultButton->setToolTip(tr("Open or switch local workspace folder (Ctrl+Shift+O)"));
    connect(m_switchVaultButton, &QToolButton::clicked, this, &VaultSidebar::openVaultDialog);

    headerLayout->addWidget(m_workspaceBadge);
    headerLayout->addWidget(m_vaultTitleLabel, 1);
    headerLayout->addWidget(m_switchVaultButton);
    rootLayout->addWidget(headerWidget);

    m_stack = new QStackedWidget(this);
    rootLayout->addWidget(m_stack, 1);

    // Page 0: Empty state
    auto* emptyPage = new QWidget(m_stack);
    auto* emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(18, 32, 18, 18);
    emptyLayout->setSpacing(12);
    emptyLayout->addStretch(1);

    auto* emptyLabel = new QLabel(
        tr("Open a local folder as your private offline workspace for pages, wikis, Kanban boards, and databases."),
        emptyPage);
    emptyLabel->setWordWrap(true);
    emptyLabel->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(emptyLabel);

    m_emptyOpenButton = new QPushButton(tr("Open Workspace Folder…"), emptyPage);
    m_emptyOpenButton->setCursor(Qt::PointingHandCursor);
    connect(m_emptyOpenButton, &QPushButton::clicked, this, &VaultSidebar::openVaultDialog);
    emptyLayout->addWidget(m_emptyOpenButton, 0, Qt::AlignCenter);
    emptyLayout->addStretch(2);

    m_stack->addWidget(emptyPage);

    // Page 1: Notion Workspace Sidebar
    auto* workspacePage = new QWidget(m_stack);
    auto* workspaceLayout = new QVBoxLayout(workspacePage);
    workspaceLayout->setContentsMargins(8, 2, 8, 8);
    workspaceLayout->setSpacing(2);

    m_searchNavBtn = makeSidebarNavButton(
        tr("  Search"),
        tr("Quick Switcher & full-text search (Ctrl+K)"),
        workspacePage);
    connect(m_searchNavBtn, &QPushButton::clicked, this, &VaultSidebar::quickSearchRequested);

    m_newPageNavBtn = makeSidebarNavButton(
        tr("  New Page"),
        tr("Create a new Markdown page (Ctrl+N)"),
        workspacePage);
    connect(m_newPageNavBtn, &QPushButton::clicked, this, &VaultSidebar::createNewNote);

    m_newDbNavBtn = makeSidebarNavButton(
        tr("  New Database"),
        tr("Create a new Table / Board / Gallery database (Ctrl+Shift+T)"),
        workspacePage);
    connect(m_newDbNavBtn, &QPushButton::clicked, this, &VaultSidebar::newSheetFromTemplateRequested);

    m_templatesNavBtn = makeSidebarNavButton(
        tr("  Templates"),
        tr("Create a page from a template (Ctrl+Shift+N)"),
        workspacePage);
    connect(m_templatesNavBtn, &QPushButton::clicked, this, &VaultSidebar::newFromTemplateRequested);

    workspaceLayout->addWidget(m_searchNavBtn);
    workspaceLayout->addWidget(m_newPageNavBtn);
    workspaceLayout->addWidget(m_newDbNavBtn);
    workspaceLayout->addWidget(m_templatesNavBtn);
    workspaceLayout->addSpacing(8);

    // FAVORITES section
    m_favoritesSection = new QWidget(workspacePage);
    auto* favLayout = new QVBoxLayout(m_favoritesSection);
    favLayout->setContentsMargins(0, 0, 0, 8);
    favLayout->setSpacing(2);

    m_favoritesHeader = new QLabel(tr("Favorites"), m_favoritesSection);
    QFont sectionFont = m_favoritesHeader->font();
    sectionFont.setWeight(QFont::DemiBold);
    sectionFont.setPointSizeF(8.5);
    m_favoritesHeader->setFont(sectionFont);
    m_favoritesHeader->setContentsMargins(8, 2, 6, 2);
    favLayout->addWidget(m_favoritesHeader);

    m_favoritesList = new QListWidget(m_favoritesSection);
    m_favoritesList->setFrameShape(QFrame::NoFrame);
    m_favoritesList->setIconSize(QSize(15, 15));
    m_favoritesList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_favoritesList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_favoritesList->setMaximumHeight(140);
    connect(m_favoritesList, &QListWidget::itemClicked, this, &VaultSidebar::onFavoriteItemClicked);
    favLayout->addWidget(m_favoritesList);

    m_favoritesSection->hide();
    workspaceLayout->addWidget(m_favoritesSection);

    // PRIVATE / PAGES section header
    auto* pagesHeaderRow = new QHBoxLayout();
    pagesHeaderRow->setContentsMargins(8, 2, 2, 2);
    pagesHeaderRow->setSpacing(2);

    m_pagesHeader = new QLabel(tr("Private"), workspacePage);
    m_pagesHeader->setFont(sectionFont);

    m_addFolderInlineBtn = new QToolButton(workspacePage);
    m_addFolderInlineBtn->setAutoRaise(true);
    m_addFolderInlineBtn->setCursor(Qt::PointingHandCursor);
    m_addFolderInlineBtn->setIconSize(QSize(13, 13));
    m_addFolderInlineBtn->setFixedSize(22, 22);
    m_addFolderInlineBtn->setToolTip(tr("New Folder"));
    connect(m_addFolderInlineBtn, &QToolButton::clicked, this, &VaultSidebar::createNewFolder);

    m_addPageInlineBtn = new QToolButton(workspacePage);
    m_addPageInlineBtn->setAutoRaise(true);
    m_addPageInlineBtn->setCursor(Qt::PointingHandCursor);
    m_addPageInlineBtn->setIconSize(QSize(13, 13));
    m_addPageInlineBtn->setFixedSize(22, 22);
    m_addPageInlineBtn->setToolTip(tr("New Page in selected folder"));
    connect(m_addPageInlineBtn, &QToolButton::clicked, this, &VaultSidebar::createNewNote);

    pagesHeaderRow->addWidget(m_pagesHeader, 1);
    pagesHeaderRow->addWidget(m_addFolderInlineBtn);
    pagesHeaderRow->addWidget(m_addPageInlineBtn);
    workspaceLayout->addLayout(pagesHeaderRow);

    // File tree backed by QFileSystemModel + safe filter proxy + NotionTreeDelegate + drag-and-drop
    m_model = new QFileSystemModel(this);
    m_model->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
    m_model->setNameFilters(
        QStringList{QStringLiteral("*.md"), QStringLiteral("*.csv"), QStringLiteral("*.xlsx")});
    m_model->setNameFilterDisables(false);

    auto* proxy = new VaultTreeFilterProxy(m_model, &m_pageMetaCache, this);
    proxy->setSourceModel(m_model);
    proxy->setDynamicSortFilter(true);
    m_proxyModel = proxy;

    auto* tree = new VaultTreeView(workspacePage);
    tree->setDropHandler([this](const QList<QUrl>& urls, const QModelIndex& dropTarget) {
        handleDroppedUrls(urls, dropTarget);
    });
    m_treeView = tree;
    m_treeView->setModel(m_proxyModel);
    m_treeView->setItemDelegate(new NotionTreeDelegate(m_model, m_proxyModel, &m_pageMetaCache, m_treeView));
    m_treeView->setFrameShape(QFrame::NoFrame);
    m_treeView->setHeaderHidden(true);
    m_treeView->setAnimated(false);
    m_treeView->setIndentation(14);
    m_treeView->setUniformRowHeights(true);
    m_treeView->setSortingEnabled(true);
    m_treeView->sortByColumn(0, Qt::AscendingOrder);
    m_treeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_treeView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_treeView->setMouseTracking(true);

    for (int col = 1; col < m_model->columnCount(); ++col) {
        m_treeView->hideColumn(col);
    }

    connect(m_treeView, &QTreeView::clicked, this, &VaultSidebar::onTreeClicked);
    connect(m_treeView, &QTreeView::activated, this, &VaultSidebar::onTreeActivated);
    connect(m_treeView,
            &QTreeView::customContextMenuRequested,
            this,
            &VaultSidebar::onCustomContextMenuRequested);
    connect(m_treeView, &QTreeView::expanded, this, [this](const QModelIndex&) {
        if (!m_restoringExpansion) {
            saveExpandedDirs();
        }
    });
    connect(m_treeView, &QTreeView::collapsed, this, [this](const QModelIndex&) {
        if (!m_restoringExpansion) {
            saveExpandedDirs();
        }
    });
    connect(m_model, &QFileSystemModel::directoryLoaded, this, [this](const QString&) {
        restoreExpandedDirs();
    });

    workspaceLayout->addWidget(m_treeView, 1);

    // Bottom Trash button
    auto* bottomDivider = new QFrame(workspacePage);
    bottomDivider->setFrameShape(QFrame::HLine);
    bottomDivider->setFrameShadow(QFrame::Plain);
    bottomDivider->setFixedHeight(1);
    workspaceLayout->addSpacing(4);
    workspaceLayout->addWidget(bottomDivider);
    workspaceLayout->addSpacing(4);

    m_trashButton = makeSidebarNavButton(
        tr("  Trash"),
        tr("View and restore deleted pages & databases"),
        workspacePage);
    connect(m_trashButton, &QPushButton::clicked, this, &VaultSidebar::openTrashRequested);
    workspaceLayout->addWidget(m_trashButton);

    m_stack->addWidget(workspacePage);
    m_stack->setCurrentIndex(0);

    applyNotionStyles();
}

void VaultSidebar::setVaultIndex(VaultIndex* index)
{
    m_vaultIndex = index;
    if (m_vaultIndex) {
        connect(m_vaultIndex, &VaultIndex::indexUpdated, this, &VaultSidebar::refreshFavorites);
    }
}

void VaultSidebar::setBeforeModifyPathCheck(std::function<bool(const QString& targetPath)> check)
{
    m_beforeModifyCheck = std::move(check);
}

QString VaultSidebar::vaultPath() const noexcept
{
    return m_vaultPath;
}

bool VaultSidebar::hasOpenVault() const noexcept
{
    return !m_vaultPath.isEmpty();
}

QString VaultSidebar::targetDirectory() const
{
    if (m_vaultPath.isEmpty()) {
        return {};
    }

    const QModelIndex srcCurrent = mapToSource(m_treeView->currentIndex());
    if (srcCurrent.isValid()) {
        if (m_model->isDir(srcCurrent)) {
            return m_model->filePath(srcCurrent);
        }
        return QFileInfo(m_model->filePath(srcCurrent)).absolutePath();
    }

    return m_vaultPath;
}

void VaultSidebar::restoreLastVault()
{
    QSettings settings;
    const QString savedPath = settings.value(QString::fromLatin1(kSettingsVaultPathKey)).toString();
    if (!savedPath.isEmpty() && QDir(savedPath).exists()) {
        setVaultPath(savedPath);
    }
}

void VaultSidebar::setVaultPath(const QString& path)
{
    if (path.isEmpty()) {
        return;
    }

    const QFileInfo dirInfo(path);
    if (!dirInfo.exists() || !dirInfo.isDir()) {
        return;
    }

    const QString canonical = dirInfo.canonicalFilePath();
    if (canonical.isEmpty()) {
        return;
    }

    m_vaultPath = canonical;

    static_cast<VaultTreeFilterProxy*>(m_proxyModel)->setVaultRoot(m_vaultPath);

    const QModelIndex srcRoot = m_model->setRootPath(m_vaultPath);
    const QModelIndex proxyRoot = mapFromSource(srcRoot);
    m_treeView->setRootIndex(proxyRoot);
    m_treeView->clearSelection();
    m_treeView->setCurrentIndex(QModelIndex{});
    m_stack->setCurrentIndex(1);

    const QString folderName = QDir(m_vaultPath).dirName();
    const QString displayWorkspace = folderName.isEmpty() ? m_vaultPath : folderName;
    m_vaultTitleLabel->setText(displayWorkspace);
    m_vaultTitleLabel->setToolTip(m_vaultPath);
    m_workspaceBadge->setText(displayWorkspace.left(1).toUpper());

    QSettings settings;
    settings.setValue(QString::fromLatin1(kSettingsVaultPathKey), m_vaultPath);

    refreshTrashCount();
    emit vaultChanged(m_vaultPath);
    refreshFavorites();
    QTimer::singleShot(100, this, &VaultSidebar::restoreExpandedDirs);
}

void VaultSidebar::openVaultDialog()
{
    const QString startDir = m_vaultPath.isEmpty() ? QDir::homePath() : m_vaultPath;
    const QString chosen = QFileDialog::getExistingDirectory(
        this,
        tr("Open Local Workspace Folder"),
        startDir,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (!chosen.isEmpty()) {
        setVaultPath(chosen);
    }
}

void VaultSidebar::createNewNote()
{
    if (!hasOpenVault()) {
        QMessageBox::information(
            this,
            tr("No Workspace Open"),
            tr("Please open a local workspace folder before creating a new page."));
        return;
    }

    const QString dirPath = targetDirectory();
    const QString defaultTitle = nextDefaultNoteTitle(dirPath);

    bool ok = false;
    QString rawName = QInputDialog::getText(
        this,
        tr("New Page"),
        tr("Page title:"),
        QLineEdit::Normal,
        defaultTitle,
        &ok);

    if (!ok) {
        return;
    }

    rawName = rawName.trimmed();
    if (!UiUtils::isValidEntryName(rawName)) {
        QMessageBox::warning(
            this,
            tr("Invalid Page Name"),
            tr("Page names cannot be empty or contain path separators."));
        return;
    }

    QString fileName = rawName;
    if (!fileName.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        fileName.append(QStringLiteral(".md"));
    }

    const QString fullPath = QDir(dirPath).filePath(fileName);
    if (QFileInfo::exists(fullPath)) {
        QMessageBox::warning(
            this,
            tr("Page Already Exists"),
            tr("A page named \"%1\" already exists in this folder.").arg(fileName));
        return;
    }

    PageMetadata meta;
    meta.title = QFileInfo(fileName).completeBaseName();
    const QString initialContent = PageMetadataIO::serializeDocument(meta, QString{});

    QSaveFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(
            this,
            tr("Could Not Create Page"),
            tr("Failed to create \"%1\": %2").arg(fullPath, file.errorString()));
        return;
    }

    file.write(initialContent.toUtf8());
    if (!file.commit()) {
        QMessageBox::critical(
            this,
            tr("Could Not Save Page"),
            tr("Failed to finalize \"%1\": %2").arg(fullPath, file.errorString()));
        return;
    }

    const QModelIndex parentIdx = mapFromSource(m_model->index(dirPath));
    if (parentIdx.isValid()) {
        m_treeView->expand(parentIdx);
    }
    selectFile(fullPath);
    emit noteCreated(fullPath);
    emit fileSelected(fullPath);
}

void VaultSidebar::createNewFolder()
{
    if (!hasOpenVault()) {
        QMessageBox::information(
            this,
            tr("No Workspace Open"),
            tr("Please open a local workspace folder before creating a new folder."));
        return;
    }

    const QString dirPath = targetDirectory();
    bool ok = false;
    QString folderName = QInputDialog::getText(
        this,
        tr("New Folder"),
        tr("Folder name:"),
        QLineEdit::Normal,
        QString(),
        &ok);

    if (!ok) {
        return;
    }

    folderName = folderName.trimmed();
    if (!UiUtils::isValidEntryName(folderName)) {
        QMessageBox::warning(
            this,
            tr("Invalid Folder Name"),
            tr("Folder names cannot be empty or contain path separators."));
        return;
    }

    QDir parentDir(dirPath);
    if (parentDir.exists(folderName)) {
        QMessageBox::warning(
            this,
            tr("Folder Already Exists"),
            tr("A folder named \"%1\" already exists here.").arg(folderName));
        return;
    }

    if (!parentDir.mkdir(folderName)) {
        QMessageBox::critical(
            this,
            tr("Could Not Create Folder"),
            tr("Failed to create folder \"%1\".").arg(folderName));
        return;
    }

    const QModelIndex parentIdx = mapFromSource(m_model->index(dirPath));
    if (parentIdx.isValid()) {
        m_treeView->expand(parentIdx);
    }

    const QString createdPath = parentDir.filePath(folderName);
    const QModelIndex createdIdx = mapFromSource(m_model->index(createdPath));
    if (createdIdx.isValid()) {
        m_treeView->setCurrentIndex(createdIdx);
        m_treeView->scrollTo(createdIdx);
    }
}

void VaultSidebar::selectFile(const QString& filePath)
{
    if (filePath.isEmpty() || !hasOpenVault()) {
        return;
    }

    const QModelIndex idx = mapFromSource(m_model->index(filePath));
    if (!idx.isValid()) {
        return;
    }

    QModelIndex ancestor = idx.parent();
    const QModelIndex rootIdx = m_treeView->rootIndex();
    while (ancestor.isValid() && ancestor != rootIdx) {
        m_treeView->expand(ancestor);
        ancestor = ancestor.parent();
    }

    const QSignalBlocker blocker(m_treeView);
    m_treeView->setCurrentIndex(idx);
    m_treeView->scrollTo(idx);
}

void VaultSidebar::refreshFavorites()
{
    m_favoritesList->clear();
    m_pageMetaCache.clear();

    if (m_vaultPath.isEmpty() || !m_vaultIndex || !m_vaultIndex->isReady()) {
        m_favoritesSection->hide();
        m_treeView->viewport()->update();
        return;
    }

    m_pageMetaCache = m_vaultIndex->pageSummariesByAbsPath();
    static_cast<VaultTreeFilterProxy*>(m_proxyModel)->resortByMetadata();
    const QVector<VaultIndex::PageSummary> favorites = m_vaultIndex->favoriteNotes();

    const NotionPalette np = NotionTheme::paletteFor(palette());
    const QIcon defaultPageIcon = NotionIcons::icon(NotionIcons::Kind::Page, np.textSecondary, 15);

    for (const VaultIndex::PageSummary& entry : favorites) {
        const QString title = entry.displayTitle.isEmpty()
            ? QFileInfo(entry.absPath).completeBaseName()
            : entry.displayTitle;

        QListWidgetItem* item = nullptr;
        if (!entry.icon.isEmpty()) {
            item = new QListWidgetItem(QStringLiteral("%1  %2").arg(entry.icon, title), m_favoritesList);
        } else {
            item = new QListWidgetItem(defaultPageIcon, QStringLiteral(" %1").arg(title), m_favoritesList);
        }
        item->setData(kFavoritePathRole, entry.absPath);
        item->setToolTip(entry.relPath);
    }

    if (favorites.isEmpty()) {
        m_favoritesSection->hide();
    } else {
        const int targetHeight = std::min(140, static_cast<int>(favorites.size()) * 27 + 4);
        m_favoritesList->setFixedHeight(targetHeight);
        m_favoritesSection->show();
    }

    m_treeView->viewport()->update();
}

void VaultSidebar::refreshTrashCount()
{
    if (m_vaultPath.isEmpty()) {
        m_trashButton->setText(tr("  Trash"));
        return;
    }

    const int count = TrashDialog::trashItemCount(m_vaultPath);
    if (count > 0) {
        m_trashButton->setText(tr("  Trash (%1)").arg(count));
    } else {
        m_trashButton->setText(tr("  Trash"));
    }
}

void VaultSidebar::changeEvent(QEvent* event)
{
    if (m_inChangeEvent) {
        return;
    }
    m_inChangeEvent = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{m_inChangeEvent};

    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        applyNotionStyles();
        refreshFavorites();
    }
}

void VaultSidebar::onTreeClicked(const QModelIndex& proxyIndex)
{
    emitIfSupportedFile(proxyIndex);
}

void VaultSidebar::onTreeActivated(const QModelIndex& proxyIndex)
{
    emitIfSupportedFile(proxyIndex);
}

void VaultSidebar::onFavoriteItemClicked(QListWidgetItem* item)
{
    if (!item) {
        return;
    }
    const QString path = item->data(kFavoritePathRole).toString();
    if (!path.isEmpty() && QFileInfo::exists(path)) {
        emit fileSelected(path);
    } else {
        refreshFavorites();
    }
}

void VaultSidebar::onCustomContextMenuRequested(const QPoint& pos)
{
    if (!hasOpenVault()) {
        return;
    }

    const QModelIndex proxyIdx = m_treeView->indexAt(pos);
    if (proxyIdx.isValid()) {
        m_treeView->setCurrentIndex(proxyIdx);
    } else {
        m_treeView->setCurrentIndex(QModelIndex{});
    }

    const QModelIndex srcIdx = mapToSource(proxyIdx);
    const bool hasItem = srcIdx.isValid();
    const bool isDir = hasItem && m_model->isDir(srcIdx);
    const QString itemPath = hasItem ? m_model->filePath(srcIdx) : QString{};
    const bool isMarkdown = hasItem && !isDir && itemPath.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive);

    QMenu menu(this);
    QAction* newNoteAction = menu.addAction(tr("New Page Here…"));
    QAction* newFromTemplateAction = menu.addAction(tr("New Page from Template…"));
    QAction* newSheetAction = menu.addAction(tr("New Database (Sheet)…"));
    QAction* newFolderAction = menu.addAction(tr("New Folder Here…"));

    connect(newNoteAction, &QAction::triggered, this, &VaultSidebar::createNewNote);
    connect(newFromTemplateAction, &QAction::triggered, this, &VaultSidebar::newFromTemplateRequested);
    connect(newSheetAction, &QAction::triggered, this, &VaultSidebar::newSheetFromTemplateRequested);
    connect(newFolderAction, &QAction::triggered, this, &VaultSidebar::createNewFolder);

    if (hasItem) {
        menu.addSeparator();

        if (isMarkdown) {
            const auto cachedIt = m_pageMetaCache.constFind(itemPath);
            const bool isFav = (cachedIt != m_pageMetaCache.constEnd())
                ? cachedIt->favorite
                : PageMetadataIO::readMetadataOnly(itemPath).favorite;
            QAction* favAction = menu.addAction(
                isFav ? tr("Remove from Favorites") : tr("Add to Favorites"));
            connect(favAction, &QAction::triggered, this, [this, itemPath]() {
                toggleFavoriteForFile(itemPath);
            });
        }

        QAction* renameAction = menu.addAction(tr("Rename…"));
        connect(renameAction, &QAction::triggered, this, [this, itemPath]() {
            renamePath(itemPath);
        });

        if (!isDir) {
            QAction* dupAction = menu.addAction(tr("Duplicate"));
            connect(dupAction, &QAction::triggered, this, [this, itemPath]() {
                duplicateFile(itemPath);
            });
        }

        menu.addSeparator();
        QAction* trashAction = menu.addAction(isDir ? tr("Move Folder to Trash") : tr("Move to Trash"));
        connect(trashAction, &QAction::triggered, this, [this, itemPath]() {
            movePathToTrash(itemPath);
        });
    }

    menu.exec(m_treeView->viewport()->mapToGlobal(pos));
}

QModelIndex VaultSidebar::mapToSource(const QModelIndex& proxyIndex) const
{
    if (!proxyIndex.isValid() || !m_proxyModel) {
        return {};
    }
    return m_proxyModel->mapToSource(proxyIndex);
}

QModelIndex VaultSidebar::mapFromSource(const QModelIndex& sourceIndex) const
{
    if (!sourceIndex.isValid() || !m_proxyModel) {
        return {};
    }
    return m_proxyModel->mapFromSource(sourceIndex);
}

void VaultSidebar::emitIfSupportedFile(const QModelIndex& proxyIndex)
{
    const QModelIndex srcIdx = mapToSource(proxyIndex);
    if (!srcIdx.isValid() || m_model->isDir(srcIdx)) {
        return;
    }

    const QString path = m_model->filePath(srcIdx);
    if (UiUtils::isSupportedDocumentFile(path)) {
        emit fileSelected(path);
    }
}

void VaultSidebar::renamePath(const QString& targetPath)
{
    const QFileInfo info(targetPath);
    if (!info.exists()) {
        return;
    }

    const QString oldCanonical = info.canonicalFilePath();
    if (m_beforeModifyCheck && !m_beforeModifyCheck(oldCanonical)) {
        return;
    }

    const bool isDir = info.isDir();
    const QString currentName = isDir ? info.fileName() : info.completeBaseName();
    const QString ext = isDir ? QString{} : info.suffix();

    bool ok = false;
    QString newName = QInputDialog::getText(
        this,
        isDir ? tr("Rename Folder") : tr("Rename Page"),
        tr("New name:"),
        QLineEdit::Normal,
        currentName,
        &ok);

    if (!ok) {
        return;
    }

    newName = newName.trimmed();
    if (!UiUtils::isValidEntryName(newName)) {
        QMessageBox::warning(
            this,
            tr("Invalid Name"),
            tr("Names cannot be empty or contain path separators."));
        return;
    }

    QString fullNewFileName = newName;
    if (!isDir && !ext.isEmpty() && !fullNewFileName.endsWith(QLatin1Char('.') + ext, Qt::CaseInsensitive)) {
        fullNewFileName.append(QLatin1Char('.') + ext);
    }

    const QString newPath = info.absoluteDir().filePath(fullNewFileName);
    if (newPath == oldCanonical) {
        return;
    }
    if (QFileInfo::exists(newPath)) {
        QMessageBox::warning(
            this,
            tr("Already Exists"),
            tr("\"%1\" already exists in this folder.").arg(fullNewFileName));
        return;
    }

    if (!QFile::rename(oldCanonical, newPath)) {
        QMessageBox::critical(
            this,
            tr("Rename Failed"),
            tr("Could not rename \"%1\".").arg(info.fileName()));
        return;
    }

    const QString newCanonical = QFileInfo(newPath).canonicalFilePath();
    emit fileRenamed(oldCanonical, newCanonical);
}

void VaultSidebar::duplicateFile(const QString& filePath)
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        return;
    }

    const QString destPath = UiUtils::uniqueFilePath(info.canonicalFilePath(), QStringLiteral("Copy"));
    if (destPath == info.canonicalFilePath() || !QFile::copy(info.canonicalFilePath(), destPath)) {
        QMessageBox::critical(
            this,
            tr("Duplicate Failed"),
            tr("Could not duplicate \"%1\".").arg(info.fileName()));
        return;
    }

    const QString canonicalCopy = QFileInfo(destPath).canonicalFilePath();
    selectFile(canonicalCopy);
    emit noteCreated(canonicalCopy);
    emit fileSelected(canonicalCopy);
}

void VaultSidebar::movePathToTrash(const QString& targetPath)
{
    const QFileInfo info(targetPath);
    if (!info.exists()) {
        return;
    }

    const QString canonical = info.canonicalFilePath();
    const bool isDir = info.isDir();

    if (isDir) {
        const QMessageBox::StandardButton choice = QMessageBox::question(
            this,
            tr("Move Folder to Trash"),
            tr("Move folder \"%1\" and its contents to local Trash (_trash/)?").arg(info.fileName()),
            QMessageBox::Yes | QMessageBox::Cancel,
            QMessageBox::Yes);
        if (choice != QMessageBox::Yes) {
            return;
        }
    }

    if (m_beforeModifyCheck && !m_beforeModifyCheck(canonical)) {
        return;
    }

    QString err;
    if (!TrashDialog::movePathToTrash(m_vaultPath, canonical, nullptr, &err)) {
        QMessageBox::critical(this, tr("Move to Trash Failed"), err);
        return;
    }

    refreshTrashCount();
    emit fileMovedToTrash(canonical, isDir);
}

void VaultSidebar::handleDroppedUrls(const QList<QUrl>& urls, const QModelIndex& dropTargetProxyIndex)
{
    if (!hasOpenVault() || urls.isEmpty()) {
        return;
    }

    QString destDir = m_vaultPath;
    if (dropTargetProxyIndex.isValid()) {
        const QModelIndex srcIdx = mapToSource(dropTargetProxyIndex);
        if (srcIdx.isValid()) {
            const QString targetPath = m_model->filePath(srcIdx);
            destDir = m_model->isDir(srcIdx) ? targetPath : QFileInfo(targetPath).absolutePath();
        }
    }

    const QString canonDestDir = QFileInfo(destDir).canonicalFilePath();
    if (canonDestDir.isEmpty()
        || (canonDestDir != m_vaultPath && !canonDestDir.startsWith(m_vaultPath + QLatin1Char('/')))) {
        return;
    }

    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QFileInfo srcInfo(url.toLocalFile());
        if (!srcInfo.exists()) {
            continue;
        }

        const QString srcCanon = srcInfo.canonicalFilePath();
        if (srcCanon == m_vaultPath) {
            continue;
        }

        const bool isInsideVault = srcCanon.startsWith(m_vaultPath + QLatin1Char('/'));
        if (srcInfo.isDir() && (canonDestDir == srcCanon || canonDestDir.startsWith(srcCanon + QLatin1Char('/')))) {
            continue;
        }
        if (srcInfo.absolutePath() == canonDestDir) {
            continue;
        }

        if (isInsideVault && m_beforeModifyCheck && !m_beforeModifyCheck(srcCanon)) {
            continue;
        }

        if (!isInsideVault) {
            if (!srcInfo.isFile() || !UiUtils::isSupportedDocumentFile(srcInfo.fileName())) {
                continue;
            }
            const QString destPath = UiUtils::uniqueFilePath(
                QDir(canonDestDir).filePath(srcInfo.fileName()),
                QStringLiteral("Imported"));
            if (QFile::copy(srcCanon, destPath)) {
                const QString canonDest = QFileInfo(destPath).canonicalFilePath();
                emit noteCreated(canonDest);
                selectFile(canonDest);
            }
            continue;
        }

        const QString desiredPath = QDir(canonDestDir).filePath(srcInfo.fileName());
        if (QFileInfo::exists(desiredPath)) {
            QMessageBox::warning(
                this,
                tr("Cannot Move Item"),
                tr("\"%1\" already exists in \"%2\".").arg(srcInfo.fileName(), QDir(m_vaultPath).relativeFilePath(canonDestDir)));
            continue;
        }

        if (!QFile::rename(srcCanon, desiredPath)) {
            QMessageBox::warning(
                this,
                tr("Move Failed"),
                tr("Could not move \"%1\".").arg(srcInfo.fileName()));
            continue;
        }

        const QString newCanon = QFileInfo(desiredPath).canonicalFilePath();
        emit fileRenamed(srcCanon, newCanon);
        selectFile(newCanon);
    }
}

void VaultSidebar::toggleFavoriteForFile(const QString& filePath)
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile()) {
        return;
    }

    const QString canonical = info.canonicalFilePath();
    const PageMetadata meta = PageMetadataIO::readMetadataOnly(canonical);
    const bool nextFav = !meta.favorite;

    QString err;
    if (!PageMetadataIO::setFileFavoriteFlag(canonical, nextFav, &err)) {
        QMessageBox::warning(this, tr("Favorite Update Failed"), err);
        return;
    }

    if (m_vaultIndex) {
        m_vaultIndex->indexSingleFile(canonical);
    }
    refreshFavorites();
    emit favoriteToggledOnDisk(canonical, nextFav);
}

void VaultSidebar::saveExpandedDirs() const
{
    if (m_vaultPath.isEmpty() || !m_treeView || !m_proxyModel) {
        return;
    }

    QStringList expandedRelPaths;
    const QDir vaultDir(m_vaultPath);

    std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& parentProxy) {
        const int rows = m_proxyModel->rowCount(parentProxy);
        for (int r = 0; r < rows; ++r) {
            const QModelIndex idx = m_proxyModel->index(r, 0, parentProxy);
            const QModelIndex srcIdx = mapToSource(idx);
            if (!srcIdx.isValid() || !m_model->isDir(srcIdx)) {
                continue;
            }
            if (m_treeView->isExpanded(idx)) {
                const QString rel = vaultDir.relativeFilePath(m_model->filePath(srcIdx));
                if (!rel.isEmpty() && rel != QStringLiteral(".") && !rel.startsWith(QStringLiteral(".."))) {
                    expandedRelPaths.append(rel);
                }
                walk(idx);
            }
        }
    };

    walk(m_treeView->rootIndex());
    QSettings().setValue(expandedSettingsKeyForVault(m_vaultPath), expandedRelPaths);
}

void VaultSidebar::restoreExpandedDirs()
{
    if (m_vaultPath.isEmpty() || !m_treeView || !m_model) {
        return;
    }

    const QStringList saved = QSettings().value(expandedSettingsKeyForVault(m_vaultPath)).toStringList();
    if (saved.isEmpty()) {
        return;
    }

    m_restoringExpansion = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{m_restoringExpansion};

    const QDir vaultDir(m_vaultPath);
    for (const QString& rel : saved) {
        const QString abs = vaultDir.filePath(rel);
        if (!QFileInfo::exists(abs)) {
            continue;
        }
        const QModelIndex idx = mapFromSource(m_model->index(abs));
        if (idx.isValid() && !m_treeView->isExpanded(idx)) {
            m_treeView->expand(idx);
        }
    }
}

void VaultSidebar::applyNotionStyles()
{
    if (m_inApplyStyles) {
        return;
    }
    m_inApplyStyles = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{m_inApplyStyles};

    const NotionPalette np = NotionTheme::paletteFor(palette());

    setStyleSheet(QStringLiteral("#VaultSidebar { background-color: %1; }").arg(np.sidebarBg.name()));

    m_workspaceBadge->setStyleSheet(QStringLiteral(
        "QLabel { background-color: %1; color: %2; border-radius: 5px; }")
                                        .arg(np.activeBg.name(), np.textPrimary.name()));
    m_vaultTitleLabel->setStyleSheet(QStringLiteral("QLabel { color: %1; }").arg(np.textPrimary.name()));

    m_switchVaultButton->setIcon(NotionIcons::icon(NotionIcons::Kind::ChevronDown, np.textSecondary, 14));
    m_addPageInlineBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Plus, np.textSecondary, 13));
    m_addFolderInlineBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Folder, np.textSecondary, 13));

    m_searchNavBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Search, np.textSecondary, 15));
    m_newPageNavBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Plus, np.textSecondary, 15));
    m_newDbNavBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Database, np.textSecondary, 15));
    m_templatesNavBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Templates, np.textSecondary, 15));
    m_trashButton->setIcon(NotionIcons::icon(NotionIcons::Kind::Trash, np.textSecondary, 15));

    const QString navBtnCss = QStringLiteral(
        "QPushButton {"
        "  text-align: left;"
        "  border: none;"
        "  border-radius: 5px;"
        "  padding: 4px 8px;"
        "  color: %1;"
        "  font-weight: 500;"
        "  background: transparent;"
        "}"
        "QPushButton:hover {"
        "  background: %2;"
        "  color: %3;"
        "}")
                                  .arg(np.textSecondary.name(), np.subtleBg.name(), np.textPrimary.name());

    m_searchNavBtn->setStyleSheet(navBtnCss);
    m_newPageNavBtn->setStyleSheet(navBtnCss);
    m_newDbNavBtn->setStyleSheet(navBtnCss);
    m_templatesNavBtn->setStyleSheet(navBtnCss);
    m_trashButton->setStyleSheet(navBtnCss);

    const QString sectionCss = QStringLiteral("QLabel { color: %1; }").arg(np.textTertiary.name());
    m_favoritesHeader->setStyleSheet(sectionCss);
    m_pagesHeader->setStyleSheet(sectionCss);

    const QString listCss = QStringLiteral(
        "QListWidget {"
        "  background: transparent;"
        "  border: none;"
        "  outline: none;"
        "}"
        "QListWidget::item {"
        "  color: %1;"
        "  border-radius: 5px;"
        "  padding: 4px 8px;"
        "}"
        "QListWidget::item:hover {"
        "  background: %2;"
        "  color: %3;"
        "}"
        "QListWidget::item:selected {"
        "  background: %4;"
        "  color: %3;"
        "}")
                                .arg(np.textSecondary.name(), np.subtleBg.name(), np.textPrimary.name(), np.activeBg.name());
    m_favoritesList->setStyleSheet(listCss);

    m_treeView->setStyleSheet(QStringLiteral(
        "QTreeView { background: transparent; border: none; outline: none; }"
        "QTreeView::branch { background: transparent; }"));
}
