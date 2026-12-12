#pragma once

#include <QPalette>
#include <QString>

class MarkdownRenderer final
{
public:
    MarkdownRenderer() = default;

    [[nodiscard]] QString renderHtml(const QString& markdown,
                                     const QPalette& palette,
                                     bool forExternalExport = false) const;
    [[nodiscard]] QString renderBodyFragment(const QString& markdown,
                                             const QPalette& palette = QPalette(),
                                             bool forExternalExport = false) const;
    [[nodiscard]] static QString preprocessWikilinks(const QString& markdown);
    [[nodiscard]] static QString buildStyleSheet(const QPalette& palette, bool forExternalExport = false);
};
