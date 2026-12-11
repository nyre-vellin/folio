#include "SheetCellDelegate.h"

#include "SheetModel.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QStyle>
#include <QStyleOptionButton>

#include <algorithm>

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

QRect checkboxRectForOption(const QStyleOptionViewItem& option)
{
    QStyleOptionButton cbOpt;
    const QRect indicator = QApplication::style()->subElementRect(
        QStyle::SE_CheckBoxIndicator,
        &cbOpt,
        option.widget);
    const int x = option.rect.x() + (option.rect.width() - indicator.width()) / 2;
    const int y = option.rect.y() + (option.rect.height() - indicator.height()) / 2;
    return QRect(x, y, indicator.width(), indicator.height());
}

} // namespace

SheetCellDelegate::SheetCellDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void SheetCellDelegate::paint(QPainter* painter,
                              const QStyleOptionViewItem& option,
                              const QModelIndex& index) const
{
    const bool isCheckbox = index.data(SheetModel::IsCheckboxRole).toBool();
    if (isCheckbox) {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        opt.text.clear();

        painter->save();
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        QStyleOptionButton cbOpt;
        cbOpt.state = QStyle::State_Enabled;
        if (index.data(SheetModel::CheckboxCheckedRole).toBool()) {
            cbOpt.state |= QStyle::State_On;
        } else {
            cbOpt.state |= QStyle::State_Off;
        }
        cbOpt.rect = checkboxRectForOption(opt);
        QApplication::style()->drawControl(QStyle::CE_CheckBox, &cbOpt, painter, opt.widget);
        painter->restore();
        return;
    }

    const QString wikiTarget = index.data(SheetModel::WikilinkTargetRole).toString();
    if (!wikiTarget.isEmpty()) {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);

        const QString displayLabel = index.data(SheetModel::WikilinkLabelRole).toString();
        opt.text.clear();

        painter->save();
        QApplication::style()->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const bool selected = opt.state.testFlag(QStyle::State_Selected);
        const bool darkMode = opt.palette.color(QPalette::Base).lightnessF() < 0.5;
        QColor linkColor = opt.palette.color(QPalette::Link);
        if (!linkColor.isValid()) {
            linkColor = opt.palette.color(QPalette::Highlight);
        }
        if (darkMode && linkColor.lightnessF() < 0.58) {
            linkColor = blendColor(linkColor, QColor(255, 255, 255), 0.35);
        }

        QFont linkFont = opt.font;
        linkFont.setUnderline(true);
        const QFontMetrics metrics(linkFont);
        const QRect textRect = opt.rect.adjusted(6, 0, -6, 0);

        painter->setFont(linkFont);
        painter->setPen(selected ? opt.palette.color(QPalette::HighlightedText) : linkColor);
        painter->drawText(
            textRect,
            Qt::AlignLeft | Qt::AlignVCenter,
            metrics.elidedText(displayLabel, Qt::ElideRight, textRect.width()));
        painter->restore();
        return;
    }

    if (index.data(SheetModel::IsErrorRole).toBool()) {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        if (!opt.state.testFlag(QStyle::State_Selected)) {
            const bool darkMode = opt.palette.color(QPalette::Base).lightnessF() < 0.5;
            opt.palette.setColor(
                QPalette::Text,
                darkMode ? QColor(248, 113, 113) : QColor(185, 28, 28));
        }
        opt.font.setBold(true);
        QStyledItemDelegate::paint(painter, opt, index);
        return;
    }

    QStyledItemDelegate::paint(painter, option, index);
}

bool SheetCellDelegate::editorEvent(QEvent* event,
                                    QAbstractItemModel* model,
                                    const QStyleOptionViewItem& option,
                                    const QModelIndex& index)
{
    if (!model || !index.isValid()) {
        return false;
    }

    const bool isCheckbox = index.data(SheetModel::IsCheckboxRole).toBool();
    if (isCheckbox) {
        if (event->type() == QEvent::MouseButtonRelease) {
            const auto* mouseEvent = static_cast<QMouseEvent*>(event);
            if (mouseEvent->button() == Qt::LeftButton && mouseEvent->modifiers() == Qt::NoModifier) {
                const bool currentlyChecked = index.data(SheetModel::CheckboxCheckedRole).toBool();
                const QString nextValue = currentlyChecked
                    ? QStringLiteral("[ ]")
                    : QStringLiteral("[x]");
                model->setData(index, nextValue, Qt::EditRole);
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            return true;
        } else if (event->type() == QEvent::KeyPress) {
            const auto* keyEvent = static_cast<QKeyEvent*>(event);
            if (keyEvent->key() == Qt::Key_Space) {
                const bool currentlyChecked = index.data(SheetModel::CheckboxCheckedRole).toBool();
                const QString nextValue = currentlyChecked
                    ? QStringLiteral("[ ]")
                    : QStringLiteral("[x]");
                model->setData(index, nextValue, Qt::EditRole);
                return true;
            }
        }
        return false;
    }

    const QString wikiTarget = index.data(SheetModel::WikilinkTargetRole).toString();
    if (!wikiTarget.isEmpty() && event->type() == QEvent::MouseButtonRelease) {
        const auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton
            && mouseEvent->modifiers().testFlag(Qt::ControlModifier)) {
            emit wikilinkActivated(wikiTarget);
            return true;
        }
    }

    return QStyledItemDelegate::editorEvent(event, model, option, index);
}

QWidget* SheetCellDelegate::createEditor(QWidget* parent,
                                         const QStyleOptionViewItem& option,
                                         const QModelIndex& index) const
{
    if (index.data(SheetModel::IsCheckboxRole).toBool()) {
        return nullptr;
    }
    return QStyledItemDelegate::createEditor(parent, option, index);
}
