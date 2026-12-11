#include "SheetIO.h"

#include "FormulaEvaluator.h"

#include <OpenXLSX.hpp>

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QSaveFile>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <string>

namespace {

bool isPureInteger(const QString& trimmed, qint64& outValue)
{
    if (trimmed.isEmpty()) {
        return false;
    }

    // Preserve strings with leading zeros (e.g., ZIP codes "02138") as text.
    const QString unsignedPart = (trimmed.startsWith(QLatin1Char('-')) || trimmed.startsWith(QLatin1Char('+')))
        ? trimmed.mid(1)
        : trimmed;
    if (unsignedPart.size() > 1 && unsignedPart.startsWith(QLatin1Char('0'))) {
        return false;
    }

    bool ok = false;
    const qint64 val = trimmed.toLongLong(&ok);
    if (!ok) {
        return false;
    }
    outValue = val;
    return true;
}

bool isPureDouble(const QString& trimmed, double& outValue)
{
    if (trimmed.isEmpty()) {
        return false;
    }
    bool ok = false;
    const double val = trimmed.toDouble(&ok);
    if (!ok || !std::isfinite(val)) {
        return false;
    }
    outValue = val;
    return true;
}

QString formatCsvField(const QString& field)
{
    const bool needsQuotes = field.contains(QLatin1Char(','))
        || field.contains(QLatin1Char('"'))
        || field.contains(QLatin1Char('\n'))
        || field.contains(QLatin1Char('\r'));

    if (!needsQuotes) {
        return field;
    }

    QString escaped = field;
    escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

void normalizeSheetData(SheetData& data)
{
    int maxCols = data.columnCount;
    for (const QVector<QString>& row : data.rows) {
        maxCols = std::max(maxCols, static_cast<int>(row.size()));
    }

    if (data.rows.isEmpty()) {
        maxCols = std::max(maxCols, 6);
        data.rows.resize(12);
    } else if (maxCols == 0) {
        maxCols = 1;
    }

    for (QVector<QString>& row : data.rows) {
        if (row.size() < maxCols) {
            row.resize(maxCols);
        }
    }
    data.columnCount = maxCols;
}

} // namespace

bool SheetIO::isCsvFile(const QString& filePath)
{
    return filePath.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive);
}

bool SheetIO::isXlsxFile(const QString& filePath)
{
    return filePath.endsWith(QStringLiteral(".xlsx"), Qt::CaseInsensitive);
}

bool SheetIO::isSheetFile(const QString& filePath)
{
    return isCsvFile(filePath) || isXlsxFile(filePath);
}

bool SheetIO::loadSheet(const QString& filePath, SheetData& outData, QString* errorOut)
{
    if (isCsvFile(filePath)) {
        return loadCsv(filePath, outData, errorOut);
    }
    if (isXlsxFile(filePath)) {
        return loadXlsx(filePath, outData, errorOut);
    }
    if (errorOut) {
        *errorOut = QObject::tr("Unsupported sheet format: \"%1\".").arg(filePath);
    }
    return false;
}

bool SheetIO::saveSheet(const QString& filePath, const SheetData& data, QString* errorOut)
{
    if (isCsvFile(filePath)) {
        return saveCsv(filePath, data, errorOut);
    }
    if (isXlsxFile(filePath)) {
        return saveXlsx(filePath, data, errorOut);
    }
    if (errorOut) {
        *errorOut = QObject::tr("Unsupported sheet format: \"%1\".").arg(filePath);
    }
    return false;
}

bool SheetIO::loadCsv(const QString& filePath, SheetData& outData, QString* errorOut)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut) {
            *errorOut = QObject::tr("Failed to open \"%1\": %2").arg(filePath, file.errorString());
        }
        return false;
    }

    QByteArray rawBytes = file.readAll();
    file.close();

    // Strip optional UTF-8 BOM emitted by spreadsheet tools.
    if (rawBytes.size() >= 3
        && static_cast<unsigned char>(rawBytes[0]) == 0xEF
        && static_cast<unsigned char>(rawBytes[1]) == 0xBB
        && static_cast<unsigned char>(rawBytes[2]) == 0xBF) {
        rawBytes.remove(0, 3);
    }

    const QString text = QString::fromUtf8(rawBytes);

    outData = SheetData{};
    outData.sheetName = QFileInfo(filePath).completeBaseName();

    if (text.isEmpty()) {
        normalizeSheetData(outData);
        return true;
    }

    // RFC 4180 compliant state machine parser.
    QVector<QString> currentRow;
    QString currentField;
    bool inQuotes = false;
    bool fieldStarted = false;

    const qsizetype len = text.size();
    for (qsizetype i = 0; i < len; ++i) {
        const QChar ch = text.at(i);

        if (inQuotes) {
            if (ch == QLatin1Char('"')) {
                if (i + 1 < len && text.at(i + 1) == QLatin1Char('"')) {
                    currentField.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                currentField.append(ch);
            }
            continue;
        }

        if (ch == QLatin1Char('"') && !fieldStarted) {
            inQuotes = true;
            fieldStarted = true;
            continue;
        }

        if (ch == QLatin1Char(',')) {
            currentRow.append(std::move(currentField));
            currentField.clear();
            fieldStarted = false;
            continue;
        }

        if (ch == QLatin1Char('\r') || ch == QLatin1Char('\n')) {
            if (ch == QLatin1Char('\r') && i + 1 < len && text.at(i + 1) == QLatin1Char('\n')) {
                ++i;
            }
            currentRow.append(std::move(currentField));
            currentField.clear();
            fieldStarted = false;
            outData.rows.append(std::move(currentRow));
            currentRow.clear();
            continue;
        }

        currentField.append(ch);
        fieldStarted = true;
    }

    if (fieldStarted || !currentRow.isEmpty()) {
        currentRow.append(std::move(currentField));
        outData.rows.append(std::move(currentRow));
    }

    normalizeSheetData(outData);
    return true;
}

bool SheetIO::saveCsv(const QString& filePath, const SheetData& data, QString* errorOut)
{
    QString output;
    output.reserve(data.rows.size() * std::max(1, data.columnCount) * 16);

    for (qsizetype r = 0; r < data.rows.size(); ++r) {
        const QVector<QString>& row = data.rows.at(r);
        const int cols = std::max(data.columnCount, static_cast<int>(row.size()));
        for (int c = 0; c < cols; ++c) {
            if (c > 0) {
                output.append(QLatin1Char(','));
            }
            const QString cell = (c < row.size()) ? row.at(c) : QString{};
            output.append(formatCsvField(cell));
        }
        output.append(QLatin1Char('\n'));
    }

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QObject::tr("Failed to open \"%1\" for writing: %2")
                            .arg(filePath, file.errorString());
        }
        return false;
    }

    const QByteArray utf8 = output.toUtf8();
    if (file.write(utf8) != utf8.size() || !file.commit()) {
        if (errorOut) {
            *errorOut = QObject::tr("Failed to save \"%1\": %2").arg(filePath, file.errorString());
        }
        return false;
    }

    return true;
}

bool SheetIO::loadXlsx(const QString& filePath, SheetData& outData, QString* errorOut)
{
    outData = SheetData{};

    try {
        OpenXLSX::XLDocument doc;
        doc.open(filePath.toStdString());

        const auto sheetNames = doc.workbook().worksheetNames();
        if (sheetNames.empty()) {
            doc.close();
            normalizeSheetData(outData);
            return true;
        }

        const std::string activeName = sheetNames.front();
        outData.sheetName = QString::fromStdString(activeName);

        auto wks = doc.workbook().worksheet(activeName);
        const std::uint32_t rowCount = wks.rowCount();
        const std::uint16_t colCount = wks.columnCount();

        if (rowCount > 0 && colCount > 0) {
            outData.rows.resize(static_cast<qsizetype>(rowCount));
            outData.columnCount = static_cast<int>(colCount);

            for (std::uint32_t r = 1; r <= rowCount; ++r) {
                QVector<QString>& destRow = outData.rows[static_cast<qsizetype>(r - 1)];
                destRow.resize(static_cast<qsizetype>(colCount));

                for (std::uint16_t c = 1; c <= colCount; ++c) {
                    const auto cell = wks.cell(r, c);
                    QString text;

                    if (cell.hasFormula()) {
                        const std::string formula = cell.formula().get();
                        if (!formula.empty()) {
                            text = QString::fromStdString(formula);
                            if (!text.startsWith(QLatin1Char('='))) {
                                text.prepend(QLatin1Char('='));
                            }
                        }
                    }

                    if (text.isEmpty()) {
                        const auto& val = cell.value();
                        switch (val.type()) {
                        case OpenXLSX::XLValueType::Integer:
                            text = QString::number(val.get<std::int64_t>());
                            break;
                        case OpenXLSX::XLValueType::Float:
                            text = FormulaEvaluator::formatNumber(val.get<double>());
                            break;
                        case OpenXLSX::XLValueType::Boolean:
                            text = val.get<bool>() ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
                            break;
                        case OpenXLSX::XLValueType::String:
                            text = QString::fromStdString(val.get<std::string>());
                            break;
                        case OpenXLSX::XLValueType::Empty:
                        case OpenXLSX::XLValueType::Error:
                        default:
                            break;
                        }
                    }

                    destRow[static_cast<qsizetype>(c - 1)] = std::move(text);
                }
            }
        }

        doc.close();
        normalizeSheetData(outData);
        return true;
    } catch (const std::exception& ex) {
        if (errorOut) {
            *errorOut = QObject::tr("Failed to load XLSX \"%1\": %2")
                            .arg(filePath, QString::fromUtf8(ex.what()));
        }
        return false;
    }
}

bool SheetIO::saveXlsx(const QString& filePath, const SheetData& data, QString* errorOut)
{
    const QFileInfo targetInfo(filePath);
    const QDir parentDir = targetInfo.absoluteDir();
    if (!parentDir.exists() && !QDir().mkpath(parentDir.absolutePath())) {
        if (errorOut) {
            *errorOut = QObject::tr("Could not create parent directory for \"%1\".").arg(filePath);
        }
        return false;
    }

    const QString tempPath = parentDir.filePath(
        QStringLiteral(".%1.%2.tmp.xlsx")
            .arg(targetInfo.fileName())
            .arg(QCoreApplication::applicationPid()));

    if (QFile::exists(tempPath)) {
        QFile::remove(tempPath);
    }

    auto lookup = [&data](int r, int c) -> QString {
        if (r < 0 || r >= data.rows.size()) {
            return {};
        }
        const QVector<QString>& row = data.rows.at(r);
        if (c < 0 || c >= row.size()) {
            return {};
        }
        return row.at(c);
    };

    try {
        OpenXLSX::XLDocument doc;
        doc.create(tempPath.toStdString());

        const auto sheetNames = doc.workbook().worksheetNames();
        auto wks = doc.workbook().worksheet(sheetNames.front());

        QString safeSheetName = data.sheetName.trimmed();
        for (const QChar bad : QStringLiteral("\\/?*[]:")) {
            safeSheetName.remove(bad);
        }
        if (safeSheetName.size() > 31) {
            safeSheetName = safeSheetName.left(31);
        }
        if (!safeSheetName.isEmpty() && safeSheetName.toStdString() != sheetNames.front()) {
            wks.setName(safeSheetName.toStdString());
        }

        for (qsizetype r = 0; r < data.rows.size(); ++r) {
            const QVector<QString>& row = data.rows.at(r);
            for (qsizetype c = 0; c < row.size(); ++c) {
                const QString& raw = row.at(c);
                if (raw.isEmpty()) {
                    continue;
                }

                auto cell = wks.cell(
                    static_cast<std::uint32_t>(r + 1),
                    static_cast<std::uint16_t>(c + 1));

                const QString trimmed = raw.trimmed();
                if (trimmed.startsWith(QLatin1Char('='))) {
                    const QString expr = trimmed.mid(1).trimmed();
                    if (!expr.isEmpty()) {
                        // Store evaluated numeric value as cached result, then attach standard OOXML formula.
                        const FormulaEvaluator::EvalResult eval = FormulaEvaluator::evaluateCell(
                            static_cast<int>(r),
                            static_cast<int>(c),
                            lookup);
                        if (eval.isNumeric && !eval.isError) {
                            cell.value() = eval.numericValue;
                        }
                        cell.formula().set(expr.toStdString());
                    }
                    continue;
                }

                qint64 intVal = 0;
                double dblVal = 0.0;
                if (isPureInteger(trimmed, intVal)) {
                    cell.value() = static_cast<std::int64_t>(intVal);
                } else if (isPureDouble(trimmed, dblVal)) {
                    cell.value() = dblVal;
                } else {
                    cell.value() = raw.toStdString();
                }
            }
        }

        doc.save();
        doc.close();
    } catch (const std::exception& ex) {
        QFile::remove(tempPath);
        if (errorOut) {
            *errorOut = QObject::tr("Failed to write XLSX \"%1\": %2")
                            .arg(filePath, QString::fromUtf8(ex.what()));
        }
        return false;
    }

    // Atomic same-directory rename on POSIX (Fedora Linux).
    const QByteArray srcUtf8 = tempPath.toUtf8();
    const QByteArray dstUtf8 = filePath.toUtf8();
    if (std::rename(srcUtf8.constData(), dstUtf8.constData()) != 0) {
        QFile::remove(tempPath);
        if (errorOut) {
            *errorOut = QObject::tr("Failed to atomically replace \"%1\".").arg(filePath);
        }
        return false;
    }

    return true;
}

QString SheetIO::extractCsvTextForIndex(const QString& filePath)
{
    SheetData data;
    if (!loadCsv(filePath, data)) {
        return {};
    }

    QStringList lines;
    lines.reserve(data.rows.size());
    for (const QVector<QString>& row : data.rows) {
        QStringList nonEmpty;
        for (const QString& cell : row) {
            const QString trimmed = cell.trimmed();
            if (!trimmed.isEmpty()) {
                nonEmpty.append(trimmed);
            }
        }
        if (!nonEmpty.isEmpty()) {
            lines.append(nonEmpty.join(QStringLiteral(" | ")));
        }
    }
    return lines.join(QLatin1Char('\n'));
}
