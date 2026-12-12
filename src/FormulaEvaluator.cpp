#include "FormulaEvaluator.h"

#include <QChar>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

constexpr int kMaxRecursionDepth = 64;
constexpr int kMaxRangeCellCount = 100000;

std::uint64_t makeCellKey(int row, int col) noexcept
{
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(row)) << 32)
        | static_cast<std::uint32_t>(col);
}

FormulaEvaluator::EvalResult makeError(const QString& code)
{
    FormulaEvaluator::EvalResult res;
    res.displayText = code;
    res.isError = true;
    return res;
}

FormulaEvaluator::EvalResult makeNumber(double val)
{
    if (!std::isfinite(val)) {
        return makeError(QStringLiteral("#ERR!"));
    }
    if (val == 0.0) {
        val = 0.0;
    }
    FormulaEvaluator::EvalResult res;
    res.numericValue = val;
    res.isNumeric = true;
    res.displayText = FormulaEvaluator::formatNumber(val);
    return res;
}

FormulaEvaluator::EvalResult makeBool(bool b)
{
    FormulaEvaluator::EvalResult res;
    res.numericValue = b ? 1.0 : 0.0;
    res.isNumeric = true;
    res.isBoolean = true;
    res.displayText = b ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
    return res;
}

FormulaEvaluator::EvalResult makeText(const QString& text)
{
    FormulaEvaluator::EvalResult res;
    res.displayText = text;
    return res;
}

bool toNumericValue(const FormulaEvaluator::EvalResult& res, double& outVal)
{
    if (res.isError) {
        return false;
    }
    if (res.isNumeric) {
        outVal = res.numericValue;
        return true;
    }
    if (res.displayText.trimmed().isEmpty()) {
        outVal = 0.0;
        return true;
    }
    return false;
}

bool toBoolValue(const FormulaEvaluator::EvalResult& res, bool& outBool)
{
    if (res.isError) {
        return false;
    }
    if (res.isBoolean || res.isNumeric) {
        outBool = (std::abs(res.numericValue) > 1e-12);
        return true;
    }
    const QString low = res.displayText.trimmed().toLower();
    if (low == QStringLiteral("true")) {
        outBool = true;
        return true;
    }
    if (low == QStringLiteral("false") || low.isEmpty()) {
        outBool = false;
        return true;
    }
    return false;
}

struct EvalContext {
    const FormulaEvaluator::CellLookup& lookup;
    std::unordered_set<std::uint64_t> activeStack;
    std::unordered_map<std::uint64_t, FormulaEvaluator::EvalResult> memo;
    int depth{0};
};

FormulaEvaluator::EvalResult evalCellInternal(int row, int col, EvalContext& ctx);

class Parser final
{
public:
    Parser(QString expr, EvalContext& ctx)
        : m_expr(std::move(expr))
        , m_ctx(ctx)
    {
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parse()
    {
        skipWhitespace();
        if (atEnd()) {
            return makeError(QStringLiteral("#ERR!"));
        }

        const FormulaEvaluator::EvalResult res = parseComparison();
        if (res.isError) {
            return res;
        }

        skipWhitespace();
        if (!atEnd()) {
            return makeError(QStringLiteral("#ERR!"));
        }
        return res;
    }

private:
    [[nodiscard]] bool atEnd() const noexcept { return m_pos >= m_expr.size(); }

    [[nodiscard]] QChar peek(qsizetype offset = 0) const noexcept
    {
        const qsizetype idx = m_pos + offset;
        return (idx >= 0 && idx < m_expr.size()) ? m_expr.at(idx) : QChar();
    }

    void skipWhitespace() noexcept
    {
        while (!atEnd() && m_expr.at(m_pos).isSpace()) {
            ++m_pos;
        }
    }

    bool consumeChar(QChar expected) noexcept
    {
        skipWhitespace();
        if (!atEnd() && m_expr.at(m_pos) == expected) {
            ++m_pos;
            return true;
        }
        return false;
    }

    void skipBalancedArgument()
    {
        int parenDepth = 0;
        bool inString = false;
        while (!atEnd()) {
            const QChar ch = peek();
            if (inString) {
                ++m_pos;
                if (ch == QLatin1Char('"')) {
                    if (peek() == QLatin1Char('"')) {
                        ++m_pos;
                    } else {
                        inString = false;
                    }
                }
                continue;
            }
            if (ch == QLatin1Char('"')) {
                inString = true;
                ++m_pos;
                continue;
            }
            if (ch == QLatin1Char('(')) {
                ++parenDepth;
                ++m_pos;
                continue;
            }
            if (ch == QLatin1Char(')')) {
                if (parenDepth == 0) {
                    return;
                }
                --parenDepth;
                ++m_pos;
                continue;
            }
            if (ch == QLatin1Char(',') && parenDepth == 0) {
                return;
            }
            ++m_pos;
        }
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseComparison()
    {
        FormulaEvaluator::EvalResult left = parseConcat();
        if (left.isError) {
            return left;
        }

        while (true) {
            skipWhitespace();
            if (atEnd()) {
                break;
            }

            QString op;
            if (peek() == QLatin1Char('<') && peek(1) == QLatin1Char('>')) {
                op = QStringLiteral("<>");
                m_pos += 2;
            } else if (peek() == QLatin1Char('!') && peek(1) == QLatin1Char('=')) {
                op = QStringLiteral("<>");
                m_pos += 2;
            } else if (peek() == QLatin1Char('<') && peek(1) == QLatin1Char('=')) {
                op = QStringLiteral("<=");
                m_pos += 2;
            } else if (peek() == QLatin1Char('>') && peek(1) == QLatin1Char('=')) {
                op = QStringLiteral(">=");
                m_pos += 2;
            } else if (peek() == QLatin1Char('=') || peek() == QLatin1Char('<') || peek() == QLatin1Char('>')) {
                op = QString(peek());
                ++m_pos;
            } else {
                break;
            }

            const FormulaEvaluator::EvalResult right = parseConcat();
            if (right.isError) {
                return right;
            }

            int cmp = 0;
            if (left.isNumeric && right.isNumeric) {
                const double diff = left.numericValue - right.numericValue;
                if (std::abs(diff) <= 1e-12) {
                    cmp = 0;
                } else {
                    cmp = (diff < 0.0) ? -1 : 1;
                }
            } else {
                cmp = left.displayText.compare(right.displayText, Qt::CaseInsensitive);
                cmp = (cmp < 0) ? -1 : (cmp > 0 ? 1 : 0);
            }

            bool result = false;
            if (op == QStringLiteral("=")) {
                result = (cmp == 0);
            } else if (op == QStringLiteral("<>")) {
                result = (cmp != 0);
            } else if (op == QStringLiteral("<")) {
                result = (cmp < 0);
            } else if (op == QStringLiteral("<=")) {
                result = (cmp <= 0);
            } else if (op == QStringLiteral(">")) {
                result = (cmp > 0);
            } else if (op == QStringLiteral(">=")) {
                result = (cmp >= 0);
            }
            left = makeBool(result);
        }

        return left;
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseConcat()
    {
        FormulaEvaluator::EvalResult left = parseExpression();
        if (left.isError) {
            return left;
        }

        while (true) {
            skipWhitespace();
            if (atEnd() || peek() != QLatin1Char('&')) {
                break;
            }
            ++m_pos;
            const FormulaEvaluator::EvalResult right = parseExpression();
            if (right.isError) {
                return right;
            }
            left = makeText(left.displayText + right.displayText);
        }
        return left;
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseExpression()
    {
        FormulaEvaluator::EvalResult left = parseTerm();
        if (left.isError) {
            return left;
        }

        while (true) {
            skipWhitespace();
            if (atEnd()) {
                break;
            }
            const QChar op = peek();
            if (op != QLatin1Char('+') && op != QLatin1Char('-')) {
                break;
            }
            ++m_pos;

            const FormulaEvaluator::EvalResult right = parseTerm();
            if (right.isError) {
                return right;
            }

            double lv = 0.0;
            double rv = 0.0;
            if (!toNumericValue(left, lv) || !toNumericValue(right, rv)) {
                return makeError(QStringLiteral("#ERR!"));
            }

            const double val = (op == QLatin1Char('+')) ? (lv + rv) : (lv - rv);
            left = makeNumber(val);
            if (left.isError) {
                return left;
            }
        }

        return left;
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseTerm()
    {
        FormulaEvaluator::EvalResult left = parsePower();
        if (left.isError) {
            return left;
        }

        while (true) {
            skipWhitespace();
            if (atEnd()) {
                break;
            }
            const QChar op = peek();
            if (op != QLatin1Char('*') && op != QLatin1Char('/')) {
                break;
            }
            ++m_pos;

            const FormulaEvaluator::EvalResult right = parsePower();
            if (right.isError) {
                return right;
            }

            double lv = 0.0;
            double rv = 0.0;
            if (!toNumericValue(left, lv) || !toNumericValue(right, rv)) {
                return makeError(QStringLiteral("#ERR!"));
            }

            if (op == QLatin1Char('/')) {
                if (std::abs(rv) == 0.0) {
                    return makeError(QStringLiteral("#DIV/0!"));
                }
                left = makeNumber(lv / rv);
            } else {
                left = makeNumber(lv * rv);
            }
            if (left.isError) {
                return left;
            }
        }

        return left;
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parsePower()
    {
        FormulaEvaluator::EvalResult base = parseUnary();
        if (base.isError) {
            return base;
        }

        skipWhitespace();
        if (!atEnd() && peek() == QLatin1Char('^')) {
            ++m_pos;
            const FormulaEvaluator::EvalResult exp = parsePower();
            if (exp.isError) {
                return exp;
            }
            double bv = 0.0;
            double ev = 0.0;
            if (!toNumericValue(base, bv) || !toNumericValue(exp, ev)) {
                return makeError(QStringLiteral("#ERR!"));
            }
            return makeNumber(std::pow(bv, ev));
        }

        return base;
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseUnary()
    {
        skipWhitespace();
        if (!atEnd() && peek() == QLatin1Char('+')) {
            ++m_pos;
            return parseUnary();
        }
        if (!atEnd() && peek() == QLatin1Char('-')) {
            ++m_pos;
            const FormulaEvaluator::EvalResult val = parseUnary();
            if (val.isError) {
                return val;
            }
            double nv = 0.0;
            if (!toNumericValue(val, nv)) {
                return makeError(QStringLiteral("#ERR!"));
            }
            return makeNumber(-nv);
        }

        FormulaEvaluator::EvalResult primary = parsePrimary();
        if (primary.isError) {
            return primary;
        }

        // Postfix percentage operator (e.g., 50% -> 0.5)
        while (!atEnd()) {
            skipWhitespace();
            if (!atEnd() && peek() == QLatin1Char('%')) {
                ++m_pos;
                double nv = 0.0;
                if (!toNumericValue(primary, nv)) {
                    return makeError(QStringLiteral("#ERR!"));
                }
                primary = makeNumber(nv / 100.0);
                if (primary.isError) {
                    return primary;
                }
            } else {
                break;
            }
        }
        return primary;
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parsePrimary()
    {
        skipWhitespace();
        if (atEnd()) {
            return makeError(QStringLiteral("#ERR!"));
        }

        if (peek() == QLatin1Char('(')) {
            ++m_pos;
            const FormulaEvaluator::EvalResult inner = parseComparison();
            if (inner.isError) {
                return inner;
            }
            if (!consumeChar(QLatin1Char(')'))) {
                return makeError(QStringLiteral("#ERR!"));
            }
            return inner;
        }

        if (peek() == QLatin1Char('"')) {
            return parseStringLiteral();
        }

        if (peek().isDigit() || peek() == QLatin1Char('.')) {
            return parseNumberLiteral();
        }

        if (peek().isLetter() || peek() == QLatin1Char('$')) {
            return parseIdentifierOrCall();
        }

        return makeError(QStringLiteral("#ERR!"));
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseStringLiteral()
    {
        if (!consumeChar(QLatin1Char('"'))) {
            return makeError(QStringLiteral("#ERR!"));
        }

        QString text;
        while (!atEnd()) {
            const QChar ch = peek();
            ++m_pos;
            if (ch == QLatin1Char('"')) {
                if (!atEnd() && peek() == QLatin1Char('"')) {
                    text.append(QLatin1Char('"'));
                    ++m_pos;
                } else {
                    return makeText(text);
                }
            } else {
                text.append(ch);
            }
        }
        return makeError(QStringLiteral("#ERR!"));
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseNumberLiteral()
    {
        const qsizetype start = m_pos;
        bool hasDigit = false;
        bool hasDot = false;

        while (!atEnd()) {
            const QChar ch = peek();
            if (ch.isDigit()) {
                hasDigit = true;
                ++m_pos;
            } else if (ch == QLatin1Char('.') && !hasDot) {
                hasDot = true;
                ++m_pos;
            } else {
                break;
            }
        }

        if (!hasDigit) {
            return makeError(QStringLiteral("#ERR!"));
        }

        bool ok = false;
        const double value = QStringView(m_expr).sliced(start, m_pos - start).toDouble(&ok);
        if (!ok || !std::isfinite(value)) {
            return makeError(QStringLiteral("#ERR!"));
        }
        return makeNumber(value);
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseIdentifierOrCall()
    {
        const qsizetype start = m_pos;
        while (!atEnd() && (peek().isLetterOrNumber() || peek() == QLatin1Char('_') || peek() == QLatin1Char('$'))) {
            ++m_pos;
        }

        const QString ident = m_expr.mid(start, m_pos - start);
        skipWhitespace();

        if (!ident.contains(QLatin1Char('$')) && !atEnd() && peek() == QLatin1Char('(')) {
            return parseFunctionCall(ident.toUpper());
        }

        if (ident.compare(QStringLiteral("TRUE"), Qt::CaseInsensitive) == 0) {
            return makeBool(true);
        }
        if (ident.compare(QStringLiteral("FALSE"), Qt::CaseInsensitive) == 0) {
            return makeBool(false);
        }

        int refRow = -1;
        int refCol = -1;
        if (!FormulaEvaluator::parseCellReference(ident, refRow, refCol)) {
            return makeError(QStringLiteral("#ERR!"));
        }

        return evalCellInternal(refRow, refCol, m_ctx);
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseFunctionCall(const QString& funcName)
    {
        if (!consumeChar(QLatin1Char('('))) {
            return makeError(QStringLiteral("#ERR!"));
        }

        if (funcName == QStringLiteral("IF")) {
            return parseIfCall();
        }
        if (funcName == QStringLiteral("ABS")) {
            return parseUnaryMathCall([](double v) { return makeNumber(std::abs(v)); });
        }
        if (funcName == QStringLiteral("ROUND")) {
            return parseRoundCall();
        }
        if (funcName == QStringLiteral("CONCAT") || funcName == QStringLiteral("CONCATENATE")) {
            return parseConcatCall();
        }

        if (funcName != QStringLiteral("SUM")
            && funcName != QStringLiteral("AVG")
            && funcName != QStringLiteral("AVERAGE")
            && funcName != QStringLiteral("COUNT")
            && funcName != QStringLiteral("COUNTA")
            && funcName != QStringLiteral("MIN")
            && funcName != QStringLiteral("MAX")) {
            return makeError(QStringLiteral("#ERR!"));
        }

        std::vector<double> numericValues;
        int nonEmptyCount = 0;

        skipWhitespace();
        if (!atEnd() && peek() != QLatin1Char(')')) {
            while (true) {
                skipWhitespace();
                const FormulaEvaluator::EvalResult argStatus =
                    parseAggregateArgument(numericValues, nonEmptyCount);
                if (argStatus.isError) {
                    return argStatus;
                }

                skipWhitespace();
                if (consumeChar(QLatin1Char(','))) {
                    continue;
                }
                break;
            }
        }

        if (!consumeChar(QLatin1Char(')'))) {
            return makeError(QStringLiteral("#ERR!"));
        }

        if (funcName == QStringLiteral("COUNT")) {
            return makeNumber(static_cast<double>(numericValues.size()));
        }
        if (funcName == QStringLiteral("COUNTA")) {
            return makeNumber(static_cast<double>(nonEmptyCount));
        }

        if (funcName == QStringLiteral("SUM")) {
            double total = 0.0;
            for (const double v : numericValues) {
                total += v;
            }
            return makeNumber(total);
        }

        if (funcName == QStringLiteral("AVG") || funcName == QStringLiteral("AVERAGE")) {
            if (numericValues.empty()) {
                return makeError(QStringLiteral("#DIV/0!"));
            }
            double total = 0.0;
            for (const double v : numericValues) {
                total += v;
            }
            return makeNumber(total / static_cast<double>(numericValues.size()));
        }

        if (funcName == QStringLiteral("MIN")) {
            if (numericValues.empty()) {
                return makeNumber(0.0);
            }
            return makeNumber(*std::min_element(numericValues.cbegin(), numericValues.cend()));
        }

        if (funcName == QStringLiteral("MAX")) {
            if (numericValues.empty()) {
                return makeNumber(0.0);
            }
            return makeNumber(*std::max_element(numericValues.cbegin(), numericValues.cend()));
        }

        return makeError(QStringLiteral("#ERR!"));
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseIfCall()
    {
        const FormulaEvaluator::EvalResult condRes = parseComparison();
        if (condRes.isError) {
            return condRes;
        }
        bool condBool = false;
        if (!toBoolValue(condRes, condBool)) {
            return makeError(QStringLiteral("#ERR!"));
        }

        if (!consumeChar(QLatin1Char(','))) {
            return makeError(QStringLiteral("#ERR!"));
        }

        FormulaEvaluator::EvalResult result;
        if (condBool) {
            result = parseComparison();
            if (result.isError) {
                return result;
            }
            skipWhitespace();
            if (consumeChar(QLatin1Char(','))) {
                skipBalancedArgument();
            }
        } else {
            skipBalancedArgument();
            skipWhitespace();
            if (consumeChar(QLatin1Char(','))) {
                result = parseComparison();
                if (result.isError) {
                    return result;
                }
            } else {
                result = makeBool(false);
            }
        }

        if (!consumeChar(QLatin1Char(')'))) {
            return makeError(QStringLiteral("#ERR!"));
        }
        return result;
    }

    template <typename Fn>
    [[nodiscard]] FormulaEvaluator::EvalResult parseUnaryMathCall(Fn&& fn)
    {
        const FormulaEvaluator::EvalResult arg = parseComparison();
        if (arg.isError) {
            return arg;
        }
        if (!consumeChar(QLatin1Char(')'))) {
            return makeError(QStringLiteral("#ERR!"));
        }
        double val = 0.0;
        if (!toNumericValue(arg, val)) {
            return makeError(QStringLiteral("#ERR!"));
        }
        return fn(val);
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseRoundCall()
    {
        const FormulaEvaluator::EvalResult valRes = parseComparison();
        if (valRes.isError) {
            return valRes;
        }
        double val = 0.0;
        if (!toNumericValue(valRes, val)) {
            return makeError(QStringLiteral("#ERR!"));
        }

        int digits = 0;
        skipWhitespace();
        if (consumeChar(QLatin1Char(','))) {
            const FormulaEvaluator::EvalResult digRes = parseComparison();
            if (digRes.isError) {
                return digRes;
            }
            double digVal = 0.0;
            if (!toNumericValue(digRes, digVal)) {
                return makeError(QStringLiteral("#ERR!"));
            }
            digits = std::clamp(static_cast<int>(std::trunc(digVal)), -10, 10);
        }

        if (!consumeChar(QLatin1Char(')'))) {
            return makeError(QStringLiteral("#ERR!"));
        }

        const double scale = std::pow(10.0, static_cast<double>(digits));
        if (!std::isfinite(scale) || scale == 0.0) {
            return makeError(QStringLiteral("#ERR!"));
        }
        return makeNumber(std::round(val * scale) / scale);
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseConcatCall()
    {
        QString out;
        skipWhitespace();
        if (!atEnd() && peek() != QLatin1Char(')')) {
            while (true) {
                skipWhitespace();
                int r1 = 0, c1 = 0, r2 = 0, c2 = 0;
                if (tryParseRange(r1, c1, r2, c2)) {
                    for (int r = r1; r <= r2; ++r) {
                        for (int c = c1; c <= c2; ++c) {
                            const FormulaEvaluator::EvalResult cellRes = evalCellInternal(r, c, m_ctx);
                            if (cellRes.isError) {
                                return cellRes;
                            }
                            out.append(cellRes.displayText);
                        }
                    }
                } else {
                    const FormulaEvaluator::EvalResult argRes = parseComparison();
                    if (argRes.isError) {
                        return argRes;
                    }
                    out.append(argRes.displayText);
                }

                skipWhitespace();
                if (consumeChar(QLatin1Char(','))) {
                    continue;
                }
                break;
            }
        }

        if (!consumeChar(QLatin1Char(')'))) {
            return makeError(QStringLiteral("#ERR!"));
        }
        return makeText(out);
    }

    bool tryParseRange(int& outRowMin, int& outColMin, int& outRowMax, int& outColMax)
    {
        const qsizetype savedPos = m_pos;
        skipWhitespace();
        if (atEnd() || (!peek().isLetter() && peek() != QLatin1Char('$'))) {
            m_pos = savedPos;
            return false;
        }

        const qsizetype firstStart = m_pos;
        while (!atEnd() && (peek().isLetterOrNumber() || peek() == QLatin1Char('$'))) {
            ++m_pos;
        }
        const QStringView firstToken = QStringView(m_expr).sliced(firstStart, m_pos - firstStart);
        skipWhitespace();

        if (atEnd() || peek() != QLatin1Char(':')) {
            m_pos = savedPos;
            return false;
        }
        ++m_pos;
        skipWhitespace();

        const qsizetype secondStart = m_pos;
        while (!atEnd() && (peek().isLetterOrNumber() || peek() == QLatin1Char('$'))) {
            ++m_pos;
        }
        const QStringView secondToken = QStringView(m_expr).sliced(secondStart, m_pos - secondStart);

        int r1 = -1, c1 = -1, r2 = -1, c2 = -1;
        if (!FormulaEvaluator::parseCellReference(firstToken, r1, c1)
            || !FormulaEvaluator::parseCellReference(secondToken, r2, c2)) {
            m_pos = savedPos;
            return false;
        }

        outRowMin = std::min(r1, r2);
        outRowMax = std::max(r1, r2);
        outColMin = std::min(c1, c2);
        outColMax = std::max(c1, c2);

        const std::int64_t totalCells =
            static_cast<std::int64_t>(outRowMax - outRowMin + 1)
            * static_cast<std::int64_t>(outColMax - outColMin + 1);
        if (totalCells <= 0 || totalCells > kMaxRangeCellCount) {
            m_pos = savedPos;
            return false;
        }
        return true;
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseAggregateArgument(std::vector<double>& outValues,
                                                                      int& outNonEmptyCount)
    {
        int rowMin = 0, colMin = 0, rowMax = 0, colMax = 0;
        if (tryParseRange(rowMin, colMin, rowMax, colMax)) {
            for (int r = rowMin; r <= rowMax; ++r) {
                for (int c = colMin; c <= colMax; ++c) {
                    const FormulaEvaluator::EvalResult cellRes = evalCellInternal(r, c, m_ctx);
                    if (cellRes.isError) {
                        return cellRes;
                    }
                    if (!cellRes.displayText.trimmed().isEmpty()) {
                        ++outNonEmptyCount;
                    }
                    if (cellRes.isNumeric) {
                        outValues.push_back(cellRes.numericValue);
                    }
                }
            }
            return makeNumber(0.0);
        }

        const FormulaEvaluator::EvalResult exprRes = parseComparison();
        if (exprRes.isError) {
            return exprRes;
        }
        if (!exprRes.displayText.trimmed().isEmpty()) {
            ++outNonEmptyCount;
        }
        if (exprRes.isNumeric) {
            outValues.push_back(exprRes.numericValue);
        }
        return makeNumber(0.0);
    }

    QString m_expr;
    EvalContext& m_ctx;
    qsizetype m_pos{0};
};

FormulaEvaluator::EvalResult evalCellInternal(int row, int col, EvalContext& ctx)
{
    if (row < 0 || col < 0) {
        return makeError(QStringLiteral("#ERR!"));
    }

    const std::uint64_t key = makeCellKey(row, col);

    if (ctx.activeStack.contains(key)) {
        return makeError(QStringLiteral("#CYCLE!"));
    }

    if (const auto cached = ctx.memo.find(key); cached != ctx.memo.end()) {
        return cached->second;
    }

    if (ctx.depth >= kMaxRecursionDepth) {
        return makeError(QStringLiteral("#CYCLE!"));
    }

    const QString raw = ctx.lookup ? ctx.lookup(row, col) : QString{};
    const QString trimmed = raw.trimmed();

    if (trimmed.isEmpty()) {
        FormulaEvaluator::EvalResult emptyRes;
        ctx.memo.emplace(key, emptyRes);
        return emptyRes;
    }

    if (trimmed.startsWith(QLatin1Char('='))) {
        ctx.activeStack.insert(key);
        ++ctx.depth;

        Parser parser(trimmed.mid(1), ctx);
        const FormulaEvaluator::EvalResult evaluated = parser.parse();

        --ctx.depth;
        ctx.activeStack.erase(key);

        ctx.memo.emplace(key, evaluated);
        return evaluated;
    }

    if (trimmed.compare(QStringLiteral("TRUE"), Qt::CaseInsensitive) == 0) {
        const FormulaEvaluator::EvalResult boolRes = makeBool(true);
        ctx.memo.emplace(key, boolRes);
        return boolRes;
    }
    if (trimmed.compare(QStringLiteral("FALSE"), Qt::CaseInsensitive) == 0) {
        const FormulaEvaluator::EvalResult boolRes = makeBool(false);
        ctx.memo.emplace(key, boolRes);
        return boolRes;
    }

    bool ok = false;
    const double number = trimmed.toDouble(&ok);
    if (ok && std::isfinite(number)) {
        const FormulaEvaluator::EvalResult numRes = makeNumber(number);
        ctx.memo.emplace(key, numRes);
        return numRes;
    }

    FormulaEvaluator::EvalResult textRes;
    textRes.displayText = raw;
    ctx.memo.emplace(key, textRes);
    return textRes;
}

bool parseCellRefWithDollars(QStringView ref,
                             int& outRow,
                             int& outCol,
                             bool& outColAbs,
                             bool& outRowAbs)
{
    outColAbs = false;
    outRowAbs = false;
    if (ref.isEmpty()) {
        return false;
    }

    qsizetype i = 0;
    const qsizetype len = ref.size();

    if (i < len && ref.at(i) == QLatin1Char('$')) {
        outColAbs = true;
        ++i;
    }

    int col = 0;
    int letterCount = 0;
    while (i < len && ref.at(i).isLetter()) {
        const char upper = ref.at(i).toUpper().toLatin1();
        if (upper < 'A' || upper > 'Z') {
            return false;
        }
        if (letterCount >= 3) {
            return false;
        }
        col = col * 26 + (upper - 'A' + 1);
        ++letterCount;
        ++i;
    }

    if (letterCount == 0 || i >= len) {
        return false;
    }

    if (i < len && ref.at(i) == QLatin1Char('$')) {
        outRowAbs = true;
        ++i;
    }

    int row = 0;
    int digitCount = 0;
    while (i < len) {
        const QChar ch = ref.at(i);
        if (!ch.isDigit()) {
            return false;
        }
        if (digitCount >= 7) {
            return false;
        }
        row = row * 10 + (ch.unicode() - '0');
        ++digitCount;
        ++i;
    }

    if (digitCount == 0 || row <= 0) {
        return false;
    }

    outRow = row - 1;
    outCol = col - 1;
    return true;
}

} // namespace

FormulaEvaluator::EvalResult FormulaEvaluator::evaluateCell(int row, int col, const CellLookup& lookup)
{
    EvalContext ctx{lookup, {}, {}, 0};
    return evalCellInternal(row, col, ctx);
}

FormulaEvaluator::EvalResult FormulaEvaluator::evaluateExpression(const QString& formulaText,
                                                                  int originRow,
                                                                  int originCol,
                                                                  const CellLookup& lookup)
{
    const QString trimmed = formulaText.trimmed();
    if (!trimmed.startsWith(QLatin1Char('='))) {
        bool ok = false;
        const double num = trimmed.toDouble(&ok);
        if (ok && std::isfinite(num)) {
            return makeNumber(num);
        }
        EvalResult res;
        res.displayText = formulaText;
        return res;
    }

    EvalContext ctx{lookup, {}, {}, 0};
    if (originRow >= 0 && originCol >= 0) {
        ctx.activeStack.insert(makeCellKey(originRow, originCol));
    }

    Parser parser(trimmed.mid(1), ctx);
    return parser.parse();
}

QVector<QVector<FormulaEvaluator::EvalResult>> FormulaEvaluator::evaluateSheet(int rows,
                                                                               int cols,
                                                                               const CellLookup& lookup)
{
    QVector<QVector<EvalResult>> results;
    if (rows <= 0 || cols <= 0) {
        return results;
    }

    results.resize(rows);
    EvalContext ctx{lookup, {}, {}, 0};
    for (int r = 0; r < rows; ++r) {
        results[r].resize(cols);
        for (int c = 0; c < cols; ++c) {
            results[r][c] = evalCellInternal(r, c, ctx);
        }
    }
    return results;
}

QString FormulaEvaluator::shiftFormulaReferences(const QString& formulaText,
                                                 int rowThreshold,
                                                 int rowDelta,
                                                 int colThreshold,
                                                 int colDelta)
{
    if (!formulaText.trimmed().startsWith(QLatin1Char('=')) || (rowDelta == 0 && colDelta == 0)) {
        return formulaText;
    }

    QString out;
    out.reserve(formulaText.size() + 8);

    const qsizetype len = formulaText.size();
    qsizetype i = 0;
    bool inString = false;

    while (i < len) {
        const QChar ch = formulaText.at(i);
        if (inString) {
            out.append(ch);
            if (ch == QLatin1Char('"')) {
                if (i + 1 < len && formulaText.at(i + 1) == QLatin1Char('"')) {
                    out.append(QLatin1Char('"'));
                    ++i;
                } else {
                    inString = false;
                }
            }
            ++i;
            continue;
        }

        if (ch == QLatin1Char('"')) {
            inString = true;
            out.append(ch);
            ++i;
            continue;
        }

        const bool prevIsIdent = (i > 0)
            && (formulaText.at(i - 1).isLetterOrNumber() || formulaText.at(i - 1) == QLatin1Char('_'));
        if (!prevIsIdent && (ch.isLetter() || ch == QLatin1Char('$'))) {
            auto readToken = [&](qsizetype pos, qsizetype& endPos) -> QStringView {
                endPos = pos;
                while (endPos < len && (formulaText.at(endPos).isLetterOrNumber()
                                        || formulaText.at(endPos) == QLatin1Char('$')
                                        || formulaText.at(endPos) == QLatin1Char('_'))) {
                    ++endPos;
                }
                return QStringView(formulaText).sliced(pos, endPos - pos);
            };

            auto formatRef = [](int r, int c, bool colAbs, bool rowAbs) -> QString {
                QString res;
                if (colAbs) {
                    res.append(QLatin1Char('$'));
                }
                res.append(columnIndexToLetters(c));
                if (rowAbs) {
                    res.append(QLatin1Char('$'));
                }
                res.append(QString::number(r + 1));
                return res;
            };

            qsizetype j = i;
            const QStringView token = readToken(i, j);
            const bool followedByParen = (j < len && formulaText.at(j) == QLatin1Char('('));

            int r1 = -1, c1 = -1;
            bool colAbs1 = false, rowAbs1 = false;
            if (!followedByParen && parseCellRefWithDollars(token, r1, c1, colAbs1, rowAbs1)) {
                // Check for a range token1:token2
                if (j < len && formulaText.at(j) == QLatin1Char(':')) {
                    qsizetype k = j + 1;
                    const QStringView token2 = readToken(k, k);
                    int r2 = -1, c2 = -1;
                    bool colAbs2 = false, rowAbs2 = false;
                    if (parseCellRefWithDollars(token2, r2, c2, colAbs2, rowAbs2)) {
                        int nr1 = r1, nr2 = r2;
                        int nc1 = c1, nc2 = c2;
                        bool invalid = false;

                        if (rowDelta > 0) {
                            if (r1 >= rowThreshold) nr1 += rowDelta;
                            if (r2 >= rowThreshold) nr2 += rowDelta;
                        } else if (rowDelta < 0) {
                            const int minR = std::min(r1, r2);
                            const int maxR = std::max(r1, r2);
                            if (minR == rowThreshold && maxR == rowThreshold) {
                                invalid = true;
                            } else {
                                auto shrinkEndpoint = [&](int r, bool isMin) -> int {
                                    if (r > rowThreshold) return r - 1;
                                    if (r == rowThreshold) return isMin ? r : std::max(0, r - 1);
                                    return r;
                                };
                                nr1 = shrinkEndpoint(r1, r1 <= r2);
                                nr2 = shrinkEndpoint(r2, r2 < r1);
                            }
                        }

                        if (colDelta > 0) {
                            if (c1 >= colThreshold) nc1 += colDelta;
                            if (c2 >= colThreshold) nc2 += colDelta;
                        } else if (colDelta < 0) {
                            const int minC = std::min(c1, c2);
                            const int maxC = std::max(c1, c2);
                            if (minC == colThreshold && maxC == colThreshold) {
                                invalid = true;
                            } else {
                                auto shrinkEndpoint = [&](int c, bool isMin) -> int {
                                    if (c > colThreshold) return c - 1;
                                    if (c == colThreshold) return isMin ? c : std::max(0, c - 1);
                                    return c;
                                };
                                nc1 = shrinkEndpoint(c1, c1 <= c2);
                                nc2 = shrinkEndpoint(c2, c2 < c1);
                            }
                        }

                        if (invalid) {
                            out.append(QStringLiteral("#REF!"));
                        } else {
                            out.append(formatRef(nr1, nc1, colAbs1, rowAbs1));
                            out.append(QLatin1Char(':'));
                            out.append(formatRef(nr2, nc2, colAbs2, rowAbs2));
                        }
                        i = k;
                        continue;
                    }
                }

                // Single cell reference
                bool invalid = false;
                int nr = r1;
                int nc = c1;
                if (rowDelta > 0) {
                    if (r1 >= rowThreshold) nr += rowDelta;
                } else if (rowDelta < 0) {
                    if (r1 == rowThreshold) invalid = true;
                    else if (r1 > rowThreshold) nr -= 1;
                }
                if (colDelta > 0) {
                    if (c1 >= colThreshold) nc += colDelta;
                } else if (colDelta < 0) {
                    if (c1 == colThreshold) invalid = true;
                    else if (c1 > colThreshold) nc -= 1;
                }

                out.append(invalid ? QStringLiteral("#REF!") : formatRef(nr, nc, colAbs1, rowAbs1));
                i = j;
                continue;
            }

            out.append(token);
            i = j;
            continue;
        }

        out.append(ch);
        ++i;
    }

    return out;
}

QString FormulaEvaluator::columnIndexToLetters(int col)
{
    if (col < 0) {
        return {};
    }

    QString letters;
    int n = col;
    while (n >= 0) {
        letters.prepend(QLatin1Char(static_cast<char>('A' + (n % 26))));
        n = (n / 26) - 1;
    }
    return letters;
}

QString FormulaEvaluator::cellCoordinate(int row, int col)
{
    if (row < 0 || col < 0) {
        return {};
    }
    return QStringLiteral("%1%2").arg(columnIndexToLetters(col)).arg(row + 1);
}

bool FormulaEvaluator::parseCellReference(QStringView ref, int& outRow, int& outCol)
{
    bool colAbs = false;
    bool rowAbs = false;
    return parseCellRefWithDollars(ref, outRow, outCol, colAbs, rowAbs);
}

QString FormulaEvaluator::formatNumber(double value)
{
    if (!std::isfinite(value)) {
        return QStringLiteral("#ERR!");
    }
    if (std::abs(value) < 1e-12) {
        return QStringLiteral("0");
    }

    const double roundedInt = std::round(value);
    if (std::abs(value - roundedInt) < 1e-9 && std::abs(roundedInt) < 1e15) {
        return QString::number(static_cast<qint64>(roundedInt));
    }

    QString formatted = QString::number(value, 'f', 6);
    if (formatted.contains(QLatin1Char('.'))) {
        while (formatted.endsWith(QLatin1Char('0'))) {
            formatted.chop(1);
        }
        if (formatted.endsWith(QLatin1Char('.'))) {
            formatted.chop(1);
        }
    }
    return formatted;
}
