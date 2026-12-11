#include "TemplateManager.h"

#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>
#include <QWidget>

namespace {

constexpr auto kTemplatesFolderName = "_templates";

QString dailyNoteStarterTemplate()
{
    return QStringLiteral(
        "# {{title}}\n\n"
        "**Date:** {{date}}  \n"
        "**Time:** {{time}}\n\n"
        "## Focus Today\n"
        "- [ ] \n\n"
        "## Notes\n\n"
        "## Log\n"
        "- {{time}} — \n");
}

QString projectHubStarterTemplate()
{
    return QStringLiteral(
        "# {{title}}\n\n"
        "Created: {{date}} at {{time}}\n\n"
        "## Overview\n\n"
        "## Milestones\n"
        "- [ ] Define goals and constraints\n"
        "- [ ] Draft initial architecture\n\n"
        "## Related Notes\n"
        "- [[Index]]\n");
}

} // namespace

QString TemplateManager::templatesDirPath(const QString& vaultPath)
{
    return QDir(vaultPath).filePath(QString::fromLatin1(kTemplatesFolderName));
}

bool TemplateManager::hasTemplatesDir(const QString& vaultPath)
{
    if (vaultPath.isEmpty()) {
        return false;
    }
    const QFileInfo info(templatesDirPath(vaultPath));
    return info.exists() && info.isDir();
}

QStringList TemplateManager::listTemplateFiles(const QString& vaultPath)
{
    if (!hasTemplatesDir(vaultPath)) {
        return {};
    }

    const QDir dir(templatesDirPath(vaultPath));
    return dir.entryList(QStringList{QStringLiteral("*.md")}, QDir::Files, QDir::Name | QDir::IgnoreCase);
}

bool TemplateManager::initializeStarterTemplates(const QString& vaultPath, QString* errorOut)
{
    const QString dirPath = templatesDirPath(vaultPath);
    if (!QDir().mkpath(dirPath)) {
        if (errorOut) {
            *errorOut = QObject::tr("Could not create directory \"%1\".").arg(dirPath);
        }
        return false;
    }

    const QDir dir(dirPath);
    const QString dailyPath = dir.filePath(QStringLiteral("Daily Note.md"));
    const QString projectPath = dir.filePath(QStringLiteral("Project Hub.md"));

    if (!QFileInfo::exists(dailyPath)) {
        if (!writeFileAtomically(dailyPath, dailyNoteStarterTemplate(), errorOut)) {
            return false;
        }
    }

    if (!QFileInfo::exists(projectPath)) {
        if (!writeFileAtomically(projectPath, projectHubStarterTemplate(), errorOut)) {
            return false;
        }
    }

    return true;
}

QString TemplateManager::expandPlaceholders(QString content,
                                            const QString& noteTitle,
                                            const QDateTime& timestamp)
{
    content.replace(QStringLiteral("{{title}}"), noteTitle);
    content.replace(QStringLiteral("{{date}}"), timestamp.toString(QStringLiteral("yyyy-MM-dd")));
    content.replace(QStringLiteral("{{time}}"), timestamp.toString(QStringLiteral("HH:mm")));
    return content;
}

QString TemplateManager::createNoteFromTemplateDialog(QWidget* parent,
                                                      const QString& vaultPath,
                                                      const QString& targetDirectory)
{
    if (vaultPath.isEmpty()) {
        QMessageBox::information(
            parent,
            QObject::tr("No Vault Open"),
            QObject::tr("Please open a vault folder before creating a note from a template."));
        return {};
    }

    if (!hasTemplatesDir(vaultPath)) {
        const QMessageBox::StandardButton reply = QMessageBox::question(
            parent,
            QObject::tr("Initialize Templates"),
            QObject::tr("No \"_templates\" folder exists in this vault yet.\n"
                        "Initialize it with starter templates (Daily Note.md and Project Hub.md)?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes);

        if (reply != QMessageBox::Yes) {
            return {};
        }

        QString err;
        if (!initializeStarterTemplates(vaultPath, &err)) {
            QMessageBox::critical(parent, QObject::tr("Template Setup Failed"), err);
            return {};
        }
    }

    QStringList templateFiles = listTemplateFiles(vaultPath);
    if (templateFiles.isEmpty()) {
        const QMessageBox::StandardButton reply = QMessageBox::question(
            parent,
            QObject::tr("No Templates Found"),
            QObject::tr("The \"_templates\" folder does not contain any .md templates yet.\n"
                        "Create starter templates (Daily Note.md and Project Hub.md)?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes);

        if (reply != QMessageBox::Yes) {
            return {};
        }

        QString err;
        if (!initializeStarterTemplates(vaultPath, &err)) {
            QMessageBox::critical(parent, QObject::tr("Template Setup Failed"), err);
            return {};
        }
        templateFiles = listTemplateFiles(vaultPath);
        if (templateFiles.isEmpty()) {
            return {};
        }
    }

    const QString destDir = targetDirectory.isEmpty() ? vaultPath : targetDirectory;
    const QString relDest = QDir(vaultPath).relativeFilePath(destDir);
    const QString displayDest = (relDest == QStringLiteral(".") || relDest.isEmpty())
        ? QObject::tr("Vault root")
        : relDest;

    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("New Note from Template"));
    dialog.setMinimumWidth(420);

    auto* mainLayout = new QVBoxLayout(&dialog);
    auto* formLayout = new QFormLayout();

    auto* templateCombo = new QComboBox(&dialog);
    for (const QString& fileName : templateFiles) {
        templateCombo->addItem(QFileInfo(fileName).completeBaseName(), fileName);
    }

    auto* titleEdit = new QLineEdit(&dialog);
    titleEdit->setPlaceholderText(QObject::tr("Enter note title..."));

    auto* folderLabel = new QLabel(displayDest, &dialog);
    auto* varsLabel = new QLabel(
        QObject::tr("Expands {{title}}, {{date}} (YYYY-MM-DD), and {{time}} (HH:mm)."),
        &dialog);
    varsLabel->setWordWrap(true);

    formLayout->addRow(QObject::tr("Template:"), templateCombo);
    formLayout->addRow(QObject::tr("Note Title:"), titleEdit);
    formLayout->addRow(QObject::tr("Destination:"), folderLabel);
    mainLayout->addLayout(formLayout);
    mainLayout->addWidget(varsLabel);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    if (QPushButton* okBtn = buttons->button(QDialogButtonBox::Ok)) {
        okBtn->setText(QObject::tr("Create Note"));
    }
    mainLayout->addWidget(buttons);

    bool userEditedTitle = false;
    QObject::connect(titleEdit, &QLineEdit::textEdited, &dialog, [&userEditedTitle]() {
        userEditedTitle = true;
    });

    auto applyDefaultTitle = [templateCombo, titleEdit, &userEditedTitle]() {
        if (userEditedTitle && !titleEdit->text().trimmed().isEmpty()) {
            return;
        }
        const QString tplName = templateCombo->currentText();
        if (tplName.contains(QStringLiteral("Daily"), Qt::CaseInsensitive)) {
            titleEdit->setText(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
        } else {
            titleEdit->setText(tplName);
        }
        titleEdit->selectAll();
    };

    QObject::connect(templateCombo, &QComboBox::currentIndexChanged, &dialog, [applyDefaultTitle](int) {
        applyDefaultTitle();
    });
    applyDefaultTitle();
    titleEdit->setFocus();

    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
        QString rawTitle = titleEdit->text().trimmed();
        if (rawTitle.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
            rawTitle.chop(3);
            rawTitle = rawTitle.trimmed();
        }
        if (!isValidNoteName(rawTitle)) {
            QMessageBox::warning(
                &dialog,
                QObject::tr("Invalid Note Title"),
                QObject::tr("Note titles cannot be empty or contain path separators."));
            titleEdit->setFocus();
            return;
        }

        const QString candidatePath = QDir(destDir).filePath(rawTitle + QStringLiteral(".md"));
        if (QFileInfo::exists(candidatePath)) {
            QMessageBox::warning(
                &dialog,
                QObject::tr("Note Already Exists"),
                QObject::tr("A note named \"%1.md\" already exists in this folder.").arg(rawTitle));
            titleEdit->setFocus();
            titleEdit->selectAll();
            return;
        }

        dialog.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    if (dialog.exec() != QDialog::Accepted) {
        return {};
    }

    QString noteTitle = titleEdit->text().trimmed();
    if (noteTitle.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive)) {
        noteTitle.chop(3);
        noteTitle = noteTitle.trimmed();
    }

    const QString templateFileName = templateCombo->currentData().toString();
    const QString templateFullPath = QDir(templatesDirPath(vaultPath)).filePath(templateFileName);

    QFile tplFile(templateFullPath);
    if (!tplFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::critical(
            parent,
            QObject::tr("Could Not Read Template"),
            QObject::tr("Failed to open \"%1\": %2").arg(templateFullPath, tplFile.errorString()));
        return {};
    }

    const QString rawTemplate = QString::fromUtf8(tplFile.readAll());
    tplFile.close();

    const QString expanded = expandPlaceholders(rawTemplate, noteTitle, QDateTime::currentDateTime());
    const QString targetFilePath = QDir(destDir).filePath(noteTitle + QStringLiteral(".md"));

    QString err;
    if (!writeFileAtomically(targetFilePath, expanded, &err)) {
        QMessageBox::critical(parent, QObject::tr("Could Not Create Note"), err);
        return {};
    }

    return QFileInfo(targetFilePath).canonicalFilePath();
}

bool TemplateManager::writeFileAtomically(const QString& filePath,
                                          const QString& content,
                                          QString* errorOut)
{
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QObject::tr("Failed to open \"%1\" for writing: %2")
                            .arg(filePath, file.errorString());
        }
        return false;
    }

    const QByteArray utf8 = content.toUtf8();
    if (file.write(utf8) != utf8.size() || !file.commit()) {
        if (errorOut) {
            *errorOut = QObject::tr("Failed to write \"%1\": %2")
                            .arg(filePath, file.errorString());
        }
        return false;
    }
    return true;
}

bool TemplateManager::isValidNoteName(const QString& name)
{
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        return false;
    }
    return !name.contains(QLatin1Char('/')) && !name.contains(QLatin1Char('\\'));
}
