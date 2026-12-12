#include "SheetUndoCommands.h"

#include "FormulaEvaluator.h"
#include "SheetModel.h"

#include <algorithm>
#include <utility>

namespace {

QVector<SheetCellChange> collectFormulaShifts(const SheetModel* model,
                                              int skipRow,
                                              int skipCol,
                                              int rowThreshold,
                                              int rowDelta,
                                              int colThreshold,
                                              int colDelta)
{
    QVector<SheetCellChange> shifts;
    if (!model) {
        return shifts;
    }

    const int rows = model->rowCount();
    const int cols = model->columnCount();
    for (int r = 0; r < rows; ++r) {
        if (r == skipRow) {
            continue;
        }
        for (int c = 0; c < cols; ++c) {
            if (c == skipCol) {
                continue;
            }
            const QString raw = model->rawValue(r, c);
            if (!raw.trimmed().startsWith(QLatin1Char('='))) {
                continue;
            }
            const QString shifted = FormulaEvaluator::shiftFormulaReferences(
                raw, rowThreshold, rowDelta, colThreshold, colDelta);
            if (shifted != raw) {
                shifts.append(SheetCellChange{r, c, raw, shifted});
            }
        }
    }
    return shifts;
}

} // namespace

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
    if (!m_formulaShifts.isEmpty()) {
        QVector<SheetCellChange> restore;
        restore.reserve(m_formulaShifts.size());
        for (const SheetCellChange& ch : m_formulaShifts) {
            restore.append(SheetCellChange{ch.row, ch.col, ch.newValue, ch.oldValue});
        }
        m_model->applyRawCellsBatchDirect(restore);
    }
    if (m_createdInitialColumn) {
        m_model->trimTrailingColumnsDirect(0);
    }
}

void InsertRowCommand::redo()
{
    if (!m_model) {
        return;
    }
    if (!m_capturedShifts) {
        m_createdInitialColumn = (m_model->columnCount() == 0);
        m_row = std::clamp(m_row, 0, m_model->rowCount());
        m_formulaShifts = collectFormulaShifts(m_model, -1, -1, m_row, +1, 0, 0);
        m_capturedShifts = true;
    }

    m_model->insertRowDirect(m_row, m_initialValues);
    if (!m_formulaShifts.isEmpty()) {
        QVector<SheetCellChange> apply;
        apply.reserve(m_formulaShifts.size());
        for (const SheetCellChange& ch : m_formulaShifts) {
            const int destRow = (ch.row >= m_row) ? (ch.row + 1) : ch.row;
            apply.append(SheetCellChange{destRow, ch.col, ch.oldValue, ch.newValue});
        }
        m_model->applyRawCellsBatchDirect(apply);
    }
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
    if (!m_formulaShifts.isEmpty()) {
        QVector<SheetCellChange> restore;
        restore.reserve(m_formulaShifts.size());
        for (const SheetCellChange& ch : m_formulaShifts) {
            restore.append(SheetCellChange{ch.row, ch.col, ch.newValue, ch.oldValue});
        }
        m_model->applyRawCellsBatchDirect(restore);
    }
}

void RemoveRowCommand::redo()
{
    if (!m_model) {
        return;
    }
    if (!m_captured) {
        m_savedRow = m_model->rowValues(m_row);
        m_formulaShifts = collectFormulaShifts(m_model, m_row, -1, m_row, -1, 0, 0);
        m_captured = true;
    }

    m_model->removeRowDirect(m_row, false);
    if (!m_formulaShifts.isEmpty()) {
        QVector<SheetCellChange> apply;
        apply.reserve(m_formulaShifts.size());
        for (const SheetCellChange& ch : m_formulaShifts) {
            const int destRow = (ch.row > m_row) ? (ch.row - 1) : ch.row;
            apply.append(SheetCellChange{destRow, ch.col, ch.oldValue, ch.newValue});
        }
        m_model->applyRawCellsBatchDirect(apply);
    }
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
    if (!m_formulaShifts.isEmpty()) {
        QVector<SheetCellChange> restore;
        restore.reserve(m_formulaShifts.size());
        for (const SheetCellChange& ch : m_formulaShifts) {
            restore.append(SheetCellChange{ch.row, ch.col, ch.newValue, ch.oldValue});
        }
        m_model->applyRawCellsBatchDirect(restore);
    }
    if (m_createdInitialRow) {
        m_model->trimTrailingRowsDirect(0);
    }
}

void InsertColumnCommand::redo()
{
    if (!m_model) {
        return;
    }
    if (!m_capturedShifts) {
        m_createdInitialRow = (m_model->rowCount() == 0);
        m_col = std::clamp(m_col, 0, m_model->columnCount());
        m_formulaShifts = collectFormulaShifts(m_model, -1, -1, 0, 0, m_col, +1);
        m_capturedShifts = true;
    }

    m_model->insertColumnDirect(m_col, m_initialValues);
    if (!m_formulaShifts.isEmpty()) {
        QVector<SheetCellChange> apply;
        apply.reserve(m_formulaShifts.size());
        for (const SheetCellChange& ch : m_formulaShifts) {
            const int destCol = (ch.col >= m_col) ? (ch.col + 1) : ch.col;
            apply.append(SheetCellChange{ch.row, destCol, ch.oldValue, ch.newValue});
        }
        m_model->applyRawCellsBatchDirect(apply);
    }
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
    if (!m_formulaShifts.isEmpty()) {
        QVector<SheetCellChange> restore;
        restore.reserve(m_formulaShifts.size());
        for (const SheetCellChange& ch : m_formulaShifts) {
            restore.append(SheetCellChange{ch.row, ch.col, ch.newValue, ch.oldValue});
        }
        m_model->applyRawCellsBatchDirect(restore);
    }
}

void RemoveColumnCommand::redo()
{
    if (!m_model) {
        return;
    }
    if (!m_captured) {
        m_savedColumn = m_model->columnValues(m_col);
        m_formulaShifts = collectFormulaShifts(m_model, -1, m_col, 0, 0, m_col, -1);
        m_captured = true;
    }

    m_model->removeColumnDirect(m_col, false);
    if (!m_formulaShifts.isEmpty()) {
        QVector<SheetCellChange> apply;
        apply.reserve(m_formulaShifts.size());
        for (const SheetCellChange& ch : m_formulaShifts) {
            const int destCol = (ch.col > m_col) ? (ch.col - 1) : ch.col;
            apply.append(SheetCellChange{ch.row, destCol, ch.oldValue, ch.newValue});
        }
        m_model->applyRawCellsBatchDirect(apply);
    }
}
