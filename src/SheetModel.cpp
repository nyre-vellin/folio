#include "SheetModel.h"

#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cstdint>
#include <utility>

SheetModel::SheetModel(QObject* parent)
    : QAbstractTableModel(parent)
    , m_undoStack(new QUndoStack(this))
{
    connect(m_undoStack, &QUndoStack::cleanChanged, this, [this](bool clean) {
        setModified(!clean);
    });
}

int SheetModel::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_rawCells.size());
}

int SheetModel::columnCount(const QModelIndex& parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return m_colCount;
}

QVariant SheetModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid()) {
        return {};
    }

    const int r = index.row();
    const int c = index.column();
    if (r < 0 || r >= m_rawCells.size() || c < 0 || c >= m_colCount) {
        return {};
    }

    const QString& raw = m_rawCells.at(r).at(c);
    const FormulaEvaluator::EvalResult& eval = m_evaluatedCells.at(r).at(c);

    switch (role) {
    case Qt::DisplayRole: {
        QString target;
        QString label;
        if (parseWikilinkCell(raw, target, label)) {
            return label;
        }
        return eval.displayText;
    }
    case Qt::EditRole:
    case RawValueRole:
        return raw;
    case IsFormulaRole:
        return raw.trimmed().startsWith(QLatin1Char('='));
    case IsErrorRole:
        return eval.isError;
    case IsCheckboxRole: {
        bool checked = false;
        return parseCheckboxCell(raw, checked);
    }
    case CheckboxCheckedRole: {
        bool checked = false;
        return parseCheckboxCell(raw, checked) && checked;
    }
    case WikilinkTargetRole: {
        QString target;
        QString label;
        if (parseWikilinkCell(raw, target, label)) {
            return target;
        }
        return QString{};
    }
    case WikilinkLabelRole: {
        QString target;
        QString label;
        if (parseWikilinkCell(raw, target, label)) {
            return label;
        }
        return QString{};
    }
    case SortValueRole: {
        if (eval.isNumeric && !eval.isError) {
            return eval.numericValue;
        }
        return eval.displayText;
    }
    case Qt::TextAlignmentRole: {
        bool checked = false;
        if (parseCheckboxCell(raw, checked)) {
            return static_cast<int>(Qt::AlignCenter);
        }
        if (eval.isNumeric && !eval.isError) {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    }
    case Qt::ToolTipRole: {
        QString target;
        QString label;
        if (parseWikilinkCell(raw, target, label)) {
            return tr("Ctrl+Click to open note \"%1\"").arg(target);
        }
        if (raw.trimmed().startsWith(QLatin1Char('='))) {
            return QStringLiteral("%1  →  %2").arg(raw, eval.displayText);
        }
        return {};
    }
    default:
        return {};
    }
}

bool SheetModel::setData(const QModelIndex& index, const QVariant& value, int role)
{
    if (!index.isValid() || (role != Qt::EditRole && role != RawValueRole)) {
        return false;
    }

    const int r = index.row();
    const int c = index.column();
    if (r < 0 || r >= m_rawCells.size() || c < 0 || c >= m_colCount) {
        return false;
    }

    const QString oldText = m_rawCells.at(r).at(c);
    const QString newText = value.toString();
    if (oldText == newText) {
        return false;
    }

    m_undoStack->push(new SetCellCommand(
        this,
        r,
        c,
        oldText,
        newText,
        tr("Edit %1").arg(FormulaEvaluator::cellCoordinate(r, c))));
    return true;
}

QVariant SheetModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role != Qt::DisplayRole) {
        return {};
    }

    if (orientation == Qt::Horizontal) {
        return FormulaEvaluator::columnIndexToLetters(section);
    }
    return QString::number(section + 1);
}

Qt::ItemFlags SheetModel::flags(const QModelIndex& index) const
{
    if (!index.isValid()) {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable;
}

void SheetModel::loadFromSheetData(const SheetData& data)
{
    m_undoStack->clear();

    beginResetModel();

    m_sheetName = data.sheetName.isEmpty() ? QStringLiteral("Sheet1") : data.sheetName;
    m_availableSheets = data.availableSheets.isEmpty() ? QStringList{m_sheetName} : data.availableSheets;
    m_activeSheetIndex = std::clamp(data.activeSheetIndex, 0, static_cast<int>(m_availableSheets.size()) - 1);

    m_rawCells = data.rows;
    m_colCount = data.columnCount;

    for (const QVector<QString>& row : m_rawCells) {
        m_colCount = std::max(m_colCount, static_cast<int>(row.size()));
    }

    if (m_rawCells.isEmpty()) {
        m_colCount = std::max(m_colCount, 6);
        m_rawCells.resize(12);
    } else if (m_colCount <= 0) {
        m_colCount = 1;
    }

    for (QVector<QString>& row : m_rawCells) {
        if (row.size() < m_colCount) {
            row.resize(m_colCount);
        }
    }

    m_evaluatedCells.resize(m_rawCells.size());
    for (QVector<FormulaEvaluator::EvalResult>& evalRow : m_evaluatedCells) {
        evalRow.resize(m_colCount);
    }

    recalculateAll(false);
    endResetModel();

    m_undoStack->setClean();
    setModified(false);
}

SheetData SheetModel::toSheetData() const
{
    SheetData out;
    out.rows = m_rawCells;
    out.columnCount = m_colCount;
    out.sheetName = m_sheetName;
    out.availableSheets = m_availableSheets;
    out.activeSheetIndex = m_activeSheetIndex;
    return out;
}

void SheetModel::clear()
{
    m_undoStack->clear();

    beginResetModel();
    m_rawCells.clear();
    m_evaluatedCells.clear();
    m_colCount = 0;
    m_sheetName = QStringLiteral("Sheet1");
    m_availableSheets.clear();
    m_activeSheetIndex = 0;
    endResetModel();

    m_undoStack->setClean();
    setModified(false);
}

QString SheetModel::sheetName() const noexcept
{
    return m_sheetName;
}

QStringList SheetModel::availableSheets() const noexcept
{
    return m_availableSheets;
}

int SheetModel::activeSheetIndex() const noexcept
{
    return m_activeSheetIndex;
}

QString SheetModel::rawValue(int row, int col) const
{
    if (row < 0 || row >= m_rawCells.size() || col < 0 || col >= m_colCount) {
        return {};
    }
    return m_rawCells.at(row).at(col);
}

FormulaEvaluator::EvalResult SheetModel::evaluatedValue(int row, int col) const
{
    if (row < 0 || row >= m_evaluatedCells.size() || col < 0 || col >= m_colCount) {
        return {};
    }
    return m_evaluatedCells.at(row).at(col);
}

QVector<QString> SheetModel::rowValues(int row) const
{
    if (row < 0 || row >= m_rawCells.size()) {
        return {};
    }
    return m_rawCells.at(row);
}

QVector<QString> SheetModel::columnValues(int col) const
{
    QVector<QString> out;
    if (col < 0 || col >= m_colCount) {
        return out;
    }
    out.reserve(m_rawCells.size());
    for (const QVector<QString>& row : m_rawCells) {
        out.append(col < row.size() ? row.at(col) : QString{});
    }
    return out;
}

SheetModel::NumericSelectionStats SheetModel::computeNumericStats(const QModelIndexList& sourceIndexes) const
{
    NumericSelectionStats stats;
    QSet<std::uint64_t> seen;

    for (const QModelIndex& idx : sourceIndexes) {
        if (!idx.isValid()) {
            continue;
        }
        const int r = idx.row();
        const int c = idx.column();
        if (r < 0 || r >= m_evaluatedCells.size() || c < 0 || c >= m_colCount) {
            continue;
        }
        const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(r)) << 32)
            | static_cast<std::uint32_t>(c);
        if (seen.contains(key)) {
            continue;
        }
        seen.insert(key);

        const FormulaEvaluator::EvalResult& eval = m_evaluatedCells.at(r).at(c);
        if (eval.isNumeric && !eval.isBoolean && !eval.isError) {
            stats.sum += eval.numericValue;
            ++stats.numericCount;
        }
    }

    if (stats.numericCount > 0) {
        stats.avg = stats.sum / static_cast<double>(stats.numericCount);
    }
    return stats;
}

QUndoStack* SheetModel::undoStack() const noexcept
{
    return m_undoStack;
}

bool SheetModel::isModified() const noexcept
{
    return m_modified;
}

void SheetModel::setModified(bool modified)
{
    if (m_modified == modified) {
        return;
    }
    m_modified = modified;
    emit modifiedChanged(m_modified);
}

void SheetModel::markClean()
{
    m_undoStack->setClean();
    setModified(false);
}

void SheetModel::setCellsBatch(QVector<SheetCellChange> changes, const QString& undoText)
{
    QVector<SheetCellChange> filtered;
    filtered.reserve(changes.size());
    for (const SheetCellChange& ch : changes) {
        if (ch.row >= 0 && ch.row < rowCount() && ch.col >= 0 && ch.col < columnCount()) {
            const QString current = rawValue(ch.row, ch.col);
            if (current != ch.newValue) {
                filtered.append(SheetCellChange{ch.row, ch.col, current, ch.newValue});
            }
        }
    }
    if (!filtered.isEmpty()) {
        m_undoStack->push(new SetCellsBatchCommand(this, std::move(filtered), undoText));
    }
}

void SheetModel::appendRow()
{
    insertRowAt(rowCount());
}

void SheetModel::appendRowWithValues(const QVector<QString>& values, const QString& undoText)
{
    m_undoStack->push(new InsertRowCommand(this, rowCount(), values, undoText));
}

void SheetModel::insertRowAt(int row)
{
    const int pos = std::clamp(row, 0, rowCount());
    m_undoStack->push(new InsertRowCommand(this, pos, {}, tr("Insert Row")));
}

void SheetModel::removeRowAt(int row)
{
    if (rowCount() <= 1 || row < 0 || row >= rowCount()) {
        return;
    }
    m_undoStack->push(new RemoveRowCommand(this, row, tr("Remove Row")));
}

void SheetModel::appendColumn()
{
    insertColumnAt(columnCount());
}

void SheetModel::insertColumnAt(int col)
{
    const int pos = std::clamp(col, 0, columnCount());
    m_undoStack->push(new InsertColumnCommand(this, pos, {}, tr("Insert Column")));
}

void SheetModel::removeColumnAt(int col)
{
    if (columnCount() <= 1 || col < 0 || col >= columnCount()) {
        return;
    }
    m_undoStack->push(new RemoveColumnCommand(this, col, tr("Remove Column")));
}

void SheetModel::clearCells(const QModelIndexList& sourceIndexes)
{
    QVector<SheetCellChange> changes;
    QSet<std::uint64_t> seen;

    for (const QModelIndex& idx : sourceIndexes) {
        if (!idx.isValid()) {
            continue;
        }
        const int r = idx.row();
        const int c = idx.column();
        if (r < 0 || r >= m_rawCells.size() || c < 0 || c >= m_colCount) {
            continue;
        }
        const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(r)) << 32)
            | static_cast<std::uint32_t>(c);
        if (seen.contains(key)) {
            continue;
        }
        seen.insert(key);

        if (!m_rawCells.at(r).at(c).isEmpty()) {
            changes.append(SheetCellChange{r, c, m_rawCells.at(r).at(c), QString{}});
        }
    }

    if (!changes.isEmpty()) {
        m_undoStack->push(new SetCellsBatchCommand(this, std::move(changes), tr("Clear Cells")));
    }
}

QString SheetModel::exportSelectionToTsv(const QModelIndexList& sourceIndexes) const
{
    if (sourceIndexes.isEmpty()) {
        return {};
    }

    int minRow = rowCount();
    int maxRow = -1;
    int minCol = columnCount();
    int maxCol = -1;

    for (const QModelIndex& idx : sourceIndexes) {
        if (!idx.isValid()) {
            continue;
        }
        minRow = std::min(minRow, idx.row());
        maxRow = std::max(maxRow, idx.row());
        minCol = std::min(minCol, idx.column());
        maxCol = std::max(maxCol, idx.column());
    }

    if (maxRow < minRow || maxCol < minCol) {
        return {};
    }

    QStringList lines;
    lines.reserve(maxRow - minRow + 1);
    for (int r = minRow; r <= maxRow; ++r) {
        QStringList fields;
        fields.reserve(maxCol - minCol + 1);
        for (int c = minCol; c <= maxCol; ++c) {
            QString cell = rawValue(r, c);
            cell.replace(QLatin1Char('\t'), QLatin1Char(' '));
            cell.replace(QLatin1Char('\n'), QLatin1Char(' '));
            cell.replace(QLatin1Char('\r'), QString{});
            fields.append(cell);
        }
        lines.append(fields.join(QLatin1Char('\t')));
    }

    return lines.join(QLatin1Char('\n'));
}

void SheetModel::pasteTsvAt(int startRow, int startCol, const QString& tsvText)
{
    if (tsvText.isEmpty() || startRow < 0 || startCol < 0) {
        return;
    }

    QString normalized = tsvText;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    normalized.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    if (normalized.endsWith(QLatin1Char('\n'))) {
        normalized.chop(1);
    }

    const QStringList lines = normalized.split(QLatin1Char('\n'));
    if (lines.isEmpty()) {
        return;
    }

    QVector<QStringList> grid;
    grid.reserve(lines.size());
    for (const QString& line : lines) {
        grid.append(line.split(QLatin1Char('\t')));
    }

    m_undoStack->push(new PasteTsvCommand(this, startRow, startCol, std::move(grid), tr("Paste Cells")));
}

bool SheetModel::parseCheckboxCell(const QString& raw, bool& outChecked)
{
    const QString trimmed = raw.trimmed();
    if (trimmed == QStringLiteral("[ ]")) {
        outChecked = false;
        return true;
    }
    if (trimmed.compare(QStringLiteral("[x]"), Qt::CaseInsensitive) == 0) {
        outChecked = true;
        return true;
    }
    return false;
}

bool SheetModel::parseWikilinkCell(const QString& raw, QString& outTarget, QString& outLabel)
{
    const QString trimmed = raw.trimmed();
    if (trimmed.size() < 5
        || !trimmed.startsWith(QStringLiteral("[["))
        || !trimmed.endsWith(QStringLiteral("]]"))) {
        return false;
    }

    const QString inner = trimmed.mid(2, trimmed.size() - 4);
    if (inner.contains(QLatin1Char('[')) || inner.contains(QLatin1Char(']'))) {
        return false;
    }

    const qsizetype pipeIdx = inner.indexOf(QLatin1Char('|'));
    if (pipeIdx >= 0) {
        outTarget = inner.left(pipeIdx).trimmed();
        outLabel = inner.mid(pipeIdx + 1).trimmed();
        if (outLabel.isEmpty()) {
            outLabel = outTarget;
        }
    } else {
        outTarget = inner.trimmed();
        outLabel = outTarget;
    }

    return !outTarget.isEmpty();
}

void SheetModel::applyRawCellDirect(int row, int col, const QString& newText)
{
    if (row < 0 || row >= m_rawCells.size() || col < 0 || col >= m_colCount) {
        return;
    }

    if (m_rawCells[row][col] == newText) {
        return;
    }

    m_rawCells[row][col] = newText;
    recalculateAll(true);
    const QModelIndex idx = index(row, col);
    emit dataChanged(idx, idx);
}

void SheetModel::applyRawCellsBatchDirect(const QVector<SheetCellChange>& changes)
{
    if (changes.isEmpty()) {
        return;
    }

    int minRow = rowCount();
    int maxRow = -1;
    int minCol = columnCount();
    int maxCol = -1;
    bool anyChanged = false;

    for (const SheetCellChange& ch : changes) {
        if (ch.row < 0 || ch.row >= m_rawCells.size() || ch.col < 0 || ch.col >= m_colCount) {
            continue;
        }
        if (m_rawCells[ch.row][ch.col] != ch.newValue) {
            m_rawCells[ch.row][ch.col] = ch.newValue;
            anyChanged = true;
            minRow = std::min(minRow, ch.row);
            maxRow = std::max(maxRow, ch.row);
            minCol = std::min(minCol, ch.col);
            maxCol = std::max(maxCol, ch.col);
        }
    }

    if (anyChanged) {
        recalculateAll(true);
        if (maxRow >= minRow && maxCol >= minCol) {
            emit dataChanged(index(minRow, minCol), index(maxRow, maxCol));
        }
    }
}

void SheetModel::insertRowDirect(int row, const QVector<QString>& initialValues)
{
    const int pos = std::clamp(row, 0, rowCount());
    const int cols = std::max(1, m_colCount);

    if (m_colCount == 0) {
        beginInsertColumns(QModelIndex(), 0, cols - 1);
        m_colCount = cols;
        endInsertColumns();
    }

    QVector<QString> newRow(m_colCount);
    const qsizetype copyCount = std::min(newRow.size(), initialValues.size());
    for (qsizetype c = 0; c < copyCount; ++c) {
        newRow[c] = initialValues.at(c);
    }

    beginInsertRows(QModelIndex(), pos, pos);
    m_rawCells.insert(pos, std::move(newRow));
    m_evaluatedCells.insert(pos, QVector<FormulaEvaluator::EvalResult>(m_colCount));
    endInsertRows();

    recalculateAll(true);
}

void SheetModel::removeRowDirect(int row, bool allowEmpty)
{
    if ((!allowEmpty && rowCount() <= 1) || row < 0 || row >= rowCount()) {
        return;
    }

    beginRemoveRows(QModelIndex(), row, row);
    m_rawCells.removeAt(row);
    m_evaluatedCells.removeAt(row);
    endRemoveRows();

    recalculateAll(true);
}

void SheetModel::insertColumnDirect(int col, const QVector<QString>& initialValues)
{
    const int pos = std::clamp(col, 0, columnCount());

    if (rowCount() == 0) {
        beginInsertRows(QModelIndex(), 0, 0);
        m_rawCells.append(QVector<QString>(m_colCount));
        m_evaluatedCells.append(QVector<FormulaEvaluator::EvalResult>(m_colCount));
        endInsertRows();
    }

    beginInsertColumns(QModelIndex(), pos, pos);
    ++m_colCount;
    for (qsizetype r = 0; r < m_rawCells.size(); ++r) {
        const QString val = (r < initialValues.size()) ? initialValues.at(r) : QString{};
        m_rawCells[r].insert(pos, val);
        m_evaluatedCells[r].insert(pos, FormulaEvaluator::EvalResult{});
    }
    endInsertColumns();

    recalculateAll(true);
}

void SheetModel::removeColumnDirect(int col, bool allowEmpty)
{
    if ((!allowEmpty && columnCount() <= 1) || col < 0 || col >= columnCount()) {
        return;
    }

    beginRemoveColumns(QModelIndex(), col, col);
    --m_colCount;
    for (qsizetype r = 0; r < m_rawCells.size(); ++r) {
        m_rawCells[r].removeAt(col);
        m_evaluatedCells[r].removeAt(col);
    }
    endRemoveColumns();

    recalculateAll(true);
}

void SheetModel::expandRowsDirect(int targetRowCount)
{
    if (targetRowCount <= rowCount()) {
        return;
    }
    const int oldRows = rowCount();
    beginInsertRows(QModelIndex(), oldRows, targetRowCount - 1);
    for (int r = oldRows; r < targetRowCount; ++r) {
        m_rawCells.append(QVector<QString>(m_colCount));
        m_evaluatedCells.append(QVector<FormulaEvaluator::EvalResult>(m_colCount));
    }
    endInsertRows();
}

void SheetModel::expandColumnsDirect(int targetColCount)
{
    if (targetColCount <= m_colCount) {
        return;
    }
    const int oldCols = m_colCount;
    beginInsertColumns(QModelIndex(), oldCols, targetColCount - 1);
    m_colCount = targetColCount;
    for (qsizetype r = 0; r < m_rawCells.size(); ++r) {
        m_rawCells[r].resize(m_colCount);
        m_evaluatedCells[r].resize(m_colCount);
    }
    endInsertColumns();
}

void SheetModel::trimTrailingRowsDirect(int targetRowCount)
{
    if (targetRowCount < 0 || targetRowCount >= rowCount()) {
        return;
    }
    beginRemoveRows(QModelIndex(), targetRowCount, rowCount() - 1);
    m_rawCells.resize(targetRowCount);
    m_evaluatedCells.resize(targetRowCount);
    endRemoveRows();
    recalculateAll(true);
}

void SheetModel::trimTrailingColumnsDirect(int targetColCount)
{
    if (targetColCount < 0 || targetColCount >= m_colCount) {
        return;
    }
    beginRemoveColumns(QModelIndex(), targetColCount, m_colCount - 1);
    m_colCount = targetColCount;
    for (qsizetype r = 0; r < m_rawCells.size(); ++r) {
        m_rawCells[r].resize(m_colCount);
        m_evaluatedCells[r].resize(m_colCount);
    }
    endRemoveColumns();
    recalculateAll(true);
}

void SheetModel::recalculateAll(bool emitChanges)
{
    const int rows = rowCount();
    const int cols = columnCount();
    if (rows <= 0 || cols <= 0) {
        return;
    }

    auto lookup = [this](int r, int c) -> QString {
        return rawValue(r, c);
    };

    const QVector<QVector<FormulaEvaluator::EvalResult>> nextGrid =
        FormulaEvaluator::evaluateSheet(rows, cols, lookup);

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const FormulaEvaluator::EvalResult& nextEval = nextGrid.at(r).at(c);
            const FormulaEvaluator::EvalResult& prevEval = m_evaluatedCells[r][c];
            const bool changed = (prevEval.displayText != nextEval.displayText)
                || (prevEval.isError != nextEval.isError)
                || (prevEval.isNumeric != nextEval.isNumeric)
                || (prevEval.isBoolean != nextEval.isBoolean);

            m_evaluatedCells[r][c] = nextEval;
            if (emitChanges && changed) {
                const QModelIndex idx = index(r, c);
                emit dataChanged(idx, idx);
            }
        }
    }
}
