#include "NotionIcons.h"

#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPolygonF>

QIcon NotionIcons::icon(Kind kind, const QColor& color, int logicalSize)
{
    constexpr qreal kDpr = 2.0;
    const int px = static_cast<int>(logicalSize * kDpr);

    QPixmap pix(px, px);
    pix.setDevicePixelRatio(kDpr);
    pix.fill(Qt::transparent);

    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Normalize coordinate space to a clean 16x16 grid.
    const qreal scale = static_cast<qreal>(logicalSize) / 16.0;
    p.scale(scale, scale);

    QPen pen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    switch (kind) {
    case Kind::Search:
        p.drawEllipse(QPointF(7.0, 7.0), 4.4, 4.4);
        p.drawLine(QPointF(10.4, 10.4), QPointF(13.8, 13.8));
        break;

    case Kind::Plus:
        p.drawLine(QPointF(8.0, 3.0), QPointF(8.0, 13.0));
        p.drawLine(QPointF(3.0, 8.0), QPointF(13.0, 8.0));
        break;

    case Kind::Page: {
        QPainterPath path;
        path.moveTo(4.0, 2.2);
        path.lineTo(9.6, 2.2);
        path.lineTo(12.6, 5.2);
        path.lineTo(12.6, 13.8);
        path.lineTo(4.0, 13.8);
        path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(9.4, 2.4), QPointF(9.4, 5.4));
        p.drawLine(QPointF(9.4, 5.4), QPointF(12.4, 5.4));
        p.drawLine(QPointF(6.0, 8.2), QPointF(10.5, 8.2));
        p.drawLine(QPointF(6.0, 10.7), QPointF(9.5, 10.7));
        break;
    }

    case Kind::Folder: {
        QPainterPath path;
        path.moveTo(2.2, 4.2);
        path.lineTo(6.3, 4.2);
        path.lineTo(7.7, 5.7);
        path.lineTo(13.8, 5.7);
        path.lineTo(13.8, 12.8);
        path.lineTo(2.2, 12.8);
        path.closeSubpath();
        p.drawPath(path);
        break;
    }

    case Kind::Database:
        p.drawRoundedRect(QRectF(2.3, 2.8, 11.4, 10.4), 1.6, 1.6);
        p.drawLine(QPointF(2.5, 6.2), QPointF(13.5, 6.2));
        p.drawLine(QPointF(2.5, 9.7), QPointF(13.5, 9.7));
        p.drawLine(QPointF(6.6, 6.2), QPointF(6.6, 13.0));
        break;

    case Kind::Templates:
        p.drawRoundedRect(QRectF(2.4, 2.4, 4.6, 4.6), 1.0, 1.0);
        p.drawRoundedRect(QRectF(9.0, 2.4, 4.6, 4.6), 1.0, 1.0);
        p.drawRoundedRect(QRectF(2.4, 9.0, 4.6, 4.6), 1.0, 1.0);
        p.drawRoundedRect(QRectF(9.0, 9.0, 4.6, 4.6), 1.0, 1.0);
        break;

    case Kind::Trash:
        p.drawLine(QPointF(2.8, 4.5), QPointF(13.2, 4.5));
        p.drawLine(QPointF(6.0, 4.5), QPointF(6.4, 2.6));
        p.drawLine(QPointF(6.4, 2.6), QPointF(9.6, 2.6));
        p.drawLine(QPointF(9.6, 2.6), QPointF(10.0, 4.5));
        p.drawRoundedRect(QRectF(4.1, 4.5, 7.8, 9.1), 1.2, 1.2);
        p.drawLine(QPointF(6.6, 7.1), QPointF(6.6, 11.2));
        p.drawLine(QPointF(9.4, 7.1), QPointF(9.4, 11.2));
        break;

    case Kind::Sidebar:
        p.drawRoundedRect(QRectF(2.2, 2.8, 11.6, 10.4), 1.6, 1.6);
        p.drawLine(QPointF(6.0, 2.9), QPointF(6.0, 13.1));
        break;

    case Kind::Back:
        p.drawLine(QPointF(12.5, 8.0), QPointF(3.8, 8.0));
        p.drawLine(QPointF(7.4, 4.4), QPointF(3.8, 8.0));
        p.drawLine(QPointF(7.4, 11.6), QPointF(3.8, 8.0));
        break;

    case Kind::Forward:
        p.drawLine(QPointF(3.5, 8.0), QPointF(12.2, 8.0));
        p.drawLine(QPointF(8.6, 4.4), QPointF(12.2, 8.0));
        p.drawLine(QPointF(8.6, 11.6), QPointF(12.2, 8.0));
        break;

    case Kind::StarOutline:
    case Kind::StarFilled: {
        QPolygonF star;
        star << QPointF(8.0, 2.1) << QPointF(9.75, 5.75) << QPointF(13.8, 6.3)
             << QPointF(10.85, 9.1) << QPointF(11.6, 13.1) << QPointF(8.0, 11.15)
             << QPointF(4.4, 13.1) << QPointF(5.15, 9.1) << QPointF(2.2, 6.3)
             << QPointF(6.25, 5.75);
        if (kind == Kind::StarFilled) {
            p.setBrush(color);
        }
        p.drawPolygon(star);
        break;
    }

    case Kind::Preview:
        p.drawRoundedRect(QRectF(2.2, 2.8, 11.6, 10.4), 1.6, 1.6);
        p.drawLine(QPointF(8.0, 2.9), QPointF(8.0, 13.1));
        break;

    case Kind::Backlinks:
        p.drawRoundedRect(QRectF(2.3, 6.2, 5.6, 3.6), 1.8, 1.8);
        p.drawRoundedRect(QRectF(8.1, 6.2, 5.6, 3.6), 1.8, 1.8);
        break;

    case Kind::More:
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(3.8, 8.0), 1.25, 1.25);
        p.drawEllipse(QPointF(8.0, 8.0), 1.25, 1.25);
        p.drawEllipse(QPointF(12.2, 8.0), 1.25, 1.25);
        break;

    case Kind::Table:
        p.drawRoundedRect(QRectF(2.2, 3.0, 11.6, 10.0), 1.4, 1.4);
        p.drawLine(QPointF(2.4, 6.3), QPointF(13.6, 6.3));
        p.drawLine(QPointF(2.4, 9.6), QPointF(13.6, 9.6));
        p.drawLine(QPointF(6.4, 3.2), QPointF(6.4, 12.8));
        break;

    case Kind::Board:
        p.drawRoundedRect(QRectF(2.2, 2.8, 3.1, 10.4), 0.9, 0.9);
        p.drawRoundedRect(QRectF(6.45, 2.8, 3.1, 7.6), 0.9, 0.9);
        p.drawRoundedRect(QRectF(10.7, 2.8, 3.1, 9.0), 0.9, 0.9);
        break;

    case Kind::Gallery:
        p.drawRoundedRect(QRectF(2.3, 2.6, 5.0, 4.8), 1.1, 1.1);
        p.drawRoundedRect(QRectF(8.7, 2.6, 5.0, 4.8), 1.1, 1.1);
        p.drawRoundedRect(QRectF(2.3, 8.8, 5.0, 4.8), 1.1, 1.1);
        p.drawRoundedRect(QRectF(8.7, 8.8, 5.0, 4.8), 1.1, 1.1);
        break;

    case Kind::ChevronDown:
        p.drawLine(QPointF(4.2, 6.2), QPointF(8.0, 10.0));
        p.drawLine(QPointF(11.8, 6.2), QPointF(8.0, 10.0));
        break;

    case Kind::ChevronRight:
        p.drawLine(QPointF(6.2, 4.2), QPointF(10.0, 8.0));
        p.drawLine(QPointF(6.2, 11.8), QPointF(10.0, 8.0));
        break;

    case Kind::ExternalLink:
        p.drawLine(QPointF(9.0, 3.0), QPointF(13.0, 3.0));
        p.drawLine(QPointF(13.0, 3.0), QPointF(13.0, 7.0));
        p.drawLine(QPointF(7.4, 8.6), QPointF(12.8, 3.2));
        p.drawLine(QPointF(6.5, 4.2), QPointF(3.2, 4.2));
        p.drawLine(QPointF(3.2, 4.2), QPointF(3.2, 12.8));
        p.drawLine(QPointF(3.2, 12.8), QPointF(11.8, 12.8));
        p.drawLine(QPointF(11.8, 12.8), QPointF(11.8, 9.5));
        break;

    case Kind::Lock:
        p.drawRoundedRect(QRectF(3.4, 7.2, 9.2, 6.4), 1.6, 1.6);
        {
            QPainterPath shackle;
            shackle.moveTo(5.4, 7.2);
            shackle.lineTo(5.4, 5.2);
            shackle.arcTo(QRectF(5.4, 2.6, 5.2, 5.2), 180.0, -180.0);
            shackle.lineTo(10.6, 7.2);
            p.drawPath(shackle);
        }
        break;

    case Kind::Unlock:
        p.drawRoundedRect(QRectF(3.4, 7.2, 9.2, 6.4), 1.6, 1.6);
        {
            QPainterPath shackle;
            shackle.moveTo(5.4, 7.2);
            shackle.lineTo(5.4, 5.2);
            shackle.arcTo(QRectF(5.4, 2.6, 5.2, 5.2), 180.0, -145.0);
            p.drawPath(shackle);
        }
        break;

    case Kind::Clock:
        p.drawEllipse(QPointF(8.0, 8.0), 5.6, 5.6);
        p.drawLine(QPointF(8.0, 4.8), QPointF(8.0, 8.2));
        p.drawLine(QPointF(8.0, 8.2), QPointF(10.4, 9.8));
        break;

    case Kind::Tag: {
        QPainterPath path;
        path.moveTo(2.6, 7.8);
        path.lineTo(2.6, 3.4);
        path.lineTo(7.0, 3.4);
        path.lineTo(13.2, 9.6);
        path.lineTo(8.8, 14.0);
        path.closeSubpath();
        p.drawPath(path);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(5.2, 6.0), 0.9, 0.9);
        break;
    }

    case Kind::Property:
        p.drawLine(QPointF(3.0, 4.5), QPointF(13.0, 4.5));
        p.drawLine(QPointF(3.0, 8.0), QPointF(10.5, 8.0));
        p.drawLine(QPointF(3.0, 11.5), QPointF(12.0, 11.5));
        break;

    case Kind::Smile:
        p.drawEllipse(QPointF(8.0, 8.0), 5.6, 5.6);
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(QPointF(6.1, 6.7), 0.85, 0.85);
        p.drawEllipse(QPointF(9.9, 6.7), 0.85, 0.85);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        {
            QPainterPath arc;
            arc.moveTo(5.6, 9.5);
            arc.quadTo(8.0, 11.8, 10.4, 9.5);
            p.drawPath(arc);
        }
        break;

    case Kind::Image:
        p.drawRoundedRect(QRectF(2.4, 3.2, 11.2, 9.6), 1.6, 1.6);
        p.drawEllipse(QPointF(5.6, 6.2), 1.0, 1.0);
        p.drawLine(QPointF(3.2, 11.8), QPointF(6.8, 8.2));
        p.drawLine(QPointF(6.8, 8.2), QPointF(9.0, 10.2));
        p.drawLine(QPointF(8.3, 9.5), QPointF(10.6, 7.3));
        p.drawLine(QPointF(10.6, 7.3), QPointF(13.2, 10.6));
        break;

    case Kind::Check:
        p.drawRoundedRect(QRectF(2.6, 2.6, 10.8, 10.8), 2.0, 2.0);
        p.drawLine(QPointF(5.2, 8.2), QPointF(7.2, 10.2));
        p.drawLine(QPointF(7.2, 10.2), QPointF(11.0, 5.8));
        break;

    case Kind::BacklinkArrow:
        p.drawLine(QPointF(4.2, 3.4), QPointF(4.2, 9.8));
        p.drawLine(QPointF(4.2, 9.8), QPointF(12.2, 9.8));
        p.drawLine(QPointF(9.4, 7.0), QPointF(12.2, 9.8));
        p.drawLine(QPointF(9.4, 12.6), QPointF(12.2, 9.8));
        break;
    }

    p.end();
    return QIcon(pix);
}
