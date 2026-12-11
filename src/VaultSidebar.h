#pragma once

#include <QString>
#include <QWidget>

class QFileSystemModel;
class QLabel;
class QModelIndex;
class QPoint;
class QPushButton;
class QStackedWidget;
class QTreeView;

class VaultSidebar final : public QWidget
{
    Q_OBJECT

public:
    explicit VaultSidebar(QWidget* parent = nullptr);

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

signals:
    void fileSelected(const QString& filePath);
    void noteCreated(const QString& filePath);
    void newFromTemplateRequested();
    void newSheetFromTemplateRequested();
    void vaultChanged(const QString& vaultPath);

private slots:
    void onTreeClicked(const QModelIndex& index);
    void onTreeActivated(const QModelIndex& index);
    void onCustomContextMenuRequested(const QPoint& pos);

private:
    [[nodiscard]] static bool isValidEntryName(const QString& name);
    void emitIfSupportedFile(const QModelIndex& index);

    QLabel* m_vaultTitleLabel{nullptr};
    QStackedWidget* m_stack{nullptr};
    QPushButton* m_emptyOpenButton{nullptr};
    QTreeView* m_treeView{nullptr};
    QFileSystemModel* m_model{nullptr};
    QString m_vaultPath;
};
