#pragma once

#include <QDialog>
#include <QVector>

class SheetModel;
class QWidget;

class CardDetailDialog final : public QDialog
{
    Q_OBJECT

public:
    CardDetailDialog(SheetModel* model, int sourceRow, QWidget* parent = nullptr);

private:
    struct FieldBinding {
        int col{0};
        QWidget* editor{nullptr};
        bool isCheckbox{false};
        bool isCombo{false};
    };

    void applyChanges();

    SheetModel* m_model{nullptr};
    int m_sourceRow{0};
    QVector<FieldBinding> m_fields;
};
