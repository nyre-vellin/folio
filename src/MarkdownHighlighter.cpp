#include "MarkdownHighlighter.h"

#include "NotionTheme.h"
#include "SheetIO.h"
#include "UiUtils.h"

#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImage>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPen>
#include <QRect>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizePolicy>
#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextOption>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace {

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

bool isImageExtension(const QString& fileName)
{
    const QString ext = QFileInfo(fileName).suffix().toLower();
    return ext == QStringLiteral("png")
        || ext == QStringLiteral("jpg")
        || ext == QStringLiteral("jpeg")
        || ext == QStringLiteral("webp")
        || ext == QStringLiteral("gif")
        || ext == QStringLiteral("bmp");
}

class BlockGutterWidget final : public QWidget
{
public:
    explicit BlockGutterWidget(MarkdownEditor* editor)
        : QWidget(editor)
        , m_editor(editor)
    {
        setMouseTracking(true);
        setCursor(Qt::PointingHandCursor);
        setContextMenuPolicy(Qt::CustomContextMenu);
        connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            m_editor->handleGutterContextMenu(pos, mapToGlobal(pos));
        });
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        m_editor->paintBlockGutter(event);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) {
            m_editor->handleGutterClick(event->position().toPoint(), event->modifiers());
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        m_editor->handleGutterHover(event->position().toPoint());
        QWidget::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent* event) override
    {
        m_editor->handleGutterLeave();
        QWidget::leaveEvent(event);
    }

private:
    MarkdownEditor* m_editor{nullptr};
};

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
    const NotionPalette np = NotionTheme::paletteFor(palette);

    const QColor mutedSyntax = UiUtils::blendColor(np.textPrimary, np.canvasBg, np.isDark ? 0.64 : 0.68);
    const QColor mutedQuote = np.textSecondary;
    const QColor inlineCodeInk = np.isDark ? QColor(QStringLiteral("#FF7B72")) : QColor(QStringLiteral("#EB5757"));
    const QColor codeBg = np.subtleBg;
    const QColor codeBlockBg = np.isDark ? QColor(QStringLiteral("#232323")) : QColor(QStringLiteral("#F7F6F3"));
    const QColor linkAccent = np.accent;
    const QColor mutedAccent = UiUtils::blendColor(linkAccent, np.canvasBg, np.isDark ? 0.35 : 0.38);

    const QFont docFont = document() ? document()->defaultFont() : QFont(NotionTheme::preferredProseFontFamily(), 11);
    const qreal basePt = docFont.pointSizeF() > 0.0 ? docFont.pointSizeF() : 11.5;

    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setPointSizeF(std::max(9.5, basePt - 1.0));

    m_syntaxFormat = QTextCharFormat{};
    m_syntaxFormat.setForeground(mutedSyntax);

    constexpr std::array<qreal, 6> headingDeltas = {9.5, 5.5, 2.5, 1.0, 0.5, 0.0};
    for (std::size_t i = 0; i < m_headingFormats.size(); ++i) {
        QTextCharFormat fmt;
        fmt.setFontWeight(QFont::Bold);
        fmt.setFontPointSize(basePt + headingDeltas[i]);
        fmt.setForeground(i <= 3 ? np.textPrimary : np.textSecondary);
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
    m_inlineCodeFormat.setForeground(inlineCodeInk);
    m_inlineCodeFormat.setBackground(codeBg);

    m_codeBlockFormat = QTextCharFormat{};
    m_codeBlockFormat.setFont(monoFont);
    m_codeBlockFormat.setForeground(np.textPrimary);
    m_codeBlockFormat.setBackground(codeBlockBg);

    m_codeFenceLangFormat = QTextCharFormat{};
    m_codeFenceLangFormat.setForeground(mutedQuote);
    m_codeFenceLangFormat.setFontItalic(true);

    m_blockquoteFormat = QTextCharFormat{};
    m_blockquoteFormat.setForeground(mutedQuote);
    m_blockquoteFormat.setFontItalic(true);

    m_calloutTagFormat = QTextCharFormat{};
    m_calloutTagFormat.setForeground(linkAccent);
    m_calloutTagFormat.setFontWeight(QFont::Bold);
    m_calloutTagFormat.setBackground(codeBg);

    m_listMarkerFormat = QTextCharFormat{};
    m_listMarkerFormat.setForeground(np.textSecondary);
    m_listMarkerFormat.setFontWeight(QFont::DemiBold);

    m_taskUncheckedFormat = QTextCharFormat{};
    m_taskUncheckedFormat.setForeground(linkAccent);
    m_taskUncheckedFormat.setFontWeight(QFont::Bold);

    m_taskCheckedFormat = QTextCharFormat{};
    m_taskCheckedFormat.setForeground(linkAccent);
    m_taskCheckedFormat.setFontWeight(QFont::Bold);

    m_taskCompletedTextFormat = QTextCharFormat{};
    m_taskCompletedTextFormat.setForeground(mutedQuote);
    m_taskCompletedTextFormat.setFontStrikeOut(true);

    m_linkLabelFormat = QTextCharFormat{};
    m_linkLabelFormat.setForeground(np.textPrimary);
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
        const QString infoStr = fenceOpen.captured(2);
        const bool isBacktick = marker.startsWith(QLatin1Char('`'));

        // CommonMark: backtick fence info strings cannot contain backticks (prevents inline ```code``` from opening a block).
        const bool closesInline = isBacktick && infoStr.contains(QLatin1Char('`'));
        if (!closesInline) {
            const int markerStart = static_cast<int>(fenceOpen.capturedStart(1));
            const int markerLen = static_cast<int>(fenceOpen.capturedLength(1));
            setFormat(0, markerStart + markerLen, m_syntaxFormat);

            const int infoStart = static_cast<int>(fenceOpen.capturedStart(2));
            const int infoLen = static_cast<int>(fenceOpen.capturedLength(2));
            if (infoLen > 0) {
                setFormat(infoStart, infoLen, m_codeFenceLangFormat);
            }

            setCurrentBlockState(isBacktick ? FencedBacktick : FencedTilde);
            return;
        }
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

    // 4. Blockquotes (> ...) & Notion Callouts.
    if (const QRegularExpressionMatch quoteMatch = m_blockquoteRegex.match(text); quoteMatch.hasMatch()) {
        const int markerLen = static_cast<int>(quoteMatch.capturedLength(1));
        const int bodyStart = static_cast<int>(quoteMatch.capturedStart(2));
        const int bodyLen = static_cast<int>(quoteMatch.capturedLength(2));

        setFormat(0, markerLen, m_syntaxFormat);
        setFormat(bodyStart, bodyLen, m_blockquoteFormat);

        static const QRegularExpression calloutRe(
            QStringLiteral(R"(^(\[!(?:NOTE|TIP|WARNING|INFO|IMPORTANT|CAUTION)\]))"),
            QRegularExpression::CaseInsensitiveOption);
        const QString bodyText = text.mid(bodyStart);
        if (const QRegularExpressionMatch calloutMatch = calloutRe.match(bodyText); calloutMatch.hasMatch()) {
            setFormat(bodyStart, static_cast<int>(calloutMatch.capturedLength(1)), m_calloutTagFormat);
        }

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

    // Inline code (`...` or ```...```) is matched first.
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

    // Wikilinks: [[Note]] and [[Note|Alias]]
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
    setObjectName(QStringLiteral("NotionMarkdownEditor"));
    setFrameShape(QFrame::NoFrame);
    setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    setPlaceholderText(tr("Press '/' for commands, '[[' to link a page, or start writing..."));
    document()->setDocumentMargin(12.0);
    setViewportMargins(kBlockGutterWidth, 0, 0, 0);
    viewport()->setMouseTracking(true);

    configureTypography();
    m_highlighter = new MarkdownHighlighter(document(), palette());

    m_blockGutter = new BlockGutterWidget(this);
    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& rect, int dy) {
        if (dy != 0) {
            m_blockGutter->scroll(0, dy);
        } else {
            m_blockGutter->update(0, rect.y(), m_blockGutter->width(), rect.height());
        }
    });

    m_slashMenu = new SlashCommandMenu(this);
    connect(m_slashMenu, &SlashCommandMenu::commandChosen, this, &MarkdownEditor::onSlashCommandChosen);

    m_wikilinkMenu = new WikilinkMenu(this);
    connect(m_wikilinkMenu, &WikilinkMenu::pageChosen, this, &MarkdownEditor::onWikilinkChosen);

    setupSelectionFormatBar();

    m_formatBarTimer = new QTimer(this);
    m_formatBarTimer->setSingleShot(true);
    m_formatBarTimer->setInterval(120);
    connect(m_formatBarTimer, &QTimer::timeout, this, &MarkdownEditor::updateSelectionFormatBar);
    connect(this, &QPlainTextEdit::selectionChanged, this, [this]() {
        if (!textCursor().hasSelection()) {
            dismissFormatBar();
        } else {
            m_formatBarTimer->start();
        }
    });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &MarkdownEditor::dismissFormatBar);

    m_embeddedHeightTimer = new QTimer(this);
    m_embeddedHeightTimer->setSingleShot(true);
    m_embeddedHeightTimer->setInterval(0);
    connect(m_embeddedHeightTimer, &QTimer::timeout, this, &MarkdownEditor::updateEmbeddedHeight);
    connect(document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this]() {
        if (m_embeddedInScrollArea && m_embeddedHeightTimer) {
            m_embeddedHeightTimer->start();
        }
    });
    connect(this, &QPlainTextEdit::textChanged, this, [this]() {
        if (m_embeddedInScrollArea && m_embeddedHeightTimer) {
            m_embeddedHeightTimer->start();
        }
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this]() {
        if (m_embeddedInScrollArea) {
            const QRect cr = cursorRect().translated(viewportMargins().left(), viewportMargins().top());
            emit cursorViewportRectChanged(cr);
        }
    });

    applyNotionEditorStyle();
}

void MarkdownEditor::setEmbeddedInScrollArea(bool embedded)
{
    m_embeddedInScrollArea = embedded;
    if (embedded) {
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
        updateEmbeddedHeight();
    } else {
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setMinimumHeight(0);
        setMaximumHeight(QWIDGETSIZE_MAX);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
}

void MarkdownEditor::updateEmbeddedHeight()
{
    if (!m_embeddedInScrollArea) {
        return;
    }

    qreal totalHeight = document()->documentMargin() * 2.0 + 18.0;
    const qreal fallbackLineHeight = std::max<qreal>(18.0, QFontMetricsF(font()).lineSpacing());
    for (QTextBlock block = document()->begin(); block.isValid(); block = block.next()) {
        if (!block.isVisible()) {
            continue;
        }
        const QRectF br = blockBoundingRect(block);
        totalHeight += (br.height() > 0.0) ? br.height() : fallbackLineHeight;
    }

    const int targetHeight = std::max(320, static_cast<int>(std::ceil(totalHeight)));
    if (minimumHeight() != targetHeight || maximumHeight() != targetHeight) {
        setMinimumHeight(targetHeight);
        setMaximumHeight(targetHeight);
        updateGeometry();
    }
}

void MarkdownEditor::applyPageTypography(NotionTheme::PageFontStyle fontStyle, bool smallText, int zoomDelta)
{
    const qreal basePt = smallText ? 9.8 : 11.5;
    const qreal effectivePt = std::max(7.5, basePt + static_cast<qreal>(zoomDelta));

    QFont f(NotionTheme::fontFamilyForStyle(fontStyle));
    f.setPointSizeF(effectivePt);
    f.setStyleHint(fontStyle == NotionTheme::PageFontStyle::Mono
                       ? QFont::Monospace
                       : (fontStyle == NotionTheme::PageFontStyle::Serif ? QFont::Serif : QFont::SansSerif));
    setFont(f);
    document()->setDefaultFont(f);

    const qreal spaceWidth = QFontMetricsF(f).horizontalAdvance(QLatin1Char(' '));
    setTabStopDistance(spaceWidth * static_cast<qreal>(kTabSpaces));

    if (m_highlighter) {
        m_highlighter->refreshPalette(palette());
    }
    if (m_embeddedInScrollArea && m_embeddedHeightTimer) {
        m_embeddedHeightTimer->start();
    }
}

void MarkdownEditor::setDocumentContext(const QString& vaultPath, const QString& noteDirPath)
{
    m_vaultPath = vaultPath;
    m_noteDirPath = noteDirPath;
}

void MarkdownEditor::setWikilinkProvider(
    std::function<QVector<VaultIndex::PageSummary>(const QString& query)> provider)
{
    m_wikilinkProvider = std::move(provider);
}

void MarkdownEditor::setupSelectionFormatBar()
{
    m_formatBar = new QFrame(this, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    m_formatBar->setObjectName(QStringLiteral("NotionFormatBar"));
    m_formatBar->setAttribute(Qt::WA_ShowWithoutActivating);
    m_formatBar->setFocusPolicy(Qt::NoFocus);

    auto* barLayout = new QHBoxLayout(m_formatBar);
    barLayout->setContentsMargins(6, 4, 6, 4);
    barLayout->setSpacing(2);

    auto addFmtBtn = [this, barLayout](const QString& label, const QString& tip, bool bold, bool italic, auto handler) {
        auto* btn = new QToolButton(m_formatBar);
        btn->setText(label);
        btn->setToolTip(tip);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setAutoRaise(true);
        btn->setCursor(Qt::PointingHandCursor);
        QFont f = btn->font();
        f.setPointSizeF(9.5);
        f.setBold(bold);
        f.setItalic(italic);
        btn->setFont(f);
        connect(btn, &QToolButton::clicked, this, [this, handler]() {
            handler();
            dismissFormatBar();
        });
        barLayout->addWidget(btn);
    };

    addFmtBtn(QStringLiteral("B"), tr("Bold (Ctrl+B)"), true, false, [this]() {
        wrapSelection(QStringLiteral("**"), QStringLiteral("**"));
    });
    addFmtBtn(QStringLiteral("I"), tr("Italic (Ctrl+I)"), false, true, [this]() {
        wrapSelection(QStringLiteral("*"), QStringLiteral("*"));
    });
    addFmtBtn(QStringLiteral("S"), tr("Strikethrough (Ctrl+Shift+S)"), false, false, [this]() {
        wrapSelection(QStringLiteral("~~"), QStringLiteral("~~"));
    });
    addFmtBtn(QStringLiteral("</>"), tr("Inline Code (Ctrl+E)"), false, false, [this]() {
        wrapSelection(QStringLiteral("`"), QStringLiteral("`"));
    });
    addFmtBtn(QStringLiteral("H1"), tr("Heading 1 (Ctrl+Shift+1)"), true, false, [this]() {
        toggleHeadingLevel(1);
    });
    addFmtBtn(QStringLiteral("H2"), tr("Heading 2 (Ctrl+Shift+2)"), true, false, [this]() {
        toggleHeadingLevel(2);
    });
    addFmtBtn(QStringLiteral("☐"), tr("To-do (Ctrl+Shift+4)"), false, false, [this]() {
        toggleTodoPrefix();
    });
    addFmtBtn(QStringLiteral("[[]]"), tr("Link to Page"), false, false, [this]() {
        wrapSelection(QStringLiteral("[["), QStringLiteral("]]"));
    });

    m_formatBar->hide();
}

void MarkdownEditor::applyNotionEditorStyle()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());

    setStyleSheet(QStringLiteral(
        "#NotionMarkdownEditor {"
        "  background-color: %1;"
        "  color: %2;"
        "  selection-background-color: %3;"
        "  selection-color: %2;"
        "}")
                      .arg(np.canvasBg.name(),
                           np.textPrimary.name(),
                           np.isDark ? QStringLiteral("#264F78") : QStringLiteral("#CFE4FA")));

    if (m_formatBar) {
        m_formatBar->setStyleSheet(QStringLiteral(
            "QFrame#NotionFormatBar {"
            "  background-color: %1;"
            "  border: 1px solid %2;"
            "  border-radius: 7px;"
            "}"
            "QFrame#NotionFormatBar QToolButton {"
            "  color: %3;"
            "  padding: 3px 7px;"
            "  border-radius: 4px;"
            "}"
            "QFrame#NotionFormatBar QToolButton:hover {"
            "  background-color: %4;"
            "}")
                                       .arg(np.elevatedBg.name(),
                                            np.strongBorder.name(),
                                            np.textPrimary.name(),
                                            np.subtleBg.name()));
    }
}

MarkdownHighlighter* MarkdownEditor::highlighter() const noexcept
{
    return m_highlighter;
}

void MarkdownEditor::dismissSlashMenu()
{
    m_slashTriggerPos = -1;
    if (m_slashMenu && m_slashMenu->isVisible()) {
        m_slashMenu->hide();
    }
}

void MarkdownEditor::dismissWikilinkMenu()
{
    m_wikilinkTriggerPos = -1;
    if (m_wikilinkMenu && m_wikilinkMenu->isVisible()) {
        m_wikilinkMenu->hide();
    }
}

void MarkdownEditor::dismissFormatBar()
{
    if (m_formatBarTimer) {
        m_formatBarTimer->stop();
    }
    if (m_formatBar && m_formatBar->isVisible()) {
        m_formatBar->hide();
    }
}

void MarkdownEditor::wrapSelection(const QString& prefix, const QString& suffix)
{
    if (isReadOnly()) {
        return;
    }

    QTextCursor cursor = textCursor();
    cursor.beginEditBlock();
    if (cursor.hasSelection()) {
        const QString selected = cursor.selectedText();
        if (selected.startsWith(prefix) && selected.endsWith(suffix)
            && selected.size() >= prefix.size() + suffix.size()) {
            cursor.insertText(selected.mid(prefix.size(), selected.size() - prefix.size() - suffix.size()));
        } else {
            cursor.insertText(prefix + selected + suffix);
        }
    } else {
        cursor.insertText(prefix + suffix);
        cursor.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, static_cast<int>(suffix.size()));
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
}

void MarkdownEditor::toggleHeadingLevel(int level)
{
    if (isReadOnly() || level < 1 || level > 6) {
        return;
    }

    QTextCursor cursor = textCursor();
    const QTextBlock block = cursor.block();
    const QString line = block.text();
    const QString targetPrefix = QString(level, QLatin1Char('#')) + QLatin1Char(' ');

    static const QRegularExpression existingHeadingRe(QStringLiteral(R"(^(#{1,6}\s+))"));
    const QRegularExpressionMatch match = existingHeadingRe.match(line);

    cursor.beginEditBlock();
    QTextCursor lineStart(block);
    if (match.hasMatch()) {
        const bool samePrefix = (match.captured(1) == targetPrefix);
        lineStart.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, static_cast<int>(match.capturedLength(1)));
        lineStart.removeSelectedText();
        if (!samePrefix) {
            lineStart.insertText(targetPrefix);
        }
    } else {
        lineStart.insertText(targetPrefix);
    }
    cursor.endEditBlock();
}

void MarkdownEditor::toggleTodoPrefix()
{
    if (isReadOnly()) {
        return;
    }

    QTextCursor cursor = textCursor();
    const QTextBlock block = cursor.block();
    const QString line = block.text();

    static const QRegularExpression todoRe(QStringLiteral(R"(^(\s*)-\s+\[([ xX])\]\s+)"));
    const QRegularExpressionMatch match = todoRe.match(line);

    cursor.beginEditBlock();
    QTextCursor lineCursor(block);
    if (match.hasMatch()) {
        const int indentLen = static_cast<int>(match.capturedLength(1));
        const int prefixLen = static_cast<int>(match.capturedLength(0));
        lineCursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, indentLen);
        lineCursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, prefixLen - indentLen);
        lineCursor.removeSelectedText();
    } else {
        int indentLen = 0;
        while (indentLen < line.size() && line.at(indentLen) == QLatin1Char(' ')) {
            ++indentLen;
        }
        lineCursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, indentLen);
        lineCursor.insertText(QStringLiteral("- [ ] "));
    }
    cursor.endEditBlock();
}

void MarkdownEditor::moveCurrentBlock(int direction)
{
    if (isReadOnly() || (direction != -1 && direction != 1)) {
        return;
    }

    const QTextCursor origCursor = textCursor();
    const QTextBlock curBlock = origCursor.block();
    if (!curBlock.isValid()) {
        return;
    }

    const QTextBlock swapBlock = (direction < 0) ? curBlock.previous() : curBlock.next();
    if (!swapBlock.isValid()) {
        return;
    }

    const int col = origCursor.positionInBlock();
    const QString curText = curBlock.text();
    const QString swapText = swapBlock.text();

    QTextCursor editCursor(document());
    editCursor.beginEditBlock();

    const QTextBlock firstBlock = (direction < 0) ? swapBlock : curBlock;
    const QTextBlock secondBlock = (direction < 0) ? curBlock : swapBlock;
    const QString newFirstText = (direction < 0) ? curText : swapText;
    const QString newSecondText = (direction < 0) ? swapText : curText;

    editCursor.setPosition(firstBlock.position());
    editCursor.setPosition(secondBlock.position() + secondBlock.length() - 1, QTextCursor::KeepAnchor);
    editCursor.insertText(newFirstText + QLatin1Char('\n') + newSecondText);
    editCursor.endEditBlock();

    const int targetBlockNum = swapBlock.blockNumber();
    const QTextBlock newCurBlock = document()->findBlockByNumber(targetBlockNum);
    if (newCurBlock.isValid()) {
        QTextCursor restored(newCurBlock);
        restored.setPosition(newCurBlock.position() + std::min(col, static_cast<int>(newCurBlock.text().size())));
        setTextCursor(restored);
    }
}

void MarkdownEditor::duplicateCurrentBlock()
{
    if (isReadOnly()) {
        return;
    }

    QTextCursor cursor = textCursor();
    const QTextBlock block = cursor.block();
    if (!block.isValid()) {
        return;
    }

    const QString line = block.text();
    const int col = cursor.positionInBlock();

    cursor.beginEditBlock();
    cursor.movePosition(QTextCursor::EndOfBlock);
    cursor.insertBlock();
    cursor.insertText(line);
    cursor.endEditBlock();

    const QTextBlock duplicated = cursor.block();
    if (duplicated.isValid()) {
        cursor.setPosition(duplicated.position() + std::min(col, static_cast<int>(duplicated.text().size())));
        setTextCursor(cursor);
    }
}

void MarkdownEditor::deleteCurrentBlock()
{
    if (isReadOnly()) {
        return;
    }

    QTextCursor cursor = textCursor();
    const QTextBlock block = cursor.block();
    if (!block.isValid()) {
        return;
    }

    cursor.beginEditBlock();
    if (document()->blockCount() == 1) {
        cursor.select(QTextCursor::BlockUnderCursor);
        cursor.removeSelectedText();
    } else if (block.next().isValid()) {
        cursor.setPosition(block.position());
        cursor.setPosition(block.next().position(), QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    } else {
        cursor.setPosition(block.previous().position() + block.previous().length() - 1);
        cursor.setPosition(block.position() + block.text().size(), QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
}

void MarkdownEditor::paintBlockGutter(QPaintEvent* event)
{
    const NotionPalette np = NotionTheme::paletteFor(palette());
    QPainter p(m_blockGutter);
    p.fillRect(event->rect(), np.canvasBg);

    if (isReadOnly() || m_hoveredBlockNumber < 0) {
        return;
    }

    const QTextBlock block = document()->findBlockByNumber(m_hoveredBlockNumber);
    if (!block.isValid() || !block.isVisible()) {
        return;
    }

    const QRectF geom = blockBoundingGeometry(block).translated(contentOffset());
    if (geom.bottom() < event->rect().top() || geom.top() > event->rect().bottom()) {
        return;
    }

    const int btnSize = 20;
    const int x = (kBlockGutterWidth - btnSize) / 2;
    const int y = static_cast<int>(geom.top() + std::max(0.0, (geom.height() - btnSize) * 0.5));
    const QRect btnRect(x, y, btnSize, btnSize);

    p.setRenderHint(QPainter::Antialiasing, true);
    if (m_gutterPlusHovered) {
        p.setPen(Qt::NoPen);
        p.setBrush(np.subtleBg);
        p.drawRoundedRect(btnRect, 4, 4);
    }

    QPen plusPen(m_gutterPlusHovered ? np.textPrimary : np.textTertiary, 1.4, Qt::SolidLine, Qt::RoundCap);
    p.setPen(plusPen);
    const QPointF c = btnRect.center();
    p.drawLine(QPointF(c.x() - 4.0, c.y()), QPointF(c.x() + 4.0, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - 4.0), QPointF(c.x(), c.y() + 4.0));
}

void MarkdownEditor::handleGutterHover(const QPoint& gutterPos)
{
    const QTextCursor c = cursorForPosition(QPoint(2, gutterPos.y()));
    const int blockNum = c.block().isValid() ? c.block().blockNumber() : -1;
    if (blockNum != m_hoveredBlockNumber || !m_gutterPlusHovered) {
        m_hoveredBlockNumber = blockNum;
        m_gutterPlusHovered = (blockNum >= 0);
        m_blockGutter->update();
    }
}

void MarkdownEditor::handleGutterLeave()
{
    if (m_gutterPlusHovered) {
        m_gutterPlusHovered = false;
        m_blockGutter->update();
    }
}

void MarkdownEditor::handleGutterClick(const QPoint& gutterPos, Qt::KeyboardModifiers modifiers)
{
    if (isReadOnly()) {
        return;
    }

    const QTextCursor hit = cursorForPosition(QPoint(2, gutterPos.y()));
    const QTextBlock block = hit.block();
    if (!block.isValid()) {
        return;
    }

    if (modifiers.testFlag(Qt::ShiftModifier)) {
        showBlockActionsMenuForBlock(block.blockNumber(), m_blockGutter->mapToGlobal(gutterPos));
        return;
    }

    QTextCursor cursor(block);
    if (!block.text().trimmed().isEmpty()) {
        cursor.movePosition(QTextCursor::EndOfBlock);
        cursor.insertBlock();
    }
    cursor.insertText(QStringLiteral("/"));
    setTextCursor(cursor);
    setFocus();

    m_slashTriggerPos = cursor.position() - 1;
    const QRect rect = cursorRect();
    const QPoint globalPos = viewport()->mapToGlobal(QPoint(rect.left(), rect.bottom() + 4));
    m_slashMenu->openAt(globalPos, QString{});
}

void MarkdownEditor::handleGutterContextMenu(const QPoint& gutterPos, const QPoint& globalPos)
{
    if (isReadOnly()) {
        return;
    }

    const QTextCursor hit = cursorForPosition(QPoint(2, gutterPos.y()));
    if (!hit.block().isValid()) {
        return;
    }
    showBlockActionsMenuForBlock(hit.block().blockNumber(), globalPos);
}

void MarkdownEditor::showBlockActionsMenuForBlock(int blockNumber, const QPoint& globalPos)
{
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid()) {
        return;
    }

    setTextCursor(QTextCursor(block));
    setFocus();

    QMenu menu(this);
    QMenu* turnInto = menu.addMenu(tr("Turn into"));
    connect(turnInto->addAction(tr("Text")), &QAction::triggered, this, [this, blockNumber]() {
        setBlockPrefix(blockNumber, QString{});
    });
    connect(turnInto->addAction(tr("Heading 1")), &QAction::triggered, this, [this, blockNumber]() {
        setBlockPrefix(blockNumber, QStringLiteral("# "));
    });
    connect(turnInto->addAction(tr("Heading 2")), &QAction::triggered, this, [this, blockNumber]() {
        setBlockPrefix(blockNumber, QStringLiteral("## "));
    });
    connect(turnInto->addAction(tr("Heading 3")), &QAction::triggered, this, [this, blockNumber]() {
        setBlockPrefix(blockNumber, QStringLiteral("### "));
    });
    connect(turnInto->addAction(tr("To-do list")), &QAction::triggered, this, [this, blockNumber]() {
        setBlockPrefix(blockNumber, QStringLiteral("- [ ] "));
    });
    connect(turnInto->addAction(tr("Bulleted list")), &QAction::triggered, this, [this, blockNumber]() {
        setBlockPrefix(blockNumber, QStringLiteral("- "));
    });
    connect(turnInto->addAction(tr("Quote")), &QAction::triggered, this, [this, blockNumber]() {
        setBlockPrefix(blockNumber, QStringLiteral("> "));
    });
    connect(turnInto->addAction(tr("Callout — Note")), &QAction::triggered, this, [this, blockNumber]() {
        setBlockPrefix(blockNumber, QStringLiteral("> [!NOTE] "));
    });

    menu.addSeparator();
    QAction* moveUpAct = menu.addAction(tr("Move Up (Alt+↑)"));
    moveUpAct->setEnabled(block.previous().isValid());
    connect(moveUpAct, &QAction::triggered, this, [this]() { moveCurrentBlock(-1); });

    QAction* moveDownAct = menu.addAction(tr("Move Down (Alt+↓)"));
    moveDownAct->setEnabled(block.next().isValid());
    connect(moveDownAct, &QAction::triggered, this, [this]() { moveCurrentBlock(1); });

    QAction* dupAct = menu.addAction(tr("Duplicate Block (Ctrl+D)"));
    connect(dupAct, &QAction::triggered, this, &MarkdownEditor::duplicateCurrentBlock);

    QAction* delAct = menu.addAction(tr("Delete Block"));
    connect(delAct, &QAction::triggered, this, &MarkdownEditor::deleteCurrentBlock);

    menu.exec(globalPos);
}

void MarkdownEditor::setBlockPrefix(int blockNumber, const QString& prefix)
{
    const QTextBlock block = document()->findBlockByNumber(blockNumber);
    if (!block.isValid() || isReadOnly()) {
        return;
    }

    static const QRegularExpression existingPrefixRe(
        QStringLiteral(R"(^\s*(?:#{1,6}\s+|-\s+\[[ xX]\]\s+|[-*+]\s+|\d+[.)]\s+|>\s*(?:\[![A-Za-z]+\]\s*)?))"));
    const QString line = block.text();
    const QRegularExpressionMatch m = existingPrefixRe.match(line);

    QTextCursor c(block);
    c.beginEditBlock();
    if (m.hasMatch()) {
        c.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, static_cast<int>(m.capturedLength(0)));
        c.removeSelectedText();
    }
    if (!prefix.isEmpty()) {
        c.insertText(prefix);
    }
    c.endEditBlock();
    setTextCursor(c);
}

QString MarkdownEditor::wikilinkAtPosition(const QPoint& viewportPos) const
{
    const QTextCursor cursor = cursorForPosition(viewportPos);
    const QTextBlock block = cursor.block();
    if (!block.isValid() || block.userState() > 0) {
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
                        return (pipePos >= 0) ? inner.left(pipePos).trimmed() : inner.trimmed();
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

QString MarkdownEditor::markdownLinkAtPosition(const QPoint& viewportPos) const
{
    const QTextCursor cursor = cursorForPosition(viewportPos);
    const QTextBlock block = cursor.block();
    if (!block.isValid() || block.userState() > 0) {
        return {};
    }

    const QString line = block.text();
    const qsizetype col = cursor.positionInBlock();
    static const QRegularExpression linkRe(QStringLiteral(R"(\[([^\]]+)\]\(([^)\s]+)\))"));

    auto it = linkRe.globalMatch(line);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        if (col >= m.capturedStart(0) && col < m.capturedEnd(0)) {
            if (m.capturedStart(0) > 0 && line.at(m.capturedStart(0) - 1) == QLatin1Char('!')) {
                continue;
            }
            return m.captured(2).trimmed();
        }
    }
    return {};
}

void MarkdownEditor::configureTypography()
{
    QFont editorFont(NotionTheme::preferredProseFontFamily());
    editorFont.setPointSizeF(11.5);
    editorFont.setStyleStrategy(QFont::PreferAntialias);
    setFont(editorFont);
    document()->setDefaultFont(editorFont);

    const QFontMetricsF metrics(editorFont);
    setTabStopDistance(metrics.horizontalAdvance(QLatin1Char(' ')) * kTabSpaces);
}

void MarkdownEditor::keyPressEvent(QKeyEvent* event)
{
    dismissFormatBar();

    if (m_slashMenu && m_slashMenu->isVisible()) {
        if (event->key() == Qt::Key_Up) {
            m_slashMenu->moveSelection(-1);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Down) {
            m_slashMenu->moveSelection(1);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Escape) {
            dismissSlashMenu();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Tab) {
            if (m_slashMenu->acceptCurrentSelection()) {
                event->accept();
                return;
            }
        }
    }

    if (m_wikilinkMenu && m_wikilinkMenu->isVisible()) {
        if (event->key() == Qt::Key_Up) {
            m_wikilinkMenu->moveSelection(-1);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Down) {
            m_wikilinkMenu->moveSelection(1);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Escape) {
            dismissWikilinkMenu();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Tab) {
            if (m_wikilinkMenu->acceptCurrentSelection()) {
                event->accept();
                return;
            }
        }
    }

    const Qt::KeyboardModifiers mods = event->modifiers();
    if (!isReadOnly() && mods == Qt::AltModifier) {
        if (event->key() == Qt::Key_Up) {
            moveCurrentBlock(-1);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Down) {
            moveCurrentBlock(1);
            event->accept();
            return;
        }
    }
    if (!isReadOnly() && mods == Qt::ControlModifier) {
        if (event->key() == Qt::Key_B) {
            wrapSelection(QStringLiteral("**"), QStringLiteral("**"));
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_I) {
            wrapSelection(QStringLiteral("*"), QStringLiteral("*"));
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_E) {
            wrapSelection(QStringLiteral("`"), QStringLiteral("`"));
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_D) {
            duplicateCurrentBlock();
            event->accept();
            return;
        }
    }
    if (!isReadOnly() && mods == (Qt::ControlModifier | Qt::ShiftModifier)) {
        if (event->key() == Qt::Key_S) {
            wrapSelection(QStringLiteral("~~"), QStringLiteral("~~"));
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_1 || event->key() == Qt::Key_Exclam) {
            toggleHeadingLevel(1);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_2 || event->key() == Qt::Key_At) {
            toggleHeadingLevel(2);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_3 || event->key() == Qt::Key_NumberSign) {
            toggleHeadingLevel(3);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_4 || event->key() == Qt::Key_Dollar) {
            toggleTodoPrefix();
            event->accept();
            return;
        }
    }

    if (event->key() == Qt::Key_Tab && mods == Qt::NoModifier) {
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
        && mods == Qt::NoModifier) {
        handleReturnKey();
        event->accept();
        return;
    }

    QPlainTextEdit::keyPressEvent(event);

    if (!isReadOnly()) {
        if (event->text() == QStringLiteral("/")) {
            const QTextCursor cursor = textCursor();
            const int pos = cursor.position();
            const int col = cursor.positionInBlock();
            const QString line = cursor.block().text();
            const bool insideCodeFence = cursor.block().userState() > 0;
            const bool atValidTrigger = !insideCodeFence
                && (col == 1 || (col > 1 && line.at(col - 2).isSpace()));
            if (atValidTrigger) {
                dismissWikilinkMenu();
                m_slashTriggerPos = pos - 1;
                const QRect rect = cursorRect();
                const QPoint globalPos = viewport()->mapToGlobal(QPoint(rect.left(), rect.bottom() + 4));
                m_slashMenu->openAt(globalPos, QString{});
                return;
            }
        } else if (m_slashTriggerPos >= 0) {
            updateSlashMenuAfterEdit();
        }

        if (event->text() == QStringLiteral("[") && m_wikilinkProvider) {
            const QTextCursor cursor = textCursor();
            const int col = cursor.positionInBlock();
            const QString line = cursor.block().text();
            const bool insideCodeFence = cursor.block().userState() > 0;
            if (!insideCodeFence && col >= 2 && line.mid(col - 2, 2) == QStringLiteral("[[")) {
                dismissSlashMenu();
                m_wikilinkTriggerPos = cursor.position() - 2;
                const QVector<VaultIndex::PageSummary> candidates = m_wikilinkProvider(QString{});
                if (!candidates.isEmpty()) {
                    const QRect rect = cursorRect();
                    const QPoint globalPos = viewport()->mapToGlobal(QPoint(rect.left(), rect.bottom() + 4));
                    m_wikilinkMenu->openAt(globalPos, candidates);
                } else {
                    m_wikilinkTriggerPos = -1;
                }
                return;
            }
        } else if (m_wikilinkTriggerPos >= 0) {
            updateWikilinkMenuAfterEdit();
        }
    }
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
    dismissSlashMenu();
    dismissWikilinkMenu();
    dismissFormatBar();

    if (event->button() == Qt::LeftButton && event->modifiers().testFlag(Qt::ControlModifier)) {
        const QString wikiTarget = wikilinkAtPosition(event->position().toPoint());
        if (!wikiTarget.isEmpty()) {
            setPointingCursor(false);
            emit wikilinkActivated(wikiTarget);
            event->accept();
            return;
        }
        const QString mdTarget = markdownLinkAtPosition(event->position().toPoint());
        if (!mdTarget.isEmpty()) {
            setPointingCursor(false);
            emit markdownLinkActivated(mdTarget);
            event->accept();
            return;
        }
    }

    if (event->button() == Qt::LeftButton && event->modifiers() == Qt::NoModifier && !isReadOnly()) {
        if (tryToggleCheckboxAtPosition(event->position().toPoint())) {
            event->accept();
            return;
        }
    }

    QPlainTextEdit::mousePressEvent(event);
}

void MarkdownEditor::mouseMoveEvent(QMouseEvent* event)
{
    const QPoint pos = event->position().toPoint();

    const QTextCursor hoverCursor = cursorForPosition(pos);
    const int blockNum = hoverCursor.block().isValid() ? hoverCursor.block().blockNumber() : -1;
    if (blockNum != m_hoveredBlockNumber) {
        m_hoveredBlockNumber = blockNum;
        m_gutterPlusHovered = false;
        m_blockGutter->update();
    }

    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        setPointingCursor(!wikilinkAtPosition(pos).isEmpty() || !markdownLinkAtPosition(pos).isEmpty());
    } else if (m_pointingCursorActive) {
        setPointingCursor(false);
    }

    QPlainTextEdit::mouseMoveEvent(event);
}

void MarkdownEditor::mouseReleaseEvent(QMouseEvent* event)
{
    QPlainTextEdit::mouseReleaseEvent(event);
    if (!isReadOnly() && textCursor().hasSelection()) {
        m_formatBarTimer->start();
    }
}

void MarkdownEditor::wheelEvent(QWheelEvent* event)
{
    if (m_embeddedInScrollArea) {
        // Bubble wheel/trackpad scrolling seamlessly to the unified page QScrollArea.
        event->ignore();
        return;
    }
    QPlainTextEdit::wheelEvent(event);
}

void MarkdownEditor::leaveEvent(QEvent* event)
{
    if (!m_gutterPlusHovered && m_hoveredBlockNumber != -1) {
        m_hoveredBlockNumber = -1;
        m_blockGutter->update();
    }
    QPlainTextEdit::leaveEvent(event);
}

void MarkdownEditor::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect cr = contentsRect();
    m_blockGutter->setGeometry(QRect(cr.left(), cr.top(), kBlockGutterWidth, cr.height()));

    if (m_embeddedInScrollArea && event->size().width() != m_lastEmbeddedWidth) {
        m_lastEmbeddedWidth = event->size().width();
        if (m_embeddedHeightTimer) {
            m_embeddedHeightTimer->start();
        }
    }
}

void MarkdownEditor::focusOutEvent(QFocusEvent* event)
{
    dismissSlashMenu();
    dismissWikilinkMenu();
    dismissFormatBar();
    QPlainTextEdit::focusOutEvent(event);
}

void MarkdownEditor::changeEvent(QEvent* event)
{
    if (m_inChangeEvent) {
        return;
    }
    m_inChangeEvent = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{m_inChangeEvent};

    QPlainTextEdit::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        applyNotionEditorStyle();
        if (m_highlighter) {
            m_highlighter->refreshPalette(palette());
        }
        if (m_blockGutter) {
            m_blockGutter->update();
        }
    }
}

bool MarkdownEditor::canInsertFromMimeData(const QMimeData* source) const
{
    if (source && (source->hasImage() || source->hasUrls())) {
        return true;
    }
    return QPlainTextEdit::canInsertFromMimeData(source);
}

bool MarkdownEditor::saveImageToVaultAssets(const QImage& image, QString& outMarkdownLink)
{
    if (image.isNull()) {
        return false;
    }

    const QString baseDir = !m_vaultPath.isEmpty() ? m_vaultPath : m_noteDirPath;
    if (baseDir.isEmpty()) {
        return false;
    }

    const QString assetsDir = QDir(baseDir).filePath(QStringLiteral("assets"));
    if (!QDir().mkpath(assetsDir)) {
        return false;
    }

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    const QString desiredPath = QDir(assetsDir).filePath(QStringLiteral("image-%1.png").arg(stamp));
    const QString destPath = UiUtils::uniqueFilePath(desiredPath, QStringLiteral("Copy"));

    if (!image.save(destPath, "PNG")) {
        return false;
    }

    const QString relOrigin = !m_noteDirPath.isEmpty() ? m_noteDirPath : baseDir;
    const QString relPath = QDir(relOrigin).relativeFilePath(destPath);
    outMarkdownLink = QStringLiteral("![image](%1)").arg(relPath);
    return true;
}

void MarkdownEditor::insertFromMimeData(const QMimeData* source)
{
    if (isReadOnly() || !source) {
        return;
    }

    if (source->hasImage()) {
        const QImage img = qvariant_cast<QImage>(source->imageData());
        QString mdLink;
        if (saveImageToVaultAssets(img, mdLink)) {
            textCursor().insertText(mdLink);
            return;
        }
    }

    if (source->hasUrls()) {
        QStringList insertions;
        const QString baseDir = !m_vaultPath.isEmpty() ? m_vaultPath : m_noteDirPath;
        const QString relOrigin = !m_noteDirPath.isEmpty() ? m_noteDirPath : baseDir;

        for (const QUrl& url : source->urls()) {
            if (!url.isLocalFile()) {
                continue;
            }
            const QFileInfo info(url.toLocalFile());
            if (!info.exists() || !info.isFile()) {
                continue;
            }

            if (isImageExtension(info.fileName()) && !baseDir.isEmpty()) {
                const QString canonSrc = info.canonicalFilePath();
                QString targetPath = canonSrc;
                if (!canonSrc.startsWith(baseDir + QLatin1Char('/'))) {
                    const QString assetsDir = QDir(baseDir).filePath(QStringLiteral("assets"));
                    if (QDir().mkpath(assetsDir)) {
                        const QString dest = UiUtils::uniqueFilePath(
                            QDir(assetsDir).filePath(info.fileName()),
                            QStringLiteral("Copy"));
                        if (QFile::copy(canonSrc, dest)) {
                            targetPath = dest;
                        }
                    }
                }
                const QString relPath = QDir(relOrigin).relativeFilePath(targetPath);
                insertions.append(QStringLiteral("![%1](%2)").arg(info.completeBaseName(), relPath));
            } else if (UiUtils::isSupportedDocumentFile(info.fileName())) {
                const QString targetName = SheetIO::isSheetFile(info.fileName())
                    ? info.fileName()
                    : info.completeBaseName();
                insertions.append(QStringLiteral("[[%1]]").arg(targetName));
            }
        }

        if (!insertions.isEmpty()) {
            textCursor().insertText(insertions.join(QLatin1Char('\n')));
            return;
        }
    }

    QPlainTextEdit::insertFromMimeData(source);
}

void MarkdownEditor::updateSelectionFormatBar()
{
    if (isReadOnly() || !hasFocus() || !m_formatBar) {
        dismissFormatBar();
        return;
    }

    const QTextCursor cursor = textCursor();
    if (!cursor.hasSelection() || cursor.selectedText().trimmed().isEmpty()) {
        dismissFormatBar();
        return;
    }

    QTextCursor startCursor(document());
    startCursor.setPosition(cursor.selectionStart());
    const QRect selRect = cursorRect(startCursor);
    m_formatBar->adjustSize();

    QPoint globalPos = viewport()->mapToGlobal(
        QPoint(selRect.left(), selRect.top() - m_formatBar->height() - 8));

    if (const QScreen* screen = QGuiApplication::screenAt(globalPos)) {
        const QRect avail = screen->availableGeometry();
        if (globalPos.x() + m_formatBar->width() > avail.right()) {
            globalPos.setX(std::max(avail.left(), avail.right() - m_formatBar->width() - 8));
        }
        if (globalPos.y() < avail.top()) {
            globalPos.setY(viewport()->mapToGlobal(QPoint(0, selRect.bottom() + 8)).y());
        }
    }

    m_formatBar->move(globalPos);
    m_formatBar->show();
    m_formatBar->raise();
}

void MarkdownEditor::onSlashCommandChosen(const SlashCommandItem& item)
{
    if (isReadOnly()) {
        return;
    }

    QTextCursor cursor = textCursor();
    const int currentPos = cursor.position();
    const int triggerPos = m_slashTriggerPos;
    m_slashTriggerPos = -1;

    cursor.beginEditBlock();
    if (triggerPos >= 0 && triggerPos <= currentPos) {
        cursor.setPosition(triggerPos);
        cursor.setPosition(currentPos, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    cursor.insertText(item.insertText);
    if (item.cursorBackOffset > 0) {
        cursor.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, item.cursorBackOffset);
    }
    cursor.endEditBlock();
    setTextCursor(cursor);
    setFocus();
}

void MarkdownEditor::onWikilinkChosen(const QString& targetLinkText)
{
    if (isReadOnly() || targetLinkText.isEmpty()) {
        return;
    }

    QTextCursor cursor = textCursor();
    const int currentPos = cursor.position();
    const int triggerPos = m_wikilinkTriggerPos;
    m_wikilinkTriggerPos = -1;

    cursor.beginEditBlock();
    if (triggerPos >= 0 && triggerPos <= currentPos) {
        cursor.setPosition(triggerPos);
        cursor.setPosition(currentPos, QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
    }
    cursor.insertText(QStringLiteral("[[%1]]").arg(targetLinkText));
    cursor.endEditBlock();
    setTextCursor(cursor);
    setFocus();
}

void MarkdownEditor::updateSlashMenuAfterEdit()
{
    if (m_slashTriggerPos < 0 || !m_slashMenu) {
        return;
    }

    const QTextCursor cursor = textCursor();
    const int pos = cursor.position();
    if (pos <= m_slashTriggerPos) {
        dismissSlashMenu();
        return;
    }

    const QTextBlock block = cursor.block();
    const int triggerCol = m_slashTriggerPos - block.position();
    const int curCol = cursor.positionInBlock();
    const QString line = block.text();

    if (triggerCol < 0 || triggerCol >= line.size() || line.at(triggerCol) != QLatin1Char('/')) {
        dismissSlashMenu();
        return;
    }

    const QString query = line.mid(triggerCol + 1, curCol - triggerCol - 1);
    if (query.contains(QLatin1Char(' ')) || query.contains(QLatin1Char('\t')) || query.size() > 24) {
        dismissSlashMenu();
        return;
    }

    m_slashMenu->updateFilter(query);
    if (!m_slashMenu->hasMatches()) {
        dismissSlashMenu();
    }
}

void MarkdownEditor::updateWikilinkMenuAfterEdit()
{
    if (m_wikilinkTriggerPos < 0 || !m_wikilinkMenu || !m_wikilinkProvider) {
        dismissWikilinkMenu();
        return;
    }

    const QTextCursor cursor = textCursor();
    const int pos = cursor.position();
    if (pos < m_wikilinkTriggerPos + 2) {
        dismissWikilinkMenu();
        return;
    }

    const QTextBlock block = cursor.block();
    const int triggerCol = m_wikilinkTriggerPos - block.position();
    const int curCol = cursor.positionInBlock();
    const QString line = block.text();

    if (triggerCol < 0 || triggerCol + 1 >= line.size() || line.mid(triggerCol, 2) != QStringLiteral("[[")) {
        dismissWikilinkMenu();
        return;
    }

    const QString query = line.mid(triggerCol + 2, curCol - (triggerCol + 2));
    if (query.contains(QLatin1Char('[')) || query.contains(QLatin1Char(']')) || query.size() > 64) {
        dismissWikilinkMenu();
        return;
    }

    m_wikilinkMenu->updateCandidates(m_wikilinkProvider(query));
    if (!m_wikilinkMenu->hasMatches()) {
        dismissWikilinkMenu();
    }
}

bool MarkdownEditor::tryToggleCheckboxAtPosition(const QPoint& viewportPos)
{
    const QTextCursor clicked = cursorForPosition(viewportPos);
    const QTextBlock block = clicked.block();
    if (!block.isValid() || block.userState() > 0) {
        return false;
    }

    const QString line = block.text();
    static const QRegularExpression taskRe(QStringLiteral(R"(^(\s*[-*+]\s+)(\[([ xX])\])(\s|$))"));
    const QRegularExpressionMatch match = taskRe.match(line);
    if (!match.hasMatch()) {
        return false;
    }

    const int boxStart = static_cast<int>(match.capturedStart(2));
    const int boxEnd = static_cast<int>(match.capturedEnd(2));
    const int col = clicked.positionInBlock();
    if (col < boxStart || col > boxEnd) {
        return false;
    }

    const bool currentlyChecked = (match.captured(3).compare(QStringLiteral("x"), Qt::CaseInsensitive) == 0);
    const QString replacement = currentlyChecked ? QStringLiteral("[ ]") : QStringLiteral("[x]");

    QTextCursor editCursor(block);
    editCursor.setPosition(block.position() + boxStart);
    editCursor.setPosition(block.position() + boxEnd, QTextCursor::KeepAnchor);
    editCursor.beginEditBlock();
    editCursor.insertText(replacement);
    editCursor.endEditBlock();
    return true;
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
    const QTextBlock block = cursor.block();
    const QString lineText = block.text();
    const int colInBlock = cursor.positionInBlock();

    if (block.userState() == 0) {
        static const QRegularExpression taskRe(QStringLiteral(R"(^(\s*[-*+]\s+)\[[ xX]\]\s+(.*)$)"));
        if (const QRegularExpressionMatch m = taskRe.match(lineText); m.hasMatch()) {
            const int prefixLen = static_cast<int>(m.capturedStart(2));
            if (colInBlock >= prefixLen) {
                cursor.beginEditBlock();
                if (m.captured(2).trimmed().isEmpty()) {
                    cursor.movePosition(QTextCursor::StartOfBlock);
                    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                } else {
                    cursor.insertBlock();
                    cursor.insertText(m.captured(1) + QStringLiteral("[ ] "));
                }
                cursor.endEditBlock();
                setTextCursor(cursor);
                return;
            }
        }

        static const QRegularExpression bulletRe(QStringLiteral(R"(^(\s*[-*+]\s+)(.*)$)"));
        if (const QRegularExpressionMatch m = bulletRe.match(lineText); m.hasMatch()) {
            const int prefixLen = static_cast<int>(m.capturedLength(1));
            if (colInBlock >= prefixLen) {
                cursor.beginEditBlock();
                if (m.captured(2).trimmed().isEmpty()) {
                    cursor.movePosition(QTextCursor::StartOfBlock);
                    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                } else {
                    cursor.insertBlock();
                    cursor.insertText(m.captured(1));
                }
                cursor.endEditBlock();
                setTextCursor(cursor);
                return;
            }
        }

        static const QRegularExpression numRe(QStringLiteral(R"(^(\s*)(\d+)([.)]\s+)(.*)$)"));
        if (const QRegularExpressionMatch m = numRe.match(lineText); m.hasMatch()) {
            const int prefixLen = static_cast<int>(m.capturedStart(4));
            if (colInBlock >= prefixLen) {
                cursor.beginEditBlock();
                if (m.captured(4).trimmed().isEmpty()) {
                    cursor.movePosition(QTextCursor::StartOfBlock);
                    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                } else {
                    const int nextNum = m.captured(2).toInt() + 1;
                    cursor.insertBlock();
                    cursor.insertText(m.captured(1) + QString::number(nextNum) + m.captured(3));
                }
                cursor.endEditBlock();
                setTextCursor(cursor);
                return;
            }
        }

        static const QRegularExpression quoteRe(QStringLiteral(R"(^(\s{0,3}(?:>\s?)+)(.*)$)"));
        if (const QRegularExpressionMatch m = quoteRe.match(lineText); m.hasMatch()) {
            const QString body = m.captured(2);
            const bool isCalloutOnly = body.trimmed().startsWith(QStringLiteral("[!"));
            if (!isCalloutOnly && colInBlock >= static_cast<int>(m.capturedLength(1))) {
                cursor.beginEditBlock();
                if (body.trimmed().isEmpty()) {
                    cursor.movePosition(QTextCursor::StartOfBlock);
                    cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
                    cursor.removeSelectedText();
                } else {
                    QString qPrefix = m.captured(1);
                    if (!qPrefix.endsWith(QLatin1Char(' '))) {
                        qPrefix.append(QLatin1Char(' '));
                    }
                    cursor.insertBlock();
                    cursor.insertText(qPrefix);
                }
                cursor.endEditBlock();
                setTextCursor(cursor);
                return;
            }
        }
    }

    int indentLen = 0;
    while (indentLen < lineText.size() && lineText.at(indentLen) == QLatin1Char(' ')) {
        ++indentLen;
    }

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
