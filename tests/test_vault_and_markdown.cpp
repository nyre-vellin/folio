#include "MarkdownRenderer.h"
#include "SheetIO.h"
#include "VaultIndex.h"

#include <QDir>
#include <QFile>
#include <QPalette>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestVaultAndMarkdown final : public QObject
{
    Q_OBJECT

private slots:
    void testMarkdownWikilinksAndBacktickSkipping();
    void testMarkdownSanitizationAndCallouts();
    void testVaultIndexTitleBacklinksXlsxAndDeletion();
};

void TestVaultAndMarkdown::testMarkdownWikilinksAndBacktickSkipping()
{
    const QString md = QStringLiteral(
        "Link [[Alpha Page|Alias]] and inline `[[NotALink]]` and inline ```[[AlsoNotALink]]```.\n\n"
        "```markdown\n"
        "[[FencedNotALink]]\n"
        "```\n\n"
        "Real [[Beta]]\n");

    const QVector<VaultIndex::ExtractedLink> links = VaultIndex::extractWikilinks(md);
    QCOMPARE(links.size(), 2);
    QCOMPARE(links[0].targetTitle, QStringLiteral("Alpha Page"));
    QCOMPARE(links[0].alias, QStringLiteral("Alias"));
    QCOMPARE(links[1].targetTitle, QStringLiteral("Beta"));

    const QString processed = MarkdownRenderer::preprocessWikilinks(md);
    QVERIFY(processed.contains(QStringLiteral("[Alias](vault://note/Alpha%20Page)")));
    QVERIFY(processed.contains(QStringLiteral("`[[NotALink]]`")));
    QVERIFY(processed.contains(QStringLiteral("```[[AlsoNotALink]]```")));
    QVERIFY(processed.contains(QStringLiteral("[[FencedNotALink]]")));
}

void TestVaultAndMarkdown::testMarkdownSanitizationAndCallouts()
{
    const QString md = QStringLiteral(
        "> [!warning]\n"
        "> Careful here\n\n"
        "<script>alert(1)</script>\n\n"
        "<a href=\"javascript:alert(2)\" onclick=\"steal()\">Click</a>\n");

    MarkdownRenderer renderer;
    const QString html = renderer.renderHtml(md, QPalette(), true);

    QVERIFY(!html.contains(QStringLiteral("<script"), Qt::CaseInsensitive));
    QVERIFY(!html.contains(QStringLiteral("onclick"), Qt::CaseInsensitive));
    QVERIFY(!html.contains(QStringLiteral("javascript:"), Qt::CaseInsensitive));
    QVERIFY(html.contains(QStringLiteral("callout-warning")));
    QVERIFY(html.contains(QStringLiteral("Careful here")));
}

void TestVaultAndMarkdown::testVaultIndexTitleBacklinksXlsxAndDeletion()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QDir root(dir.path());
    QVERIFY(root.mkpath(QStringLiteral("sub")));

    auto writeMd = [](const QString& path, const QString& text) {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            return false;
        }
        f.write(text.toUtf8());
        return true;
    };

    const QString alphaPath = root.filePath(QStringLiteral("note-001.md"));
    const QString betaPath = root.filePath(QStringLiteral("Beta.md"));
    const QString gammaPath = root.filePath(QStringLiteral("sub/Gamma.md"));
    const QString sheetPath = root.filePath(QStringLiteral("tracker.xlsx"));

    QVERIFY(writeMd(alphaPath,
                    QStringLiteral("---\ntitle: Project Alpha\n---\nLinks to [[Beta]].\n")));
    QVERIFY(writeMd(betaPath,
                    QStringLiteral("# Beta\nUniqueBetaSearchToken\n")));
    QVERIFY(writeMd(gammaPath,
                    QStringLiteral("# Gamma\nMentions [[Project Alpha]].\n")));

    SheetData sheet;
    sheet.sheetName = QStringLiteral("Sheet1");
    sheet.columnCount = 2;
    sheet.rows = {
        {QStringLiteral("Name"), QStringLiteral("Token")},
        {QStringLiteral("Row1"), QStringLiteral("SpreadsheetSearchToken")},
    };
    QString err;
    QVERIFY2(SheetIO::saveXlsx(sheetPath, sheet, &err), qPrintable(err));

    VaultIndex index;
    QSignalSpy updatedSpy(&index, &VaultIndex::indexUpdated);
    index.setVaultPath(dir.path());
    QVERIFY(updatedSpy.wait(10000));
    QVERIFY(index.isReady());

    // Display-title resolution & backlinks
    QCOMPARE(index.resolveWikilinkTarget(QStringLiteral("Project Alpha")),
             QFileInfo(alphaPath).canonicalFilePath());
    QCOMPARE(index.backlinksForNote(betaPath).size(), 1);
    QCOMPARE(index.backlinksForNote(alphaPath).size(), 1);
    QCOMPARE(index.backlinksForNote(alphaPath).first().sourceRelPath,
             QStringLiteral("sub/Gamma.md"));

    // Xlsx FTS indexing
    const auto xlsxHits = index.search(QStringLiteral("SpreadsheetSearchToken"));
    QCOMPARE(xlsxHits.size(), 1);
    QCOMPARE(xlsxHits.first().relPath, QStringLiteral("tracker.xlsx"));

    // Deleting file from disk before removeSingleFile must still purge from index
    QVERIFY(QFile::remove(betaPath));
    index.removeSingleFile(betaPath);
    QVERIFY(index.search(QStringLiteral("UniqueBetaSearchToken")).isEmpty());

    // Directory prefix removal
    index.removeDirectoryPrefix(root.filePath(QStringLiteral("sub")));
    QVERIFY(index.backlinksForNote(alphaPath).isEmpty());
}

QTEST_MAIN(TestVaultAndMarkdown)
#include "test_vault_and_markdown.moc"
