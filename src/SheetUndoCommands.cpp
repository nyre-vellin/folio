#include "SheetUndoCommands.h"

#include "SheetModel.h"

#include <algorithm>
#include <utility>

SetCellCommand::SetCellCommand(SheetModel* model,
                               int row,
                               int col,
                               QString oldValue,
                               QString newValue,
                               const QString& text)
    : QUndoCommand(text)
    , m_model(model)
    , m_row(row)
    , m_col(col)
    , m_oldValue(std::move(oldValue))
    , m_newValue(std::move(newValue))
{
}

void SetCellCommand::undo()
{
    if (m_model) {
        m_model->applyRawCellDirect(m_row, m_col, m_oldValue);
    }
}

void SetCellCommand::redo()
{
    if (m_model) {
        m_model->applyRawCellDirect(m_row, m_col, m_newValue);
    }
}

SetCellsBatchCommand::SetCellsBatchCommand(SheetModel* model,
                                           QVector<SheetCellChange> changes,
                                           const QString& text)
    : QUndoCommand(text)
    , m_model(model)
    , m_changes(std::move(changes))
{
}

void SetCellsBatchCommand::undo()
{
    if (!m_model || m_changes.isEmpty()) {
        return;
    }

    QVector<SheetCellChange> reverseChanges;
    reverseChanges.reserve(m_changes.size());
    for (const SheetCellChange& ch : m_changes) {
        reverseChanges.append(SheetCellChange{ch.row, ch.col, ch.newValue, ch.oldValue});
    }
    m_model->applyRawCellsBatchDirect(reverseChanges);
}

void SetCellsBatchCommand::redo()
{
    if (!m_model || m_changes.isEmpty()) {
        return;
    }
    m_model->applyRawCellsBatchDirect(m_changes);
}

PasteTsvCommand::PasteTsvCommand(SheetModel* model,
                                 int startRow,
                                 int startCol,
                                 QVector<QStringList> grid,
                                 const QString& text)
    : QUndoCommand(text)
    , m_model(model)
    , m_startRow(startRow)
    , m_startCol(startCol)
    , m_grid(std::move(grid))
{
}

void PasteTsvCommand::undo()
{
    if (!m_model || !m_initialized) {
        return;
    }

    if (!m_overwrittenCells.isEmpty()) {
        QVector<SheetCellChange> restoreChanges;
        restoreChanges.reserve(m_overwrittenCells.size());
        for (const SheetCellChange& ch : m_overwrittenCells) {
            restoreChanges.append(SheetCellChange{ch.row, ch.col, ch.newValue, ch.oldValue});
        }
        m_model->applyRawCellsBatchDirect(restoreChanges);
    }

    if (m_newRowCount > m_oldRowCount) {
        m_model->trimTrailingRowsDirect(m_oldRowCount);
    }
    if (m_newColCount > m_oldColCount) {
        m_model->trimTrailingColumnsDirect(m_oldColCount);
    }
}

void PasteTsvCommand::redo()
{
    if (!m_model || m_grid.isEmpty()) {
        return;
    }

    if (!m_initialized) {
        m_oldRowCount = m_model->rowCount();
        m_oldColCount = m_model->columnCount();

        int pasteCols = 0;
        for (const QStringList& rowVals : m_grid) {
            pasteCols = std::max(pasteCols, static_cast<int>(rowVals.size()));
        }

        m_newRowCount = std::max(m_oldRowCount, m_startRow + static_cast<int>(m_grid.size()));
        m_newColCount = std::max(m_oldColCount, m_startCol + pasteCols);

        m_overwrittenCells.clear();
        for (qsizetype dr = 0; dr < m_grid.size(); ++dr) {
            const QStringList& rowVals = m_grid.at(dr);
            for (qsizetype dc = 0; dc < rowVals.size(); ++dc) {
                const int r = m_startRow + static_cast<int>(dr);
                const int c = m_startCol + static_cast<int>(dc);
                if (r < m_oldRowCount && c < m_oldColCount) {
                    const QString prev = m_model->rawValue(r, c);
                    if (prev != rowVals.at(dc)) {
                        m_overwrittenCells.append(SheetCellChange{r, c, prev, rowVals.at(dc)});
                    }
                }
            }
        }
        m_initialized = true;
    }

    if (m_newColCount > m_model->columnCount()) {
        m_model->expandColumnsDirect(m_newColCount);
    }
    if (m_newRowCount > m_model->rowCount()) {
        m_model->expandRowsDirect(m_newRowCount);
    }

    QVector<SheetCellChange> applyChanges;
    applyChanges.reserve(m_grid.size() * 4);
    for (qsizetype dr = 0; dr < m_grid.size(); ++dr) {
        const QStringList& rowVals = m_grid.at(dr);
        for (qsizetype dc = 0; dc < rowVals.size(); ++dc) {
            const int r = m_startRow + static_cast<int>(dr);
            const int c = m_startCol + static_cast<int>(dc);
            applyChanges.append(SheetCellChange{r, c, m_model->rawValue(r, c), rowVals.at(dc)});
        }
    }
    m_model->applyRawCellsBatchDirect(applyChanges);
}

InsertRowCommand::InsertRowCommand(SheetModel* model,
                                   int row,
                                   QVector<QString> initialValues,
                                   const QString& text)
    : QUndoCommand(text)
    , m_model(model)
    , m_row(row)
    , m_initialValues(std::move(initialValues))
{
}

void InsertRowCommand::undo()
{
    if (!m_model) {
        return;
    }
    m_model->removeRowDirect(m_row, true);
    if (m_createdInitialColumn) {
        m_model->trimTrailingColumnsDirect(0);
    }
}

void InsertRowCommand::redo()
{
    if (!m_model) {
        return;
    }
    m_createdInitialColumn = (m_model->columnCount() == 0);
    m_row = std::clamp(m_row, 0, m_model->rowCount());
    m_model->insertRowDirect(m_row, m_initialValues);
}

RemoveRowCommand::RemoveRowCommand(SheetModel* model, int row, const QString& text)
    : QUndoCommand(text)
    , m_model(model)
    , m_row(row)
{
}

void RemoveRowCommand::undo()
{
    if (!m_model || !m_captured) {
        return;
    }
    m_model->insertRowDirect(m_row, m_savedRow);
}

void RemoveRowCommand::redo()
{
    if (!m_model) {
        return;
    }
    if (!m_captured) {
        m_savedRow = m_model->rowValues(m_row);
        m_captured = true;
    }
    m_model->removeRowDirect(m_row, false);
}

InsertColumnCommand::InsertColumnCommand(SheetModel* model,
                                         int col,
                                         QVector<QString> initialValues,
                                         const QString& text)
    : QUndoCommand(text)
    , m_model(model)
    , m_col(col)
    , m_initialValues(std::move(initialValues))
{
}

void InsertColumnCommand::undo()
{
    if (!m_model) {
        return;
    }
    m_model->removeColumnDirect(m_col, true);
    if (m_createdInitialRow) {
        m_model->trimTrailingRowsDirect(0);
    }
}

void InsertColumnCommand::redo()
{
    if (!m_model) {
        return;
    }
    m_createdInitialRow = (m_model->rowCount() == 0);
    m_col = std::clamp(m_col, 0, m_model->columnCount());
    m_model->insertColumnDirect(m_col, m_initialValues);
}

RemoveColumnCommand::RemoveColumnCommand(SheetModel* model, int col, const QString& text)
    : QUndoCommand(text)
    , m_model(model)
    , m_col(col)
{
}

void RemoveColumnCommand::undo()
{
    if (!m_model || !m_captured) {
        return;
    }
    m_model->insertColumnDirect(m_col, m_savedColumn);
}

void RemoveColumnCommand::redo()
{
    if (!m_model) {
        return;
    }
    if (!m_captured) {
        m_savedColumn = m_model->columnValues(m_col);
        m_captured = true;
    }
    m_model->removeColumnDirect(m_col, false);
}
