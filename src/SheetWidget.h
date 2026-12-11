#pragma once

#include <QString>
#include <QWidget>

class KanbanView;
class SheetCellDelegate;
class SheetModel;

class QButtonGroup;
class QComboBox;
class QEvent;
class QFileSystemWatcher;
class QItemSelection;
class QLabel;
class QLineEdit;
class QModelIndex;
class QPoint;
class QPushButton;
class QSortFilterProxyModel;
class QStackedWidget;
class QTableView;
class QTimer;
class QUndoStack;

class SheetWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit SheetWidget(QWidget* parent = nullptr);

    bool loadFile(const QString& filePath, QString* errorOut = nullptr);
    bool saveFile(QString* errorOut = nullptr);
    void clear();

    void undo();
    void redo();
    [[nodiscard]] bool canUndo() const;
    [[nodiscard]] bool canRedo() const;
    [[nodiscard]] QUndoStack* undoStack() const noexcept;

    void setBoardViewActive(bool boardActive);
    void toggleViewMode();
    [[nodiscard]] bool isBoardViewActive() const noexcept;

    [[nodiscard]] QString currentFilePath() const noexcept;
    [[nodiscard]] bool isModified() const noexcept;
    [[nodiscard]] QString activeCellSummary() const;

signals:
    void modifiedChanged(bool modified);
    void wikilinkActivated(const QString& targetTitle);
    void activeCellChanged(const QString& summary);
    void fileReloadedFromDisk(const QString& filePath);
    void undoAvailabilityChanged();
    void viewModeChanged(bool boardActive);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onCurrentCellChanged(const QModelIndex& current, const QModelIndex& previous);
    void onSelectionChanged(const QItemSelection& selected, const QItemSelection& deselected);
    void onModelDataChanged();
    void onFormulaBarReturnPressed();
    void onFilterTextChanged(const QString& text);
    void onViewToggleClicked(int id);
    void onGroupByColumnChanged(int index);
    void refreshGroupByCombo(bool autoSelectRecommended = false);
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
    QStackedWidget* m_viewStack{nullptr};
    QTableView* m_tableView{nullptr};
    KanbanView* m_kanbanView{nullptr};

    QWidget* m_formulaBarContainer{nullptr};
    QButtonGroup* m_viewModeGroup{nullptr};
    QPushButton* m_tableModeButton{nullptr};
    QPushButton* m_boardModeButton{nullptr};
    QLabel* m_groupByLabel{nullptr};
    QComboBox* m_groupByCombo{nullptr};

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
