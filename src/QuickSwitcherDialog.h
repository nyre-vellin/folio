#pragma once

#include <QDialog>
#include <QString>

class VaultIndex;

class QEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QShowEvent;

class QuickSwitcherDialog final : public QDialog
{
    Q_OBJECT

public:
    enum class Action {
        None,
        OpenExisting,
        CreateNew
    };

    explicit QuickSwitcherDialog(const VaultIndex* index, QWidget* parent = nullptr);

    [[nodiscard]] Action selectedAction() const noexcept;
    [[nodiscard]] QString selectedFilePath() const noexcept;
    [[nodiscard]] QString newNoteTitle() const noexcept;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void onQueryChanged(const QString& query);
    void activateCurrentItem();
    void onItemClicked(QListWidgetItem* item);

private:
    void populateResults(const QString& query);
    void moveSelection(int delta);
    [[nodiscard]] static bool isValidNewNoteTitle(const QString& title);

    const VaultIndex* m_index{nullptr};
    QLineEdit* m_searchInput{nullptr};
    QListWidget* m_resultsList{nullptr};
    QLabel* m_hintLabel{nullptr};

    Action m_action{Action::None};
    QString m_selectedFilePath;
    QString m_newNoteTitle;
};
