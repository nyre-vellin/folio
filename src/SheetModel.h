#pragma once

#include "FormulaEvaluator.h"
#include "SheetIO.h"

#include <QAbstractTableModel>
#include <QModelIndexList>
#include <QString>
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

    explicit SheetModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] bool setData(const QModelIndex& index, const QVariant& value, int role = Qt::EditRole) override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;

    void loadFromSheetData(const SheetData& data);
    [[nodiscard]] SheetData toSheetData() const;
    void clear();

    [[nodiscard]] QString rawValue(int row, int col) const;
    [[nodiscard]] bool isModified() const noexcept;
    void setModified(bool modified);

    void appendRow();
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
    void recalculateAll(bool emitChanges);

    QVector<QVector<QString>> m_rawCells;
    QVector<QVector<FormulaEvaluator::EvalResult>> m_evaluatedCells;
    int m_colCount{0};
    QString m_sheetName{QStringLiteral("Sheet1")};
    bool m_modified{false};
};
