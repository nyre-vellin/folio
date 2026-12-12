#pragma once

#include <QColor>
#include <QIcon>

class NotionIcons final
{
public:
    enum class Kind {
        Search,
        Plus,
        Page,
        Folder,
        Database,
        Templates,
        Trash,
        Sidebar,
        Back,
        Forward,
        StarOutline,
        StarFilled,
        Preview,
        Backlinks,
        More,
        Table,
        Board,
        Gallery,
        ChevronDown,
        ChevronRight,
        ExternalLink,
        Lock,
        Unlock,
        Clock,
        Tag,
        Property,
        Smile,
        Image,
        Check,
        BacklinkArrow,
    };

    // Renders a razor-sharp 2x HiDPI vector icon tinted to `color` using QPainter.
    [[nodiscard]] static QIcon icon(Kind kind, const QColor& color, int logicalSize = 16);
};
