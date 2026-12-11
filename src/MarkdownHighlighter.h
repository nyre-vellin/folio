#pragma once

#include <QPalette>
#include <QPlainTextEdit>
#include <QPoint>
#include <QRegularExpression>
#include <QString>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

#include <array>

class QEvent;
class QKeyEvent;
class QMouseEvent;
class QTextDocument;

class MarkdownHighlighter final : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    explicit MarkdownHighlighter(QTextDocument* document, const QPalette& palette);

    void refreshPalette(const QPalette& palette);

protected:
    void highlightBlock(const QString& text) override;

private:
    enum BlockState : int {
        Normal = 0,
        FencedBacktick = 1,
        FencedTilde = 2
    };

    void rebuildFormats(const QPalette& palette);
    void applyInlineRules(const QString& text, int startOffset);
    void mergeSpanFormat(int start, int count, const QTextCharFormat& overlay);

    QPalette m_palette;

    // Semantic formats updated automatically when the system palette changes.
    QTextCharFormat m_syntaxFormat;
    std::array<QTextCharFormat, 6> m_headingFormats;
    QTextCharFormat m_boldFormat;
    QTextCharFormat m_italicFormat;
    QTextCharFormat m_boldItalicFormat;
    QTextCharFormat m_strikethroughFormat;
    QTextCharFormat m_inlineCodeFormat;
    QTextCharFormat m_codeBlockFormat;
    QTextCharFormat m_codeFenceLangFormat;
    QTextCharFormat m_blockquoteFormat;
    QTextCharFormat m_listMarkerFormat;
    QTextCharFormat m_taskUncheckedFormat;
    QTextCharFormat m_taskCheckedFormat;
    QTextCharFormat m_taskCompletedTextFormat;
    QTextCharFormat m_linkLabelFormat;
    QTextCharFormat m_wikiTargetMutedFormat;
    QTextCharFormat m_hrFormat;

    // Pre-compiled regular expressions for zero-allocation-per-block matching.
    const QRegularExpression m_fenceOpenRegex;
    const QRegularExpression m_fenceCloseBacktickRegex;
    const QRegularExpression m_fenceCloseTildeRegex;
    const QRegularExpression m_headingRegex;
    const QRegularExpression m_hrRegex;
    const QRegularExpression m_blockquoteRegex;
    const QRegularExpression m_taskListRegex;
    const QRegularExpression m_listMarkerRegex;
    const QRegularExpression m_inlineCodeRegex;
    const QRegularExpression m_boldItalicRegex;
    const QRegularExpression m_boldRegex;
    const QRegularExpression m_italicAsteriskRegex;
    const QRegularExpression m_italicUnderscoreRegex;
    const QRegularExpression m_strikeRegex;
    const QRegularExpression m_markdownLinkRegex;
    const QRegularExpression m_wikiLinkRegex;
};

class MarkdownEditor final : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit MarkdownEditor(QWidget* parent = nullptr);

    [[nodiscard]] MarkdownHighlighter* highlighter() const noexcept;
    [[nodiscard]] QString wikilinkAtPosition(const QPoint& viewportPos) const;

signals:
    void wikilinkActivated(const QString& targetTitle);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void configureTypography();
    void indentSelection();
    void outdentSelection();
    void handleReturnKey();
    void setPointingCursor(bool enabled);

    static constexpr int kTabSpaces = 4;

    MarkdownHighlighter* m_highlighter{nullptr};
    bool m_pointingCursorActive{false};
};
