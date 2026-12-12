#pragma once

#include "PageMetadata.h"

#include <QPixmap>
#include <QString>
#include <QWidget>

class QEvent;
class QFrame;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QResizeEvent;
class QToolButton;
class QVBoxLayout;

class PageHeaderWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit PageHeaderWidget(QWidget* parent = nullptr);

    void setVaultPath(const QString& vaultPath);
    void setMetadata(const PageMetadata& meta, const QString& fallbackTitle);
    [[nodiscard]] PageMetadata metadata() const;
    [[nodiscard]] QString displayTitle() const;

    void setFavorite(bool favorite);
    [[nodiscard]] bool isFavorite() const noexcept;
    void setFullWidthMode(bool fullWidth);

    void clear();

signals:
    void metadataChanged();
    void titleReturnPressed();

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onIconClicked();
    void onAddOrChangeCover();
    void onRemoveCover();
    void onTitleEdited(const QString& text);
    void onAddTagClicked();
    void onAddPropertyClicked();

private:
    void refreshVisuals();
    void refreshCoverBanner();
    void updateCoverScaledPixmap();
    void refreshTagsUi();
    void refreshPropertiesUi();
    void applyPaletteStyles();
    [[nodiscard]] QString resolveCoverPath(const QString& coverValue) const;

    static constexpr int kCenteredColumnMaxWidth = 860;

    PageMetadata m_meta;
    QString m_vaultPath;
    QString m_fallbackTitle;
    QPixmap m_coverSourcePixmap;
    bool m_suppressSignals{false};
    bool m_fullWidth{false};
    bool m_inChangeEvent{false};

    QFrame* m_coverBanner{nullptr};
    QLabel* m_coverImageLabel{nullptr};
    QPushButton* m_changeCoverBtn{nullptr};
    QPushButton* m_removeCoverBtn{nullptr};

    QHBoxLayout* m_contentCenterRow{nullptr};
    QWidget* m_contentColumn{nullptr};

    QWidget* m_actionsRow{nullptr};
    QToolButton* m_addIconBtn{nullptr};
    QToolButton* m_addCoverBtn{nullptr};
    QToolButton* m_addTagBtn{nullptr};
    QToolButton* m_addPropBtn{nullptr};

    QToolButton* m_iconButton{nullptr};
    QLineEdit* m_titleEdit{nullptr};

    QWidget* m_tagsRow{nullptr};
    QHBoxLayout* m_tagsLayout{nullptr};

    QWidget* m_propertiesContainer{nullptr};
    QVBoxLayout* m_propertiesLayout{nullptr};
    QFrame* m_bottomDivider{nullptr};
};
