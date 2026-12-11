#pragma once

#include <QString>
#include <QStyledItemDelegate>

class QAbstractItemModel;
class QEvent;
class QModelIndex;
class QPainter;
class QStyleOptionViewItem;
class QWidget;

class SheetCellDelegate final : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit SheetCellDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

    bool editorEvent(QEvent* event,
                     QAbstractItemModel* model,
                     const QStyleOptionViewItem& option,
                     const QModelIndex& index) override;

    QWidget* createEditor(QWidget* parent,
                          const QStyleOptionViewItem& option,
                          const QModelIndex& index) const override;

signals:
    void wikilinkActivated(const QString& targetTitle);
};
