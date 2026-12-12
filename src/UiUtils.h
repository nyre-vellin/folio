#pragma once

#include <QColor>
#include <QString>

namespace UiUtils {

// Linearly blends two colors by t in [0.0, 1.0].
[[nodiscard]] QColor blendColor(const QColor& a, const QColor& b, qreal t);

// Formats a QColor as a 6-digit CSS hex string (#RRGGBB).
[[nodiscard]] QString toCssHex(const QColor& color);

// Validates a page, folder, or database name (non-empty, not "."/"..", no path separators).
[[nodiscard]] bool isValidEntryName(const QString& name);

// Returns a non-colliding file path by appending " (<suffixTag> N)" before the extension if needed.
[[nodiscard]] QString uniqueFilePath(const QString& desiredPath, const QString& suffixTag);

// Truncates text by Unicode grapheme clusters so multi-codeunit emojis and ZWJ sequences are never split.
[[nodiscard]] QString truncateGraphemes(const QString& text, int maxGraphemes);

// Returns true for supported Folio workspace documents (.md, .csv, .xlsx).
[[nodiscard]] bool isSupportedDocumentFile(const QString& filePath);

} // namespace UiUtils
