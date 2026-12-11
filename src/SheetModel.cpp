#include "SheetModel.h"

#include <QStringList>

#include <algorithm>

SheetModel::SheetModel(QObject* parent)
    : QAbstractTableModel(parent)
{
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

    const QString newText = value.toString();
    if (m_rawCells[r][c] == newText) {
        return false;
    }

    m_rawCells[r][c] = newText;
    recalculateAll(true);
    emit dataChanged(index, index);
    setModified(true);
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
    beginResetModel();

    m_sheetName = data.sheetName.isEmpty() ? QStringLiteral("Sheet1") : data.sheetName;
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

    setModified(false);
}

SheetData SheetModel::toSheetData() const
{
    SheetData out;
    out.rows = m_rawCells;
    out.columnCount = m_colCount;
    out.sheetName = m_sheetName;
    return out;
}

void SheetModel::clear()
{
    beginResetModel();
    m_rawCells.clear();
    m_evaluatedCells.clear();
    m_colCount = 0;
    m_sheetName = QStringLiteral("Sheet1");
    endResetModel();
    setModified(false);
}

QString SheetModel::rawValue(int row, int col) const
{
    if (row < 0 || row >= m_rawCells.size() || col < 0 || col >= m_colCount) {
        return {};
    }
    return m_rawCells.at(row).at(col);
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

void SheetModel::appendRow()
{
    insertRowAt(rowCount());
}

void SheetModel::insertRowAt(int row)
{
    const int pos = std::clamp(row, 0, rowCount());
    const int cols = std::max(1, m_colCount);

    if (m_colCount == 0) {
        beginInsertColumns(QModelIndex(), 0, cols - 1);
        m_colCount = cols;
        endInsertColumns();
    }

    beginInsertRows(QModelIndex(), pos, pos);
    m_rawCells.insert(pos, QVector<QString>(m_colCount));
    m_evaluatedCells.insert(pos, QVector<FormulaEvaluator::EvalResult>(m_colCount));
    endInsertRows();

    recalculateAll(true);
    setModified(true);
}

void SheetModel::removeRowAt(int row)
{
    if (rowCount() <= 1 || row < 0 || row >= rowCount()) {
        return;
    }

    beginRemoveRows(QModelIndex(), row, row);
    m_rawCells.removeAt(row);
    m_evaluatedCells.removeAt(row);
    endRemoveRows();

    recalculateAll(true);
    setModified(true);
}

void SheetModel::appendColumn()
{
    insertColumnAt(columnCount());
}

void SheetModel::insertColumnAt(int col)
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
        m_rawCells[r].insert(pos, QString{});
        m_evaluatedCells[r].insert(pos, FormulaEvaluator::EvalResult{});
    }
    endInsertColumns();

    recalculateAll(true);
    setModified(true);
}

void SheetModel::removeColumnAt(int col)
{
    if (columnCount() <= 1 || col < 0 || col >= columnCount()) {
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
    setModified(true);
}

void SheetModel::clearCells(const QModelIndexList& sourceIndexes)
{
    bool anyChanged = false;
    for (const QModelIndex& idx : sourceIndexes) {
        if (!idx.isValid()) {
            continue;
        }
        const int r = idx.row();
        const int c = idx.column();
        if (r >= 0 && r < m_rawCells.size() && c >= 0 && c < m_colCount) {
            if (!m_rawCells[r][c].isEmpty()) {
                m_rawCells[r][c].clear();
                anyChanged = true;
            }
        }
    }

    if (anyChanged) {
        recalculateAll(true);
        if (rowCount() > 0 && columnCount() > 0) {
            emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
        }
        setModified(true);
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
    int pasteCols = 0;
    for (const QString& line : lines) {
        const QStringList cols = line.split(QLatin1Char('\t'));
        pasteCols = std::max(pasteCols, static_cast<int>(cols.size()));
        grid.append(cols);
    }

    const int neededRows = startRow + static_cast<int>(grid.size());
    const int neededCols = startCol + pasteCols;

    if (neededCols > m_colCount) {
        const int oldCols = m_colCount;
        beginInsertColumns(QModelIndex(), oldCols, neededCols - 1);
        m_colCount = neededCols;
        for (qsizetype r = 0; r < m_rawCells.size(); ++r) {
            m_rawCells[r].resize(m_colCount);
            m_evaluatedCells[r].resize(m_colCount);
        }
        endInsertColumns();
    }

    if (neededRows > rowCount()) {
        const int oldRows = rowCount();
        beginInsertRows(QModelIndex(), oldRows, neededRows - 1);
        for (int r = oldRows; r < neededRows; ++r) {
            m_rawCells.append(QVector<QString>(m_colCount));
            m_evaluatedCells.append(QVector<FormulaEvaluator::EvalResult>(m_colCount));
        }
        endInsertRows();
    }

    bool anyChanged = false;
    for (qsizetype dr = 0; dr < grid.size(); ++dr) {
        const QStringList& rowVals = grid.at(dr);
        for (qsizetype dc = 0; dc < rowVals.size(); ++dc) {
            const int r = startRow + static_cast<int>(dr);
            const int c = startCol + static_cast<int>(dc);
            if (m_rawCells[r][c] != rowVals.at(dc)) {
                m_rawCells[r][c] = rowVals.at(dc);
                anyChanged = true;
            }
        }
    }

    if (anyChanged) {
        recalculateAll(true);
        emit dataChanged(
            index(startRow, startCol),
            index(neededRows - 1, neededCols - 1));
        setModified(true);
    }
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

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const FormulaEvaluator::EvalResult nextEval = FormulaEvaluator::evaluateCell(r, c, lookup);
            const FormulaEvaluator::EvalResult& prevEval = m_evaluatedCells[r][c];
            const bool changed = (prevEval.displayText != nextEval.displayText)
                || (prevEval.isError != nextEval.isError)
                || (prevEval.isNumeric != nextEval.isNumeric);

            m_evaluatedCells[r][c] = nextEval;
            if (emitChanges && changed) {
                const QModelIndex idx = index(r, c);
                emit dataChanged(idx, idx);
            }
        }
    }
}
