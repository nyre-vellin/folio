#include "TrashDialog.h"

#include "SheetIO.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
constexpr int kTrashedAbsPathRole = Qt::UserRole + 1;
constexpr int kOriginalRelPathRole = Qt::UserRole + 2;
constexpr int kSearchTextRole = Qt::UserRole + 3;

bool isSupportedTrashFile(const QString& fileName)
{
    return fileName.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)
        || SheetIO::isSheetFile(fileName);
}

QString uniqueFilePath(const QString& desiredPath, const QString& suffixTag)
{
    if (!QFileInfo::exists(desiredPath)) {
        return desiredPath;
    }

    const QFileInfo info(desiredPath);
    const QDir dir = info.absoluteDir();
    const QString base = info.completeBaseName();
    const QString ext = info.suffix();

    for (int i = 1; i < 10000; ++i) {
        const QString candidateName = ext.isEmpty()
            ? QStringLiteral("%1 (%2 %3)").arg(base, suffixTag).arg(i)
            : QStringLiteral("%1 (%2 %3).%4").arg(base, suffixTag).arg(i).arg(ext);
        const QString candidate = dir.filePath(candidateName);
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return desiredPath;
}
} // namespace

TrashDialog::TrashDialog(const QString& vaultPath, QWidget* parent)
    : QDialog(parent)
    , m_vaultPath(vaultPath)
{
    setWindowTitle(tr("Trash"));
    setModal(true);
    resize(560, 420);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(10);

    auto* titleLabel = new QLabel(tr("Deleted Pages & Databases"), this);
    QFont titleFont = titleLabel->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() + 2.0);
    titleLabel->setFont(titleFont);
    rootLayout->addWidget(titleLabel);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setWordWrap(true);
    rootLayout->addWidget(m_summaryLabel);

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText(tr("Filter deleted items..."));
    m_filterEdit->setClearButtonEnabled(true);
    connect(m_filterEdit, &QLineEdit::textChanged, this, &TrashDialog::applyFilter);
    rootLayout->addWidget(m_filterEdit);

    m_listWidget = new QListWidget(this);
    m_listWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    m_listWidget->setAlternatingRowColors(false);
    connect(m_listWidget, &QListWidget::currentItemChanged, this, &TrashDialog::updateButtonStates);
    connect(m_listWidget, &QListWidget::itemDoubleClicked, this, &TrashDialog::onRestoreSelected);
    rootLayout->addWidget(m_listWidget, 1);

    auto* buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(8);

    m_restoreButton = new QPushButton(tr("Restore"), this);
    connect(m_restoreButton, &QPushButton::clicked, this, &TrashDialog::onRestoreSelected);

    m_deleteButton = new QPushButton(tr("Delete Permanently"), this);
    connect(m_deleteButton, &QPushButton::clicked, this, &TrashDialog::onDeleteSelectedPermanently);

    m_emptyButton = new QPushButton(tr("Empty Trash"), this);
    connect(m_emptyButton, &QPushButton::clicked, this, &TrashDialog::onEmptyTrash);

    auto* closeButton = new QPushButton(tr("Close"), this);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);

    buttonRow->addWidget(m_restoreButton);
    buttonRow->addWidget(m_deleteButton);
    buttonRow->addStretch(1);
    buttonRow->addWidget(m_emptyButton);
    buttonRow->addWidget(closeButton);
    rootLayout->addLayout(buttonRow);

    reloadItems();
}

QString TrashDialog::trashDirPath(const QString& vaultPath)
{
    if (vaultPath.isEmpty()) {
        return {};
    }
    return QDir(vaultPath).filePath(QStringLiteral("_trash"));
}

int TrashDialog::trashItemCount(const QString& vaultPath)
{
    const QString trashDir = trashDirPath(vaultPath);
    if (trashDir.isEmpty() || !QDir(trashDir).exists()) {
        return 0;
    }

    int count = 0;
    QDirIterator it(trashDir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        if (isSupportedTrashFile(it.fileInfo().fileName())) {
            ++count;
        }
    }
    return count;
}

bool TrashDialog::moveFileToTrash(const QString& vaultPath,
                                  const QString& absFilePath,
                                  QString* trashedPathOut,
                                  QString* errorOut)
{
    if (vaultPath.isEmpty() || absFilePath.isEmpty()) {
        if (errorOut) {
            *errorOut = QObject::tr("Invalid vault or file path.");
        }
        return false;
    }

    const QFileInfo srcInfo(absFilePath);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        if (errorOut) {
            *errorOut = QObject::tr("File does not exist.");
        }
        return false;
    }

    const QDir vaultDir(vaultPath);
    QString relPath = vaultDir.relativeFilePath(srcInfo.canonicalFilePath());
    if (relPath.isEmpty() || relPath.startsWith(QStringLiteral(".."))) {
        relPath = srcInfo.fileName();
    }

    const QString trashRoot = trashDirPath(vaultPath);
    QString destPath = QDir(trashRoot).filePath(relPath);
    destPath = uniqueFilePath(destPath, QStringLiteral("deleted"));

    const QFileInfo destInfo(destPath);
    if (!QDir().mkpath(destInfo.absolutePath())) {
        if (errorOut) {
            *errorOut = QObject::tr("Could not create trash folder \"%1\".").arg(destInfo.absolutePath());
        }
        return false;
    }

    if (!QFile::rename(srcInfo.canonicalFilePath(), destPath)) {
        if (errorOut) {
            *errorOut = QObject::tr("Failed to move \"%1\" to Trash.").arg(srcInfo.fileName());
        }
        return false;
    }

    if (trashedPathOut) {
        *trashedPathOut = destPath;
    }
    return true;
}

void TrashDialog::reloadItems()
{
    m_listWidget->clear();

    const QString trashRoot = trashDirPath(m_vaultPath);
    const QDir trashDir(trashRoot);

    int totalCount = 0;
    if (!trashRoot.isEmpty() && trashDir.exists()) {
        QDirIterator it(trashRoot, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString absPath = it.next();
            const QFileInfo info = it.fileInfo();
            if (!isSupportedTrashFile(info.fileName())) {
                continue;
            }

            const QString relOriginal = trashDir.relativeFilePath(absPath);
            const QString iconPrefix = SheetIO::isSheetFile(info.fileName())
                ? QStringLiteral("▦ ")
                : QStringLiteral("📄 ");
            const QString displayName = SheetIO::isSheetFile(info.fileName())
                ? info.fileName()
                : info.completeBaseName();
            const QString modifiedStr = info.lastModified().toString(QStringLiteral("yyyy-MM-dd hh:mm"));

            auto* item = new QListWidgetItem(
                QStringLiteral("%1%2\n    %3  ·  %4")
                    .arg(iconPrefix, displayName, relOriginal, modifiedStr),
                m_listWidget);
            item->setData(kTrashedAbsPathRole, absPath);
            item->setData(kOriginalRelPathRole, relOriginal);
            item->setData(kSearchTextRole, (displayName + QLatin1Char(' ') + relOriginal).toLower());
            ++totalCount;
        }
    }

    if (totalCount == 0) {
        m_summaryLabel->setText(tr("Trash is empty. Deleted pages are stored locally in _trash/."));
    } else {
        m_summaryLabel->setText(
            tr("%1 item(s) in local Trash (_trash/). Double-click an item to restore it.").arg(totalCount));
    }

    applyFilter(m_filterEdit->text());
    updateButtonStates();
}

void TrashDialog::applyFilter(const QString& filterText)
{
    const QString needle = filterText.trimmed().toLower();
    for (int i = 0; i < m_listWidget->count(); ++i) {
        QListWidgetItem* item = m_listWidget->item(i);
        const QString haystack = item->data(kSearchTextRole).toString();
        const bool visible = needle.isEmpty() || haystack.contains(needle);
        item->setHidden(!visible);
    }
    updateButtonStates();
}

void TrashDialog::onRestoreSelected()
{
    QListWidgetItem* item = m_listWidget->currentItem();
    if (!item || item->isHidden()) {
        return;
    }

    const QString trashedAbs = item->data(kTrashedAbsPathRole).toString();
    const QString origRel = item->data(kOriginalRelPathRole).toString();
    if (trashedAbs.isEmpty() || origRel.isEmpty()) {
        return;
    }

    QString targetPath = QDir(m_vaultPath).filePath(origRel);
    targetPath = uniqueFilePath(targetPath, QStringLiteral("restored"));

    const QFileInfo targetInfo(targetPath);
    if (!QDir().mkpath(targetInfo.absolutePath())) {
        QMessageBox::critical(
            this,
            tr("Restore Failed"),
            tr("Could not recreate destination folder \"%1\".").arg(targetInfo.absolutePath()));
        return;
    }

    if (!QFile::rename(trashedAbs, targetPath)) {
        QMessageBox::critical(
            this,
            tr("Restore Failed"),
            tr("Failed to restore \"%1\".").arg(QFileInfo(trashedAbs).fileName()));
        return;
    }

    pruneEmptyDirectories(QFileInfo(trashedAbs).absolutePath(), trashDirPath(m_vaultPath));
    reloadItems();
    emit trashChanged();
    emit fileRestored(QFileInfo(targetPath).canonicalFilePath());
}

void TrashDialog::onDeleteSelectedPermanently()
{
    QListWidgetItem* item = m_listWidget->currentItem();
    if (!item || item->isHidden()) {
        return;
    }

    const QString trashedAbs = item->data(kTrashedAbsPathRole).toString();
    const QFileInfo info(trashedAbs);

    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("Delete Permanently"),
        tr("Permanently delete \"%1\"? This cannot be undone.").arg(info.fileName()),
        QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Cancel);

    if (choice != QMessageBox::Yes) {
        return;
    }

    if (!QFile::remove(trashedAbs)) {
        QMessageBox::critical(
            this,
            tr("Delete Failed"),
            tr("Could not delete \"%1\".").arg(info.fileName()));
        return;
    }

    pruneEmptyDirectories(info.absolutePath(), trashDirPath(m_vaultPath));
    reloadItems();
    emit trashChanged();
}

void TrashDialog::onEmptyTrash()
{
    if (m_listWidget->count() == 0) {
        return;
    }

    const QMessageBox::StandardButton choice = QMessageBox::warning(
        this,
        tr("Empty Trash"),
        tr("Permanently delete all %1 item(s) in Trash? This cannot be undone.")
            .arg(m_listWidget->count()),
        QMessageBox::Yes | QMessageBox::Cancel,
        QMessageBox::Cancel);

    if (choice != QMessageBox::Yes) {
        return;
    }

    QDir trashDir(trashDirPath(m_vaultPath));
    if (trashDir.exists() && !trashDir.removeRecursively()) {
        QMessageBox::critical(
            this,
            tr("Empty Trash Failed"),
            tr("Some files in Trash could not be deleted."));
    }

    reloadItems();
    emit trashChanged();
}

void TrashDialog::updateButtonStates()
{
    QListWidgetItem* current = m_listWidget->currentItem();
    const bool hasSelected = current != nullptr && !current->isHidden();
    m_restoreButton->setEnabled(hasSelected);
    m_deleteButton->setEnabled(hasSelected);
    m_emptyButton->setEnabled(m_listWidget->count() > 0);
}

void TrashDialog::pruneEmptyDirectories(const QString& dirPath, const QString& stopRoot)
{
    if (dirPath.isEmpty() || stopRoot.isEmpty()) {
        return;
    }

    QDir current(dirPath);
    const QString canonicalStop = QFileInfo(stopRoot).canonicalFilePath();
    while (current.exists()) {
        const QString canonicalCur = QFileInfo(current.absolutePath()).canonicalFilePath();
        if (canonicalCur.isEmpty() || canonicalCur == canonicalStop) {
            break;
        }
        if (!current.entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty()) {
            break;
        }
        const QString leafName = current.dirName();
        if (!current.cdUp() || !current.rmdir(leafName)) {
            break;
        }
    }
}
