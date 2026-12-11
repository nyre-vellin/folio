#include "FormulaEvaluator.h"

#include <QChar>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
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
        val = 0.0; // Normalize -0.0 to +0.0
    }
    FormulaEvaluator::EvalResult res;
    res.numericValue = val;
    res.isNumeric = true;
    res.displayText = FormulaEvaluator::formatNumber(val);
    return res;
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
    Parser(const QString& expr, EvalContext& ctx)
        : m_expr(expr)
        , m_ctx(ctx)
    {
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parse()
    {
        skipWhitespace();
        if (atEnd()) {
            return makeError(QStringLiteral("#ERR!"));
        }

        const FormulaEvaluator::EvalResult res = parseExpression();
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

    [[nodiscard]] QChar peek() const noexcept
    {
        return atEnd() ? QChar() : m_expr.at(m_pos);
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
            if (!left.isNumeric || !right.isNumeric) {
                return makeError(QStringLiteral("#ERR!"));
            }

            const double val = (op == QLatin1Char('+'))
                ? (left.numericValue + right.numericValue)
                : (left.numericValue - right.numericValue);
            left = makeNumber(val);
            if (left.isError) {
                return left;
            }
        }

        return left;
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseTerm()
    {
        FormulaEvaluator::EvalResult left = parseUnary();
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

            const FormulaEvaluator::EvalResult right = parseUnary();
            if (right.isError) {
                return right;
            }
            if (!left.isNumeric || !right.isNumeric) {
                return makeError(QStringLiteral("#ERR!"));
            }

            if (op == QLatin1Char('/')) {
                if (std::abs(right.numericValue) == 0.0) {
                    return makeError(QStringLiteral("#DIV/0!"));
                }
                left = makeNumber(left.numericValue / right.numericValue);
            } else {
                left = makeNumber(left.numericValue * right.numericValue);
            }
            if (left.isError) {
                return left;
            }
        }

        return left;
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
            if (!val.isNumeric) {
                return makeError(QStringLiteral("#ERR!"));
            }
            return makeNumber(-val.numericValue);
        }
        return parsePrimary();
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parsePrimary()
    {
        skipWhitespace();
        if (atEnd()) {
            return makeError(QStringLiteral("#ERR!"));
        }

        if (peek() == QLatin1Char('(')) {
            ++m_pos;
            const FormulaEvaluator::EvalResult inner = parseExpression();
            if (inner.isError) {
                return inner;
            }
            if (!consumeChar(QLatin1Char(')'))) {
                return makeError(QStringLiteral("#ERR!"));
            }
            return inner;
        }

        if (peek().isDigit() || peek() == QLatin1Char('.')) {
            return parseNumberLiteral();
        }

        if (peek().isLetter()) {
            return parseIdentifierOrCall();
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
        while (!atEnd() && (peek().isLetterOrNumber() || peek() == QLatin1Char('_'))) {
            ++m_pos;
        }

        const QString ident = m_expr.mid(start, m_pos - start);
        skipWhitespace();

        if (!atEnd() && peek() == QLatin1Char('(')) {
            return parseFunctionCall(ident.toUpper());
        }

        int refRow = -1;
        int refCol = -1;
        if (!FormulaEvaluator::parseCellReference(ident, refRow, refCol)) {
            return makeError(QStringLiteral("#ERR!"));
        }

        return resolveSingleCellNumeric(refRow, refCol);
    }

    [[nodiscard]] FormulaEvaluator::EvalResult resolveSingleCellNumeric(int row, int col)
    {
        const FormulaEvaluator::EvalResult cellRes = evalCellInternal(row, col, m_ctx);
        if (cellRes.isError) {
            return cellRes;
        }
        if (cellRes.isNumeric) {
            return cellRes;
        }
        if (cellRes.displayText.trimmed().isEmpty()) {
            return makeNumber(0.0);
        }
        return makeError(QStringLiteral("#ERR!"));
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseFunctionCall(const QString& funcName)
    {
        if (!consumeChar(QLatin1Char('('))) {
            return makeError(QStringLiteral("#ERR!"));
        }

        if (funcName != QStringLiteral("SUM")
            && funcName != QStringLiteral("AVG")
            && funcName != QStringLiteral("AVERAGE")
            && funcName != QStringLiteral("COUNT")
            && funcName != QStringLiteral("MIN")
            && funcName != QStringLiteral("MAX")) {
            return makeError(QStringLiteral("#ERR!"));
        }

        std::vector<double> values;
        skipWhitespace();
        if (!atEnd() && peek() != QLatin1Char(')')) {
            while (true) {
                skipWhitespace();
                const FormulaEvaluator::EvalResult argStatus = parseFunctionArgument(values);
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
            return makeNumber(static_cast<double>(values.size()));
        }

        if (funcName == QStringLiteral("SUM")) {
            double total = 0.0;
            for (const double v : values) {
                total += v;
            }
            return makeNumber(total);
        }

        if (funcName == QStringLiteral("AVG") || funcName == QStringLiteral("AVERAGE")) {
            if (values.empty()) {
                return makeError(QStringLiteral("#DIV/0!"));
            }
            double total = 0.0;
            for (const double v : values) {
                total += v;
            }
            return makeNumber(total / static_cast<double>(values.size()));
        }

        if (funcName == QStringLiteral("MIN")) {
            if (values.empty()) {
                return makeNumber(0.0);
            }
            return makeNumber(*std::min_element(values.cbegin(), values.cend()));
        }

        if (funcName == QStringLiteral("MAX")) {
            if (values.empty()) {
                return makeNumber(0.0);
            }
            return makeNumber(*std::max_element(values.cbegin(), values.cend()));
        }

        return makeError(QStringLiteral("#ERR!"));
    }

    [[nodiscard]] FormulaEvaluator::EvalResult parseFunctionArgument(std::vector<double>& outValues)
    {
        skipWhitespace();
        const qsizetype savedPos = m_pos;

        // Check for cell range syntax: A1:B10
        if (!atEnd() && peek().isLetter()) {
            const qsizetype firstStart = m_pos;
            while (!atEnd() && peek().isLetterOrNumber()) {
                ++m_pos;
            }
            const QStringView firstToken = QStringView(m_expr).sliced(firstStart, m_pos - firstStart);
            skipWhitespace();

            if (!atEnd() && peek() == QLatin1Char(':')) {
                ++m_pos;
                skipWhitespace();
                const qsizetype secondStart = m_pos;
                while (!atEnd() && peek().isLetterOrNumber()) {
                    ++m_pos;
                }
                const QStringView secondToken = QStringView(m_expr).sliced(secondStart, m_pos - secondStart);

                int r1 = -1;
                int c1 = -1;
                int r2 = -1;
                int c2 = -1;
                if (!FormulaEvaluator::parseCellReference(firstToken, r1, c1)
                    || !FormulaEvaluator::parseCellReference(secondToken, r2, c2)) {
                    return makeError(QStringLiteral("#ERR!"));
                }

                const int rowMin = std::min(r1, r2);
                const int rowMax = std::max(r1, r2);
                const int colMin = std::min(c1, c2);
                const int colMax = std::max(c1, c2);

                const std::int64_t totalCells =
                    static_cast<std::int64_t>(rowMax - rowMin + 1)
                    * static_cast<std::int64_t>(colMax - colMin + 1);
                if (totalCells <= 0 || totalCells > kMaxRangeCellCount) {
                    return makeError(QStringLiteral("#ERR!"));
                }

                for (int r = rowMin; r <= rowMax; ++r) {
                    for (int c = colMin; c <= colMax; ++c) {
                        const FormulaEvaluator::EvalResult cellRes = evalCellInternal(r, c, m_ctx);
                        if (cellRes.isError) {
                            return cellRes;
                        }
                        if (cellRes.isNumeric) {
                            outValues.push_back(cellRes.numericValue);
                        }
                    }
                }
                return makeNumber(0.0);
            }
        }

        // Not a range: rewind and parse a general expression argument.
        m_pos = savedPos;
        const FormulaEvaluator::EvalResult exprRes = parseExpression();
        if (exprRes.isError) {
            return exprRes;
        }
        if (exprRes.isNumeric) {
            outValues.push_back(exprRes.numericValue);
        }
        return makeNumber(0.0);
    }

    const QString& m_expr;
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
    if (ref.isEmpty()) {
        return false;
    }

    qsizetype i = 0;
    const qsizetype len = ref.size();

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
