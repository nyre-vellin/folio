#pragma once

#include <QString>
#include <QStringView>
#include <QVector>

#include <functional>

class FormulaEvaluator final
{
public:
    struct EvalResult {
        QString displayText;
        double numericValue{0.0};
        bool isNumeric{false};
        bool isBoolean{false};
        bool isError{false};
    };

    using CellLookup = std::function<QString(int row, int col)>;

    FormulaEvaluator() = delete;

    [[nodiscard]] static EvalResult evaluateCell(int row, int col, const CellLookup& lookup);
    [[nodiscard]] static EvalResult evaluateExpression(const QString& formulaText,
                                                       int originRow,
                                                       int originCol,
                                                       const CellLookup& lookup);

    // Evaluates the entire sheet in one memoized pass for O(N) performance on chained formulas.
    [[nodiscard]] static QVector<QVector<EvalResult>> evaluateSheet(int rows,
                                                                    int cols,
                                                                    const CellLookup& lookup);

    // Shifts cell references inside a formula when a row or column is inserted (+1) or removed (-1).
    [[nodiscard]] static QString shiftFormulaReferences(const QString& formulaText,
                                                        int rowThreshold,
                                                        int rowDelta,
                                                        int colThreshold,
                                                        int colDelta);

    [[nodiscard]] static QString columnIndexToLetters(int col);
    [[nodiscard]] static QString cellCoordinate(int row, int col);
    [[nodiscard]] static bool parseCellReference(QStringView ref, int& outRow, int& outCol);
    [[nodiscard]] static QString formatNumber(double value);
};
