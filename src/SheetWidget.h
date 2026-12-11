#pragma once

#include <QString>
#include <QWidget>

class SheetCellDelegate;
class SheetModel;

class QEvent;
class QFileSystemWatcher;
class QLabel;
class QLineEdit;
class QModelIndex;
class QPoint;
class QPushButton;
class QSortFilterProxyModel;
class QTableView;
class QTimer;

class SheetWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit SheetWidget(QWidget* parent = nullptr);

    bool loadFile(const QString& filePath, QString* errorOut = nullptr);
    bool saveFile(QString* errorOut = nullptr);
    void clear();

    [[nodiscard]] QString currentFilePath() const noexcept;
    [[nodiscard]] bool isModified() const noexcept;
    [[nodiscard]] QString activeCellSummary() const;

signals:
    void modifiedChanged(bool modified);
    void wikilinkActivated(const QString& targetTitle);
    void activeCellChanged(const QString& summary);
    void fileReloadedFromDisk(const QString& filePath);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onCurrentCellChanged(const QModelIndex& current, const QModelIndex& previous);
    void onModelDataChanged();
    void onFormulaBarReturnPressed();
    void onFilterTextChanged(const QString& text);
    void onAddRow();
    void onRemoveRow();
    void onAddColumn();
    void onRemoveColumn();
    void onOpenLinkedNoteClicked();
    void onOpenInExternalApp();
    void onTableContextMenuRequested(const QPoint& pos);
    void onWatchedFileChanged(const QString& path);
    void handleExternalFileChange();

private:
    void copySelectionToClipboard();
    void pasteClipboardAtCurrentCell();
    void deleteSelectedCells();
    void syncFormulaBarFromCurrentCell();
    void updateWatchedSheetFile(const QString& filePath);
    [[nodiscard]] QModelIndex currentSourceIndex() const;

    SheetModel* m_model{nullptr};
    QSortFilterProxyModel* m_proxyModel{nullptr};
    SheetCellDelegate* m_delegate{nullptr};
    QTableView* m_tableView{nullptr};

    QLabel* m_coordLabel{nullptr};
    QLineEdit* m_formulaBar{nullptr};
    QLineEdit* m_filterInput{nullptr};
    QPushButton* m_addRowButton{nullptr};
    QPushButton* m_removeRowButton{nullptr};
    QPushButton* m_addColButton{nullptr};
    QPushButton* m_removeColButton{nullptr};
    QPushButton* m_openLinkButton{nullptr};
    QPushButton* m_openExternalButton{nullptr};

    QFileSystemWatcher* m_fileWatcher{nullptr};
    QTimer* m_externalChangeTimer{nullptr};

    QString m_filePath;
    qint64 m_lastKnownMtimeMs{0};
    bool m_promptingReload{false};
};
