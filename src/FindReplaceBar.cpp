#include "FindReplaceBar.h"

#include "NotionTheme.h"
#include "UiUtils.h"

#include <QColor>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QVBoxLayout>

FindReplaceBar::FindReplaceBar(QPlainTextEdit* editor, QWidget* parent)
    : QWidget(parent)
    , m_editor(editor)
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(8, 6, 8, 6);
    rootLayout->setSpacing(4);

    // Row 1: Find input + match count + Case/WholeWord/Regex + Prev/Next + Close.
    auto* findRowLayout = new QHBoxLayout();
    findRowLayout->setContentsMargins(0, 0, 0, 0);
    findRowLayout->setSpacing(5);

    auto* findLabel = new QLabel(tr("Find:"), this);
    findLabel->setFixedWidth(56);
    findRowLayout->addWidget(findLabel);

    m_findInput = new QLineEdit(this);
    m_findInput->setPlaceholderText(tr("Find in note (Enter: Next, Shift+Enter: Previous)"));
    m_findInput->setClearButtonEnabled(true);
    m_findInput->installEventFilter(this);
    connect(m_findInput, &QLineEdit::textChanged, this, &FindReplaceBar::onSearchTextChanged);
    findRowLayout->addWidget(m_findInput, 1);

    m_matchCountLabel = new QLabel(this);
    m_matchCountLabel->setMinimumWidth(84);
    m_matchCountLabel->setAlignment(Qt::AlignCenter);
    findRowLayout->addWidget(m_matchCountLabel);

    m_caseButton = new QToolButton(this);
    m_caseButton->setText(QStringLiteral("Aa"));
    m_caseButton->setCheckable(true);
    m_caseButton->setToolTip(tr("Match Case"));
    connect(m_caseButton, &QToolButton::toggled, this, &FindReplaceBar::onSearchTextChanged);
    findRowLayout->addWidget(m_caseButton);

    m_wholeWordButton = new QToolButton(this);
    m_wholeWordButton->setText(QStringLiteral("W"));
    m_wholeWordButton->setCheckable(true);
    m_wholeWordButton->setToolTip(tr("Match Whole Word"));
    connect(m_wholeWordButton, &QToolButton::toggled, this, &FindReplaceBar::onSearchTextChanged);
    findRowLayout->addWidget(m_wholeWordButton);

    m_regexButton = new QToolButton(this);
    m_regexButton->setText(QStringLiteral(".*"));
    m_regexButton->setCheckable(true);
    m_regexButton->setToolTip(tr("Use Regular Expression"));
    connect(m_regexButton, &QToolButton::toggled, this, &FindReplaceBar::onSearchTextChanged);
    findRowLayout->addWidget(m_regexButton);

    m_prevButton = new QPushButton(tr("Prev"), this);
    m_prevButton->setToolTip(tr("Find Previous (Shift+Enter)"));
    connect(m_prevButton, &QPushButton::clicked, this, &FindReplaceBar::findPrevious);
    findRowLayout->addWidget(m_prevButton);

    m_nextButton = new QPushButton(tr("Next"), this);
    m_nextButton->setToolTip(tr("Find Next (Enter)"));
    connect(m_nextButton, &QPushButton::clicked, this, &FindReplaceBar::findNext);
    findRowLayout->addWidget(m_nextButton);

    m_closeButton = new QToolButton(this);
    m_closeButton->setText(QStringLiteral("✕"));
    m_closeButton->setAutoRaise(true);
    m_closeButton->setToolTip(tr("Close Find Bar (Esc)"));
    connect(m_closeButton, &QToolButton::clicked, this, &FindReplaceBar::closeBar);
    findRowLayout->addWidget(m_closeButton);

    rootLayout->addLayout(findRowLayout);

    // Row 2: Replace input + Replace / Replace All buttons
    m_replaceRow = new QWidget(this);
    auto* replaceRowLayout = new QHBoxLayout(m_replaceRow);
    replaceRowLayout->setContentsMargins(0, 0, 0, 0);
    replaceRowLayout->setSpacing(6);

    auto* replaceLabel = new QLabel(tr("Replace:"), m_replaceRow);
    replaceLabel->setFixedWidth(56);
    replaceRowLayout->addWidget(replaceLabel);

    m_replaceInput = new QLineEdit(m_replaceRow);
    m_replaceInput->setPlaceholderText(tr("Replacement text..."));
    m_replaceInput->setClearButtonEnabled(true);
    m_replaceInput->installEventFilter(this);
    connect(m_replaceInput, &QLineEdit::returnPressed, this, &FindReplaceBar::replaceCurrent);
    replaceRowLayout->addWidget(m_replaceInput, 1);

    m_replaceButton = new QPushButton(tr("Replace"), m_replaceRow);
    connect(m_replaceButton, &QPushButton::clicked, this, &FindReplaceBar::replaceCurrent);
    replaceRowLayout->addWidget(m_replaceButton);

    m_replaceAllButton = new QPushButton(tr("Replace All"), m_replaceRow);
    connect(m_replaceAllButton, &QPushButton::clicked, this, &FindReplaceBar::replaceAll);
    replaceRowLayout->addWidget(m_replaceAllButton);

    rootLayout->addWidget(m_replaceRow);

    if (m_editor) {
        connect(m_editor, &QPlainTextEdit::textChanged, this, &FindReplaceBar::onEditorTextChanged);
    }

    hide();
}

void FindReplaceBar::showFind()
{
    prefillFromSelection();
    m_replaceRow->hide();
    show();
    m_findInput->setFocus();
    m_findInput->selectAll();
    updateHighlightsAndCounter();
}

void FindReplaceBar::showReplace()
{
    prefillFromSelection();
    m_replaceRow->show();
    show();
    if (m_findInput->text().isEmpty()) {
        m_findInput->setFocus();
    } else {
        m_replaceInput->setFocus();
        m_replaceInput->selectAll();
    }
    updateHighlightsAndCounter();
}

void FindReplaceBar::closeBar()
{
    const bool wasVisible = isVisible();
    hide();
    clearHighlights();
    if (wasVisible && m_editor) {
        m_editor->setFocus();
    }
}

bool FindReplaceBar::findNext()
{
    return findMatch(false);
}

bool FindReplaceBar::findPrevious()
{
    return findMatch(true);
}

void FindReplaceBar::replaceCurrent()
{
    if (!m_editor || m_editor->isReadOnly()) {
        return;
    }

    const QString query = m_findInput->text();
    if (query.isEmpty()) {
        return;
    }

    QTextCursor cursor = m_editor->textCursor();
    if (cursor.hasSelection()) {
        bool matchesCurrent = false;
        if (m_regexButton->isChecked()) {
            const QRegularExpression re = buildSearchRegex();
            if (re.isValid()) {
                const QRegularExpressionMatch m = re.match(cursor.selectedText());
                matchesCurrent = m.hasMatch() && m.capturedLength(0) == cursor.selectedText().size();
            }
        } else {
            matchesCurrent = (cursor.selectedText().compare(query, caseSensitivity()) == 0);
        }

        if (matchesCurrent) {
            cursor.insertText(m_replaceInput->text());
            m_editor->setTextCursor(cursor);
        }
    }

    findNext();
    updateHighlightsAndCounter();
}

void FindReplaceBar::replaceAll()
{
    if (!m_editor || m_editor->isReadOnly()) {
        return;
    }

    const QString query = m_findInput->text();
    if (query.isEmpty()) {
        return;
    }

    const QString replacement = m_replaceInput->text();
    const bool useRegex = m_regexButton->isChecked();
    QRegularExpression regex;
    if (useRegex) {
        regex = buildSearchRegex();
        if (!regex.isValid()) {
            m_matchCountLabel->setText(tr("Invalid regex"));
            return;
        }
    }

    const QTextDocument::FindFlags flags = buildFindFlags(false);
    QTextDocument* doc = m_editor->document();
    QTextCursor editCursor(doc);
    editCursor.beginEditBlock();

    QTextCursor searchCursor(doc);
    searchCursor.movePosition(QTextCursor::Start);

    int count = 0;
    while (true) {
        searchCursor = useRegex
            ? doc->find(regex, searchCursor, flags)
            : doc->find(query, searchCursor, flags);
        if (searchCursor.isNull()) {
            break;
        }
        if (searchCursor.selectionStart() == searchCursor.selectionEnd()) {
            if (!searchCursor.movePosition(QTextCursor::NextCharacter)) {
                break;
            }
            continue;
        }
        editCursor.setPosition(searchCursor.selectionStart());
        editCursor.setPosition(searchCursor.selectionEnd(), QTextCursor::KeepAnchor);
        editCursor.insertText(replacement);
        searchCursor.setPosition(editCursor.position());
        ++count;
    }

    editCursor.endEditBlock();
    updateHighlightsAndCounter();

    if (count > 0) {
        m_matchCountLabel->setText(tr("Replaced %1").arg(count));
    }
}

bool FindReplaceBar::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == m_findInput || watched == m_replaceInput) && event->type() == QEvent::KeyPress) {
        const auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            closeBar();
            return true;
        }
        if (watched == m_findInput
            && (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)) {
            if (keyEvent->modifiers().testFlag(Qt::ShiftModifier)) {
                findPrevious();
            } else {
                findNext();
            }
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FindReplaceBar::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        closeBar();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void FindReplaceBar::onSearchTextChanged()
{
    if (!isVisible()) {
        return;
    }
    updateHighlightsAndCounter();
    if (!m_findInput->text().isEmpty() && m_editor) {
        QTextCursor cursor = m_editor->textCursor();
        cursor.setPosition(cursor.selectionStart());
        m_editor->setTextCursor(cursor);
        findNext();
    }
}

void FindReplaceBar::onEditorTextChanged()
{
    if (!isVisible()) {
        return;
    }
    updateHighlightsAndCounter();
}

void FindReplaceBar::updateHighlightsAndCounter()
{
    if (!m_editor || !isVisible()) {
        return;
    }

    const QString query = m_findInput->text();
    if (query.isEmpty()) {
        clearHighlights();
        m_matchCountLabel->clear();
        return;
    }

    const bool useRegex = m_regexButton->isChecked();
    QRegularExpression regex;
    if (useRegex) {
        regex = buildSearchRegex();
        if (!regex.isValid()) {
            clearHighlights();
            m_matchCountLabel->setText(tr("Invalid regex"));
            return;
        }
    }

    const QTextDocument::FindFlags flags = buildFindFlags(false);
    const NotionPalette np = NotionTheme::paletteFor(m_editor->palette());
    const QColor matchBg = UiUtils::blendColor(np.accent, np.canvasBg, np.isDark ? 0.58 : 0.75);

    QTextCharFormat matchFmt;
    matchFmt.setBackground(matchBg);

    QList<QTextEdit::ExtraSelection> selections;
    QTextDocument* doc = m_editor->document();
    QTextCursor cursor(doc);
    cursor.movePosition(QTextCursor::Start);

    const int activeSelStart = m_editor->textCursor().selectionStart();
    int totalMatches = 0;
    int activeIndex = 0;

    while (true) {
        cursor = useRegex
            ? doc->find(regex, cursor, flags)
            : doc->find(query, cursor, flags);
        if (cursor.isNull()) {
            break;
        }
        if (cursor.selectionStart() == cursor.selectionEnd()) {
            if (!cursor.movePosition(QTextCursor::NextCharacter)) {
                break;
            }
            continue;
        }
        ++totalMatches;
        if (cursor.selectionStart() == activeSelStart) {
            activeIndex = totalMatches;
        }

        QTextEdit::ExtraSelection sel;
        sel.cursor = cursor;
        sel.format = matchFmt;
        selections.append(sel);
    }

    m_editor->setExtraSelections(selections);

    if (totalMatches == 0) {
        m_matchCountLabel->setText(tr("No matches"));
    } else if (activeIndex > 0) {
        m_matchCountLabel->setText(QStringLiteral("%1 / %2").arg(activeIndex).arg(totalMatches));
    } else {
        m_matchCountLabel->setText(tr("%1 matches").arg(totalMatches));
    }
}

void FindReplaceBar::clearHighlights()
{
    if (m_editor) {
        m_editor->setExtraSelections({});
    }
}

bool FindReplaceBar::findMatch(bool backward)
{
    if (!m_editor) {
        return false;
    }

    const QString query = m_findInput->text();
    if (query.isEmpty()) {
        return false;
    }

    const bool useRegex = m_regexButton->isChecked();
    QRegularExpression regex;
    if (useRegex) {
        regex = buildSearchRegex();
        if (!regex.isValid()) {
            m_matchCountLabel->setText(tr("Invalid regex"));
            return false;
        }
    }

    const QTextDocument::FindFlags flags = buildFindFlags(backward);
    bool found = useRegex
        ? m_editor->find(regex, flags)
        : m_editor->find(query, flags);

    if (!found) {
        QTextCursor wrapCursor = m_editor->textCursor();
        wrapCursor.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        m_editor->setTextCursor(wrapCursor);
        found = useRegex
            ? m_editor->find(regex, flags)
            : m_editor->find(query, flags);
    }

    updateHighlightsAndCounter();
    return found;
}

QTextDocument::FindFlags FindReplaceBar::buildFindFlags(bool backward) const
{
    QTextDocument::FindFlags flags;
    if (backward) {
        flags |= QTextDocument::FindBackward;
    }
    if (m_caseButton->isChecked()) {
        flags |= QTextDocument::FindCaseSensitively;
    }
    if (!m_regexButton->isChecked() && m_wholeWordButton->isChecked()) {
        flags |= QTextDocument::FindWholeWords;
    }
    return flags;
}

QRegularExpression FindReplaceBar::buildSearchRegex() const
{
    QString pattern = m_findInput->text();
    if (m_wholeWordButton->isChecked()) {
        pattern = QStringLiteral("\\b(?:%1)\\b").arg(pattern);
    }
    QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
    if (!m_caseButton->isChecked()) {
        opts |= QRegularExpression::CaseInsensitiveOption;
    }
    return QRegularExpression(pattern, opts);
}

Qt::CaseSensitivity FindReplaceBar::caseSensitivity() const
{
    return m_caseButton->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
}

void FindReplaceBar::prefillFromSelection()
{
    if (!m_editor) {
        return;
    }
    const QString selected = m_editor->textCursor().selectedText();
    if (!selected.isEmpty() && !selected.contains(QChar::ParagraphSeparator)) {
        const QSignalBlocker blocker(m_findInput);
        m_findInput->setText(selected);
    }
}
