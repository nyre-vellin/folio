#pragma once

#include <QString>
#include <QWidget>

class SheetModel;

class QEvent;
class QGridLayout;
class QResizeEvent;
class QScrollArea;

class GalleryView final : public QWidget
{
    Q_OBJECT

public:
    explicit GalleryView(SheetModel* model, QWidget* parent = nullptr);

    void setGalleryActive(bool active);
    [[nodiscard]] bool isGalleryActive() const noexcept;

    void setFilterText(const QString& text);

signals:
    void wikilinkActivated(const QString& targetTitle);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onModelChanged();
    void rebuildIfNeeded();

private:
    void scheduleRebuild();
    void rebuildGrid();
    void clearGridWidgets();
    [[nodiscard]] int computeColumnCount() const;
    [[nodiscard]] bool rowMatchesFilter(int row) const;
    void addNewCardItem();
    void editCardDetails(int sourceRow);
    void editCardTitle(int sourceRow);
    void openCardDetailDialog(int sourceRow);
    void deleteCardRow(int sourceRow);

    SheetModel* m_model{nullptr};
    QScrollArea* m_scrollArea{nullptr};
    QWidget* m_gridCanvas{nullptr};
    QGridLayout* m_gridLayout{nullptr};

    QString m_filterText;
    int m_lastColumnCount{0};
    bool m_galleryActive{false};
    bool m_dirty{true};
    bool m_rebuildScheduled{false};
    bool m_inChangeEvent{false};
};
