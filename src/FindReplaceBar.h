#pragma once

#include <QTextDocument>
#include <QWidget>

class QEvent;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QRegularExpression;
class QToolButton;

class FindReplaceBar final : public QWidget
{
    Q_OBJECT

public:
    explicit FindReplaceBar(QPlainTextEdit* editor, QWidget* parent = nullptr);

public slots:
    void showFind();
    void showReplace();
    void closeBar();
    bool findNext();
    bool findPrevious();
    void replaceCurrent();
    void replaceAll();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private slots:
    void onSearchTextChanged();
    void onEditorTextChanged();

private:
    void updateHighlightsAndCounter();
    void clearHighlights();
    [[nodiscard]] bool findMatch(bool backward);
    [[nodiscard]] QTextDocument::FindFlags buildFindFlags(bool backward) const;
    [[nodiscard]] QRegularExpression buildSearchRegex() const;
    [[nodiscard]] Qt::CaseSensitivity caseSensitivity() const;
    void prefillFromSelection();

    QPlainTextEdit* m_editor{nullptr};
    QLineEdit* m_findInput{nullptr};
    QLineEdit* m_replaceInput{nullptr};
    QWidget* m_replaceRow{nullptr};
    QLabel* m_matchCountLabel{nullptr};
    QToolButton* m_caseButton{nullptr};
    QToolButton* m_wholeWordButton{nullptr};
    QToolButton* m_regexButton{nullptr};
    QPushButton* m_prevButton{nullptr};
    QPushButton* m_nextButton{nullptr};
    QPushButton* m_replaceButton{nullptr};
    QPushButton* m_replaceAllButton{nullptr};
    QToolButton* m_closeButton{nullptr};
};
