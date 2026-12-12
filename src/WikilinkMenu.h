#pragma once

#include "VaultIndex.h"

#include <QFrame>
#include <QPoint>
#include <QString>
#include <QVector>

class QEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;

class WikilinkMenu final : public QFrame
{
    Q_OBJECT

public:
    explicit WikilinkMenu(QWidget* parent = nullptr);

    void openAt(const QPoint& globalPos, const QVector<VaultIndex::PageSummary>& candidates);
    void updateCandidates(const QVector<VaultIndex::PageSummary>& candidates);
    void moveSelection(int delta);
    [[nodiscard]] bool acceptCurrentSelection();
    [[nodiscard]] bool hasMatches() const;

signals:
    void pageChosen(const QString& targetLinkText);

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onItemClicked(QListWidgetItem* item);

private:
    void rebuildList(const QVector<VaultIndex::PageSummary>& candidates);
    void applyPaletteStyle();

    QLabel* m_headerLabel{nullptr};
    QListWidget* m_listWidget{nullptr};
    QVector<VaultIndex::PageSummary> m_items;
    bool m_inChangeEvent{false};
};
