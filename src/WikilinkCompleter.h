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

class WikilinkCompleter final : public QFrame
{
    Q_OBJECT

public:
    explicit WikilinkCompleter(QWidget* parent = nullptr);

    void setVaultIndex(VaultIndex* index);

    void openAt(const QPoint& globalPos, const QString& initialQuery);
    void updateFilter(const QString& query);
    void moveSelection(int delta);
    [[nodiscard]] bool acceptCurrentSelection();
    [[nodiscard]] bool hasMatches() const;

signals:
    void linkChosen(const QString& targetTitle);

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onItemClicked(QListWidgetItem* item);

private:
    void applyPaletteStyles();
    void populateList(const QString& query);

    static constexpr int kMaxResults = 8;

    VaultIndex* m_vaultIndex{nullptr};
    QLabel* m_headerLabel{nullptr};
    QListWidget* m_listWidget{nullptr};
    QVector<VaultIndex::SearchResult> m_results;
};
