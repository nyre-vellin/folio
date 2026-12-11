#include "VaultSidebar.h"

#include "SheetIO.h"

#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFont>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr auto kSettingsVaultPathKey = "vault/lastPath";
} // namespace

VaultSidebar::VaultSidebar(QWidget* parent)
    : QWidget(parent)
{
    setMinimumWidth(190);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_vaultTitleLabel = new QLabel(tr("NO VAULT OPEN"), this);
    QFont headerFont = m_vaultTitleLabel->font();
    headerFont.setBold(true);
    headerFont.setPointSizeF(std::max(9.0, headerFont.pointSizeF() - 1.0));
    m_vaultTitleLabel->setFont(headerFont);
    m_vaultTitleLabel->setContentsMargins(12, 10, 12, 8);
    m_vaultTitleLabel->setWordWrap(false);
    rootLayout->addWidget(m_vaultTitleLabel);

    m_stack = new QStackedWidget(this);
    rootLayout->addWidget(m_stack, 1);

    // Page 0: Empty state when no vault folder is open yet.
    auto* emptyPage = new QWidget(m_stack);
    auto* emptyLayout = new QVBoxLayout(emptyPage);
    emptyLayout->setContentsMargins(16, 32, 16, 16);
    emptyLayout->setSpacing(12);
    emptyLayout->addStretch(1);

    auto* emptyLabel = new QLabel(
        tr("Open a local folder to browse and create Markdown notes and spreadsheets."),
        emptyPage);
    emptyLabel->setWordWrap(true);
    emptyLabel->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(emptyLabel);

    m_emptyOpenButton = new QPushButton(tr("Open Vault..."), emptyPage);
    connect(m_emptyOpenButton, &QPushButton::clicked, this, &VaultSidebar::openVaultDialog);
    emptyLayout->addWidget(m_emptyOpenButton, 0, Qt::AlignCenter);
    emptyLayout->addStretch(2);

    m_stack->addWidget(emptyPage);

    // Page 1: QTreeView backed by QFileSystemModel showing folders, .md, .csv, and .xlsx files.
    m_model = new QFileSystemModel(this);
    m_model->setFilter(QDir::AllDirs | QDir::Files | QDir::NoDotAndDotDot);
    m_model->setNameFilters(
        QStringList{QStringLiteral("*.md"), QStringLiteral("*.csv"), QStringLiteral("*.xlsx")});
    m_model->setNameFilterDisables(false);

    m_treeView = new QTreeView(m_stack);
    m_treeView->setModel(m_model);
    m_treeView->setFrameShape(QFrame::NoFrame);
    m_treeView->setHeaderHidden(true);
    m_treeView->setAnimated(false);
    m_treeView->setIndentation(16);
    m_treeView->setUniformRowHeights(true);
    m_treeView->setSortingEnabled(true);
    m_treeView->sortByColumn(0, Qt::AscendingOrder);
    m_treeView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_treeView->setContextMenuPolicy(Qt::CustomContextMenu);

    for (int col = 1; col < m_model->columnCount(); ++col) {
        m_treeView->hideColumn(col);
    }

    connect(m_treeView, &QTreeView::clicked, this, &VaultSidebar::onTreeClicked);
    connect(m_treeView, &QTreeView::activated, this, &VaultSidebar::onTreeActivated);
    connect(m_treeView,
            &QTreeView::customContextMenuRequested,
            this,
            &VaultSidebar::onCustomContextMenuRequested);

    m_stack->addWidget(m_treeView);
    m_stack->setCurrentIndex(0);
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

    const QModelIndex current = m_treeView->currentIndex();
    if (current.isValid()) {
        if (m_model->isDir(current)) {
            return m_model->filePath(current);
        }
        return QFileInfo(m_model->filePath(current)).absolutePath();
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

    const QModelIndex rootIndex = m_model->setRootPath(m_vaultPath);
    m_treeView->setRootIndex(rootIndex);
    m_treeView->clearSelection();
    m_treeView->setCurrentIndex(QModelIndex{});
    m_stack->setCurrentIndex(1);

    const QString folderName = QDir(m_vaultPath).dirName();
    m_vaultTitleLabel->setText(folderName.isEmpty() ? m_vaultPath : folderName.toUpper());
    m_vaultTitleLabel->setToolTip(m_vaultPath);

    QSettings settings;
    settings.setValue(QString::fromLatin1(kSettingsVaultPathKey), m_vaultPath);

    emit vaultChanged(m_vaultPath);
}

void VaultSidebar::openVaultDialog()
{
    const QString startDir = m_vaultPath.isEmpty() ? QDir::homePath() : m_vaultPath;
    const QString chosen = QFileDialog::getExistingDirectory(
        this,
        tr("Open Knowledge Vault"),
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
            tr("No Vault Open"),
            tr("Please open a vault folder before creating a new note."));
        return;
    }

    const QString dirPath = targetDirectory();
    bool ok = false;
    QString rawName = QInputDialog::getText(
        this,
        tr("New Note"),
        tr("Note name:"),
        QLineEdit::Normal,
        tr("Untitled"),
        &ok);

    if (!ok) {
        return;
    }

    rawName = rawName.trimmed();
    if (!isValidEntryName(rawName)) {
        QMessageBox::warning(
            this,
            tr("Invalid Note Name"),
            tr("Note names cannot be empty or contain path separators."));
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
            tr("Note Already Exists"),
            tr("A note named \"%1\" already exists in this folder.").arg(fileName));
        return;
    }

    const QString headingTitle = QFileInfo(fileName).completeBaseName();
    const QString initialContent = QStringLiteral("# %1\n\n").arg(headingTitle);

    QSaveFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(
            this,
            tr("Could Not Create Note"),
            tr("Failed to create \"%1\": %2").arg(fullPath, file.errorString()));
        return;
    }

    file.write(initialContent.toUtf8());
    if (!file.commit()) {
        QMessageBox::critical(
            this,
            tr("Could Not Save Note"),
            tr("Failed to finalize \"%1\": %2").arg(fullPath, file.errorString()));
        return;
    }

    const QModelIndex parentIdx = m_model->index(dirPath);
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
            tr("No Vault Open"),
            tr("Please open a vault folder before creating a new folder."));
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
    if (!isValidEntryName(folderName)) {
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

    const QModelIndex parentIdx = m_model->index(dirPath);
    if (parentIdx.isValid()) {
        m_treeView->expand(parentIdx);
    }

    const QString createdPath = parentDir.filePath(folderName);
    const QModelIndex createdIdx = m_model->index(createdPath);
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

    const QModelIndex idx = m_model->index(filePath);
    if (!idx.isValid()) {
        return;
    }

    // Expand ancestor directories inside the vault so the selected file is visible.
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

void VaultSidebar::onTreeClicked(const QModelIndex& index)
{
    emitIfSupportedFile(index);
}

void VaultSidebar::onTreeActivated(const QModelIndex& index)
{
    emitIfSupportedFile(index);
}

void VaultSidebar::onCustomContextMenuRequested(const QPoint& pos)
{
    if (!hasOpenVault()) {
        return;
    }

    const QModelIndex idx = m_treeView->indexAt(pos);
    if (idx.isValid()) {
        m_treeView->setCurrentIndex(idx);
    } else {
        m_treeView->setCurrentIndex(QModelIndex{});
    }

    QMenu menu(this);
    QAction* newNoteAction = menu.addAction(tr("New Note Here..."));
    QAction* newFromTemplateAction = menu.addAction(tr("New Note from Template Here..."));
    QAction* newSheetFromTemplateAction = menu.addAction(tr("New Sheet from Template Here..."));
    menu.addSeparator();
    QAction* newFolderAction = menu.addAction(tr("New Folder Here..."));

    connect(newNoteAction, &QAction::triggered, this, &VaultSidebar::createNewNote);
    connect(newFromTemplateAction, &QAction::triggered, this, &VaultSidebar::newFromTemplateRequested);
    connect(newSheetFromTemplateAction,
            &QAction::triggered,
            this,
            &VaultSidebar::newSheetFromTemplateRequested);
    connect(newFolderAction, &QAction::triggered, this, &VaultSidebar::createNewFolder);

    menu.exec(m_treeView->viewport()->mapToGlobal(pos));
}

bool VaultSidebar::isValidEntryName(const QString& name)
{
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        return false;
    }
    return !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\'));
}

void VaultSidebar::emitIfSupportedFile(const QModelIndex& index)
{
    if (!index.isValid() || m_model->isDir(index)) {
        return;
    }

    const QString path = m_model->filePath(index);
    if (path.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive) || SheetIO::isSheetFile(path)) {
        emit fileSelected(path);
    }
}
