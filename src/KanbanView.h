#pragma once

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class SheetModel;

class QEvent;
class QHBoxLayout;
class QScrollArea;

class KanbanView final : public QWidget
{
    Q_OBJECT

public:
    explicit KanbanView(SheetModel* model, QWidget* parent = nullptr);

    void setBoardActive(bool active);
    [[nodiscard]] bool isBoardActive() const noexcept;

    void setFilterText(const QString& text);
    void setGroupColumn(int column);
    [[nodiscard]] int groupColumn() const noexcept;

    [[nodiscard]] int recommendedGroupColumn() const;
    [[nodiscard]] QStringList headerColumnNames() const;

signals:
    void wikilinkActivated(const QString& targetTitle);
    void columnsSchemaChanged();

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onModelChanged();
    void onModelStructureChanged();
    void rebuildIfNeeded();

private:
    void scheduleRebuild();
    void rebuildBoard();
    void clearBoardWidgets();
    [[nodiscard]] bool rowMatchesFilter(int row) const;
    void moveCardToGroup(int sourceRow, const QString& targetGroupName);
    void addCardInGroup(const QString& targetGroupName);
    void editCardDetails(int sourceRow);
    void editCardTitle(int sourceRow);
    void openCardDetailDialog(int sourceRow);
    void deleteCardRow(int sourceRow);

    SheetModel* m_model{nullptr};
    QScrollArea* m_scrollArea{nullptr};
    QWidget* m_boardCanvas{nullptr};
    QHBoxLayout* m_columnsLayout{nullptr};
    QVector<QPair<QString, QScrollArea*>> m_columnScrollAreas;

    QString m_filterText;
    int m_groupColumn{-1};
    bool m_boardActive{false};
    bool m_dirty{true};
    bool m_rebuildScheduled{false};
    bool m_inChangeEvent{false};
};
