#pragma once

#include "VaultIndex.h"

#include <QDockWidget>
#include <QString>
#include <QVector>

class QEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QStackedWidget;

class BacklinksPanel final : public QDockWidget
{
    Q_OBJECT

public:
    explicit BacklinksPanel(QWidget* parent = nullptr);

    void setBacklinks(const QString& noteTitle, const QVector<VaultIndex::BacklinkItem>& items);
    void clearBacklinks();

signals:
    void noteActivated(const QString& absFilePath);

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onItemClicked(QListWidgetItem* item);

private:
    void applyNotionStyle();

    QLabel* m_headerLabel{nullptr};
    QStackedWidget* m_stack{nullptr};
    QLabel* m_emptyLabel{nullptr};
    QListWidget* m_listWidget{nullptr};
    bool m_inChangeEvent{false};
};
