#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

struct SheetData {
    QVector<QVector<QString>> rows;
    QString sheetName{QStringLiteral("Sheet1")};
    QStringList availableSheets;
    int activeSheetIndex{0};
    int columnCount{0};
};

class SheetIO final
{
public:
    SheetIO() = delete;

    [[nodiscard]] static bool isCsvFile(const QString& filePath);
    [[nodiscard]] static bool isXlsxFile(const QString& filePath);
    [[nodiscard]] static bool isSheetFile(const QString& filePath);

    [[nodiscard]] static bool loadSheet(const QString& filePath,
                                        SheetData& outData,
                                        QString* errorOut = nullptr,
                                        int sheetIndex = 0);
    [[nodiscard]] static bool saveSheet(const QString& filePath,
                                        const SheetData& data,
                                        QString* errorOut = nullptr);

    [[nodiscard]] static bool loadCsv(const QString& filePath,
                                      SheetData& outData,
                                      QString* errorOut = nullptr);
    [[nodiscard]] static bool saveCsv(const QString& filePath,
                                      const SheetData& data,
                                      QString* errorOut = nullptr);

    [[nodiscard]] static bool loadXlsx(const QString& filePath,
                                       SheetData& outData,
                                       QString* errorOut = nullptr,
                                       int sheetIndex = 0);
    [[nodiscard]] static bool saveXlsx(const QString& filePath,
                                       const SheetData& data,
                                       QString* errorOut = nullptr);

    [[nodiscard]] static QString extractCsvTextForIndex(const QString& filePath);
    [[nodiscard]] static QString extractXlsxTextForIndex(const QString& filePath);
};
