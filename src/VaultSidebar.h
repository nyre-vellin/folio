#pragma once

#include "VaultIndex.h"

#include <QHash>
#include <QString>
#include <QWidget>

class QEvent;
class QFileSystemModel;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QModelIndex;
class QPoint;
class QPushButton;
class QSortFilterProxyModel;
class QStackedWidget;
class QToolButton;
class QTreeView;

class VaultSidebar final : public QWidget
{
    Q_OBJECT

public:
    explicit VaultSidebar(QWidget* parent = nullptr);

    void setVaultIndex(VaultIndex* index);

    [[nodiscard]] QString vaultPath() const noexcept;
    [[nodiscard]] bool hasOpenVault() const noexcept;
    [[nodiscard]] QString targetDirectory() const;

    void restoreLastVault();

public slots:
    void setVaultPath(const QString& path);
    void openVaultDialog();
    void createNewNote();
    void createNewFolder();
    void selectFile(const QString& filePath);
    void refreshFavorites();
    void refreshTrashCount();

signals:
    void fileSelected(const QString& filePath);
    void noteCreated(const QString& filePath);
    void quickSearchRequested();
    void newFromTemplateRequested();
    void newSheetFromTemplateRequested();
    void openTrashRequested();
    void vaultChanged(const QString& vaultPath);
    void fileRenamed(const QString& oldPath, const QString& newPath);
    void fileMovedToTrash(const QString& oldPath);
    void favoriteToggledOnDisk(const QString& filePath, bool isFavorite);

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onTreeClicked(const QModelIndex& proxyIndex);
    void onTreeActivated(const QModelIndex& proxyIndex);
    void onFavoriteItemClicked(QListWidgetItem* item);
    void onCustomContextMenuRequested(const QPoint& pos);

private:
    [[nodiscard]] static bool isValidEntryName(const QString& name);
    [[nodiscard]] QModelIndex mapToSource(const QModelIndex& proxyIndex) const;
    [[nodiscard]] QModelIndex mapFromSource(const QModelIndex& sourceIndex) const;
    void emitIfSupportedFile(const QModelIndex& proxyIndex);
    void renamePath(const QString& targetPath);
    void duplicateFile(const QString& filePath);
    void moveFileToTrash(const QString& filePath);
    void toggleFavoriteForFile(const QString& filePath);
    void applyNotionStyles();

    VaultIndex* m_vaultIndex{nullptr};
    QHash<QString, VaultIndex::PageSummary> m_pageMetaCache;

    QLabel* m_workspaceBadge{nullptr};
    QLabel* m_vaultTitleLabel{nullptr};
    QToolButton* m_switchVaultButton{nullptr};

    QStackedWidget* m_stack{nullptr};
    QPushButton* m_emptyOpenButton{nullptr};

    QPushButton* m_searchNavBtn{nullptr};
    QPushButton* m_newPageNavBtn{nullptr};
    QPushButton* m_newDbNavBtn{nullptr};
    QPushButton* m_templatesNavBtn{nullptr};

    QWidget* m_favoritesSection{nullptr};
    QLabel* m_favoritesHeader{nullptr};
    QListWidget* m_favoritesList{nullptr};

    QLabel* m_pagesHeader{nullptr};
    QToolButton* m_addPageInlineBtn{nullptr};
    QToolButton* m_addFolderInlineBtn{nullptr};

    QTreeView* m_treeView{nullptr};
    QFileSystemModel* m_model{nullptr};
    QSortFilterProxyModel* m_proxyModel{nullptr};

    QPushButton* m_trashButton{nullptr};
    QString m_vaultPath;
};
