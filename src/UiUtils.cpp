#include "UiUtils.h"

#include "SheetIO.h"

#include <QDir>
#include <QFileInfo>
#include <QTextBoundaryFinder>

#include <algorithm>

namespace UiUtils {

QColor blendColor(const QColor& a, const QColor& b, qreal t)
{
    const qreal clamped = std::clamp(t, 0.0, 1.0);
    return QColor::fromRgbF(
        a.redF() * (1.0 - clamped) + b.redF() * clamped,
        a.greenF() * (1.0 - clamped) + b.greenF() * clamped,
        a.blueF() * (1.0 - clamped) + b.blueF() * clamped,
        1.0);
}

QString toCssHex(const QColor& color)
{
    return color.name(QColor::HexRgb);
}

bool isValidEntryName(const QString& name)
{
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        return false;
    }
    return !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\'));
}

QString uniqueFilePath(const QString& desiredPath, const QString& suffixTag)
{
    if (!QFileInfo::exists(desiredPath)) {
        return desiredPath;
    }

    const QFileInfo info(desiredPath);
    const QDir dir = info.absoluteDir();
    const QString base = info.completeBaseName();
    const QString ext = info.suffix();

    for (int i = 1; i < 10000; ++i) {
        const QString tag = (i == 1 && suffixTag == QStringLiteral("Copy"))
            ? suffixTag
            : QStringLiteral("%1 %2").arg(suffixTag).arg(i);
        const QString candidateName = ext.isEmpty()
            ? QStringLiteral("%1 (%2)").arg(base, tag)
            : QStringLiteral("%1 (%2).%3").arg(base, tag, ext);
        const QString candidate = dir.filePath(candidateName);
        if (!QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return desiredPath;
}

QString truncateGraphemes(const QString& text, int maxGraphemes)
{
    if (text.isEmpty() || maxGraphemes <= 0) {
        return {};
    }

    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, text);
    int count = 0;
    qsizetype endPos = 0;
    while (finder.toNextBoundary() != -1) {
        ++count;
        endPos = finder.position();
        if (count >= maxGraphemes) {
            return text.left(endPos);
        }
    }
    return text;
}

bool isSupportedDocumentFile(const QString& filePath)
{
    return filePath.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)
        || SheetIO::isSheetFile(filePath);
}

} // namespace UiUtils
