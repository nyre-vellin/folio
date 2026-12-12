#include "PageMetadata.h"
#include "SheetIO.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestMetadataAndIo final : public QObject
{
    Q_OBJECT

private slots:
    void testYamlFrontmatterLongHeaderAndRoundTrip();
    void testSetFileFavoritePreservesContent();
    void testCsvRoundTripBomQuotesMultiline();
    void testMultiSheetXlsxPreservation();
};

void TestMetadataAndIo::testYamlFrontmatterLongHeaderAndRoundTrip()
{
    QString raw = QStringLiteral(
        "---\n"
        "title: \"Design: Core #1\"\n"
        "icon: \xF0\x9F\x93\x9D\n"
        "favorite: true\n"
        "locked: true\n"
        "tags: [cpp, qt6, design]\n"
        "custom_nested:\n"
        "  - item-one\n"
        "  - item-two\n");

    for (int i = 0; i < 160; ++i) {
        raw.append(QStringLiteral("prop_%1: val_%1\n").arg(i));
    }
    raw.append(QStringLiteral("---\n\nBody paragraph line 1\n"));

    PageMetadata meta;
    QString body;
    PageMetadataIO::parseDocument(raw, meta, body);

    QCOMPARE(meta.title, QStringLiteral("Design: Core #1"));
    QCOMPARE(meta.favorite, true);
    QCOMPARE(meta.locked, true);
    QCOMPARE(meta.tags, (QStringList{QStringLiteral("cpp"), QStringLiteral("qt6"), QStringLiteral("design")}));
    QCOMPARE(meta.properties.size(), 160);
    QVERIFY(!meta.rawExtraLines.isEmpty());
    QVERIFY(body.contains(QStringLiteral("Body paragraph line 1")));

    const QString serialized = PageMetadataIO::serializeDocument(meta, body);
    QVERIFY(serialized.contains(QStringLiteral("locked: true")));
    QVERIFY(serialized.contains(QStringLiteral("custom_nested:")));
    QVERIFY(serialized.contains(QStringLiteral("  - item-one")));

    PageMetadata meta2;
    QString body2;
    PageMetadataIO::parseDocument(serialized, meta2, body2);
    QCOMPARE(meta2, meta);
    QCOMPARE(body2, body);
}

void TestMetadataAndIo::testSetFileFavoritePreservesContent()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString mdPath = QDir(dir.path()).filePath(QStringLiteral("note.md"));
    const QString initial = QStringLiteral(
        "---\n"
        "title: Keepsake\n"
        "notes_nested:\n"
        "  - keep me\n"
        "---\n"
        "Hello world\n");

    QFile out(mdPath);
    QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Text));
    out.write(initial.toUtf8());
    out.close();

    QString err;
    QVERIFY2(PageMetadataIO::setFileFavoriteFlag(mdPath, true, &err), qPrintable(err));

    const PageMetadata headerOnly = PageMetadataIO::readMetadataOnly(mdPath);
    QCOMPARE(headerOnly.title, QStringLiteral("Keepsake"));
    QCOMPARE(headerOnly.favorite, true);
    QVERIFY(!headerOnly.rawExtraLines.isEmpty());
}

void TestMetadataAndIo::testCsvRoundTripBomQuotesMultiline()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString csvPath = QDir(dir.path()).filePath(QStringLiteral("data.csv"));
    {
        QFile f(csvPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QByteArray bytes("\xEF\xBB\xBF");
        bytes.append("Name,Notes\n\"Ada, \"\"Dev\"\"\",\"Line 1\nLine 2\"\n");
        f.write(bytes);
    }

    SheetData loaded;
    QString err;
    QVERIFY2(SheetIO::loadCsv(csvPath, loaded, &err), qPrintable(err));
    QCOMPARE(loaded.rows.size(), 2);
    QCOMPARE(loaded.rows[0][0], QStringLiteral("Name"));
    QCOMPARE(loaded.rows[1][0], QStringLiteral("Ada, \"Dev\""));
    QCOMPARE(loaded.rows[1][1], QStringLiteral("Line 1\nLine 2"));

    const QString csvOutPath = QDir(dir.path()).filePath(QStringLiteral("out.csv"));
    QVERIFY2(SheetIO::saveCsv(csvOutPath, loaded, &err), qPrintable(err));

    SheetData reloaded;
    QVERIFY2(SheetIO::loadCsv(csvOutPath, reloaded, &err), qPrintable(err));
    QCOMPARE(reloaded.rows, loaded.rows);
}

void TestMetadataAndIo::testMultiSheetXlsxPreservation()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString xlsxPath = QDir(dir.path()).filePath(QStringLiteral("workbook.xlsx"));

    SheetData firstSheet;
    firstSheet.sheetName = QStringLiteral("Tasks");
    firstSheet.columnCount = 2;
    firstSheet.rows = {
        {QStringLiteral("Item"), QStringLiteral("Count")},
        {QStringLiteral("Build"), QStringLiteral("10")},
    };
    QString err;
    QVERIFY2(SheetIO::saveXlsx(xlsxPath, firstSheet, &err), qPrintable(err));

    // Add a second sheet to the workbook on disk.
    SheetData secondSheet;
    secondSheet.sheetName = QStringLiteral("Archive");
    secondSheet.columnCount = 2;
    secondSheet.rows = {
        {QStringLiteral("Old"), QStringLiteral("MarkerTokenXlsx")},
        {QStringLiteral("Y2025"), QStringLiteral("99")},
    };
    QVERIFY2(SheetIO::saveXlsx(xlsxPath, secondSheet, &err), qPrintable(err));

    // Reload sheet 0 and verify both tabs exist cleanly.
    SheetData loaded0;
    QVERIFY2(SheetIO::loadXlsx(xlsxPath, loaded0, &err, 0), qPrintable(err));
    QCOMPARE(loaded0.availableSheets.size(), 2);
    QCOMPARE(loaded0.sheetName, QStringLiteral("Tasks"));
    QCOMPARE(loaded0.rows[1][0], QStringLiteral("Build"));

    // Modify sheet 0 and save back cleanly without clobbering sheet 1 ("Archive").
    loaded0.rows[1][0] = QStringLiteral("Release");
    QVERIFY2(SheetIO::saveXlsx(xlsxPath, loaded0, &err), qPrintable(err));

    SheetData verify0;
    SheetData verify1;
    QVERIFY2(SheetIO::loadXlsx(xlsxPath, verify0, &err, 0), qPrintable(err));
    QVERIFY2(SheetIO::loadXlsx(xlsxPath, verify1, &err, 1), qPrintable(err));
    QCOMPARE(verify0.rows[1][0], QStringLiteral("Release"));
    QCOMPARE(verify1.sheetName, QStringLiteral("Archive"));
    QCOMPARE(verify1.rows[0][1], QStringLiteral("MarkerTokenXlsx"));

    const QString indexed = SheetIO::extractXlsxTextForIndex(xlsxPath);
    QVERIFY(indexed.contains(QStringLiteral("Release")));
    QVERIFY(indexed.contains(QStringLiteral("MarkerTokenXlsx")));
}

QTEST_MAIN(TestMetadataAndIo)
#include "test_metadata_and_io.moc"
