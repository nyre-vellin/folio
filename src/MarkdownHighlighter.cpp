#include "MarkdownHighlighter.h"

#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextOption>

#include <algorithm>
#include <utility>
#include <vector>

namespace {

QColor blendColor(const QColor& a, const QColor& b, qreal t)
{
    const qreal clamped = std::clamp(t, 0.0, 1.0);
    return QColor::fromRgbF(
        a.redF() * (1.0 - clamped) + b.redF() * clamped,
        a.greenF() * (1.0 - clamped) + b.greenF() * clamped,
        a.blueF() * (1.0 - clamped) + b.blueF() * clamped,
        1.0);
}

bool overlapsRange(const std::vector<std::pair<int, int>>& ranges, int start, int end)
{
    for (const auto& [rStart, rEnd] : ranges) {
        if (start < rEnd && end > rStart) {
            return true;
        }
    }
    return false;
}

bool isFenceLine(const QString& text)
{
    static const QRegularExpression fenceRe(QStringLiteral(R"(^\s{0,3}(?:`{3,}|~{3,}))"));
    return fenceRe.match(text).hasMatch();
}

} // namespace

MarkdownHighlighter::MarkdownHighlighter(QTextDocument* document, const QPalette& palette)
    : QSyntaxHighlighter(document)
    , m_palette(palette)
    , m_fenceOpenRegex(QStringLiteral(R"(^\s{0,3}(`{3,}|~{3,})(.*)$)"))
    , m_fenceCloseBacktickRegex(QStringLiteral(R"(^\s{0,3}`{3,}\s*$)"))
    , m_fenceCloseTildeRegex(QStringLiteral(R"(^\s{0,3}~{3,}\s*$)"))
    , m_headingRegex(QStringLiteral(R"(^(#{1,6})(\s+)(.*)$)"))
    , m_hrRegex(QStringLiteral(R"(^\s{0,3}(?:(?:\*\s*){3,}|(?:-\s*){3,}|(?:_\s*){3,})$)"))
    , m_blockquoteRegex(QStringLiteral(R"(^(\s{0,3}(?:>\s?)+)(.*)$)"))
    , m_taskListRegex(QStringLiteral(R"(^(\s*[-*+]\s+)(\[([ xX])\])(\s*.*)$)"))
    , m_listMarkerRegex(QStringLiteral(R"(^(\s*(?:[-*+]|\d+[.)])\s+))"))
    , m_inlineCodeRegex(QStringLiteral(R"((?<!`)(`+)(?!`)(.+?)(?<!`)(\1)(?!`))"))
    , m_boldItalicRegex(QStringLiteral(R"((\*\*\*|___)(?=\S)(.+?)(?<=\S)(\1))"))
    , m_boldRegex(QStringLiteral(R"((\*\*|__)(?=\S)(.+?)(?<=\S)(\1))"))
    , m_italicAsteriskRegex(QStringLiteral(R"((?<!\*)(\*)(?!\s|\*)([^\*]+?)(?<!\s)(\*)(?!\*))"))
    , m_italicUnderscoreRegex(QStringLiteral(R"((?<![\w_])(_)(?!\s|_)([^_]+?)(?<!\s)(_)(?![\w_]))"))
    , m_strikeRegex(QStringLiteral(R"((~~)(?=\S)(.+?)(?<=\S)(~~))"))
    , m_markdownLinkRegex(QStringLiteral(R"((\[)([^\]]+)(\]\()([^)]+)(\)))"))
    , m_wikiLinkRegex(QStringLiteral(R"((\[\[)([^\]|]+)(?:(\|)([^\]]+))?(\]\]))"))
{
    rebuildFormats(m_palette);
}

void MarkdownHighlighter::refreshPalette(const QPalette& palette)
{
    m_palette = palette;
    rebuildFormats(m_palette);
    rehighlight();
}

void MarkdownHighlighter::rebuildFormats(const QPalette& palette)
{
    const QColor base = palette.color(QPalette::Base);
    const QColor text = palette.color(QPalette::Text);
    const QColor link = palette.color(QPalette::Link);
    const QColor highlight = palette.color(QPalette::Highlight);
    const bool darkMode = base.lightnessF() < 0.5;

    const QColor mutedSyntax = blendColor(text, base, darkMode ? 0.56 : 0.58);
    const QColor mutedQuote = blendColor(text, base, darkMode ? 0.30 : 0.34);
    const QColor codeBg = darkMode
        ? blendColor(base, QColor(255, 255, 255), 0.08)
        : blendColor(base, QColor(0, 0, 0), 0.055);
    const QColor codeBlockBg = darkMode
        ? blendColor(base, QColor(255, 255, 255), 0.055)
        : blendColor(base, QColor(0, 0, 0), 0.04);

    // Ensure heading/link accent maintains strong contrast in both light and dark themes.
    QColor headingAccent = link.isValid() ? link : highlight;
    if (darkMode && headingAccent.lightnessF() < 0.58) {
        headingAccent = blendColor(headingAccent, QColor(255, 255, 255), 0.35);
    } else if (!darkMode && headingAccent.lightnessF() > 0.48) {
        headingAccent = blendColor(headingAccent, QColor(0, 0, 0), 0.25);
    }

    const QColor mutedAccent = blendColor(headingAccent, base, darkMode ? 0.35 : 0.38);

    const QFont docFont = document() ? document()->defaultFont() : QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const qreal basePt = docFont.pointSizeF() > 0.0 ? docFont.pointSizeF() : 11.0;

    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setPointSizeF(std::max(9.5, basePt - 0.5));

    m_syntaxFormat = QTextCharFormat{};
    m_syntaxFormat.setForeground(mutedSyntax);

    constexpr std::array<qreal, 6> headingDeltas = {5.0, 3.5, 2.0, 1.0, 0.5, 0.0};
    for (std::size_t i = 0; i < m_headingFormats.size(); ++i) {
        QTextCharFormat fmt;
        fmt.setFontWeight(QFont::Bold);
        fmt.setFontPointSize(basePt + headingDeltas[i]);
        fmt.setForeground(i <= 2 ? headingAccent : text);
        m_headingFormats[i] = fmt;
    }

    m_boldFormat = QTextCharFormat{};
    m_boldFormat.setFontWeight(QFont::Bold);

    m_italicFormat = QTextCharFormat{};
    m_italicFormat.setFontItalic(true);

    m_boldItalicFormat = QTextCharFormat{};
    m_boldItalicFormat.setFontWeight(QFont::Bold);
    m_boldItalicFormat.setFontItalic(true);

    m_strikethroughFormat = QTextCharFormat{};
    m_strikethroughFormat.setFontStrikeOut(true);
    m_strikethroughFormat.setForeground(mutedQuote);

    m_inlineCodeFormat = QTextCharFormat{};
    m_inlineCodeFormat.setFont(monoFont);
    m_inlineCodeFormat.setBackground(codeBg);

    m_codeBlockFormat = QTextCharFormat{};
    m_codeBlockFormat.setFont(monoFont);
    m_codeBlockFormat.setBackground(codeBlockBg);

    m_codeFenceLangFormat = QTextCharFormat{};
    m_codeFenceLangFormat.setForeground(mutedQuote);
    m_codeFenceLangFormat.setFontItalic(true);

    m_blockquoteFormat = QTextCharFormat{};
    m_blockquoteFormat.setForeground(mutedQuote);
    m_blockquoteFormat.setFontItalic(true);

    m_listMarkerFormat = QTextCharFormat{};
    m_listMarkerFormat.setForeground(mutedSyntax);
    m_listMarkerFormat.setFontWeight(QFont::DemiBold);

    m_taskUncheckedFormat = QTextCharFormat{};
    m_taskUncheckedFormat.setForeground(headingAccent);
    m_taskUncheckedFormat.setFontWeight(QFont::Bold);

    m_taskCheckedFormat = QTextCharFormat{};
    m_taskCheckedFormat.setForeground(headingAccent);
    m_taskCheckedFormat.setFontWeight(QFont::Bold);

    m_taskCompletedTextFormat = QTextCharFormat{};
    m_taskCompletedTextFormat.setForeground(mutedQuote);
    m_taskCompletedTextFormat.setFontStrikeOut(true);

    m_linkLabelFormat = QTextCharFormat{};
    m_linkLabelFormat.setForeground(headingAccent);
    m_linkLabelFormat.setFontUnderline(true);

    m_wikiTargetMutedFormat = QTextCharFormat{};
    m_wikiTargetMutedFormat.setForeground(mutedAccent);

    m_hrFormat = QTextCharFormat{};
    m_hrFormat.setForeground(mutedSyntax);
}

void MarkdownHighlighter::highlightBlock(const QString& text)
{
    const int prevState = previousBlockState();

    // 1. Multi-line fenced code blocks (``` or ~~~).
    if (prevState == FencedBacktick || prevState == FencedTilde) {
        const auto& closeRegex = (prevState == FencedBacktick)
            ? m_fenceCloseBacktickRegex
            : m_fenceCloseTildeRegex;

        if (closeRegex.match(text).hasMatch()) {
            setFormat(0, static_cast<int>(text.size()), m_syntaxFormat);
            setCurrentBlockState(Normal);
        } else {
            setFormat(0, static_cast<int>(text.size()), m_codeBlockFormat);
            setCurrentBlockState(prevState);
        }
        return;
    }

    if (const QRegularExpressionMatch fenceOpen = m_fenceOpenRegex.match(text); fenceOpen.hasMatch()) {
        const QString marker = fenceOpen.captured(1);
        const int markerStart = static_cast<int>(fenceOpen.capturedStart(1));
        const int markerLen = static_cast<int>(fenceOpen.capturedLength(1));
        setFormat(0, markerStart + markerLen, m_syntaxFormat);

        const int infoStart = static_cast<int>(fenceOpen.capturedStart(2));
        const int infoLen = static_cast<int>(fenceOpen.capturedLength(2));
        if (infoLen > 0) {
            setFormat(infoStart, infoLen, m_codeFenceLangFormat);
        }

        setCurrentBlockState(marker.startsWith(QLatin1Char('`')) ? FencedBacktick : FencedTilde);
        return;
    }

    setCurrentBlockState(Normal);

    if (text.isEmpty()) {
        return;
    }

    // 2. Horizontal rules (---, ***, ___).
    if (m_hrRegex.match(text).hasMatch()) {
        setFormat(0, static_cast<int>(text.size()), m_hrFormat);
        return;
    }

    // 3. ATX Headings (# through ######).
    if (const QRegularExpressionMatch headingMatch = m_headingRegex.match(text); headingMatch.hasMatch()) {
        const std::size_t level = static_cast<std::size_t>(
            std::clamp<qsizetype>(headingMatch.capturedLength(1), 1, 6));
        const QTextCharFormat& headingFmt = m_headingFormats[level - 1];

        const int markerLen = static_cast<int>(headingMatch.capturedLength(1) + headingMatch.capturedLength(2));
        const int titleStart = static_cast<int>(headingMatch.capturedStart(3));
        const int titleLen = static_cast<int>(headingMatch.capturedLength(3));

        QTextCharFormat mutedHeadingMarker = m_syntaxFormat;
        mutedHeadingMarker.setFontPointSize(headingFmt.fontPointSize());
        setFormat(0, markerLen, mutedHeadingMarker);
        setFormat(titleStart, titleLen, headingFmt);

        applyInlineRules(text, titleStart);
        return;
    }

    // 4. Blockquotes (> ...).
    if (const QRegularExpressionMatch quoteMatch = m_blockquoteRegex.match(text); quoteMatch.hasMatch()) {
        const int markerLen = static_cast<int>(quoteMatch.capturedLength(1));
        const int bodyStart = static_cast<int>(quoteMatch.capturedStart(2));
        const int bodyLen = static_cast<int>(quoteMatch.capturedLength(2));

        setFormat(0, markerLen, m_syntaxFormat);
        setFormat(bodyStart, bodyLen, m_blockquoteFormat);
        applyInlineRules(text, bodyStart);
        return;
    }

    // 5. Task list checkboxes (- [ ], - [x], - [X]).
    if (const QRegularExpressionMatch taskMatch = m_taskListRegex.match(text); taskMatch.hasMatch()) {
        const int bulletLen = static_cast<int>(taskMatch.capturedLength(1));
        const int boxStart = static_cast<int>(taskMatch.capturedStart(2));
        const int boxLen = static_cast<int>(taskMatch.capturedLength(2));
        const int checkStart = static_cast<int>(taskMatch.capturedStart(3));
        const QString checkChar = taskMatch.captured(3);
        const int bodyStart = static_cast<int>(taskMatch.capturedStart(4));
        const int bodyLen = static_cast<int>(taskMatch.capturedLength(4));

        const bool isChecked = (checkChar == QStringLiteral("x") || checkChar == QStringLiteral("X"));

        setFormat(0, bulletLen, m_listMarkerFormat);
        setFormat(boxStart, boxLen, m_syntaxFormat);
        if (isChecked) {
            setFormat(checkStart, 1, m_taskCheckedFormat);
            setFormat(bodyStart, bodyLen, m_taskCompletedTextFormat);
        } else {
            setFormat(boxStart, boxLen, m_taskUncheckedFormat);
        }

        applyInlineRules(text, bodyStart);
        return;
    }

    // 6. Standard unordered/ordered list markers.
    int inlineStartOffset = 0;
    if (const QRegularExpressionMatch listMatch = m_listMarkerRegex.match(text); listMatch.hasMatch()) {
        const int markerLen = static_cast<int>(listMatch.capturedLength(1));
        setFormat(0, markerLen, m_listMarkerFormat);
        inlineStartOffset = markerLen;
    }

    applyInlineRules(text, inlineStartOffset);
}

void MarkdownHighlighter::applyInlineRules(const QString& text, int startOffset)
{
    std::vector<std::pair<int, int>> protectedRanges;

    // Inline code (`...`) is matched first so delimiters inside code are ignored by emphasis & link rules.
    auto codeIt = m_inlineCodeRegex.globalMatch(text, startOffset);
    while (codeIt.hasNext()) {
        const QRegularExpressionMatch m = codeIt.next();
        const int fullStart = static_cast<int>(m.capturedStart(0));
        const int fullEnd = static_cast<int>(m.capturedEnd(0));
        protectedRanges.emplace_back(fullStart, fullEnd);

        const int openStart = static_cast<int>(m.capturedStart(1));
        const int openLen = static_cast<int>(m.capturedLength(1));
        const int bodyStart = static_cast<int>(m.capturedStart(2));
        const int bodyLen = static_cast<int>(m.capturedLength(2));
        const int closeStart = static_cast<int>(m.capturedStart(3));
        const int closeLen = static_cast<int>(m.capturedLength(3));

        QTextCharFormat mutedCodeTick = m_inlineCodeFormat;
        mutedCodeTick.setForeground(m_syntaxFormat.foreground());

        mergeSpanFormat(openStart, openLen, mutedCodeTick);
        mergeSpanFormat(bodyStart, bodyLen, m_inlineCodeFormat);
        mergeSpanFormat(closeStart, closeLen, mutedCodeTick);
    }

    // Wikilinks: [[Note]] and [[Note|Alias]] — protect from emphasis rules inside note titles.
    auto wikiIt = m_wikiLinkRegex.globalMatch(text, startOffset);
    while (wikiIt.hasNext()) {
        const QRegularExpressionMatch m = wikiIt.next();
        const int fullStart = static_cast<int>(m.capturedStart(0));
        const int fullEnd = static_cast<int>(m.capturedEnd(0));
        if (overlapsRange(protectedRanges, fullStart, fullEnd)) {
            continue;
        }
        protectedRanges.emplace_back(fullStart, fullEnd);

        const int openStart = static_cast<int>(m.capturedStart(1));
        const int openLen = static_cast<int>(m.capturedLength(1));
        const int targetStart = static_cast<int>(m.capturedStart(2));
        const int targetLen = static_cast<int>(m.capturedLength(2));
        const int pipeStart = static_cast<int>(m.capturedStart(3));
        const int pipeLen = static_cast<int>(m.capturedLength(3));
        const int aliasStart = static_cast<int>(m.capturedStart(4));
        const int aliasLen = static_cast<int>(m.capturedLength(4));
        const int closeStart = static_cast<int>(m.capturedStart(5));
        const int closeLen = static_cast<int>(m.capturedLength(5));

        mergeSpanFormat(openStart, openLen, m_syntaxFormat);
        if (pipeLen > 0 && aliasLen > 0) {
            mergeSpanFormat(targetStart, targetLen, m_wikiTargetMutedFormat);
            mergeSpanFormat(pipeStart, pipeLen, m_syntaxFormat);
            mergeSpanFormat(aliasStart, aliasLen, m_linkLabelFormat);
        } else {
            mergeSpanFormat(targetStart, targetLen, m_linkLabelFormat);
        }
        mergeSpanFormat(closeStart, closeLen, m_syntaxFormat);
    }

    auto applyDelimitedRule = [&](const QRegularExpression& regex, const QTextCharFormat& bodyFormat, bool protect) {
        auto it = regex.globalMatch(text, startOffset);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const int fullStart = static_cast<int>(m.capturedStart(0));
            const int fullEnd = static_cast<int>(m.capturedEnd(0));
            if (overlapsRange(protectedRanges, fullStart, fullEnd)) {
                continue;
            }

            const int openStart = static_cast<int>(m.capturedStart(1));
            const int openLen = static_cast<int>(m.capturedLength(1));
            const int bodyStart = static_cast<int>(m.capturedStart(2));
            const int bodyLen = static_cast<int>(m.capturedLength(2));
            const int closeStart = static_cast<int>(m.capturedStart(3));
            const int closeLen = static_cast<int>(m.capturedLength(3));

            mergeSpanFormat(openStart, openLen, m_syntaxFormat);
            mergeSpanFormat(bodyStart, bodyLen, bodyFormat);
            mergeSpanFormat(closeStart, closeLen, m_syntaxFormat);

            if (protect) {
                protectedRanges.emplace_back(fullStart, fullEnd);
            }
        }
    };

    // Apply ***bold+italic*** before **bold** and *italic* so tokens do not double-match.
    applyDelimitedRule(m_boldItalicRegex, m_boldItalicFormat, true);
    applyDelimitedRule(m_boldRegex, m_boldFormat, false);
    applyDelimitedRule(m_italicAsteriskRegex, m_italicFormat, false);
    applyDelimitedRule(m_italicUnderscoreRegex, m_italicFormat, false);
    applyDelimitedRule(m_strikeRegex, m_strikethroughFormat, false);

    // Standard Markdown links: [label](target)
    auto linkIt = m_markdownLinkRegex.globalMatch(text, startOffset);
    while (linkIt.hasNext()) {
        const QRegularExpressionMatch m = linkIt.next();
        const int fullStart = static_cast<int>(m.capturedStart(0));
        const int fullEnd = static_cast<int>(m.capturedEnd(0));
        if (overlapsRange(protectedRanges, fullStart, fullEnd)) {
            continue;
        }

        mergeSpanFormat(static_cast<int>(m.capturedStart(1)), static_cast<int>(m.capturedLength(1)), m_syntaxFormat);
        mergeSpanFormat(static_cast<int>(m.capturedStart(2)), static_cast<int>(m.capturedLength(2)), m_linkLabelFormat);
        mergeSpanFormat(static_cast<int>(m.capturedStart(3)), static_cast<int>(m.capturedLength(3)), m_syntaxFormat);
        mergeSpanFormat(static_cast<int>(m.capturedStart(4)), static_cast<int>(m.capturedLength(4)), m_syntaxFormat);
        mergeSpanFormat(static_cast<int>(m.capturedStart(5)), static_cast<int>(m.capturedLength(5)), m_syntaxFormat);
    }
}

void MarkdownHighlighter::mergeSpanFormat(int start, int count, const QTextCharFormat& overlay)
{
    if (count <= 0) {
        return;
    }

    int pos = start;
    const int end = start + count;
    while (pos < end) {
        const QTextCharFormat baseFmt = format(pos);
        int runEnd = pos + 1;
        while (runEnd < end && format(runEnd) == baseFmt) {
            ++runEnd;
        }

        QTextCharFormat merged = baseFmt;
        merged.merge(overlay);
        setFormat(pos, runEnd - pos, merged);
        pos = runEnd;
    }
}

// ---------------------------------------------------------------------------
// MarkdownEditor
// ---------------------------------------------------------------------------

MarkdownEditor::MarkdownEditor(QWidget* parent)
    : QPlainTextEdit(parent)
{
    setFrameShape(QFrame::NoFrame);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    setPlaceholderText(tr("Open a vault and select or create a Markdown note..."));
    document()->setDocumentMargin(24.0);
    viewport()->setMouseTracking(true);

    configureTypography();
    m_highlighter = new MarkdownHighlighter(document(), palette());
}

MarkdownHighlighter* MarkdownEditor::highlighter() const noexcept
{
    return m_highlighter;
}

QString MarkdownEditor::wikilinkAtPosition(const QPoint& viewportPos) const
{
    const QTextCursor cursor = cursorForPosition(viewportPos);
    const QTextBlock block = cursor.block();
    if (!block.isValid()) {
        return {};
    }

    // Ignore lines inside fenced code blocks or fence delimiters.
    if (block.userState() > 0) {
        return {};
    }

    const QString line = block.text();
    if (isFenceLine(line)) {
        return {};
    }

    const qsizetype col = cursor.positionInBlock();
    const qsizetype len = line.size();
    qsizetype i = 0;

    while (i < len) {
        // Skip inline code spans (`...`).
        if (line.at(i) == QLatin1Char('`')) {
            qsizetype tickCount = 0;
            while (i + tickCount < len && line.at(i + tickCount) == QLatin1Char('`')) {
                ++tickCount;
            }
            const QString closingTicks(tickCount, QLatin1Char('`'));
            const qsizetype closePos = line.indexOf(closingTicks, i + tickCount);
            if (closePos >= 0) {
                i = closePos + tickCount;
                continue;
            }
            i += tickCount;
            continue;
        }

        if (i + 1 < len && line.at(i) == QLatin1Char('[') && line.at(i + 1) == QLatin1Char('[')) {
            const qsizetype closePos = line.indexOf(QStringLiteral("]]"), i + 2);
            if (closePos > i + 2) {
                const qsizetype linkEnd = closePos + 2;
                if (col >= i && col < linkEnd) {
                    const QString inner = line.mid(i + 2, closePos - (i + 2));
                    if (!inner.contains(QLatin1Char('[')) && !inner.contains(QLatin1Char(']'))) {
                        const qsizetype pipePos = inner.indexOf(QLatin1Char('|'));
                        const QString target = (pipePos >= 0) ? inner.left(pipePos).trimmed() : inner.trimmed();
                        return target;
                    }
                }
                i = linkEnd;
                continue;
            }
        }

        ++i;
    }

    return {};
}

void MarkdownEditor::configureTypography()
{
    QFont editorFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (editorFont.pointSizeF() <= 0.0 || editorFont.pointSizeF() < 11.0) {
        editorFont.setPointSizeF(11.0);
    }
    setFont(editorFont);
    document()->setDefaultFont(editorFont);

    const QFontMetricsF metrics(editorFont);
    setTabStopDistance(metrics.horizontalAdvance(QLatin1Char(' ')) * kTabSpaces);
}

void MarkdownEditor::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Tab && event->modifiers() == Qt::NoModifier) {
        indentSelection();
        event->accept();
        return;
    }

    if (event->key() == Qt::Key_Backtab) {
        outdentSelection();
        event->accept();
        return;
    }

    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && event->modifiers() == Qt::NoModifier) {
        handleReturnKey();
        event->accept();
        return;
    }

    QPlainTextEdit::keyPressEvent(event);
}

void MarkdownEditor::keyReleaseEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Control && m_pointingCursorActive) {
        setPointingCursor(false);
    }
    QPlainTextEdit::keyReleaseEvent(event);
}

void MarkdownEditor::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::ControlModifier)) {
        const QString target = wikilinkAtPosition(event->position().toPoint());
        if (!target.isEmpty()) {
            setPointingCursor(false);
            emit wikilinkActivated(target);
            event->accept();
            return;
        }
    }

    QPlainTextEdit::mousePressEvent(event);
}

void MarkdownEditor::mouseMoveEvent(QMouseEvent* event)
{
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        setPointingCursor(!wikilinkAtPosition(event->position().toPoint()).isEmpty());
    } else if (m_pointingCursorActive) {
        setPointingCursor(false);
    }

    QPlainTextEdit::mouseMoveEvent(event);
}

void MarkdownEditor::changeEvent(QEvent* event)
{
    QPlainTextEdit::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        if (m_highlighter) {
            m_highlighter->refreshPalette(palette());
        }
    }
}

void MarkdownEditor::indentSelection()
{
    QTextCursor cursor = textCursor();
    const QString spaces(kTabSpaces, QLatin1Char(' '));

    if (!cursor.hasSelection()) {
        cursor.insertText(spaces);
        return;
    }

    const int startPos = cursor.selectionStart();
    const int endPos = cursor.selectionEnd();

    QTextBlock startBlock = document()->findBlock(startPos);
    QTextBlock endBlock = document()->findBlock(endPos);

    // If selection ends exactly at column 0 of the last block, do not indent that trailing block.
    if (endBlock != startBlock && endPos == endBlock.position()) {
        endBlock = endBlock.previous();
    }

    cursor.beginEditBlock();
    for (QTextBlock block = startBlock; block.isValid(); block = block.next()) {
        QTextCursor lineCursor(block);
        lineCursor.insertText(spaces);
        if (block == endBlock) {
            break;
        }
    }
    cursor.endEditBlock();
}

void MarkdownEditor::outdentSelection()
{
    QTextCursor cursor = textCursor();
    const int startPos = cursor.hasSelection() ? cursor.selectionStart() : cursor.position();
    const int endPos = cursor.hasSelection() ? cursor.selectionEnd() : cursor.position();

    QTextBlock startBlock = document()->findBlock(startPos);
    QTextBlock endBlock = document()->findBlock(endPos);

    if (cursor.hasSelection() && endBlock != startBlock && endPos == endBlock.position()) {
        endBlock = endBlock.previous();
    }

    cursor.beginEditBlock();
    for (QTextBlock block = startBlock; block.isValid(); block = block.next()) {
        const QString lineText = block.text();
        int removeCount = 0;
        if (lineText.startsWith(QLatin1Char('\t'))) {
            removeCount = 1;
        } else {
            while (removeCount < kTabSpaces
                   && removeCount < lineText.size()
                   && lineText.at(removeCount) == QLatin1Char(' ')) {
                ++removeCount;
            }
        }

        if (removeCount > 0) {
            QTextCursor lineCursor(block);
            lineCursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, removeCount);
            lineCursor.removeSelectedText();
        }

        if (block == endBlock) {
            break;
        }
    }
    cursor.endEditBlock();
}

void MarkdownEditor::handleReturnKey()
{
    QTextCursor cursor = textCursor();
    const QString lineText = cursor.block().text();

    // Preserve current line's leading spaces for clean list & code indentation.
    int indentLen = 0;
    while (indentLen < lineText.size() && lineText.at(indentLen) == QLatin1Char(' ')) {
        ++indentLen;
    }

    const int colInBlock = cursor.positionInBlock();
    const int effectiveIndent = std::min(indentLen, colInBlock);

    cursor.beginEditBlock();
    cursor.insertBlock();
    if (effectiveIndent > 0) {
        cursor.insertText(lineText.left(effectiveIndent));
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
}

void MarkdownEditor::setPointingCursor(bool enabled)
{
    if (m_pointingCursorActive == enabled) {
        return;
    }
    m_pointingCursorActive = enabled;
    viewport()->setCursor(enabled ? Qt::PointingHandCursor : Qt::IBeamCursor);
}
