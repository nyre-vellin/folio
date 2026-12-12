#pragma once

#include "FormulaEvaluator.h"
#include "SheetIO.h"
#include "SheetUndoCommands.h"

#include <QAbstractTableModel>
#include <QModelIndexList>
#include <QString>
#include <QStringList>
#include <QUndoStack>
#include <QVariant>
#include <QVector>

class SheetModel final : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum CustomRole : int {
        RawValueRole = Qt::UserRole + 1,
        IsFormulaRole = Qt::UserRole + 2,
        IsErrorRole = Qt::UserRole + 3,
        IsCheckboxRole = Qt::UserRole + 4,
        CheckboxCheckedRole = Qt::UserRole + 5,
        WikilinkTargetRole = Qt::UserRole + 6,
        WikilinkLabelRole = Qt::UserRole + 7,
        SortValueRole = Qt::UserRole + 8
    };

    struct NumericSelectionStats {
        int numericCount{0};
        double sum{0.0};
        double avg{0.0};
    };

    explicit SheetModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;

    void loadFromSheetData(const SheetData& data);
    [[nodiscard]] SheetData toSheetData() const;
    void clear();

    [[nodiscard]] QString sheetName() const noexcept;
    [[nodiscard]] QStringList availableSheets() const noexcept;
    [[nodiscard]] int activeSheetIndex() const noexcept;

    [[nodiscard]] QString rawValue(int row, int col) const;
    [[nodiscard]] FormulaEvaluator::EvalResult evaluatedValue(int row, int col) const;
    [[nodiscard]] QVector<QString> rowValues(int row) const;
    [[nodiscard]] QVector<QString> columnValues(int col) const;
    [[nodiscard]] NumericSelectionStats computeNumericStats(const QModelIndexList& sourceIndexes) const;

    [[nodiscard]] QUndoStack* undoStack() const noexcept;
    [[nodiscard]] bool isModified() const noexcept;
    void setModified(bool modified);
    void markClean();

    void setCellsBatch(QVector<SheetCellChange> changes, const QString& undoText = QStringLiteral("Edit Item"));

    void appendRow();
    void appendRowWithValues(const QVector<QString>& values, const QString& undoText = QStringLiteral("Add Row"));
    void insertRowAt(int row);
    void removeRowAt(int row);

    void appendColumn();
    void insertColumnAt(int col);
    void removeColumnAt(int col);

    void clearCells(const QModelIndexList& sourceIndexes);
    [[nodiscard]] QString exportSelectionToTsv(const QModelIndexList& sourceIndexes) const;
    void pasteTsvAt(int startRow, int startCol, const QString& tsvText);

    [[nodiscard]] static bool parseCheckboxCell(const QString& raw, bool& outChecked);
    [[nodiscard]] static bool parseWikilinkCell(const QString& raw, QString& outTarget, QString& outLabel);

signals:
    void modifiedChanged(bool modified);

private:
    friend class SetCellCommand;
    friend class SetCellsBatchCommand;
    friend class PasteTsvCommand;
    friend class InsertRowCommand;
    friend class RemoveRowCommand;
    friend class InsertColumnCommand;
    friend class RemoveColumnCommand;

    void applyRawCellDirect(int row, int col, const QString& newText);
    void applyRawCellsBatchDirect(const QVector<SheetCellChange>& changes);
    void insertRowDirect(int row, const QVector<QString>& initialValues);
    void removeRowDirect(int row, bool allowEmpty);
    void insertColumnDirect(int col, const QVector<QString>& initialValues);
    void removeColumnDirect(int col, bool allowEmpty);
    void expandRowsDirect(int targetRowCount);
    void expandColumnsDirect(int targetColCount);
    void trimTrailingRowsDirect(int targetRowCount);
    void trimTrailingColumnsDirect(int targetColCount);

    void recalculateAll(bool emitChanges);

    QUndoStack* m_undoStack{nullptr};
    QVector<QVector<QString>> m_rawCells;
    QVector<QVector<FormulaEvaluator::EvalResult>> m_evaluatedCells;
    int m_colCount{0};
    QString m_sheetName{QStringLiteral("Sheet1")};
    QStringList m_availableSheets;
    int m_activeSheetIndex{0};
    bool m_modified{false};
};
