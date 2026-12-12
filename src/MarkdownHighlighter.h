#pragma once

#include "NotionTheme.h"
#include "SlashCommandMenu.h"
#include "VaultIndex.h"
#include "WikilinkMenu.h"

#include <QPalette>
#include <QPlainTextEdit>
#include <QPoint>
#include <QRegularExpression>
#include <QString>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

#include <array>
#include <functional>

class QEvent;
class QFocusEvent;
class QFrame;
class QKeyEvent;
class QMimeData;
class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QTextDocument;
class QTimer;
class QWheelEvent;
class QWidget;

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
    QTextCharFormat m_calloutTagFormat;
    QTextCharFormat m_listMarkerFormat;
    QTextCharFormat m_taskUncheckedFormat;
    QTextCharFormat m_taskCheckedFormat;
    QTextCharFormat m_taskCompletedTextFormat;
    QTextCharFormat m_linkLabelFormat;
    QTextCharFormat m_wikiTargetMutedFormat;
    QTextCharFormat m_hrFormat;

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

    void setDocumentContext(const QString& vaultPath, const QString& noteDirPath);
    void setWikilinkProvider(std::function<QVector<VaultIndex::PageSummary>(const QString& query)> provider);
    void setEmbeddedInScrollArea(bool embedded);
    void updateEmbeddedHeight();
    void applyPageTypography(NotionTheme::PageFontStyle fontStyle, bool smallText, int zoomDelta);

    [[nodiscard]] MarkdownHighlighter* highlighter() const noexcept;
    [[nodiscard]] QString wikilinkAtPosition(const QPoint& viewportPos) const;
    [[nodiscard]] QString markdownLinkAtPosition(const QPoint& viewportPos) const;
    void dismissSlashMenu();
    void dismissWikilinkMenu();
    void dismissFormatBar();
    void wrapSelection(const QString& prefix, const QString& suffix);
    void toggleHeadingLevel(int level);
    void toggleTodoPrefix();
    void moveCurrentBlock(int direction);
    void duplicateCurrentBlock();
    void deleteCurrentBlock();

    void paintBlockGutter(QPaintEvent* event);
    void handleGutterClick(const QPoint& gutterPos, Qt::KeyboardModifiers modifiers);
    void handleGutterContextMenu(const QPoint& gutterPos, const QPoint& globalPos);
    void handleGutterHover(const QPoint& gutterPos);
    void handleGutterLeave();

signals:
    void wikilinkActivated(const QString& targetTitle);
    void markdownLinkActivated(const QString& rawTarget);
    void cursorViewportRectChanged(const QRect& rectInEditor);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void changeEvent(QEvent* event) override;
    [[nodiscard]] bool canInsertFromMimeData(const QMimeData* source) const override;
    void insertFromMimeData(const QMimeData* source) override;

private slots:
    void onSlashCommandChosen(const SlashCommandItem& item);
    void onWikilinkChosen(const QString& targetLinkText);
    void updateSelectionFormatBar();

private:
    void configureTypography();
    void setupSelectionFormatBar();
    void applyNotionEditorStyle();
    void indentSelection();
    void outdentSelection();
    void handleReturnKey();
    void updateSlashMenuAfterEdit();
    void updateWikilinkMenuAfterEdit();
    void showBlockActionsMenuForBlock(int blockNumber, const QPoint& globalPos);
    void setBlockPrefix(int blockNumber, const QString& prefix);
    [[nodiscard]] bool tryToggleCheckboxAtPosition(const QPoint& viewportPos);
    [[nodiscard]] bool saveImageToVaultAssets(const QImage& image, QString& outMarkdownLink);
    void setPointingCursor(bool enabled);

    static constexpr int kTabSpaces = 4;
    static constexpr int kBlockGutterWidth = 28;

    MarkdownHighlighter* m_highlighter{nullptr};
    SlashCommandMenu* m_slashMenu{nullptr};
    WikilinkMenu* m_wikilinkMenu{nullptr};
    std::function<QVector<VaultIndex::PageSummary>(const QString&)> m_wikilinkProvider;
    QWidget* m_blockGutter{nullptr};
    QFrame* m_formatBar{nullptr};
    QTimer* m_formatBarTimer{nullptr};
    QString m_vaultPath;
    QString m_noteDirPath;
    int m_slashTriggerPos{-1};
    int m_wikilinkTriggerPos{-1};
    int m_hoveredBlockNumber{-1};
    bool m_gutterPlusHovered{false};
    bool m_pointingCursorActive{false};
    bool m_inChangeEvent{false};
    bool m_embeddedInScrollArea{false};
    int m_lastEmbeddedWidth{-1};
    QTimer* m_embeddedHeightTimer{nullptr};
};
