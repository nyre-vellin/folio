#pragma once

#include <QFrame>
#include <QMetaType>
#include <QPoint>
#include <QString>
#include <QVector>

class QEvent;
class QLabel;
class QListWidget;
class QListWidgetItem;

struct SlashCommandItem {
    QString id;
    QString icon;
    QString title;
    QString description;
    QString keywords;
    QString insertText;
    int cursorBackOffset{0};
};
Q_DECLARE_METATYPE(SlashCommandItem)

class SlashCommandMenu final : public QFrame
{
    Q_OBJECT

public:
    explicit SlashCommandMenu(QWidget* parent = nullptr);

    void openAt(const QPoint& globalPos, const QString& initialFilter = QString{});
    void updateFilter(const QString& filterText);
    void moveSelection(int delta);
    [[nodiscard]] bool acceptCurrentSelection();
    [[nodiscard]] bool hasMatches() const;

signals:
    void commandChosen(const SlashCommandItem& item);

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onItemClicked(QListWidgetItem* item);

private:
    void populateCommands();
    void rebuildList(const QString& filterText);
    void applyPaletteStyle();

    QLabel* m_headerLabel{nullptr};
    QListWidget* m_listWidget{nullptr};
    QVector<SlashCommandItem> m_allCommands;
    QVector<SlashCommandItem> m_filteredCommands;
    bool m_inChangeEvent{false};
};
