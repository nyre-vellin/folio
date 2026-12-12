#include "CardDetailDialog.h"

#include "FormulaEvaluator.h"
#include "NotionTheme.h"
#include "SheetModel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QVBoxLayout>

CardDetailDialog::CardDetailDialog(SheetModel* model, int sourceRow, QWidget* parent)
    : QDialog(parent)
    , m_model(model)
    , m_sourceRow(sourceRow)
{
    setWindowTitle(tr("Edit Record Details"));
    setModal(true);
    resize(480, 420);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(12);

    const QString titlePreview = (m_model && m_model->columnCount() > 0)
        ? m_model->data(m_model->index(sourceRow, 0), Qt::DisplayRole).toString().trimmed()
        : QString{};
    auto* heading = new QLabel(
        titlePreview.isEmpty() ? tr("Record #%1").arg(sourceRow + 1) : titlePreview,
        this);
    QFont hf = heading->font();
    hf.setBold(true);
    hf.setPointSizeF(hf.pointSizeF() + 3.0);
    heading->setFont(hf);
    rootLayout->addWidget(heading);

    auto* scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);

    auto* formHost = new QWidget(scroll);
    auto* form = new QFormLayout(formHost);
    form->setContentsMargins(0, 4, 8, 4);
    form->setSpacing(10);

    if (m_model && sourceRow >= 1 && sourceRow < m_model->rowCount()) {
        const int cols = m_model->columnCount();
        const int rows = m_model->rowCount();
        const NotionPalette np = NotionTheme::paletteFor(palette());

        for (int c = 0; c < cols; ++c) {
            QString colLabel = m_model->rawValue(0, c).trimmed();
            if (colLabel.isEmpty()) {
                colLabel = tr("Column %1").arg(FormulaEvaluator::columnIndexToLetters(c));
            }

            const QString raw = m_model->rawValue(sourceRow, c);
            bool checked = false;
            if (SheetModel::parseCheckboxCell(raw, checked)) {
                auto* cb = new QCheckBox(formHost);
                cb->setChecked(checked);
                form->addRow(colLabel + QLatin1Char(':'), cb);
                m_fields.append(FieldBinding{c, cb, true, false});
                continue;
            }

            const bool looksCategorical =
                colLabel.compare(QStringLiteral("Status"), Qt::CaseInsensitive) == 0
                || colLabel.compare(QStringLiteral("Stage"), Qt::CaseInsensitive) == 0
                || colLabel.compare(QStringLiteral("Category"), Qt::CaseInsensitive) == 0
                || colLabel.compare(QStringLiteral("Priority"), Qt::CaseInsensitive) == 0;

            if (looksCategorical) {
                QSet<QString> seen;
                QStringList options;
                for (int r = 1; r < rows; ++r) {
                    const QString val = m_model->rawValue(r, c).trimmed();
                    if (!val.isEmpty() && !val.startsWith(QLatin1Char('=')) && !seen.contains(val)) {
                        seen.insert(val);
                        options.append(val);
                    }
                }
                auto* combo = new QComboBox(formHost);
                combo->setEditable(true);
                combo->addItem(QString{});
                combo->addItems(options);
                combo->setCurrentText(raw);
                form->addRow(colLabel + QLatin1Char(':'), combo);
                m_fields.append(FieldBinding{c, combo, false, true});
                continue;
            }

            auto* edit = new QLineEdit(raw, formHost);
            edit->setPlaceholderText(tr("Empty (or =formula, [ ], [[Page]])"));
            if (raw.trimmed().startsWith(QLatin1Char('='))) {
                const auto eval = m_model->evaluatedValue(sourceRow, c);
                auto* container = new QWidget(formHost);
                auto* vbox = new QVBoxLayout(container);
                vbox->setContentsMargins(0, 0, 0, 0);
                vbox->setSpacing(2);
                vbox->addWidget(edit);
                auto* evalHint = new QLabel(tr("Evaluates to: %1").arg(eval.displayText), container);
                evalHint->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;").arg(np.textSecondary.name()));
                vbox->addWidget(evalHint);
                form->addRow(colLabel + QLatin1Char(':'), container);
            } else {
                form->addRow(colLabel + QLatin1Char(':'), edit);
            }
            m_fields.append(FieldBinding{c, edit, false, false});
        }
    }

    scroll->setWidget(formHost);
    rootLayout->addWidget(scroll, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        applyChanges();
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    rootLayout->addWidget(buttons);
}

void CardDetailDialog::applyChanges()
{
    if (!m_model || m_sourceRow < 1 || m_sourceRow >= m_model->rowCount()) {
        return;
    }

    QVector<SheetCellChange> changes;
    changes.reserve(m_fields.size());

    for (const FieldBinding& fb : m_fields) {
        QString nextValue;
        if (fb.isCheckbox) {
            const auto* cb = qobject_cast<QCheckBox*>(fb.editor);
            nextValue = (cb && cb->isChecked()) ? QStringLiteral("[x]") : QStringLiteral("[ ]");
        } else if (fb.isCombo) {
            const auto* combo = qobject_cast<QComboBox*>(fb.editor);
            nextValue = combo ? combo->currentText().trimmed() : QString{};
        } else {
            const auto* edit = qobject_cast<QLineEdit*>(fb.editor);
            nextValue = edit ? edit->text() : QString{};
        }

        const QString oldValue = m_model->rawValue(m_sourceRow, fb.col);
        if (oldValue != nextValue) {
            changes.append(SheetCellChange{m_sourceRow, fb.col, oldValue, nextValue});
        }
    }

    if (!changes.isEmpty()) {
        m_model->setCellsBatch(std::move(changes), tr("Edit Card Details"));
    }
}
