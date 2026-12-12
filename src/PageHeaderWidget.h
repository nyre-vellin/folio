#pragma once

#include "NotionTheme.h"
#include "PageMetadata.h"
#include "VaultIndex.h"

#include <QPixmap>
#include <QString>
#include <QVector>
#include <QWidget>

class QEnterEvent;
class QEvent;
class QFrame;
class QGraphicsOpacityEffect;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPropertyAnimation;
class QPushButton;
class QResizeEvent;
class QShowEvent;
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

    void setLocked(bool locked);
    [[nodiscard]] bool isLocked() const noexcept;

    void setFullWidthMode(bool fullWidth);
    void setPageTypography(NotionTheme::PageFontStyle fontStyle, bool smallText);
    void setBacklinks(const QVector<VaultIndex::BacklinkItem>& items);
    void focusTitle();

    void clear();

signals:
    void metadataChanged();
    void titleReturnPressed();
    void backlinkActivated(const QString& absFilePath);

protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onIconClicked();
    void onAddOrChangeCover();
    void onRemoveCover();
    void onTitleEdited(const QString& text);
    void onAddTagClicked();
    void onAddPropertyMenu();
    void onAddCustomPropertyClicked();
    void onToggleBacklinksExpanded();

private:
    void refreshVisuals();
    void refreshCoverBanner();
    void updateCoverScaledPixmap();
    void updateFloatingIconGeometry();
    void updateContentTopMargin();
    void updateTitleFont();
    void refreshPropertiesTableUi();
    void refreshBacklinksStripUi();
    void animateOpacity(QPropertyAnimation* anim, QGraphicsOpacityEffect* effect, qreal targetOpacity);
    void applyPaletteStyles();
    [[nodiscard]] QString resolveCoverPath(const QString& coverValue) const;

    static constexpr int kCenteredColumnMaxWidth = 860;
    static constexpr int kCoverBannerHeight = 192;
    static constexpr int kPageIconSize = 78;
    static constexpr int kContentLeftPadding = 40;
    static constexpr int kPropertyLabelWidth = 150;

    PageMetadata m_meta;
    QString m_vaultPath;
    QString m_fallbackTitle;
    QPixmap m_coverSourcePixmap;
    QVector<VaultIndex::BacklinkItem> m_backlinks;

    NotionTheme::PageFontStyle m_fontStyle{NotionTheme::PageFontStyle::Default};
    bool m_smallText{false};
    bool m_suppressSignals{false};
    bool m_fullWidth{false};
    bool m_headerHovered{false};
    bool m_coverHovered{false};
    bool m_menuOpen{false};
    bool m_backlinksExpanded{false};
    bool m_inChangeEvent{false};

    QFrame* m_coverBanner{nullptr};
    QLabel* m_coverImageLabel{nullptr};
    QWidget* m_coverControlsWidget{nullptr};
    QGraphicsOpacityEffect* m_coverControlsOpacity{nullptr};
    QPropertyAnimation* m_coverControlsAnim{nullptr};
    QPushButton* m_changeCoverBtn{nullptr};
    QPushButton* m_removeCoverBtn{nullptr};

    QHBoxLayout* m_contentCenterRow{nullptr};
    QWidget* m_contentColumn{nullptr};
    QVBoxLayout* m_contentLayout{nullptr};

    QWidget* m_actionsRow{nullptr};
    QGraphicsOpacityEffect* m_actionsOpacity{nullptr};
    QPropertyAnimation* m_actionsAnim{nullptr};
    QToolButton* m_addIconBtn{nullptr};
    QToolButton* m_addCoverBtn{nullptr};
    QToolButton* m_addPropBtn{nullptr};

    QToolButton* m_iconButton{nullptr};
    QLineEdit* m_titleEdit{nullptr};

    QWidget* m_propertiesContainer{nullptr};
    QVBoxLayout* m_propertiesLayout{nullptr};

    QWidget* m_backlinksStrip{nullptr};
    QToolButton* m_backlinksToggleBtn{nullptr};
    QWidget* m_backlinksListContainer{nullptr};
    QVBoxLayout* m_backlinksListLayout{nullptr};

    QFrame* m_bottomDivider{nullptr};
};
