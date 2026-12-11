#pragma once

#include <QPalette>
#include <QString>

class MarkdownRenderer final
{
public:
    MarkdownRenderer() = default;

    [[nodiscard]] QString renderHtml(const QString& markdown, const QPalette& palette) const;
    [[nodiscard]] QString renderBodyFragment(const QString& markdown) const;
    [[nodiscard]] static QString preprocessWikilinks(const QString& markdown);
    [[nodiscard]] static QString buildStyleSheet(const QPalette& palette);
};
