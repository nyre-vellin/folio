#include "MarkdownRenderer.h"

#include "NotionTheme.h"

#include <md4c-html.h>

#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QRegularExpression>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <string>

namespace {

void md4cOutputCallback(const MD_CHAR* chunk, MD_SIZE size, void* userdata)
{
    auto* out = static_cast<std::string*>(userdata);
    out->append(chunk, static_cast<std::size_t>(size));
}

void replaceAllInPlace(std::string& haystack, const std::string& needle, const std::string& replacement)
{
    if (needle.empty()) {
        return;
    }
    std::size_t pos = 0;
    while ((pos = haystack.find(needle, pos)) != std::string::npos) {
        haystack.replace(pos, needle.size(), replacement);
        pos += replacement.size();
    }
}

QString escapeMarkdownLinkLabel(const QString& label)
{
    QString out;
    out.reserve(label.size() + 4);
    for (const QChar ch : label) {
        if (ch == QLatin1Char('\\') || ch == QLatin1Char('[') || ch == QLatin1Char(']')) {
            out.append(QLatin1Char('\\'));
        }
        out.append(ch);
    }
    return out;
}

} // namespace

QString MarkdownRenderer::preprocessWikilinks(const QString& markdown)
{
    if (!markdown.contains(QStringLiteral("[["))) {
        return markdown;
    }

    static const QRegularExpression fenceOpenRegex(QStringLiteral(R"(^\s{0,3}(`{3,}|~{3,}))"));
    static const QRegularExpression fenceCloseBacktickRegex(QStringLiteral(R"(^\s{0,3}`{3,}\s*$)"));
    static const QRegularExpression fenceCloseTildeRegex(QStringLiteral(R"(^\s{0,3}~{3,}\s*$)"));

    enum class FenceState { None, Backtick, Tilde };
    FenceState fenceState = FenceState::None;

    const QStringList lines = markdown.split(QLatin1Char('\n'));
    QStringList outputLines;
    outputLines.reserve(lines.size());

    for (const QString& rawLine : lines) {
        QString line = rawLine;
        const bool hadCR = line.endsWith(QLatin1Char('\r'));
        if (hadCR) {
            line.chop(1);
        }

        if (fenceState != FenceState::None) {
            const auto& closeRe = (fenceState == FenceState::Backtick)
                ? fenceCloseBacktickRegex
                : fenceCloseTildeRegex;
            if (closeRe.match(line).hasMatch()) {
                fenceState = FenceState::None;
            }
            outputLines.append(rawLine);
            continue;
        }

        if (const QRegularExpressionMatch openMatch = fenceOpenRegex.match(line); openMatch.hasMatch()) {
            fenceState = openMatch.captured(1).startsWith(QLatin1Char('`'))
                ? FenceState::Backtick
                : FenceState::Tilde;
            outputLines.append(rawLine);
            continue;
        }

        if (!line.contains(QStringLiteral("[["))) {
            outputLines.append(rawLine);
            continue;
        }

        QString converted;
        converted.reserve(line.size() + 32);

        const qsizetype len = line.size();
        qsizetype i = 0;
        while (i < len) {
            // Preserve inline code spans verbatim.
            if (line.at(i) == QLatin1Char('`')) {
                qsizetype tickCount = 0;
                while (i + tickCount < len && line.at(i + tickCount) == QLatin1Char('`')) {
                    ++tickCount;
                }
                const QString closingTicks(tickCount, QLatin1Char('`'));
                const qsizetype closePos = line.indexOf(closingTicks, i + tickCount);
                if (closePos >= 0) {
                    const qsizetype spanEnd = closePos + tickCount;
                    converted.append(QStringView(line).sliced(i, spanEnd - i));
                    i = spanEnd;
                    continue;
                }
                converted.append(QStringView(line).sliced(i, tickCount));
                i += tickCount;
                continue;
            }

            if (i + 1 < len && line.at(i) == QLatin1Char('[') && line.at(i + 1) == QLatin1Char('[')) {
                const qsizetype closePos = line.indexOf(QStringLiteral("]]"), i + 2);
                if (closePos > i + 2) {
                    const QString inner = line.mid(i + 2, closePos - (i + 2));
                    if (!inner.contains(QLatin1Char('[')) && !inner.contains(QLatin1Char(']'))) {
                        QString rawTarget = inner;
                        QString rawAlias;
                        const qsizetype pipePos = inner.indexOf(QLatin1Char('|'));
                        if (pipePos >= 0) {
                            rawTarget = inner.left(pipePos);
                            rawAlias = inner.mid(pipePos + 1);
                        }

                        const QString target = rawTarget.trimmed();
                        const QString label = rawAlias.trimmed().isEmpty() ? target : rawAlias.trimmed();
                        if (!target.isEmpty()) {
                            const QByteArray encodedTarget = QUrl::toPercentEncoding(target);
                            converted.append(QLatin1Char('['));
                            converted.append(escapeMarkdownLinkLabel(label));
                            converted.append(QStringLiteral("](vault://note/"));
                            converted.append(QString::fromLatin1(encodedTarget));
                            converted.append(QLatin1Char(')'));
                            i = closePos + 2;
                            continue;
                        }
                    }
                }
            }

            converted.append(line.at(i));
            ++i;
        }

        if (hadCR) {
            converted.append(QLatin1Char('\r'));
        }
        outputLines.append(std::move(converted));
    }

    return outputLines.join(QLatin1Char('\n'));
}

QString MarkdownRenderer::renderBodyFragment(const QString& markdown) const
{
    if (markdown.isEmpty()) {
        return {};
    }

    const QString preprocessed = preprocessWikilinks(markdown);
    const QByteArray utf8 = preprocessed.toUtf8();
    std::string html;
    html.reserve(static_cast<std::size_t>(utf8.size()) * 2 + 256);

    constexpr unsigned parserFlags = MD_DIALECT_GITHUB;
    constexpr unsigned rendererFlags = 0;

    const int status = md_html(
        utf8.constData(),
        static_cast<MD_SIZE>(utf8.size()),
        &md4cOutputCallback,
        &html,
        parserFlags,
        rendererFlags);

    if (status != 0) {
        return QStringLiteral("<p><em>Unable to render Markdown preview.</em></p>");
    }

    // QTextBrowser does not render HTML <input type="checkbox"> controls.
    // Convert md4c GFM task list checkboxes into crisp Unicode checkbox spans.
    replaceAllInPlace(
        html,
        R"(<input type="checkbox" class="task-list-item-checkbox" disabled checked>)",
        R"(<span class="task-checked">&#9745;</span>&nbsp;)");
    replaceAllInPlace(
        html,
        R"(<input type="checkbox" class="task-list-item-checkbox" disabled checked />)",
        R"(<span class="task-checked">&#9745;</span>&nbsp;)");
    replaceAllInPlace(
        html,
        R"(<input type="checkbox" class="task-list-item-checkbox" disabled>)",
        R"(<span class="task-unchecked">&#9744;</span>&nbsp;)");
    replaceAllInPlace(
        html,
        R"(<input type="checkbox" class="task-list-item-checkbox" disabled />)",
        R"(<span class="task-unchecked">&#9744;</span>&nbsp;)");

    // Style Notion-style callout blockquotes (> [!NOTE], > [!TIP], > [!WARNING], > [!INFO]).
    replaceAllInPlace(
        html,
        "<blockquote>\n<p>[!NOTE]",
        R"(<blockquote class="callout callout-note"><p><strong class="callout-label">&#128161; Note</strong><br>)");
    replaceAllInPlace(
        html,
        "<blockquote>\n<p>[!TIP]",
        R"(<blockquote class="callout callout-tip"><p><strong class="callout-label">&#9989; Tip</strong><br>)");
    replaceAllInPlace(
        html,
        "<blockquote>\n<p>[!WARNING]",
        R"(<blockquote class="callout callout-warning"><p><strong class="callout-label">&#9888; Warning</strong><br>)");
    replaceAllInPlace(
        html,
        "<blockquote>\n<p>[!INFO]",
        R"(<blockquote class="callout callout-note"><p><strong class="callout-label">&#8505; Info</strong><br>)");

    return QString::fromUtf8(html.data(), static_cast<qsizetype>(html.size()));
}

QString MarkdownRenderer::buildStyleSheet(const QPalette& palette)
{
    const NotionPalette np = NotionTheme::paletteFor(palette);
    const QColor inlineCodeInk = np.isDark ? QColor(QStringLiteral("#FF7B72")) : QColor(QStringLiteral("#EB5757"));
    const QColor codeBlockBg = np.isDark ? QColor(QStringLiteral("#232323")) : QColor(QStringLiteral("#F7F6F3"));
    const QColor tableHeaderBg = np.sidebarBg;
    const QColor quoteBg = np.isDark ? QColor(QStringLiteral("#252525")) : QColor(QStringLiteral("#F7F6F3"));

    const QString sansFamily = NotionTheme::preferredProseFontFamily();
    const QString monoFamily = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();

    QString css = QStringLiteral(R"(
body {
    font-family: "@SANS@", sans-serif;
    font-size: 11.5pt;
    line-height: 1.6;
    color: @TEXT@;
    background-color: @BASE@;
    margin: 24px 32px;
}
h1, h2, h3, h4, h5, h6 {
    color: @TEXT@;
    font-weight: 700;
    margin-top: 22px;
    margin-bottom: 8px;
}
h1 { font-size: 22pt; }
h2 { font-size: 17pt; }
h3 { font-size: 14pt; }
h4 { font-size: 12pt; }
h5, h6 { font-size: 11pt; color: @MUTED@; }
p {
    margin-top: 0;
    margin-bottom: 10px;
}
a {
    color: @TEXT@;
    text-decoration: underline;
}
ul, ol {
    margin-top: 4px;
    margin-bottom: 10px;
}
li {
    margin-bottom: 4px;
}
blockquote {
    margin: 10px 0 12px 0;
    padding: 8px 14px;
    color: @MUTED@;
    border-left: 3px solid @TEXT@;
    background-color: transparent;
}
code {
    font-family: "@MONO@", monospace;
    font-size: 10pt;
    color: @CODE_INK@;
    background-color: @CODE_BG@;
    padding: 2px 5px;
    border-radius: 3px;
}
pre {
    font-family: "@MONO@", monospace;
    font-size: 10pt;
    color: @TEXT@;
    background-color: @CODE_BLOCK_BG@;
    padding: 14px 16px;
    margin: 12px 0;
    white-space: pre-wrap;
    border-radius: 6px;
}
pre code {
    color: @TEXT@;
    background-color: transparent;
    padding: 0;
}
table {
    border-collapse: collapse;
    margin: 12px 0;
    width: 100%;
}
th, td {
    border: 1px solid @BORDER@;
    padding: 7px 10px;
    text-align: left;
}
th {
    background-color: @TABLE_HEADER_BG@;
    color: @MUTED@;
    font-weight: 600;
}
hr {
    border: 0;
    border-top: 1px solid @BORDER@;
    margin: 18px 0;
}
del {
    color: @MUTED@;
}
.task-checked {
    color: @ACCENT@;
    font-weight: 700;
}
.task-unchecked {
    color: @MUTED@;
    font-weight: 700;
}
blockquote.callout {
    font-style: normal;
    color: @TEXT@;
    background-color: @QUOTE_BG@;
    border-left: none;
    border-radius: 6px;
    padding: 12px 16px;
}
blockquote.callout-tip {
    background-color: @QUOTE_BG@;
    border-left: 3px solid #2B8A5B;
}
blockquote.callout-warning {
    background-color: @QUOTE_BG@;
    border-left: 3px solid #D97706;
}
.callout-label {
    color: @TEXT@;
}
details {
    margin: 8px 0 10px 0;
    padding: 8px 12px;
    background-color: @QUOTE_BG@;
    border-radius: 6px;
}
summary {
    font-weight: 600;
    margin-bottom: 4px;
}
)");

    css.replace(QStringLiteral("@SANS@"), sansFamily);
    css.replace(QStringLiteral("@MONO@"), monoFamily);
    css.replace(QStringLiteral("@TEXT@"), np.textPrimary.name());
    css.replace(QStringLiteral("@BASE@"), np.canvasBg.name());
    css.replace(QStringLiteral("@ACCENT@"), np.accent.name());
    css.replace(QStringLiteral("@BORDER@"), np.border.name());
    css.replace(QStringLiteral("@MUTED@"), np.textSecondary.name());
    css.replace(QStringLiteral("@QUOTE_BG@"), quoteBg.name());
    css.replace(QStringLiteral("@CODE_INK@"), inlineCodeInk.name());
    css.replace(QStringLiteral("@CODE_BG@"), np.subtleBg.name());
    css.replace(QStringLiteral("@CODE_BLOCK_BG@"), codeBlockBg.name());
    css.replace(QStringLiteral("@TABLE_HEADER_BG@"), tableHeaderBg.name());
    return css;
}

QString MarkdownRenderer::renderHtml(const QString& markdown, const QPalette& palette) const
{
    const QString css = buildStyleSheet(palette);
    const QString body = renderBodyFragment(markdown);

    return QStringLiteral(
               "<!DOCTYPE html>"
               "<html><head><meta charset=\"utf-8\"><style>%1</style></head>"
               "<body>%2</body></html>")
        .arg(css, body);
}
