#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

struct PageProperty {
    QString key;
    QString value;

    bool operator==(const PageProperty& other) const = default;
};

struct PageMetadata {
    QString title;
    QString icon;
    QString cover; // Empty, "preset:<id>", vault-relative path, or local file path
    bool favorite{false};
    bool locked{false};
    QStringList tags;
    QVector<PageProperty> properties;
    QStringList rawExtraLines; // Preserves unknown nested YAML, block lists, comments, or multiline scalars

    [[nodiscard]] bool isEmpty() const noexcept;
    bool operator==(const PageMetadata& other) const = default;
};

class PageMetadataIO final
{
public:
    // Splits a Markdown file into structured YAML frontmatter metadata + clean Markdown body.
    static void parseDocument(const QString& rawFileContent,
                              PageMetadata& outMeta,
                              QString& outBody);

    // Serializes metadata + body back to standard Markdown (omitting frontmatter if metadata is empty).
    [[nodiscard]] static QString serializeDocument(const PageMetadata& meta,
                                                   const QString& body);

    // Fast header-only read (stops right after closing "---") for sidebar icons & Favorites scanning.
    [[nodiscard]] static PageMetadata readMetadataOnly(const QString& filePath);

    // Updates only the favorite flag in a Markdown file on disk while preserving body & other metadata.
    static bool setFileFavoriteFlag(const QString& filePath, bool favorite, QString* errorOut = nullptr);
};
