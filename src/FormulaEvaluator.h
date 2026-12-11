#pragma once

#include <QString>
#include <QStringView>

#include <functional>

class FormulaEvaluator final
{
public:
    struct EvalResult {
        QString displayText;
        double numericValue{0.0};
        bool isNumeric{false};
        bool isError{false};
    };

    using CellLookup = std::function<QString(int row, int col)>;

    FormulaEvaluator() = delete;

    [[nodiscard]] static EvalResult evaluateCell(int row, int col, const CellLookup& lookup);
    [[nodiscard]] static EvalResult evaluateExpression(const QString& formulaText,
                                                       int originRow,
                                                       int originCol,
                                                       const CellLookup& lookup);

    [[nodiscard]] static QString columnIndexToLetters(int col);
    [[nodiscard]] static QString cellCoordinate(int row, int col);
    [[nodiscard]] static bool parseCellReference(QStringView ref, int& outRow, int& outCol);
    [[nodiscard]] static QString formatNumber(double value);
};
