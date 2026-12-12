#pragma once

#include <QDialog>
#include <QString>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;

class TrashDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit TrashDialog(const QString& vaultPath, QWidget* parent = nullptr);

    [[nodiscard]] static QString trashDirPath(const QString& vaultPath);
    [[nodiscard]] static int trashItemCount(const QString& vaultPath);
    static bool moveFileToTrash(const QString& vaultPath,
                                const QString& absFilePath,
                                QString* trashedPathOut = nullptr,
                                QString* errorOut = nullptr);
    static bool movePathToTrash(const QString& vaultPath,
                                const QString& absPath,
                                QString* trashedPathOut = nullptr,
                                QString* errorOut = nullptr);

signals:
    void fileRestored(const QString& restoredAbsPath);
    void trashChanged();

private slots:
    void reloadItems();
    void applyFilter(const QString& filterText);
    void onRestoreSelected();
    void onDeleteSelectedPermanently();
    void onEmptyTrash();
    void updateButtonStates();

private:
    static void pruneEmptyDirectories(const QString& dirPath, const QString& stopRoot);

    QString m_vaultPath;
    QLineEdit* m_filterEdit{nullptr};
    QLabel* m_summaryLabel{nullptr};
    QListWidget* m_listWidget{nullptr};
    QPushButton* m_restoreButton{nullptr};
    QPushButton* m_deleteButton{nullptr};
    QPushButton* m_emptyButton{nullptr};
};
