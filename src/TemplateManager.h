#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

class QWidget;

class TemplateManager final
{
public:
    TemplateManager() = delete;

    [[nodiscard]] static QString templatesDirPath(const QString& vaultPath);
    [[nodiscard]] static bool hasTemplatesDir(const QString& vaultPath);
    [[nodiscard]] static QStringList listTemplateFiles(const QString& vaultPath);
    [[nodiscard]] static QStringList listSheetTemplateFiles(const QString& vaultPath);

    static bool initializeStarterTemplates(const QString& vaultPath, QString* errorOut = nullptr);
    static bool initializeStarterSheetTemplates(const QString& vaultPath, QString* errorOut = nullptr);

    [[nodiscard]] static QString expandPlaceholders(
        QString content,
        const QString& noteTitle,
        const QDateTime& timestamp = QDateTime::currentDateTime());

    // Prompts user to pick a Markdown template and title, writes expanded .md file to targetDirectory,
    // and returns the canonical path of the created note (or empty string if cancelled/failed).
    [[nodiscard]] static QString createNoteFromTemplateDialog(
        QWidget* parent,
        const QString& vaultPath,
        const QString& targetDirectory);

    // Prompts user to pick a Sheet template (.xlsx/.csv), sheet name, and output format,
    // writes the new spreadsheet atomically into targetDirectory, and returns its canonical path.
    [[nodiscard]] static QString createSheetFromTemplateDialog(
        QWidget* parent,
        const QString& vaultPath,
        const QString& targetDirectory);

private:
    [[nodiscard]] static bool writeFileAtomically(const QString& filePath,
                                                  const QString& content,
                                                  QString* errorOut = nullptr);
    [[nodiscard]] static bool isValidNoteName(const QString& name);
};
