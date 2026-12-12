#include "FormulaEvaluator.h"
#include "MarkdownRenderer.h"
#include "NotionTheme.h"
#include "PageMetadata.h"
#include "SheetIO.h"
#include "VaultIndex.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPalette>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <cmath>

class FolioCoreTests final : public QObject
{
    Q_OBJECT

private slots:
    void testFormulaAbsoluteRefsAndFunctions();
    void testFormulaEmptyMinMaxAndLazyIf();
    void testFormulaCycleAndBatchEvaluateSheet();
    void testFormulaReferenceShifting();
    void testPageMetadataYamlRoundTrip();
    void testPageMetadataLargeHeaderRead();
    void testSheetIoCsvAndXlsxMultiSheet();
    void testMarkdownRendererFencesAndCallouts();
    void testVaultIndexDisplayTitleAndXlsx();
    void testSharedFileNameValidation();
};

void FolioCoreTests::testFormulaAbsoluteRefsAndFunctions()
{
    const QVector<QVector<QString>> grid = {
        {QStringLiteral("Item"), QStringLiteral("Qty"), QStringLiteral("Price"), QStringLiteral("Total")},
        {QStringLiteral("Apple"), QStringLiteral("3"), QStringLiteral("2.5"), QStringLiteral("=$B$2*C2")},
        {QStringLiteral("Banana"), QStringLiteral("4"), QStringLiteral("1.25"), QStringLiteral("=B3*$C3")},
        {QStringLiteral("Sum"), QStringLiteral("=COUNTA(A2:A3)"), QStringLiteral("=ROUND(ABS(-3.14159), 2)"), QStringLiteral("=SUM(D2:D3)")},
        {QStringLiteral("Label"), QStringLiteral("=CONCAT(A2, \" & \", A3)"), QStringLiteral("=A2 & \"!\" "), QStringLiteral("=IF(D4>=12, \"Big\", \"Small\")")},
    };

    auto lookup = [&grid](int r, int c) -> QString {
        if (r < 0 || c < 0 || r >= grid.size() || c >= grid.at(r).size()) {
            return {};
        }
        return grid.at(r).at(c);
    };

    const auto r1 = FormulaEvaluator::evaluateCell(1, 3, lookup);
    QVERIFY(!r1.isError && r1.isNumeric);
    QCOMPARE(r1.numericValue, 7.5);

    const auto r2 = FormulaEvaluator::evaluateCell(2, 3, lookup);
    QVERIFY(!r2.isError && r2.isNumeric);
    QCOMPARE(r2.numericValue, 5.0);

    const auto countA = FormulaEvaluator::evaluateCell(3, 1, lookup);
    QVERIFY(!countA.isError && countA.isNumeric);
    QCOMPARE(countA.numericValue, 2.0);

    const auto rounded = FormulaEvaluator::evaluateCell(3, 2, lookup);
    QVERIFY(!rounded.isError && rounded.isNumeric);
    QVERIFY(std::abs(rounded.numericValue - 3.14) < 1e-9);

    const auto total = FormulaEvaluator::evaluateCell(3, 3, lookup);
    QVERIFY(!total.isError && total.isNumeric);
    QCOMPARE(total.numericValue, 12.5);

    const auto concatRes = FormulaEvaluator::evaluateCell(4, 1, lookup);
    QVERIFY(!concatRes.isError && !concatRes.isNumeric);
    QCOMPARE(concatRes.displayText, QStringLiteral("Apple & Banana"));

    const auto ifRes = FormulaEvaluator::evaluateCell(4, 3, lookup);
    QVERIFY(!ifRes.isError && !ifRes.isNumeric);
    QCOMPARE(ifRes.displayText, QStringLiteral("Big"));
}

void FolioCoreTests::testFormulaEmptyMinMaxAndLazyIf()
{
    const QVector<QVector<QString>> grid = {
        {QString(), QString(), QStringLiteral("=MIN(A1:B1)"), QStringLiteral("=MAX(A1:B1)")},
        {QStringLiteral("=IF(0, 1/0, 42)"), QStringLiteral("=IF(1<>2, 10, 1/0)"), QStringLiteral("=IF(TRUE, \"ok\", \"bad\")"), QStringLiteral("=IF(FALSE, \"bad\", \"ok\")")},
    };

    auto lookup = [&grid](int r, int c) -> QString {
        if (r < 0 || c < 0 || r >= grid.size() || c >= grid.at(r).size()) {
            return {};
        }
        return grid.at(r).at(c);
    };

    const auto emptyMin = FormulaEvaluator::evaluateCell(0, 2, lookup);
    QVERIFY(!emptyMin.isError);
    QVERIFY(emptyMin.displayText.isEmpty());

    const auto emptyMax = FormulaEvaluator::evaluateCell(0, 3, lookup);
    QVERIFY(!emptyMax.isError);
    QVERIFY(emptyMax.displayText.isEmpty());

    // Lazy IF must NOT evaluate the unchosen 1/0 branch.
    const auto lazyFalse = FormulaEvaluator::evaluateCell(1, 0, lookup);
    QVERIFY(!lazyFalse.isError && lazyFalse.isNumeric);
    QCOMPARE(lazyFalse.numericValue, 42.0);

    const auto lazyTrue = FormulaEvaluator::evaluateCell(1, 1, lookup);
    QVERIFY(!lazyTrue.isError && lazyTrue.isNumeric);
    QCOMPARE(lazyTrue.numericValue, 10.0);

    const auto boolTrue = FormulaEvaluator::evaluateCell(1, 2, lookup);
    QCOMPARE(boolTrue.displayText, QStringLiteral("ok"));

    const auto boolFalse = FormulaEvaluator::evaluateCell(1, 3, lookup);
    QCOMPARE(boolFalse.displayText, QStringLiteral("ok"));
}

void FolioCoreTests::testFormulaCycleAndBatchEvaluateSheet()
{
    const QVector<QVector<QString>> grid = {
        {QStringLiteral("=B1+1"), QStringLiteral("=A1+1")},
        {QStringLiteral("10"), QStringLiteral("=A2*2")},
        {QStringLiteral("=B2+5"), QStringLiteral("=A3*3")},
    };

    auto lookup = [&grid](int r, int c) -> QString {
        if (r < 0 || c < 0 || r >= grid.size() || c >= grid.at(r).size()) {
            return {};
        }
        return grid.at(r).at(c);
    };

    const auto results = FormulaEvaluator::evaluateSheet(3, 2, lookup);
    QCOMPARE(results.size(), 3);
    QVERIFY(results[0][0].isError);
    QCOMPARE(results[0][0].displayText, QStringLiteral("#CYCLE!"));
    QVERIFY(!results[2][1].isError && results[2][1].isNumeric);
    QCOMPARE(results[2][1].numericValue, 75.0);
}

void FolioCoreTests::testFormulaReferenceShifting()
{
    // Insert row at index 1 (Excel row 2): B1 stays B1, B2 -> B3, $B$2 -> $B$3 (anchor preserved), B3 -> B4.
    const QString shiftedInsert = FormulaEvaluator::shiftFormulaForRowChange(
        QStringLiteral("=SUM(B1:B2)+$B$2+B3"), 1, 1);
    QCOMPARE(shiftedInsert, QStringLiteral("=SUM(B1:B3)+$B$3+B4"));

    // Delete row at index 2 (Excel row 3): B3 -> #REF!, B4 -> B3.
    const QString shiftedDelete = FormulaEvaluator::shiftFormulaForRowChange(
        QStringLiteral("=B3+B4"), 2, -1);
    QCOMPARE(shiftedDelete, QStringLiteral("=#REF!+B3"));

    // Insert col at index 1 (Excel col B): B1 -> C1, $B1 -> $C1 (anchor preserved), C1 -> D1.
    const QString shiftedCol = FormulaEvaluator::shiftFormulaForColChange(
        QStringLiteral("=B1+$B1+C1"), 1, 1);
    QCOMPARE(shiftedCol, QStringLiteral("=C1+$C1+D1"));

    // Strings inside quotes must NOT be rewritten.
    const QString quotedFormula = FormulaEvaluator::shiftFormulaForRowChange(
        QStringLiteral("=CONCAT(\"B2\", B2)"), 1, 1);
    QCOMPARE(quotedFormula, QStringLiteral("=CONCAT(\"B2\", B3)"));
}

void FolioCoreTests::testPageMetadataYamlRoundTrip()
{
    const QString original = QStringLiteral(
        "---\n"
        "title: Architecture Spec\n"
        "icon: 🚀\n"
        "favorite: true\n"
        "tags: [cpp20, qt6]\n"
        "status: Draft\n"
        "# preserved comment\n"
        "author:\n"
        "  name: Ada\n"
        "  team: Core\n"
        "aliases:\n"
        "  - Arch\n"
        "  - Design\n"
        "---\n\n"
        "# Body Heading\n\n"
        "Hello world.\n");

    PageMetadata meta;
    QString body;
    PageMetadataIO::parseDocument(original, meta, body);

    QCOMPARE(meta.title, QStringLiteral("Architecture Spec"));
    QCOMPARE(meta.icon, QStringLiteral("🚀"));
    QVERIFY(meta.favorite);
    QCOMPARE(meta.tags, QStringList({QStringLiteral("cpp20"), QStringLiteral("qt6")}));
    QCOMPARE(meta.properties.size(), 1);
    QCOMPARE(meta.properties.first().key, QStringLiteral("status"));
    QCOMPARE(meta.properties.first().value, QStringLiteral("Draft"));
    QVERIFY(!meta.extraYamlLines.isEmpty());

    const QString serialized = PageMetadataIO::serializeDocument(meta, body);
    QVERIFY(serialized.contains(QStringLiteral("# preserved comment")));
    QVERIFY(serialized.contains(QStringLiteral("author:\n  name: Ada\n  team: Core")));
    QVERIFY(serialized.contains(QStringLiteral("aliases:\n  - Arch\n  - Design")));

    PageMetadata reparsed;
    QString reparsedBody;
    PageMetadataIO::parseDocument(serialized, reparsed, reparsedBody);
    QCOMPARE(reparsed, meta);
    QCOMPARE(reparsedBody, body);
}

void FolioCoreTests::testPageMetadataLargeHeaderRead()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QString notePath = tmp.filePath(QStringLiteral("large_frontmatter.md"));

    QString content = QStringLiteral("---\ntitle: Big Header\n");
    for (int i = 0; i < 200; ++i) {
        content.append(QStringLiteral("prop_%1: value_%1\n").arg(i));
    }
    content.append(QStringLiteral("favorite: true\n---\n\nBody text.\n"));

    QFile f(notePath);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
    f.write(content.toUtf8());
    f.close();

    const PageMetadata meta = PageMetadataIO::readMetadataOnly(notePath);
    QCOMPARE(meta.title, QStringLiteral("Big Header"));
    QVERIFY(meta.favorite);
    QCOMPARE(meta.properties.size(), 200);
}

void FolioCoreTests::testSheetIoCsvAndXlsxMultiSheet()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    // 1. CSV round-trip & newline separator in extractSheetTextForIndex (no false "[[a | b]]").
    const QString csvPath = tmp.filePath(QStringLiteral("notes.csv"));
    SheetData csvData;
    csvData.columnCount = 2;
    csvData.rows = {
        {QStringLiteral("Left"), QStringLiteral("Right")},
        {QStringLiteral("[[Alpha"), QStringLiteral("Beta]]")},
        {QStringLiteral("[[Real Note]]"), QStringLiteral("hello, \"quoted\"")},
    };
    QString err;
    QVERIFY2(SheetIO::saveCsv(csvPath, csvData, &err), qPrintable(err));

    SheetData csvReloaded;
    QVERIFY2(SheetIO::loadCsv(csvPath, csvReloaded, &err), qPrintable(err));
    QCOMPARE(csvReloaded.rows.size(), 3);
    QCOMPARE(csvReloaded.rows[2][1], QStringLiteral("hello, \"quoted\""));

    const QString csvIndexText = SheetIO::extractSheetTextForIndex(csvPath);
    const auto csvLinks = VaultIndex::extractWikilinks(csvIndexText);
    QCOMPARE(csvLinks.size(), 1);
    QCOMPARE(csvLinks.first().targetTitle, QStringLiteral("Real Note"));

    // 2. XLSX save, load, multi-sheet preservation, and index text extraction.
    const QString xlsxPath = tmp.filePath(QStringLiteral("multi.xlsx"));
    SheetData sheet1;
    sheet1.sheetName = QStringLiteral("Tasks");
    sheet1.columnCount = 2;
    sheet1.rows = {
        {QStringLiteral("Task"), QStringLiteral("Link")},
        {QStringLiteral("Ship v0.7"), QStringLiteral("[[Release Plan]]")},
    };
    QVERIFY2(SheetIO::saveXlsx(xlsxPath, sheet1, &err), qPrintable(err));

    SheetData sheet2;
    sheet2.sheetName = QStringLiteral("Summary");
    sheet2.columnCount = 2;
    sheet2.rows = {
        {QStringLiteral("Metric"), QStringLiteral("Value")},
        {QStringLiteral("Target"), QStringLiteral("100")},
    };
    QVERIFY2(SheetIO::saveXlsx(xlsxPath, sheet2, &err), qPrintable(err));

    // Overwrite "Tasks" again and verify "Summary" is still preserved!
    sheet1.rows.append({QStringLiteral("Add tests"), QStringLiteral("[[QA Hub]]")});
    QVERIFY2(SheetIO::saveXlsx(xlsxPath, sheet1, &err), qPrintable(err));

    SheetData loadedTasks;
    QVERIFY2(SheetIO::loadXlsx(xlsxPath, loadedTasks, &err, QStringLiteral("Tasks")), qPrintable(err));
    QVERIFY(loadedTasks.availableSheets.contains(QStringLiteral("Tasks")));
    QVERIFY(loadedTasks.availableSheets.contains(QStringLiteral("Summary")));
    QCOMPARE(loadedTasks.rows.size(), 3);

    SheetData loadedSummary;
    QVERIFY2(SheetIO::loadXlsx(xlsxPath, loadedSummary, &err, QStringLiteral("Summary")), qPrintable(err));
    QCOMPARE(loadedSummary.rows.size(), 2);
    QCOMPARE(loadedSummary.rows[1][1], QStringLiteral("100"));

    const QString xlsxIndexText = SheetIO::extractSheetTextForIndex(xlsxPath);
    QVERIFY(xlsxIndexText.contains(QStringLiteral("[[Release Plan]]")));
    QVERIFY(xlsxIndexText.contains(QStringLiteral("[[QA Hub]]")));
    QVERIFY(xlsxIndexText.contains(QStringLiteral("Metric")));
}

void FolioCoreTests::testMarkdownRendererFencesAndCallouts()
{
    // Inline triple-backticks must not swallow subsequent wikilinks.
    const QString md = QStringLiteral(
        "```[[NotALink]]```\n\n"
        "See [[Actual Page]] for details.\n\n"
        "> [!tip] Helpful hint\n\n"
        "> [!CAUTION]\n"
        "> Watch out.\n");

    const QString preprocessed = MarkdownRenderer::preprocessWikilinks(md);
    QVERIFY(preprocessed.contains(QStringLiteral("```[[NotALink]]```")));
    QVERIFY(preprocessed.contains(QStringLiteral("[Actual Page](vault://note/Actual%20Page)")));

    MarkdownRenderer renderer;
    const QString html = renderer.renderHtml(md, QPalette{});
    QVERIFY(html.contains(QStringLiteral("callout-tip")));
    QVERIFY(html.contains(QStringLiteral("callout-caution")));
}

void FolioCoreTests::testVaultIndexDisplayTitleAndXlsx()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString vaultDir = tmp.path();
    const QString targetPath = QDir(vaultDir).filePath(QStringLiteral("2026-q1-spec.md"));
    const QString sourcePath = QDir(vaultDir).filePath(QStringLiteral("index.md"));
    const QString sheetPath = QDir(vaultDir).filePath(QStringLiteral("roadmap.xlsx"));

    {
        QFile f(targetPath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("---\ntitle: Quarterly Architecture\nicon: 🧭\n---\n\nCore details.\n");
    }
    {
        QFile f(sourcePath);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("Linked via display title: [[Quarterly Architecture]].\n");
    }
    {
        SheetData s;
        s.sheetName = QStringLiteral("Roadmap");
        s.columnCount = 2;
        s.rows = {
            {QStringLiteral("Item"), QStringLiteral("Spec")},
            {QStringLiteral("Phase 5"), QStringLiteral("[[Quarterly Architecture]]")},
        };
        QString err;
        QVERIFY2(SheetIO::saveXlsx(sheetPath, s, &err), qPrintable(err));
    }

    VaultIndex index;
    index.setVaultPath(vaultDir);
    index.indexSingleFile(targetPath);
    index.indexSingleFile(sourcePath);
    index.indexSingleFile(sheetPath);

    QVERIFY(index.hasExactTitleMatch(QStringLiteral("Quarterly Architecture")));
    QCOMPARE(QFileInfo(index.resolveWikilinkTarget(QStringLiteral("Quarterly Architecture"))).canonicalFilePath(),
             QFileInfo(targetPath).canonicalFilePath());

    const auto backlinks = index.backlinksForNote(targetPath);
    QCOMPARE(backlinks.size(), 2);

    // Search inside XLSX cell content works via FTS5.
    const auto xlsxHits = index.search(QStringLiteral("Phase"), 10);
    bool foundSheet = false;
    for (const auto& hit : xlsxHits) {
        if (hit.relPath == QStringLiteral("roadmap.xlsx")) {
            foundSheet = true;
        }
    }
    QVERIFY(foundSheet);

    // removeSingleFile works even after the file has already been deleted from disk.
    QVERIFY(QFile::remove(sourcePath));
    index.removeSingleFile(sourcePath);
    const auto afterRemove = index.backlinksForNote(targetPath);
    QCOMPARE(afterRemove.size(), 1);
}

void FolioCoreTests::testSharedFileNameValidation()
{
    QVERIFY(NotionTheme::isValidFileName(QStringLiteral("My Page")));
    QVERIFY(!NotionTheme::isValidFileName(QString{}));
    QVERIFY(!NotionTheme::isValidFileName(QStringLiteral(".")));
    QVERIFY(!NotionTheme::isValidFileName(QStringLiteral("..")));
    QVERIFY(!NotionTheme::isValidFileName(QStringLiteral("sub/page")));
    QVERIFY(!NotionTheme::isValidFileName(QStringLiteral("sub\\page")));
}

QTEST_MAIN(FolioCoreTests)
#include "test_folio_core.moc"
