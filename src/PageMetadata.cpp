#include "PageMetadata.h"

#include <QFile>
#include <QSaveFile>
#include <QTextStream>

namespace {

QString unquoteYamlScalar(QString value)
{
    value = value.trimmed();
    if (value.size() >= 2) {
        const QChar first = value.front();
        const QChar last = value.back();
        if (first == QLatin1Char('"') && last == QLatin1Char('"')) {
            QString inner = value.mid(1, value.size() - 2);
            inner.replace(QStringLiteral("\\\""), QStringLiteral("\""));
            inner.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
            return inner;
        }
        if (first == QLatin1Char('\'') && last == QLatin1Char('\'')) {
            QString inner = value.mid(1, value.size() - 2);
            inner.replace(QStringLiteral("''"), QStringLiteral("'"));
            return inner;
        }
    }
    return value;
}

QString quoteYamlScalar(const QString& value)
{
    if (value.isEmpty()) {
        return QStringLiteral("\"\"");
    }

    bool needsQuotes = value.front().isSpace() || value.back().isSpace();
    if (!needsQuotes) {
        const QChar first = value.front();
        if (first == QLatin1Char('-') || first == QLatin1Char('?') || first == QLatin1Char('&')
            || first == QLatin1Char('*') || first == QLatin1Char('!') || first == QLatin1Char('|')
            || first == QLatin1Char('>') || first == QLatin1Char('%') || first == QLatin1Char('@')
            || first == QLatin1Char('`')) {
            needsQuotes = true;
        }
    }
    if (!needsQuotes) {
        for (const QChar ch : value) {
            if (ch == QLatin1Char(':') || ch == QLatin1Char('#') || ch == QLatin1Char('"')
                || ch == QLatin1Char('\'') || ch == QLatin1Char('[') || ch == QLatin1Char(']')
                || ch == QLatin1Char('{') || ch == QLatin1Char('}') || ch == QLatin1Char(',')
                || ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) {
                needsQuotes = true;
                break;
            }
        }
    }

    if (!needsQuotes) {
        return value;
    }

    QString escaped = value;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    escaped.replace(QLatin1Char('\n'), QLatin1Char(' '));
    escaped.replace(QLatin1Char('\r'), QString{});
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

QStringList parseInlineYamlList(const QString& raw)
{
    QString trimmed = raw.trimmed();
    if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
        trimmed = trimmed.mid(1, trimmed.size() - 2);
    }

    QStringList out;
    QString current;
    bool inDoubleQuote = false;
    bool inSingleQuote = false;

    for (qsizetype i = 0; i < trimmed.size(); ++i) {
        const QChar ch = trimmed.at(i);
        if (ch == QLatin1Char('"') && !inSingleQuote) {
            inDoubleQuote = !inDoubleQuote;
            current.append(ch);
        } else if (ch == QLatin1Char('\'') && !inDoubleQuote) {
            inSingleQuote = !inSingleQuote;
            current.append(ch);
        } else if (ch == QLatin1Char(',') && !inDoubleQuote && !inSingleQuote) {
            const QString item = unquoteYamlScalar(current);
            if (!item.isEmpty()) {
                out.append(item);
            }
            current.clear();
        } else {
            current.append(ch);
        }
    }

    const QString tail = unquoteYamlScalar(current);
    if (!tail.isEmpty()) {
        out.append(tail);
    }
    return out;
}

bool isIndentedLine(const QString& rawLine)
{
    return !rawLine.isEmpty() && (rawLine.front() == QLatin1Char(' ') || rawLine.front() == QLatin1Char('\t'));
}

void parseYamlBlockLines(const QStringList& lines, PageMetadata& outMeta)
{
    bool readingTagsList = false;
    bool inRawExtraBlock = false;

    for (qsizetype idx = 0; idx < lines.size(); ++idx) {
        const QString& rawLine = lines.at(idx);
        const QString trimmed = rawLine.trimmed();

        if (trimmed.isEmpty()) {
            if (inRawExtraBlock) {
                outMeta.rawExtraLines.append(rawLine);
            }
            continue;
        }

        if (trimmed.startsWith(QLatin1Char('#'))) {
            outMeta.rawExtraLines.append(rawLine);
            continue;
        }

        if (readingTagsList && trimmed.startsWith(QStringLiteral("- "))) {
            const QString tag = unquoteYamlScalar(trimmed.mid(2));
            if (!tag.isEmpty() && !outMeta.tags.contains(tag)) {
                outMeta.tags.append(tag);
            }
            continue;
        }
        readingTagsList = false;

        if (inRawExtraBlock) {
            if (isIndentedLine(rawLine) || trimmed.startsWith(QStringLiteral("- "))) {
                outMeta.rawExtraLines.append(rawLine);
                continue;
            }
            inRawExtraBlock = false;
        }

        if (isIndentedLine(rawLine)) {
            outMeta.rawExtraLines.append(rawLine);
            inRawExtraBlock = true;
            continue;
        }

        const qsizetype colonIdx = trimmed.indexOf(QLatin1Char(':'));
        if (colonIdx <= 0) {
            outMeta.rawExtraLines.append(rawLine);
            continue;
        }

        const QString key = unquoteYamlScalar(trimmed.left(colonIdx));
        const QString rawValue = trimmed.mid(colonIdx + 1).trimmed();

        if (key.compare(QStringLiteral("title"), Qt::CaseInsensitive) == 0) {
            outMeta.title = unquoteYamlScalar(rawValue);
        } else if (key.compare(QStringLiteral("icon"), Qt::CaseInsensitive) == 0) {
            outMeta.icon = unquoteYamlScalar(rawValue);
        } else if (key.compare(QStringLiteral("cover"), Qt::CaseInsensitive) == 0) {
            outMeta.cover = unquoteYamlScalar(rawValue);
        } else if (key.compare(QStringLiteral("favorite"), Qt::CaseInsensitive) == 0) {
            const QString lowered = unquoteYamlScalar(rawValue).toLower();
            outMeta.favorite = (lowered == QStringLiteral("true") || lowered == QStringLiteral("yes")
                                || lowered == QStringLiteral("1"));
        } else if (key.compare(QStringLiteral("locked"), Qt::CaseInsensitive) == 0) {
            const QString lowered = unquoteYamlScalar(rawValue).toLower();
            outMeta.locked = (lowered == QStringLiteral("true") || lowered == QStringLiteral("yes")
                              || lowered == QStringLiteral("1"));
        } else if (key.compare(QStringLiteral("tags"), Qt::CaseInsensitive) == 0) {
            if (rawValue.isEmpty()) {
                readingTagsList = true;
            } else {
                const QStringList parsed = parseInlineYamlList(rawValue);
                for (const QString& tag : parsed) {
                    if (!outMeta.tags.contains(tag)) {
                        outMeta.tags.append(tag);
                    }
                }
            }
        } else {
            // Preserve block lists, nested maps, or multiline scalars verbatim in rawExtraLines.
            const bool nextIsNested = (idx + 1 < lines.size())
                && (isIndentedLine(lines.at(idx + 1))
                    || lines.at(idx + 1).trimmed().startsWith(QStringLiteral("- ")));
            const bool startsBlockScalar = (rawValue == QStringLiteral("|")
                                            || rawValue == QStringLiteral(">")
                                            || rawValue == QStringLiteral("|-")
                                            || rawValue == QStringLiteral(">-"));
            if ((rawValue.isEmpty() && nextIsNested) || startsBlockScalar) {
                outMeta.rawExtraLines.append(rawLine);
                inRawExtraBlock = true;
            } else {
                outMeta.properties.append(PageProperty{key, unquoteYamlScalar(rawValue)});
            }
        }
    }
}

} // namespace

bool PageMetadata::isEmpty() const noexcept
{
    return title.trimmed().isEmpty()
        && icon.trimmed().isEmpty()
        && cover.trimmed().isEmpty()
        && !favorite
        && !locked
        && tags.isEmpty()
        && properties.isEmpty()
        && rawExtraLines.isEmpty();
}

void PageMetadataIO::parseDocument(const QString& rawFileContent,
                                   PageMetadata& outMeta,
                                   QString& outBody)
{
    outMeta = PageMetadata{};
    outBody = rawFileContent;

    QString normalized = rawFileContent;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));

    if (!normalized.startsWith(QStringLiteral("---\n")) && normalized != QStringLiteral("---")) {
        return;
    }

    const QStringList lines = normalized.split(QLatin1Char('\n'));
    if (lines.size() < 2 || lines.first().trimmed() != QStringLiteral("---")) {
        return;
    }

    qsizetype closingIdx = -1;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (t == QStringLiteral("---") || t == QStringLiteral("...")) {
            closingIdx = i;
            break;
        }
    }

    if (closingIdx < 0) {
        return;
    }

    QStringList yamlLines;
    yamlLines.reserve(closingIdx - 1);
    for (qsizetype i = 1; i < closingIdx; ++i) {
        yamlLines.append(lines.at(i));
    }
    parseYamlBlockLines(yamlLines, outMeta);

    qsizetype bodyStart = closingIdx + 1;
    // Strip a single blank separator line between frontmatter and body for clean editing.
    if (bodyStart < lines.size() && lines.at(bodyStart).isEmpty()) {
        ++bodyStart;
    }

    QStringList bodyLines;
    if (bodyStart < lines.size()) {
        bodyLines.reserve(lines.size() - bodyStart);
        for (qsizetype i = bodyStart; i < lines.size(); ++i) {
            bodyLines.append(lines.at(i));
        }
    }
    outBody = bodyLines.join(QLatin1Char('\n'));
}

QString PageMetadataIO::serializeDocument(const PageMetadata& meta, const QString& body)
{
    if (meta.isEmpty()) {
        return body;
    }

    QStringList yaml;
    yaml.append(QStringLiteral("---"));

    if (!meta.title.trimmed().isEmpty()) {
        yaml.append(QStringLiteral("title: %1").arg(quoteYamlScalar(meta.title.trimmed())));
    }
    if (!meta.icon.trimmed().isEmpty()) {
        yaml.append(QStringLiteral("icon: %1").arg(quoteYamlScalar(meta.icon.trimmed())));
    }
    if (!meta.cover.trimmed().isEmpty()) {
        yaml.append(QStringLiteral("cover: %1").arg(quoteYamlScalar(meta.cover.trimmed())));
    }
    if (meta.favorite) {
        yaml.append(QStringLiteral("favorite: true"));
    }
    if (meta.locked) {
        yaml.append(QStringLiteral("locked: true"));
    }
    if (!meta.tags.isEmpty()) {
        QStringList quotedTags;
        quotedTags.reserve(meta.tags.size());
        for (const QString& tag : meta.tags) {
            if (!tag.trimmed().isEmpty()) {
                quotedTags.append(quoteYamlScalar(tag.trimmed()));
            }
        }
        if (!quotedTags.isEmpty()) {
            yaml.append(QStringLiteral("tags: [%1]").arg(quotedTags.join(QStringLiteral(", "))));
        }
    }

    for (const PageProperty& prop : meta.properties) {
        const QString cleanKey = prop.key.trimmed();
        if (cleanKey.isEmpty()) {
            continue;
        }
        yaml.append(QStringLiteral("%1: %2").arg(quoteYamlScalar(cleanKey), quoteYamlScalar(prop.value.trimmed())));
    }

    for (const QString& extraLine : meta.rawExtraLines) {
        yaml.append(extraLine);
    }

    yaml.append(QStringLiteral("---"));

    if (body.isEmpty()) {
        return yaml.join(QLatin1Char('\n')) + QStringLiteral("\n");
    }

    return yaml.join(QLatin1Char('\n')) + QStringLiteral("\n\n") + body;
}

PageMetadata PageMetadataIO::readMetadataOnly(const QString& filePath)
{
    PageMetadata meta;
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return meta;
    }

    QTextStream in(&file);
    if (in.atEnd()) {
        return meta;
    }

    const QString firstLine = in.readLine().trimmed();
    if (firstLine != QStringLiteral("---")) {
        return meta;
    }

    QStringList yamlLines;
    constexpr int kMaxHeaderLines = 4096;
    for (int i = 0; i < kMaxHeaderLines && !in.atEnd(); ++i) {
        const QString line = in.readLine();
        const QString trimmed = line.trimmed();
        if (trimmed == QStringLiteral("---") || trimmed == QStringLiteral("...")) {
            parseYamlBlockLines(yamlLines, meta);
            return meta;
        }
        yamlLines.append(line);
    }

    return meta;
}

bool PageMetadataIO::setFileFavoriteFlag(const QString& filePath, bool favorite, QString* errorOut)
{
    QFile readFile(filePath);
    if (!readFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = readFile.errorString();
        }
        return false;
    }

    const QString raw = QString::fromUtf8(readFile.readAll());
    readFile.close();

    PageMetadata meta;
    QString body;
    parseDocument(raw, meta, body);
    if (meta.favorite == favorite) {
        return true;
    }

    meta.favorite = favorite;
    const QString updated = serializeDocument(meta, body);

    QSaveFile saveFile(filePath);
    if (!saveFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = saveFile.errorString();
        }
        return false;
    }

    const QByteArray utf8 = updated.toUtf8();
    if (saveFile.write(utf8) != utf8.size() || !saveFile.commit()) {
        if (errorOut) {
            *errorOut = saveFile.errorString();
        }
        return false;
    }

    return true;
}
