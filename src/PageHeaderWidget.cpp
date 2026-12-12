#include "PageHeaderWidget.h"

#include "NotionIcons.h"
#include "NotionTheme.h"
#include "UiUtils.h"

#include <QAction>
#include <QCheckBox>
#include <QColor>
#include <QCursor>
#include <QDate>
#include <QDialog>
#include <QDir>
#include <QEasingCurve>
#include <QEnterEvent>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QMenu>
#include <QPalette>
#include <QPixmap>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStringList>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace {

struct CoverPreset {
    const char* id;
    const char* label;
    const char* startHex;
    const char* endHex;
};

constexpr std::array<CoverPreset, 8> kCoverPresets = {{
    {"slate", "Slate Mist", "#475569", "#1E293B"},
    {"ocean", "Deep Ocean", "#0284C7", "#1E3A8A"},
    {"forest", "Pine Forest", "#059669", "#064E3B"},
    {"sunset", "Warm Sunset", "#EA580C", "#9A3412"},
    {"amber", "Golden Amber", "#D97706", "#78350F"},
    {"lavender", "Soft Indigo", "#6366F1", "#4338CA"},
    {"rose", "Dusty Rose", "#DB2777", "#831843"},
    {"graphite", "Minimal Graphite", "#52525B", "#27272A"},
}};

const CoverPreset* findCoverPreset(const QString& coverValue)
{
    if (!coverValue.startsWith(QStringLiteral("preset:"))) {
        return nullptr;
    }
    const QString id = coverValue.mid(7).trimmed();
    for (const CoverPreset& preset : kCoverPresets) {
        if (id.compare(QLatin1String(preset.id), Qt::CaseInsensitive) == 0) {
            return &preset;
        }
    }
    return nullptr;
}

QStringList builtInPageIcons()
{
    return {
        QStringLiteral("📄"), QStringLiteral("📝"), QStringLiteral("📚"), QStringLiteral("📖"),
        QStringLiteral("💡"), QStringLiteral("🎯"), QStringLiteral("🚀"), QStringLiteral("📌"),
        QStringLiteral("🗂️"), QStringLiteral("✅"), QStringLiteral("📊"), QStringLiteral("📈"),
        QStringLiteral("🔬"), QStringLiteral("🧠"), QStringLiteral("⚙️"), QStringLiteral("🛠️"),
        QStringLiteral("📅"), QStringLiteral("🗓️"), QStringLiteral("⏰"), QStringLiteral("🧭"),
        QStringLiteral("🌱"), QStringLiteral("🔥"), QStringLiteral("⭐"), QStringLiteral("✨"),
        QStringLiteral("🔒"), QStringLiteral("🔑"), QStringLiteral("📦"), QStringLiteral("🎨"),
        QStringLiteral("🧪"), QStringLiteral("💻"), QStringLiteral("🖥️"), QStringLiteral("🐧"),
        QStringLiteral("🏠"), QStringLiteral("🌍"), QStringLiteral("✈️"), QStringLiteral("🎵"),
        QStringLiteral("💬"), QStringLiteral("📋"), QStringLiteral("📎"), QStringLiteral("🔖"),
    };
}

bool isBooleanPropertyValue(const QString& raw, bool& outChecked)
{
    const QString low = raw.trimmed().toLower();
    if (low == QStringLiteral("true") || low == QStringLiteral("yes")
        || low == QStringLiteral("[x]") || low == QStringLiteral("checked")) {
        outChecked = true;
        return true;
    }
    if (low == QStringLiteral("false") || low == QStringLiteral("no")
        || low == QStringLiteral("[ ]") || low == QStringLiteral("unchecked")) {
        outChecked = false;
        return true;
    }
    return false;
}

bool isSelectStylePropertyKey(const QString& key)
{
    const QString low = key.trimmed().toLower();
    return low == QStringLiteral("status")
        || low == QStringLiteral("priority")
        || low == QStringLiteral("stage")
        || low == QStringLiteral("category")
        || low == QStringLiteral("type")
        || low == QStringLiteral("state");
}

bool isDatePropertyKey(const QString& key)
{
    const QString low = key.trimmed().toLower();
    return low.contains(QStringLiteral("date"))
        || low == QStringLiteral("due")
        || low == QStringLiteral("created")
        || low == QStringLiteral("updated")
        || low == QStringLiteral("deadline");
}

NotionIcons::Kind propertyIconKind(const QString& key, const QString& value)
{
    bool dummy = false;
    if (isBooleanPropertyValue(value, dummy)) {
        return NotionIcons::Kind::Check;
    }
    if (isDatePropertyKey(key)) {
        return NotionIcons::Kind::Clock;
    }
    if (isSelectStylePropertyKey(key)) {
        return NotionIcons::Kind::Tag;
    }
    return NotionIcons::Kind::Property;
}

} // namespace

PageHeaderWidget::PageHeaderWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("PageHeaderWidget"));
    setAttribute(Qt::WA_StyledBackground, true);
    setMouseTracking(true);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 1. Full-bleed edge-to-edge Notion Cover Banner (192px tall) with hover-only controls.
    m_coverBanner = new QFrame(this);
    m_coverBanner->setObjectName(QStringLiteral("PageCoverBanner"));
    m_coverBanner->setFixedHeight(kCoverBannerHeight);
    m_coverBanner->setMouseTracking(true);
    m_coverBanner->installEventFilter(this);
    m_coverBanner->hide();

    auto* coverLayout = new QVBoxLayout(m_coverBanner);
    coverLayout->setContentsMargins(20, 12, 20, 12);
    coverLayout->setSpacing(0);
    coverLayout->addStretch(1);

    m_coverControlsWidget = new QWidget(m_coverBanner);
    auto* coverControlsRow = new QHBoxLayout(m_coverControlsWidget);
    coverControlsRow->setContentsMargins(0, 0, 0, 0);
    coverControlsRow->setSpacing(6);
    coverControlsRow->addStretch(1);

    m_changeCoverBtn = new QPushButton(tr("Change cover"), m_coverControlsWidget);
    m_changeCoverBtn->setCursor(Qt::PointingHandCursor);
    m_changeCoverBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: rgba(25, 25, 25, 175); color: #F8FAFC; border: none; "
        "border-radius: 5px; padding: 4px 10px; font-size: 11.5px; font-weight: 500; }"
        "QPushButton:hover { background-color: rgba(25, 25, 25, 230); }"));
    connect(m_changeCoverBtn, &QPushButton::clicked, this, &PageHeaderWidget::onAddOrChangeCover);

    m_removeCoverBtn = new QPushButton(tr("Remove"), m_coverControlsWidget);
    m_removeCoverBtn->setCursor(Qt::PointingHandCursor);
    m_removeCoverBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: rgba(25, 25, 25, 175); color: #F8FAFC; border: none; "
        "border-radius: 5px; padding: 4px 10px; font-size: 11.5px; font-weight: 500; }"
        "QPushButton:hover { background-color: rgba(224, 62, 62, 225); }"));
    connect(m_removeCoverBtn, &QPushButton::clicked, this, &PageHeaderWidget::onRemoveCover);

    coverControlsRow->addWidget(m_changeCoverBtn);
    coverControlsRow->addWidget(m_removeCoverBtn);
    coverLayout->addWidget(m_coverControlsWidget);

    m_coverControlsOpacity = new QGraphicsOpacityEffect(m_coverControlsWidget);
    m_coverControlsOpacity->setOpacity(0.0);
    m_coverControlsWidget->setGraphicsEffect(m_coverControlsOpacity);
    m_coverControlsAnim = new QPropertyAnimation(m_coverControlsOpacity, "opacity", this);
    m_coverControlsAnim->setDuration(140);
    m_coverControlsAnim->setEasingCurve(QEasingCurve::OutCubic);

    m_coverImageLabel = new QLabel(m_coverBanner);
    m_coverImageLabel->setAlignment(Qt::AlignCenter);
    m_coverImageLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_coverImageLabel->lower();
    m_coverImageLabel->hide();

    rootLayout->addWidget(m_coverBanner);

    // 2. Centered Notion Header Column aligned cleanly with the document body below it.
    m_contentCenterRow = new QHBoxLayout();
    m_contentCenterRow->setContentsMargins(16, 0, 16, 0);
    m_contentCenterRow->setSpacing(0);

    m_contentColumn = new QWidget(this);
    m_contentColumn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_contentColumn->setMaximumWidth(kCenteredColumnMaxWidth);

    m_contentLayout = new QVBoxLayout(m_contentColumn);
    m_contentLayout->setContentsMargins(kContentLeftPadding, 42, 20, 6);
    m_contentLayout->setSpacing(4);

    // Hover-revealed quick-add action strip (fixed height so the title never jumps on hover).
    m_actionsRow = new QWidget(m_contentColumn);
    m_actionsRow->setFixedHeight(26);
    auto* actionsLayout = new QHBoxLayout(m_actionsRow);
    actionsLayout->setContentsMargins(0, 0, 0, 0);
    actionsLayout->setSpacing(4);

    auto makeSubtleBtn = [this](const QString& label) {
        auto* btn = new QToolButton(m_actionsRow);
        btn->setText(label);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setIconSize(QSize(13, 13));
        btn->setAutoRaise(true);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    m_addIconBtn = makeSubtleBtn(tr("Add icon"));
    m_addCoverBtn = makeSubtleBtn(tr("Add cover"));
    m_addPropBtn = makeSubtleBtn(tr("Add property"));

    connect(m_addIconBtn, &QToolButton::clicked, this, &PageHeaderWidget::onIconClicked);
    connect(m_addCoverBtn, &QToolButton::clicked, this, &PageHeaderWidget::onAddOrChangeCover);
    connect(m_addPropBtn, &QToolButton::clicked, this, &PageHeaderWidget::onAddPropertyMenu);

    actionsLayout->addWidget(m_addIconBtn);
    actionsLayout->addWidget(m_addCoverBtn);
    actionsLayout->addWidget(m_addPropBtn);
    actionsLayout->addStretch(1);
    m_contentLayout->addWidget(m_actionsRow);

    m_actionsOpacity = new QGraphicsOpacityEffect(m_actionsRow);
    m_actionsOpacity->setOpacity(0.0);
    m_actionsRow->setGraphicsEffect(m_actionsOpacity);
    m_actionsAnim = new QPropertyAnimation(m_actionsOpacity, "opacity", this);
    m_actionsAnim->setDuration(140);
    m_actionsAnim->setEasingCurve(QEasingCurve::OutCubic);

    // Large Notion H1 Title directly below the icon / hover actions row.
    m_titleEdit = new QLineEdit(m_contentColumn);
    m_titleEdit->setFrame(false);
    m_titleEdit->setPlaceholderText(tr("Untitled"));
    connect(m_titleEdit, &QLineEdit::textEdited, this, &PageHeaderWidget::onTitleEdited);
    connect(m_titleEdit, &QLineEdit::returnPressed, this, &PageHeaderWidget::titleReturnPressed);
    m_contentLayout->addWidget(m_titleEdit);

    // Unified Notion Property Table directly below the H1 title (Tags is a Multi-select row here).
    m_propertiesContainer = new QWidget(m_contentColumn);
    m_propertiesLayout = new QVBoxLayout(m_propertiesContainer);
    m_propertiesLayout->setContentsMargins(0, 6, 0, 4);
    m_propertiesLayout->setSpacing(2);
    m_propertiesContainer->hide();
    m_contentLayout->addWidget(m_propertiesContainer);

    // Inline collapsible Backlinks strip (↳ N backlinks) directly under Title/Properties.
    m_backlinksStrip = new QWidget(m_contentColumn);
    auto* blStripLayout = new QVBoxLayout(m_backlinksStrip);
    blStripLayout->setContentsMargins(0, 4, 0, 2);
    blStripLayout->setSpacing(4);

    m_backlinksToggleBtn = new QToolButton(m_backlinksStrip);
    m_backlinksToggleBtn->setObjectName(QStringLiteral("InlineBacklinksToggle"));
    m_backlinksToggleBtn->setAutoRaise(true);
    m_backlinksToggleBtn->setCursor(Qt::PointingHandCursor);
    m_backlinksToggleBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_backlinksToggleBtn->setIconSize(QSize(13, 13));
    connect(m_backlinksToggleBtn, &QToolButton::clicked, this, &PageHeaderWidget::onToggleBacklinksExpanded);
    blStripLayout->addWidget(m_backlinksToggleBtn, 0, Qt::AlignLeft);

    m_backlinksListContainer = new QWidget(m_backlinksStrip);
    m_backlinksListLayout = new QVBoxLayout(m_backlinksListContainer);
    m_backlinksListLayout->setContentsMargins(16, 2, 0, 6);
    m_backlinksListLayout->setSpacing(3);
    m_backlinksListContainer->hide();
    blStripLayout->addWidget(m_backlinksListContainer);

    m_backlinksStrip->hide();
    m_contentLayout->addWidget(m_backlinksStrip);

    // Subtle divider only shown when properties or backlinks are present.
    m_bottomDivider = new QFrame(m_contentColumn);
    m_bottomDivider->setFrameShape(QFrame::HLine);
    m_bottomDivider->setFixedHeight(1);
    m_bottomDivider->hide();
    m_contentLayout->addSpacing(4);
    m_contentLayout->addWidget(m_bottomDivider);

    m_contentCenterRow->addStretch(1);
    m_contentCenterRow->addWidget(m_contentColumn, 1000);
    m_contentCenterRow->addStretch(1);
    rootLayout->addLayout(m_contentCenterRow);

    // 3. Floating 78x78 Notion Page Icon (positioned above title & overlapping cover edge when present).
    m_iconButton = new QToolButton(this);
    m_iconButton->setObjectName(QStringLiteral("FloatingPageIcon"));
    m_iconButton->setAutoRaise(true);
    m_iconButton->setCursor(Qt::PointingHandCursor);
    m_iconButton->setToolTip(tr("Click to change or remove page icon"));
    QFont iconFont = m_iconButton->font();
    iconFont.setPointSize(42);
    m_iconButton->setFont(iconFont);
    m_iconButton->setFixedSize(kPageIconSize, kPageIconSize);
    m_iconButton->hide();
    m_iconButton->raise();
    connect(m_iconButton, &QToolButton::clicked, this, &PageHeaderWidget::onIconClicked);

    updateTitleFont();
    applyPaletteStyles();
}

void PageHeaderWidget::setVaultPath(const QString& vaultPath)
{
    m_vaultPath = vaultPath;
}

void PageHeaderWidget::setMetadata(const PageMetadata& meta, const QString& fallbackTitle)
{
    m_suppressSignals = true;
    m_meta = meta;
    m_fallbackTitle = fallbackTitle;
    m_backlinksExpanded = false;
    refreshVisuals();
    m_suppressSignals = false;
}

PageMetadata PageHeaderWidget::metadata() const
{
    return m_meta;
}

QString PageHeaderWidget::displayTitle() const
{
    const QString t = m_meta.title.trimmed();
    if (!t.isEmpty()) {
        return t;
    }
    return m_fallbackTitle.isEmpty() ? tr("Untitled") : m_fallbackTitle;
}

void PageHeaderWidget::setFavorite(bool favorite)
{
    if (m_meta.favorite == favorite) {
        return;
    }
    m_meta.favorite = favorite;
    if (!m_suppressSignals) {
        emit metadataChanged();
    }
}

bool PageHeaderWidget::isFavorite() const noexcept
{
    return m_meta.favorite;
}

void PageHeaderWidget::setLocked(bool locked)
{
    if (m_meta.locked == locked) {
        return;
    }
    m_meta.locked = locked;
    refreshVisuals();
    if (!m_suppressSignals) {
        emit metadataChanged();
    }
}

bool PageHeaderWidget::isLocked() const noexcept
{
    return m_meta.locked;
}

void PageHeaderWidget::setFullWidthMode(bool fullWidth)
{
    m_fullWidth = fullWidth;
    if (!m_contentColumn || !m_contentCenterRow) {
        return;
    }
    m_contentColumn->setMaximumWidth(fullWidth ? QWIDGETSIZE_MAX : kCenteredColumnMaxWidth);
    m_contentCenterRow->setStretch(0, fullWidth ? 0 : 1);
    m_contentCenterRow->setStretch(1, 1000);
    m_contentCenterRow->setStretch(2, fullWidth ? 0 : 1);
    QTimer::singleShot(0, this, &PageHeaderWidget::updateFloatingIconGeometry);
}

void PageHeaderWidget::setPageTypography(NotionTheme::PageFontStyle fontStyle, bool smallText)
{
    m_fontStyle = fontStyle;
    m_smallText = smallText;
    updateTitleFont();
}

void PageHeaderWidget::setBacklinks(const QVector<VaultIndex::BacklinkItem>& items)
{
    m_backlinks = items;
    refreshBacklinksStripUi();
}

void PageHeaderWidget::focusTitle()
{
    if (m_titleEdit && !m_meta.locked) {
        m_titleEdit->setFocus();
        m_titleEdit->selectAll();
    }
}

void PageHeaderWidget::clear()
{
    m_suppressSignals = true;
    m_meta = PageMetadata{};
    m_fallbackTitle.clear();
    m_coverSourcePixmap = QPixmap{};
    m_backlinks.clear();
    m_backlinksExpanded = false;
    refreshVisuals();
    refreshBacklinksStripUi();
    m_suppressSignals = false;
}

void PageHeaderWidget::changeEvent(QEvent* event)
{
    if (m_inChangeEvent) {
        return;
    }
    m_inChangeEvent = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{m_inChangeEvent};

    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        applyPaletteStyles();
        refreshPropertiesTableUi();
        refreshBacklinksStripUi();
    }
}

void PageHeaderWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_coverImageLabel && m_coverImageLabel->isVisible() && m_coverBanner) {
        m_coverImageLabel->setGeometry(m_coverBanner->rect());
        updateCoverScaledPixmap();
    }
    updateFloatingIconGeometry();
}

void PageHeaderWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, &PageHeaderWidget::updateFloatingIconGeometry);
}

void PageHeaderWidget::enterEvent(QEnterEvent* event)
{
    QWidget::enterEvent(event);
    m_headerHovered = true;
    if (!m_meta.locked) {
        animateOpacity(m_actionsAnim, m_actionsOpacity, 1.0);
    }
}

void PageHeaderWidget::leaveEvent(QEvent* event)
{
    QWidget::leaveEvent(event);
    m_headerHovered = false;
    if (!m_menuOpen) {
        animateOpacity(m_actionsAnim, m_actionsOpacity, 0.0);
    }
}

bool PageHeaderWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_coverBanner) {
        if (event->type() == QEvent::Enter) {
            m_coverHovered = true;
            if (!m_meta.locked) {
                animateOpacity(m_coverControlsAnim, m_coverControlsOpacity, 1.0);
            }
        } else if (event->type() == QEvent::Leave) {
            m_coverHovered = false;
            if (!m_menuOpen) {
                animateOpacity(m_coverControlsAnim, m_coverControlsOpacity, 0.0);
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PageHeaderWidget::animateOpacity(QPropertyAnimation* anim,
                                      QGraphicsOpacityEffect* effect,
                                      qreal targetOpacity)
{
    if (!anim || !effect) {
        return;
    }
    anim->stop();
    anim->setStartValue(effect->opacity());
    anim->setEndValue(targetOpacity);
    anim->start();
}

void PageHeaderWidget::onIconClicked()
{
    if (m_meta.locked) {
        return;
    }
    m_menuOpen = true;

    QDialog picker(this);
    picker.setWindowTitle(tr("Choose Page Icon"));
    picker.setModal(true);

    auto* layout = new QVBoxLayout(&picker);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto* grid = new QGridLayout();
    grid->setSpacing(4);

    const QStringList icons = builtInPageIcons();
    constexpr int kCols = 8;
    for (qsizetype i = 0; i < icons.size(); ++i) {
        const QString iconText = icons.at(i);
        auto* btn = new QToolButton(&picker);
        btn->setText(iconText);
        btn->setAutoRaise(true);
        btn->setFixedSize(36, 36);
        QFont f = btn->font();
        f.setPointSize(16);
        btn->setFont(f);
        connect(btn, &QToolButton::clicked, &picker, [this, iconText, &picker]() {
            m_meta.icon = iconText;
            refreshVisuals();
            emit metadataChanged();
            picker.accept();
        });
        grid->addWidget(btn, static_cast<int>(i / kCols), static_cast<int>(i % kCols));
    }
    layout->addLayout(grid);

    auto* bottomRow = new QHBoxLayout();
    auto* customBtn = new QPushButton(tr("Custom…"), &picker);
    connect(customBtn, &QPushButton::clicked, &picker, [this, &picker]() {
        bool ok = false;
        const QString custom = QInputDialog::getText(
            &picker,
            tr("Custom Icon"),
            tr("Enter an emoji or short symbol:"),
            QLineEdit::Normal,
            m_meta.icon,
            &ok);
        if (ok && !custom.trimmed().isEmpty()) {
            m_meta.icon = UiUtils::truncateGraphemes(custom.trimmed(), 2);
            refreshVisuals();
            emit metadataChanged();
            picker.accept();
        }
    });

    auto* removeBtn = new QPushButton(tr("Remove Icon"), &picker);
    removeBtn->setEnabled(!m_meta.icon.isEmpty());
    connect(removeBtn, &QPushButton::clicked, &picker, [this, &picker]() {
        m_meta.icon.clear();
        refreshVisuals();
        emit metadataChanged();
        picker.accept();
    });

    bottomRow->addWidget(customBtn);
    bottomRow->addStretch(1);
    bottomRow->addWidget(removeBtn);
    layout->addLayout(bottomRow);

    picker.exec();
    m_menuOpen = false;
    if (!m_headerHovered) {
        animateOpacity(m_actionsAnim, m_actionsOpacity, 0.0);
    }
}

void PageHeaderWidget::onAddOrChangeCover()
{
    if (m_meta.locked) {
        return;
    }
    m_menuOpen = true;

    QMenu menu(this);
    for (const CoverPreset& preset : kCoverPresets) {
        QAction* act = menu.addAction(tr(preset.label));
        const QString value = QStringLiteral("preset:%1").arg(QLatin1String(preset.id));
        connect(act, &QAction::triggered, this, [this, value]() {
            m_meta.cover = value;
            refreshVisuals();
            emit metadataChanged();
        });
    }

    menu.addSeparator();
    QAction* customImageAct = menu.addAction(tr("Choose Local Image…"));
    connect(customImageAct, &QAction::triggered, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this,
            tr("Choose Cover Image"),
            m_vaultPath.isEmpty() ? QString{} : m_vaultPath,
            tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
        if (path.isEmpty()) {
            return;
        }

        QString storedCover = path;
        if (!m_vaultPath.isEmpty()) {
            const QFileInfo srcInfo(path);
            const QString canonSrc = srcInfo.canonicalFilePath();
            const QString canonVault = QFileInfo(m_vaultPath).canonicalFilePath();
            if (!canonVault.isEmpty() && canonSrc.startsWith(canonVault + QLatin1Char('/'))) {
                storedCover = QDir(canonVault).relativeFilePath(canonSrc);
            } else {
                const QString coversDir = QDir(canonVault).filePath(QStringLiteral("assets/covers"));
                if (QDir().mkpath(coversDir)) {
                    const QString destPath = UiUtils::uniqueFilePath(
                        QDir(coversDir).filePath(srcInfo.fileName()),
                        QStringLiteral("Cover"));
                    if (QFile::copy(path, destPath)) {
                        storedCover = QDir(canonVault).relativeFilePath(destPath);
                    }
                }
            }
        }

        m_meta.cover = storedCover;
        refreshVisuals();
        emit metadataChanged();
    });

    if (!m_meta.cover.isEmpty()) {
        menu.addSeparator();
        QAction* removeAct = menu.addAction(tr("Remove Cover"));
        connect(removeAct, &QAction::triggered, this, &PageHeaderWidget::onRemoveCover);
    }

    QWidget* anchor = m_coverBanner->isVisible()
        ? static_cast<QWidget*>(m_changeCoverBtn)
        : static_cast<QWidget*>(m_addCoverBtn);
    menu.exec(anchor->mapToGlobal(QPoint(0, anchor->height())));

    m_menuOpen = false;
    if (!m_coverHovered) {
        animateOpacity(m_coverControlsAnim, m_coverControlsOpacity, 0.0);
    }
    if (!m_headerHovered) {
        animateOpacity(m_actionsAnim, m_actionsOpacity, 0.0);
    }
}

void PageHeaderWidget::onRemoveCover()
{
    if (m_meta.locked || m_meta.cover.isEmpty()) {
        return;
    }
    m_meta.cover.clear();
    m_coverSourcePixmap = QPixmap{};
    refreshVisuals();
    emit metadataChanged();
}

void PageHeaderWidget::onTitleEdited(const QString& text)
{
    if (m_suppressSignals || m_meta.locked) {
        return;
    }
    m_meta.title = text;
    emit metadataChanged();
}

void PageHeaderWidget::onAddTagClicked()
{
    if (m_meta.locked) {
        return;
    }
    bool ok = false;
    const QString tag = QInputDialog::getText(
        this,
        tr("Add Tag"),
        tr("Tag name:"),
        QLineEdit::Normal,
        QString{},
        &ok);
    const QString clean = tag.trimmed();
    if (!ok || clean.isEmpty()) {
        return;
    }
    if (!m_meta.tags.contains(clean, Qt::CaseInsensitive)) {
        m_meta.tags.append(clean);
        refreshPropertiesTableUi();
        emit metadataChanged();
    }
}

void PageHeaderWidget::onAddPropertyMenu()
{
    if (m_meta.locked) {
        return;
    }
    m_menuOpen = true;

    QMenu menu(this);
    QAction* tagsAct = menu.addAction(tr("Tags (Multi-select)"));
    connect(tagsAct, &QAction::triggered, this, &PageHeaderWidget::onAddTagClicked);

    QAction* statusAct = menu.addAction(tr("Status (Select)"));
    connect(statusAct, &QAction::triggered, this, [this]() {
        bool exists = false;
        for (const PageProperty& prop : std::as_const(m_meta.properties)) {
            if (prop.key.compare(QStringLiteral("Status"), Qt::CaseInsensitive) == 0) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            m_meta.properties.append(PageProperty{QStringLiteral("Status"), QStringLiteral("In Progress")});
            refreshPropertiesTableUi();
            emit metadataChanged();
        }
    });

    QAction* dateAct = menu.addAction(tr("Date"));
    connect(dateAct, &QAction::triggered, this, [this]() {
        m_meta.properties.append(PageProperty{
            QStringLiteral("Date"),
            QDate::currentDate().toString(Qt::ISODate)});
        refreshPropertiesTableUi();
        emit metadataChanged();
    });

    QAction* checkAct = menu.addAction(tr("Checkbox (Done)"));
    connect(checkAct, &QAction::triggered, this, [this]() {
        m_meta.properties.append(PageProperty{QStringLiteral("Done"), QStringLiteral("false")});
        refreshPropertiesTableUi();
        emit metadataChanged();
    });

    menu.addSeparator();
    QAction* customAct = menu.addAction(tr("Custom Property…"));
    connect(customAct, &QAction::triggered, this, &PageHeaderWidget::onAddCustomPropertyClicked);

    menu.exec(QCursor::pos());
    m_menuOpen = false;
    if (!m_headerHovered) {
        animateOpacity(m_actionsAnim, m_actionsOpacity, 0.0);
    }
}

void PageHeaderWidget::onAddCustomPropertyClicked()
{
    if (m_meta.locked) {
        return;
    }
    bool okKey = false;
    const QString key = QInputDialog::getText(
        this,
        tr("Add Page Property"),
        tr("Property name (e.g. Owner, Priority, Due, Category):"),
        QLineEdit::Normal,
        QString{},
        &okKey);
    const QString cleanKey = key.trimmed();
    if (!okKey || cleanKey.isEmpty()) {
        return;
    }

    if (cleanKey.compare(QStringLiteral("tags"), Qt::CaseInsensitive) == 0) {
        onAddTagClicked();
        return;
    }

    qsizetype existingIdx = -1;
    for (qsizetype i = 0; i < m_meta.properties.size(); ++i) {
        if (m_meta.properties.at(i).key.compare(cleanKey, Qt::CaseInsensitive) == 0) {
            existingIdx = i;
            break;
        }
    }

    const QString existingVal = (existingIdx >= 0) ? m_meta.properties.at(existingIdx).value : QString{};
    bool okVal = false;
    const QString val = QInputDialog::getText(
        this,
        existingIdx >= 0 ? tr("Update Property") : tr("Property Value"),
        tr("Value for \"%1\":").arg(cleanKey),
        QLineEdit::Normal,
        existingVal,
        &okVal);
    if (!okVal) {
        return;
    }

    if (existingIdx >= 0) {
        m_meta.properties[existingIdx].value = val.trimmed();
    } else {
        m_meta.properties.append(PageProperty{cleanKey, val.trimmed()});
    }
    refreshPropertiesTableUi();
    emit metadataChanged();
}

void PageHeaderWidget::onToggleBacklinksExpanded()
{
    m_backlinksExpanded = !m_backlinksExpanded;
    refreshBacklinksStripUi();
}

void PageHeaderWidget::updateTitleFont()
{
    if (!m_titleEdit) {
        return;
    }
    QFont titleFont(NotionTheme::fontFamilyForStyle(m_fontStyle));
    titleFont.setBold(true);
    titleFont.setPointSizeF(m_smallText ? 24.0 : 30.0);
    m_titleEdit->setFont(titleFont);
}

void PageHeaderWidget::updateContentTopMargin()
{
    if (!m_contentLayout) {
        return;
    }

    const bool hasCover = !m_meta.cover.trimmed().isEmpty();
    const bool hasIcon = !m_meta.icon.trimmed().isEmpty();

    int topMargin = 42;
    if (hasCover && hasIcon) {
        topMargin = 50; // Leaves room for lower half (39px) of floating 78px icon + breathing space.
    } else if (hasCover && !hasIcon) {
        topMargin = 20;
    } else if (!hasCover && hasIcon) {
        topMargin = 112; // Leaves clean room for 78px icon above the hover row & title.
    } else {
        topMargin = 42;
    }

    m_contentLayout->setContentsMargins(kContentLeftPadding, topMargin, 20, 6);
}

void PageHeaderWidget::updateFloatingIconGeometry()
{
    if (!m_iconButton || !m_contentColumn) {
        return;
    }

    const bool hasIcon = !m_meta.icon.trimmed().isEmpty();
    m_iconButton->setVisible(hasIcon);
    if (!hasIcon) {
        return;
    }

    const QPoint colTopLeft = m_contentColumn->mapTo(this, QPoint(0, 0));
    const int iconX = colTopLeft.x() + kContentLeftPadding - 6;

    const bool hasCover = m_coverBanner && m_coverBanner->isVisible();
    const int iconY = hasCover
        ? (m_coverBanner->geometry().bottom() + 1 - (kPageIconSize / 2))
        : 26;

    m_iconButton->move(iconX, std::max(4, iconY));
    m_iconButton->raise();
}

void PageHeaderWidget::refreshVisuals()
{
    refreshCoverBanner();
    updateContentTopMargin();

    const bool hasIcon = !m_meta.icon.trimmed().isEmpty();
    const bool locked = m_meta.locked;

    m_iconButton->setText(m_meta.icon.trimmed());
    m_iconButton->setCursor(locked ? Qt::ArrowCursor : Qt::PointingHandCursor);
    m_iconButton->setToolTip(locked ? tr("Page is locked") : tr("Click to change or remove page icon"));

    m_addIconBtn->setVisible(!hasIcon && !locked);
    m_addCoverBtn->setVisible(m_meta.cover.trimmed().isEmpty() && !locked);
    m_addPropBtn->setVisible(!locked);
    m_actionsRow->setVisible(!locked);
    if (locked && m_actionsOpacity) {
        m_actionsOpacity->setOpacity(0.0);
    }
    if (locked && m_coverControlsOpacity) {
        m_coverControlsOpacity->setOpacity(0.0);
    }

    m_titleEdit->setReadOnly(locked);
    {
        const QSignalBlocker blocker(m_titleEdit);
        const QString displayedTitle = m_meta.title.trimmed().isEmpty() ? m_fallbackTitle : m_meta.title;
        m_titleEdit->setText(displayedTitle);
    }

    refreshPropertiesTableUi();
    updateFloatingIconGeometry();
    QTimer::singleShot(0, this, &PageHeaderWidget::updateFloatingIconGeometry);
}

QString PageHeaderWidget::resolveCoverPath(const QString& coverValue) const
{
    const QFileInfo info(coverValue);
    if (info.isAbsolute()) {
        return coverValue;
    }
    if (!m_vaultPath.isEmpty()) {
        return QDir(m_vaultPath).filePath(coverValue);
    }
    return coverValue;
}

void PageHeaderWidget::updateCoverScaledPixmap()
{
    if (m_coverSourcePixmap.isNull() || !m_coverImageLabel || !m_coverBanner) {
        return;
    }

    const QSize targetSize = m_coverBanner->size();
    if (targetSize.width() <= 0 || targetSize.height() <= 0) {
        return;
    }

    const qreal dpr = m_coverBanner->devicePixelRatioF();
    const QSize pixelSize(
        static_cast<int>(targetSize.width() * dpr),
        static_cast<int>(targetSize.height() * dpr));

    QPixmap scaled = m_coverSourcePixmap.scaled(
        pixelSize,
        Qt::KeepAspectRatioByExpanding,
        Qt::SmoothTransformation);
    const int cropX = std::max(0, (scaled.width() - pixelSize.width()) / 2);
    const int cropY = std::max(0, (scaled.height() - pixelSize.height()) / 2);
    QPixmap cropped = scaled.copy(cropX, cropY, pixelSize.width(), pixelSize.height());
    cropped.setDevicePixelRatio(dpr);
    m_coverImageLabel->setPixmap(cropped);
}

void PageHeaderWidget::refreshCoverBanner()
{
    const QString cover = m_meta.cover.trimmed();
    if (cover.isEmpty()) {
        m_coverSourcePixmap = QPixmap{};
        m_coverBanner->hide();
        m_coverImageLabel->hide();
        return;
    }

    m_coverBanner->show();

    if (const CoverPreset* preset = findCoverPreset(cover)) {
        m_coverSourcePixmap = QPixmap{};
        m_coverImageLabel->hide();
        m_coverBanner->setStyleSheet(
            QStringLiteral(
                "QFrame#PageCoverBanner { "
                "background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 %1, stop:1 %2); "
                "border: none; }")
                .arg(QLatin1String(preset->startHex), QLatin1String(preset->endHex)));
        return;
    }

    const QString resolvedPath = resolveCoverPath(cover);
    if (QFileInfo::exists(resolvedPath)) {
        const QPixmap pix(resolvedPath);
        if (!pix.isNull()) {
            m_coverSourcePixmap = pix;
            m_coverBanner->setStyleSheet(QStringLiteral(
                "QFrame#PageCoverBanner { background-color: #1E293B; border: none; }"));
            m_coverImageLabel->setGeometry(m_coverBanner->rect());
            m_coverImageLabel->show();
            m_coverImageLabel->lower();
            updateCoverScaledPixmap();
            return;
        }
    }

    m_coverSourcePixmap = QPixmap{};
    m_coverImageLabel->hide();
    m_coverBanner->setStyleSheet(QStringLiteral(
        "QFrame#PageCoverBanner { "
        "background: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 #475569, stop:1 #1E293B); "
        "border: none; }"));
}

void PageHeaderWidget::refreshPropertiesTableUi()
{
    while (QLayoutItem* item = m_propertiesLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    const bool hasAnyRows = !m_meta.tags.isEmpty() || !m_meta.properties.isEmpty();
    if (!hasAnyRows) {
        m_propertiesContainer->hide();
        m_bottomDivider->setVisible(!m_backlinks.isEmpty());
        return;
    }

    const NotionPalette np = NotionTheme::paletteFor(palette());
    const bool locked = m_meta.locked;

    auto makePropLabelColumn = [&](NotionIcons::Kind iconKind, const QString& labelText, QWidget* rowParent) {
        auto* cell = new QWidget(rowParent);
        cell->setFixedWidth(kPropertyLabelWidth);
        auto* lay = new QHBoxLayout(cell);
        lay->setContentsMargins(0, 3, 8, 3);
        lay->setSpacing(7);

        auto* iconLbl = new QLabel(cell);
        iconLbl->setPixmap(NotionIcons::icon(iconKind, np.textTertiary, 14).pixmap(14, 14));
        iconLbl->setFixedSize(14, 14);
        lay->addWidget(iconLbl);

        auto* textLbl = new QLabel(labelText, cell);
        textLbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12.5px;").arg(np.textSecondary.name()));
        lay->addWidget(textLbl, 1);
        return cell;
    };

    // 1. Tags rendered as a native Notion Multi-select property row inside the property table.
    if (!m_meta.tags.isEmpty()) {
        auto* tagsRow = new QWidget(m_propertiesContainer);
        auto* rowLayout = new QHBoxLayout(tagsRow);
        rowLayout->setContentsMargins(0, 2, 0, 2);
        rowLayout->setSpacing(6);

        rowLayout->addWidget(makePropLabelColumn(NotionIcons::Kind::Tag, tr("Tags"), tagsRow));

        for (qsizetype i = 0; i < m_meta.tags.size(); ++i) {
            const QString tag = m_meta.tags.at(i);
            const NotionTagColors pill = NotionTheme::tagColors(tag, np.isDark);
            auto* chipBtn = new QPushButton(locked ? tag : QStringLiteral("%1  ×").arg(tag), tagsRow);
            chipBtn->setFlat(true);
            chipBtn->setEnabled(!locked);
            chipBtn->setCursor(locked ? Qt::ArrowCursor : Qt::PointingHandCursor);
            chipBtn->setToolTip(locked ? tag : tr("Click to remove tag \"%1\"").arg(tag));
            chipBtn->setStyleSheet(
                QStringLiteral(
                    "QPushButton { background-color: %1; color: %2; border: none; "
                    "border-radius: 4px; padding: 2px 8px; font-size: 12px; font-weight: 500; }")
                    .arg(pill.bg.name(), pill.fg.name()));
            if (!locked) {
                connect(chipBtn, &QPushButton::clicked, this, [this, i]() {
                    if (i >= 0 && i < m_meta.tags.size()) {
                        m_meta.tags.removeAt(i);
                        refreshPropertiesTableUi();
                        emit metadataChanged();
                    }
                });
            }
            rowLayout->addWidget(chipBtn);
        }

        if (!locked) {
            auto* addChipBtn = new QToolButton(tagsRow);
            addChipBtn->setText(QStringLiteral("+"));
            addChipBtn->setAutoRaise(true);
            addChipBtn->setCursor(Qt::PointingHandCursor);
            addChipBtn->setFixedSize(22, 22);
            addChipBtn->setToolTip(tr("Add another tag"));
            addChipBtn->setStyleSheet(QStringLiteral(
                "QToolButton { color: %1; border-radius: 4px; font-size: 13px; }"
                "QToolButton:hover { background-color: %2; color: %3; }")
                                          .arg(np.textTertiary.name(), np.subtleBg.name(), np.textPrimary.name()));
            connect(addChipBtn, &QToolButton::clicked, this, &PageHeaderWidget::onAddTagClicked);
            rowLayout->addWidget(addChipBtn);
        }

        rowLayout->addStretch(1);
        m_propertiesLayout->addWidget(tagsRow);
    }

    // 2. Structured key/value page properties (Checkbox, Select Pill, or inline editable text).
    for (qsizetype i = 0; i < m_meta.properties.size(); ++i) {
        const PageProperty& prop = m_meta.properties.at(i);

        auto* rowWidget = new QWidget(m_propertiesContainer);
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 1, 0, 1);
        rowLayout->setSpacing(6);

        rowLayout->addWidget(makePropLabelColumn(propertyIconKind(prop.key, prop.value), prop.key, rowWidget));

        bool boolVal = false;
        if (isBooleanPropertyValue(prop.value, boolVal)) {
            auto* checkBox = new QCheckBox(rowWidget);
            checkBox->setChecked(boolVal);
            checkBox->setEnabled(!locked);
            checkBox->setCursor(locked ? Qt::ArrowCursor : Qt::PointingHandCursor);
            checkBox->setStyleSheet(QStringLiteral(
                "QCheckBox::indicator { width: 16px; height: 16px; border-radius: 3px; border: 1.5px solid %1; background: transparent; }"
                "QCheckBox::indicator:checked { background-color: %2; border-color: %2; }")
                                        .arg(np.strongBorder.name(), np.accent.name()));
            connect(checkBox, &QCheckBox::toggled, this, [this, i](bool checked) {
                if (i >= 0 && i < m_meta.properties.size()) {
                    m_meta.properties[i].value = checked ? QStringLiteral("true") : QStringLiteral("false");
                    emit metadataChanged();
                }
            });
            rowLayout->addWidget(checkBox);
            rowLayout->addStretch(1);
        } else if (isSelectStylePropertyKey(prop.key) && !prop.value.trimmed().isEmpty()) {
            const NotionTagColors pill = NotionTheme::tagColors(prop.value, np.isDark);
            auto* pillBtn = new QPushButton(prop.value, rowWidget);
            pillBtn->setFlat(true);
            pillBtn->setEnabled(!locked);
            pillBtn->setCursor(locked ? Qt::ArrowCursor : Qt::PointingHandCursor);
            pillBtn->setToolTip(locked ? prop.value : tr("Click to edit %1").arg(prop.key));
            pillBtn->setStyleSheet(
                QStringLiteral(
                    "QPushButton { background-color: %1; color: %2; border: none; "
                    "border-radius: 4px; padding: 2px 9px; font-size: 12px; font-weight: 500; }")
                    .arg(pill.bg.name(), pill.fg.name()));
            if (!locked) {
                connect(pillBtn, &QPushButton::clicked, this, [this, i]() {
                    if (i < 0 || i >= m_meta.properties.size()) {
                        return;
                    }
                    bool ok = false;
                    const QString updated = QInputDialog::getText(
                        this,
                        tr("Edit %1").arg(m_meta.properties.at(i).key),
                        tr("Value:"),
                        QLineEdit::Normal,
                        m_meta.properties.at(i).value,
                        &ok);
                    if (ok) {
                        m_meta.properties[i].value = updated.trimmed();
                        refreshPropertiesTableUi();
                        emit metadataChanged();
                    }
                });
            }
            rowLayout->addWidget(pillBtn);
            rowLayout->addStretch(1);
        } else {
            auto* valueEdit = new QLineEdit(prop.value, rowWidget);
            valueEdit->setFrame(false);
            valueEdit->setReadOnly(locked);
            valueEdit->setPlaceholderText(tr("Empty"));
            valueEdit->setStyleSheet(
                QStringLiteral(
                    "QLineEdit { background: transparent; color: %1; padding: 3px 6px; border-radius: 4px; font-size: 12.5px; }"
                    "QLineEdit:hover, QLineEdit:focus { background: %2; }")
                    .arg(np.textPrimary.name(), np.subtleBg.name()));
            connect(valueEdit, &QLineEdit::textEdited, this, [this, i](const QString& newVal) {
                if (i >= 0 && i < m_meta.properties.size()) {
                    m_meta.properties[i].value = newVal;
                    emit metadataChanged();
                }
            });
            rowLayout->addWidget(valueEdit, 1);
        }

        if (!locked) {
            auto* delBtn = new QToolButton(rowWidget);
            delBtn->setText(QStringLiteral("×"));
            delBtn->setAutoRaise(true);
            delBtn->setFixedSize(22, 22);
            delBtn->setCursor(Qt::PointingHandCursor);
            delBtn->setToolTip(tr("Remove property"));
            delBtn->setStyleSheet(QStringLiteral(
                "QToolButton { color: %1; border-radius: 4px; font-size: 13px; }"
                "QToolButton:hover { background-color: %2; color: %3; }")
                                      .arg(np.textTertiary.name(), np.subtleBg.name(), np.textPrimary.name()));
            connect(delBtn, &QToolButton::clicked, this, [this, i]() {
                if (i >= 0 && i < m_meta.properties.size()) {
                    m_meta.properties.removeAt(i);
                    refreshPropertiesTableUi();
                    emit metadataChanged();
                }
            });
            rowLayout->addWidget(delBtn);
        }

        m_propertiesLayout->addWidget(rowWidget);
    }

    // 3. Subtle "+ Add a property" footer row inside property table (matching Notion).
    if (!locked) {
        auto* addRowBtn = new QToolButton(m_propertiesContainer);
        addRowBtn->setText(tr("Add a property"));
        addRowBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Plus, np.textTertiary, 12));
        addRowBtn->setIconSize(QSize(12, 12));
        addRowBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        addRowBtn->setAutoRaise(true);
        addRowBtn->setCursor(Qt::PointingHandCursor);
        addRowBtn->setStyleSheet(QStringLiteral(
            "QToolButton { color: %1; font-size: 12px; padding: 3px 6px; border-radius: 4px; background: transparent; }"
            "QToolButton:hover { background-color: %2; color: %3; }")
                                     .arg(np.textTertiary.name(), np.subtleBg.name(), np.textSecondary.name()));
        connect(addRowBtn, &QToolButton::clicked, this, &PageHeaderWidget::onAddPropertyMenu);
        m_propertiesLayout->addWidget(addRowBtn, 0, Qt::AlignLeft);
    }

    m_propertiesContainer->show();
    m_bottomDivider->show();
}

void PageHeaderWidget::refreshBacklinksStripUi()
{
    while (QLayoutItem* item = m_backlinksListLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    if (m_backlinks.isEmpty()) {
        m_backlinksStrip->hide();
        const bool hasProps = !m_meta.tags.isEmpty() || !m_meta.properties.isEmpty();
        m_bottomDivider->setVisible(hasProps);
        return;
    }

    const NotionPalette np = NotionTheme::paletteFor(palette());
    const int count = static_cast<int>(m_backlinks.size());

    m_backlinksToggleBtn->setIcon(NotionIcons::icon(
        m_backlinksExpanded ? NotionIcons::Kind::ChevronDown : NotionIcons::Kind::BacklinkArrow,
        np.textTertiary,
        13));
    m_backlinksToggleBtn->setText(
        count == 1 ? tr("1 backlink") : tr("%1 backlinks").arg(count));
    m_backlinksToggleBtn->setStyleSheet(QStringLiteral(
        "QToolButton#InlineBacklinksToggle { color: %1; font-size: 12px; padding: 3px 7px; "
        "border-radius: 4px; background: transparent; }"
        "QToolButton#InlineBacklinksToggle:hover { background-color: %2; color: %3; }")
                                            .arg(np.textTertiary.name(), np.subtleBg.name(), np.textSecondary.name()));

    if (m_backlinksExpanded) {
        for (const VaultIndex::BacklinkItem& item : std::as_const(m_backlinks)) {
            auto* rowBtn = new QPushButton(m_backlinksListContainer);
            rowBtn->setFlat(true);
            rowBtn->setCursor(Qt::PointingHandCursor);
            rowBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Page, np.textSecondary, 14));
            rowBtn->setIconSize(QSize(14, 14));

            QString label = item.sourceTitle;
            if (!item.contextSnippet.trimmed().isEmpty()) {
                QString snippet = item.contextSnippet.trimmed();
                if (snippet.size() > 72) {
                    snippet = snippet.left(71) + QStringLiteral("…");
                }
                label.append(QStringLiteral("   —   %1").arg(snippet));
            }
            rowBtn->setText(label);
            rowBtn->setToolTip(item.sourceRelPath);
            rowBtn->setStyleSheet(QStringLiteral(
                "QPushButton { text-align: left; color: %1; background: transparent; border: none; "
                "border-radius: 5px; padding: 5px 8px; font-size: 12.5px; }"
                "QPushButton:hover { background-color: %2; }")
                                      .arg(np.textPrimary.name(), np.subtleBg.name()));

            const QString targetPath = item.sourceAbsPath;
            connect(rowBtn, &QPushButton::clicked, this, [this, targetPath]() {
                emit backlinkActivated(targetPath);
            });
            m_backlinksListLayout->addWidget(rowBtn);
        }
        m_backlinksListContainer->show();
    } else {
        m_backlinksListContainer->hide();
    }

    m_backlinksStrip->show();
    m_bottomDivider->show();
}

void PageHeaderWidget::applyPaletteStyles()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());

    setStyleSheet(QStringLiteral("#PageHeaderWidget { background-color: %1; }").arg(np.canvasBg.name()));

    m_addIconBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Smile, np.textTertiary, 13));
    m_addCoverBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Image, np.textTertiary, 13));
    m_addPropBtn->setIcon(NotionIcons::icon(NotionIcons::Kind::Property, np.textTertiary, 13));

    const QString subtleBtnCss = QStringLiteral(
        "QToolButton { color: %1; font-size: 12px; padding: 3px 7px; border-radius: 4px; background: transparent; }"
        "QToolButton:hover { background-color: %2; color: %3; }")
                                     .arg(np.textTertiary.name(), np.subtleBg.name(), np.textSecondary.name());
    m_addIconBtn->setStyleSheet(subtleBtnCss);
    m_addCoverBtn->setStyleSheet(subtleBtnCss);
    m_addPropBtn->setStyleSheet(subtleBtnCss);

    m_iconButton->setStyleSheet(QStringLiteral(
        "QToolButton#FloatingPageIcon { background: transparent; border: none; border-radius: 8px; padding: 0px; }"
        "QToolButton#FloatingPageIcon:hover { background-color: %1; }")
                                    .arg(np.isDark ? QStringLiteral("rgba(255,255,255,18)")
                                                   : QStringLiteral("rgba(55,53,47,12)")));

    m_titleEdit->setStyleSheet(
        QStringLiteral("QLineEdit { background: transparent; color: %1; padding: 2px 0px; }")
            .arg(np.textPrimary.name()));

    m_bottomDivider->setStyleSheet(
        QStringLiteral("QFrame { background-color: %1; border: none; }").arg(np.border.name()));
}
