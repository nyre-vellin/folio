#include "FormulaEvaluator.h"
#include "SheetModel.h"
#include "SheetWidget.h"

#include <QAbstractItemModel>
#include <QtTest>

class TestFormulaAndSheet final : public QObject
{
    Q_OBJECT

private slots:
    void testArithmeticAndFunctions();
    void testAbsoluteAndShiftedReferences();
    void testModelUndoRedoAndRowShift();
    void testSheetProxyPinsHeaderRow();
};

void TestFormulaAndSheet::testArithmeticAndFunctions()
{
    SheetData data;
    data.columnCount = 4;
    data.rows = {
        {QStringLiteral("Val"), QStringLiteral("Label"), QStringLiteral("Expr"), QStringLiteral("Notes")},
        {QStringLiteral("10"), QStringLiteral("Alpha"), QStringLiteral("=SUM(A2:A4)"), QStringLiteral("sum")},
        {QStringLiteral("20"), QStringLiteral("Beta"), QStringLiteral("=AVERAGE(A2:A4)"), QStringLiteral("avg")},
        {QStringLiteral("30"), QString(), QStringLiteral("=IF(C2>50, \"high\", \"low\")"), QStringLiteral("cond")},
        {QStringLiteral("-42.567"), QStringLiteral("=50%"), QStringLiteral("=ROUND(ABS(A5), 1)"), QStringLiteral("math")},
        {QStringLiteral("=B6"), QStringLiteral("=A6"), QStringLiteral("=COUNTA(B2:B5)"), QStringLiteral("counta")},
        {QStringLiteral("2"), QStringLiteral("3"), QStringLiteral("=CONCAT(B2, \"-\", A7^B7)"), QStringLiteral("pow")},
        {QStringLiteral("1"), QStringLiteral("0"), QStringLiteral("=A8/B8"), QStringLiteral("div0")},
    };

    const auto lookup = [&](int r, int c) -> QString {
        if (r < 0 || r >= data.rows.size() || c < 0 || c >= data.rows.at(r).size()) {
            return {};
        }
        return data.rows.at(r).at(c);
    };

    const auto grid = FormulaEvaluator::evaluateSheet(
        static_cast<int>(data.rows.size()),
        data.columnCount,
        lookup);

    QCOMPARE(grid[1][2].displayText, QStringLiteral("60"));
    QCOMPARE(grid[2][2].displayText, QStringLiteral("20"));
    QCOMPARE(grid[3][2].displayText, QStringLiteral("high"));
    QCOMPARE(grid[4][2].displayText, QStringLiteral("42.6"));
    QCOMPARE(grid[4][1].displayText, QStringLiteral("0.5"));
    QCOMPARE(grid[5][0].displayText, QStringLiteral("#CYCLE!"));
    QVERIFY(grid[5][0].isError);
    QCOMPARE(grid[5][2].displayText, QStringLiteral("3")); // B2=Alpha, B3=Beta, B4="", B5=50%
    QCOMPARE(grid[6][2].displayText, QStringLiteral("Alpha-8"));
    QCOMPARE(grid[7][2].displayText, QStringLiteral("#DIV/0!"));
    QVERIFY(grid[7][2].isError);
}

void TestFormulaAndSheet::testAbsoluteAndShiftedReferences()
{
    const QString f = QStringLiteral("=$A$1 + B2 + SUM($B$2:C5)");
    const QString afterRowInsert = FormulaEvaluator::shiftFormulaReferences(f, 1, 1, -1, 0);
    QCOMPARE(afterRowInsert, QStringLiteral("=$A$1 + B3 + SUM($B$3:C6)"));

    const QString afterColInsert = FormulaEvaluator::shiftFormulaReferences(afterRowInsert, -1, 0, 1, 1);
    QCOMPARE(afterColInsert, QStringLiteral("=$A$1 + C3 + SUM($C$3:D6)"));

    const QString rangeShrink = FormulaEvaluator::shiftFormulaReferences(
        QStringLiteral("=SUM(A2:A4)"),
        3,
        -1,
        -1,
        0);
    QCOMPARE(rangeShrink, QStringLiteral("=SUM(A2:A3)"));

    const QString removedSingleRef = FormulaEvaluator::shiftFormulaReferences(
        QStringLiteral("=A3 + 1"),
        2,
        -1,
        -1,
        0);
    QCOMPARE(removedSingleRef, QStringLiteral("=#REF! + 1"));
}

void TestFormulaAndSheet::testModelUndoRedoAndRowShift()
{
    SheetModel model;
    SheetData data;
    data.columnCount = 2;
    data.rows = {
        {QStringLiteral("Qty"), QStringLiteral("Running")},
        {QStringLiteral("10"), QStringLiteral("=A2*2")},
        {QStringLiteral("20"), QStringLiteral("=A3*2")},
    };
    model.loadFromSheetData(data);

    model.insertRowAt(1);
    QCOMPARE(model.rowCount(), 4);
    QCOMPARE(model.rawValue(2, 1), QStringLiteral("=A3*2"));
    QCOMPARE(model.rawValue(3, 1), QStringLiteral("=A4*2"));

    model.undoStack()->undo();
    QCOMPARE(model.rowCount(), 3);
    QCOMPARE(model.rawValue(1, 1), QStringLiteral("=A2*2"));
    QCOMPARE(model.rawValue(2, 1), QStringLiteral("=A3*2"));

    model.undoStack()->redo();
    QCOMPARE(model.rowCount(), 4);
    QCOMPARE(model.rawValue(2, 1), QStringLiteral("=A3*2"));
}

void TestFormulaAndSheet::testSheetProxyPinsHeaderRow()
{
    SheetModel model;
    SheetData data;
    data.columnCount = 2;
    data.rows = {
        {QStringLiteral("Task"), QStringLiteral("Score")},
        {QStringLiteral("Zulu"), QStringLiteral("1")},
        {QStringLiteral("Alpha"), QStringLiteral("100")},
        {QStringLiteral("Mike"), QStringLiteral("20")},
    };
    model.loadFromSheetData(data);

    SheetProxyModel proxy;
    proxy.setSourceModel(&model);
    proxy.setSortRole(SheetModel::SortValueRole);

    proxy.sort(0, Qt::AscendingOrder);
    QCOMPARE(proxy.index(0, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Task"));
    QCOMPARE(proxy.index(1, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Alpha"));
    QCOMPARE(proxy.index(3, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Zulu"));

    proxy.sort(1, Qt::DescendingOrder);
    QCOMPARE(proxy.index(0, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Task"));
    QCOMPARE(proxy.index(1, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Alpha"));

    proxy.setFilterCaseSensitivity(Qt::CaseInsensitive);
    proxy.setFilterKeyColumn(-1);
    proxy.setFilterFixedString(QStringLiteral("alpha"));
    QCOMPARE(proxy.rowCount(), 2);
    QCOMPARE(proxy.index(0, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Task"));
    QCOMPARE(proxy.index(1, 0).data(Qt::DisplayRole).toString(), QStringLiteral("Alpha"));
}

QTEST_MAIN(TestFormulaAndSheet)
#include "test_formula_and_sheet.moc"
