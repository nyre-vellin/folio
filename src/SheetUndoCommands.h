#pragma once

#include <QString>
#include <QStringList>
#include <QUndoCommand>
#include <QVector>

class SheetModel;

struct SheetCellChange {
    int row{0};
    int col{0};
    QString oldValue;
    QString newValue;
};

class SetCellCommand final : public QUndoCommand
{
public:
    SetCellCommand(SheetModel* model,
                   int row,
                   int col,
                   QString oldValue,
                   QString newValue,
                   const QString& text = QStringLiteral("Edit Cell"));

    void undo() override;
    void redo() override;

private:
    SheetModel* m_model{nullptr};
    int m_row{0};
    int m_col{0};
    QString m_oldValue;
    QString m_newValue;
};

class SetCellsBatchCommand final : public QUndoCommand
{
public:
    SetCellsBatchCommand(SheetModel* model,
                         QVector<SheetCellChange> changes,
                         const QString& text = QStringLiteral("Edit Cells"));

    void undo() override;
    void redo() override;

private:
    SheetModel* m_model{nullptr};
    QVector<SheetCellChange> m_changes;
};

class PasteTsvCommand final : public QUndoCommand
{
public:
    PasteTsvCommand(SheetModel* model,
                    int startRow,
                    int startCol,
                    QVector<QStringList> grid,
                    const QString& text = QStringLiteral("Paste Cells"));

    void undo() override;
    void redo() override;

private:
    SheetModel* m_model{nullptr};
    int m_startRow{0};
    int m_startCol{0};
    QVector<QStringList> m_grid;
    int m_oldRowCount{0};
    int m_oldColCount{0};
    int m_newRowCount{0};
    int m_newColCount{0};
    QVector<SheetCellChange> m_overwrittenCells;
    bool m_initialized{false};
};

class InsertRowCommand final : public QUndoCommand
{
public:
    InsertRowCommand(SheetModel* model,
                     int row,
                     QVector<QString> initialValues = {},
                     const QString& text = QStringLiteral("Insert Row"));

    void undo() override;
    void redo() override;

private:
    SheetModel* m_model{nullptr};
    int m_row{0};
    QVector<QString> m_initialValues;
    QVector<SheetCellChange> m_formulaShifts;
    bool m_createdInitialColumn{false};
    bool m_capturedShifts{false};
};

class RemoveRowCommand final : public QUndoCommand
{
public:
    RemoveRowCommand(SheetModel* model,
                     int row,
                     const QString& text = QStringLiteral("Remove Row"));

    void undo() override;
    void redo() override;

private:
    SheetModel* m_model{nullptr};
    int m_row{0};
    QVector<QString> m_savedRow;
    QVector<SheetCellChange> m_formulaShifts;
    bool m_captured{false};
};

class InsertColumnCommand final : public QUndoCommand
{
public:
    InsertColumnCommand(SheetModel* model,
                        int col,
                        QVector<QString> initialValues = {},
                        const QString& text = QStringLiteral("Insert Column"));

    void undo() override;
    void redo() override;

private:
    SheetModel* m_model{nullptr};
    int m_col{0};
    QVector<QString> m_initialValues;
    QVector<SheetCellChange> m_formulaShifts;
    bool m_createdInitialRow{false};
    bool m_capturedShifts{false};
};

class RemoveColumnCommand final : public QUndoCommand
{
public:
    RemoveColumnCommand(SheetModel* model,
                        int col,
                        const QString& text = QStringLiteral("Remove Column"));

    void undo() override;
    void redo() override;

private:
    SheetModel* m_model{nullptr};
    int m_col{0};
    QVector<QString> m_savedColumn;
    QVector<SheetCellChange> m_formulaShifts;
    bool m_captured{false};
};
