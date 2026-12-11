#include "MarkdownRenderer.h"

#include <md4c-html.h>

#include <QByteArray>
#include <QColor>
#include <QFont>
#include <QFontDatabase>

#include <algorithm>
#include <string>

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

} // namespace

QString MarkdownRenderer::renderBodyFragment(const QString& markdown) const
{
    if (markdown.isEmpty()) {
        return {};
    }

    const QByteArray utf8 = markdown.toUtf8();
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

    return QString::fromUtf8(html.data(), static_cast<qsizetype>(html.size()));
}

QString MarkdownRenderer::buildStyleSheet(const QPalette& palette)
{
    const QColor base = palette.color(QPalette::Base);
    const QColor text = palette.color(QPalette::Text);
    const QColor link = palette.color(QPalette::Link);
    const QColor highlight = palette.color(QPalette::Highlight);
    const bool darkMode = base.lightnessF() < 0.5;

    const QColor mutedText = blendColor(text, base, darkMode ? 0.32 : 0.38);
    const QColor borderColor = blendColor(text, base, darkMode ? 0.78 : 0.82);
    const QColor codeBg = darkMode
        ? blendColor(base, QColor(255, 255, 255), 0.08)
        : blendColor(base, QColor(0, 0, 0), 0.05);
    const QColor tableHeaderBg = darkMode
        ? blendColor(base, QColor(255, 255, 255), 0.06)
        : blendColor(base, QColor(0, 0, 0), 0.04);
    const QColor quoteBg = darkMode
        ? blendColor(base, QColor(255, 255, 255), 0.04)
        : blendColor(base, QColor(0, 0, 0), 0.03);

    QColor accentColor = link.isValid() ? link : highlight;
    if (darkMode && accentColor.lightnessF() < 0.60) {
        accentColor = blendColor(accentColor, QColor(255, 255, 255), 0.35);
    } else if (!darkMode && accentColor.lightnessF() > 0.48) {
        accentColor = blendColor(accentColor, QColor(0, 0, 0), 0.20);
    }

    const QString sansFamily = QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
    const QString monoFamily = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();

    QString css = QStringLiteral(R"(
body {
    font-family: "@SANS@", sans-serif;
    font-size: 11pt;
    color: @TEXT@;
    background-color: @BASE@;
    margin: 20px 26px;
}
h1, h2, h3, h4, h5, h6 {
    color: @TEXT@;
    font-weight: 700;
    margin-top: 18px;
    margin-bottom: 8px;
}
h1 {
    font-size: 20pt;
    color: @ACCENT@;
    border-bottom: 1px solid @BORDER@;
    padding-bottom: 4px;
}
h2 {
    font-size: 16pt;
    color: @ACCENT@;
    border-bottom: 1px solid @BORDER@;
    padding-bottom: 3px;
}
h3 { font-size: 13.5pt; }
h4 { font-size: 12pt; }
h5, h6 { font-size: 11pt; color: @MUTED@; }
p {
    margin-top: 0;
    margin-bottom: 10px;
}
a {
    color: @ACCENT@;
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
    background-color: @QUOTE_BG@;
    font-style: italic;
}
code {
    font-family: "@MONO@", monospace;
    font-size: 10pt;
    background-color: @CODE_BG@;
    padding: 1px 4px;
}
pre {
    font-family: "@MONO@", monospace;
    font-size: 10pt;
    background-color: @CODE_BG@;
    padding: 10px 12px;
    margin: 10px 0 12px 0;
    white-space: pre-wrap;
}
pre code {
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
    padding: 6px 10px;
    text-align: left;
}
th {
    background-color: @TABLE_HEADER_BG@;
    font-weight: 700;
}
hr {
    border: 0;
    border-top: 1px solid @BORDER@;
    margin: 16px 0;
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
)");

    css.replace(QStringLiteral("@SANS@"), sansFamily);
    css.replace(QStringLiteral("@MONO@"), monoFamily);
    css.replace(QStringLiteral("@TEXT@"), text.name());
    css.replace(QStringLiteral("@BASE@"), base.name());
    css.replace(QStringLiteral("@ACCENT@"), accentColor.name());
    css.replace(QStringLiteral("@BORDER@"), borderColor.name());
    css.replace(QStringLiteral("@MUTED@"), mutedText.name());
    css.replace(QStringLiteral("@QUOTE_BG@"), quoteBg.name());
    css.replace(QStringLiteral("@CODE_BG@"), codeBg.name());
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
