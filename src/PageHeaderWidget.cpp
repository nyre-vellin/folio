#include "PageHeaderWidget.h"

#include "NotionTheme.h"
#include "UiUtils.h"

#include <QAction>
#include <QColor>
#include <QDialog>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLayoutItem>
#include <QLineEdit>
#include <QMenu>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QToolButton>
#include <QVBoxLayout>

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

} // namespace

PageHeaderWidget::PageHeaderWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("PageHeaderWidget"));
    setAttribute(Qt::WA_StyledBackground, true);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 1. Full-bleed edge-to-edge Notion Cover Banner (156px tall).
    m_coverBanner = new QFrame(this);
    m_coverBanner->setObjectName(QStringLiteral("PageCoverBanner"));
    m_coverBanner->setFixedHeight(156);
    m_coverBanner->hide();

    auto* coverLayout = new QVBoxLayout(m_coverBanner);
    coverLayout->setContentsMargins(16, 10, 16, 10);
    coverLayout->setSpacing(0);

    auto* coverControlsRow = new QHBoxLayout();
    coverControlsRow->setContentsMargins(0, 0, 0, 0);
    coverControlsRow->setSpacing(6);
    coverControlsRow->addStretch(1);

    m_changeCoverBtn = new QPushButton(tr("Change cover"), m_coverBanner);
    m_changeCoverBtn->setCursor(Qt::PointingHandCursor);
    m_changeCoverBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: rgba(25, 25, 25, 165); color: #F8FAFC; border: none; "
        "border-radius: 5px; padding: 4px 10px; font-size: 11px; font-weight: 500; }"
        "QPushButton:hover { background-color: rgba(25, 25, 25, 225); }"));
    connect(m_changeCoverBtn, &QPushButton::clicked, this, &PageHeaderWidget::onAddOrChangeCover);

    m_removeCoverBtn = new QPushButton(tr("Remove"), m_coverBanner);
    m_removeCoverBtn->setCursor(Qt::PointingHandCursor);
    m_removeCoverBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: rgba(25, 25, 25, 165); color: #F8FAFC; border: none; "
        "border-radius: 5px; padding: 4px 10px; font-size: 11px; font-weight: 500; }"
        "QPushButton:hover { background-color: rgba(224, 62, 62, 220); }"));
    connect(m_removeCoverBtn, &QPushButton::clicked, this, &PageHeaderWidget::onRemoveCover);

    coverControlsRow->addWidget(m_changeCoverBtn);
    coverControlsRow->addWidget(m_removeCoverBtn);
    coverLayout->addLayout(coverControlsRow);
    coverLayout->addStretch(1);

    m_coverImageLabel = new QLabel(m_coverBanner);
    m_coverImageLabel->setAlignment(Qt::AlignCenter);
    m_coverImageLabel->lower();
    m_coverImageLabel->hide();

    rootLayout->addWidget(m_coverBanner);

    // 2. Centered Notion Header Column aligned cleanly with the Markdown editor below it.
    m_contentCenterRow = new QHBoxLayout();
    m_contentCenterRow->setContentsMargins(16, 0, 16, 0);
    m_contentCenterRow->setSpacing(0);

    m_contentColumn = new QWidget(this);
    m_contentColumn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_contentColumn->setMaximumWidth(kCenteredColumnMaxWidth);

    auto* contentLayout = new QVBoxLayout(m_contentColumn);
    contentLayout->setContentsMargins(40, 22, 20, 8);
    contentLayout->setSpacing(6);

    // Quick-add action strip
    m_actionsRow = new QWidget(m_contentColumn);
    auto* actionsLayout = new QHBoxLayout(m_actionsRow);
    actionsLayout->setContentsMargins(0, 0, 0, 0);
    actionsLayout->setSpacing(4);

    auto makeSubtleBtn = [this](const QString& label) {
        auto* btn = new QToolButton(m_actionsRow);
        btn->setText(label);
        btn->setAutoRaise(true);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };

    m_addIconBtn = makeSubtleBtn(tr("Add icon"));
    m_addCoverBtn = makeSubtleBtn(tr("Add cover"));
    m_addTagBtn = makeSubtleBtn(tr("Add tag"));
    m_addPropBtn = makeSubtleBtn(tr("Add property"));

    connect(m_addIconBtn, &QToolButton::clicked, this, &PageHeaderWidget::onIconClicked);
    connect(m_addCoverBtn, &QToolButton::clicked, this, &PageHeaderWidget::onAddOrChangeCover);
    connect(m_addTagBtn, &QToolButton::clicked, this, &PageHeaderWidget::onAddTagClicked);
    connect(m_addPropBtn, &QToolButton::clicked, this, &PageHeaderWidget::onAddPropertyClicked);

    actionsLayout->addWidget(m_addIconBtn);
    actionsLayout->addWidget(m_addCoverBtn);
    actionsLayout->addWidget(m_addTagBtn);
    actionsLayout->addWidget(m_addPropBtn);
    actionsLayout->addStretch(1);
    contentLayout->addWidget(m_actionsRow);

    // Large Notion Emoji Icon + 26pt Bold Borderless Editable Title.
    auto* titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(0, 2, 0, 4);
    titleRow->setSpacing(10);

    m_iconButton = new QToolButton(m_contentColumn);
    m_iconButton->setAutoRaise(true);
    m_iconButton->setCursor(Qt::PointingHandCursor);
    m_iconButton->setToolTip(tr("Click to change or remove page icon"));
    QFont iconFont = m_iconButton->font();
    iconFont.setPointSize(30);
    m_iconButton->setFont(iconFont);
    m_iconButton->setFixedSize(52, 52);
    m_iconButton->hide();
    connect(m_iconButton, &QToolButton::clicked, this, &PageHeaderWidget::onIconClicked);
    titleRow->addWidget(m_iconButton, 0, Qt::AlignVCenter);

    m_titleEdit = new QLineEdit(m_contentColumn);
    m_titleEdit->setFrame(false);
    m_titleEdit->setPlaceholderText(tr("Untitled"));
    QFont titleFont(NotionTheme::preferredProseFontFamily());
    titleFont.setBold(true);
    titleFont.setPointSize(26);
    m_titleEdit->setFont(titleFont);
    connect(m_titleEdit, &QLineEdit::textEdited, this, &PageHeaderWidget::onTitleEdited);
    connect(m_titleEdit, &QLineEdit::returnPressed, this, &PageHeaderWidget::titleReturnPressed);
    titleRow->addWidget(m_titleEdit, 1);

    contentLayout->addLayout(titleRow);

    m_tagsRow = new QWidget(m_contentColumn);
    m_tagsLayout = new QHBoxLayout(m_tagsRow);
    m_tagsLayout->setContentsMargins(0, 2, 0, 2);
    m_tagsLayout->setSpacing(6);
    m_tagsRow->hide();
    contentLayout->addWidget(m_tagsRow);

    m_propertiesContainer = new QWidget(m_contentColumn);
    m_propertiesLayout = new QVBoxLayout(m_propertiesContainer);
    m_propertiesLayout->setContentsMargins(0, 2, 0, 4);
    m_propertiesLayout->setSpacing(3);
    m_propertiesContainer->hide();
    contentLayout->addWidget(m_propertiesContainer);

    m_bottomDivider = new QFrame(m_contentColumn);
    m_bottomDivider->setFrameShape(QFrame::HLine);
    m_bottomDivider->setFixedHeight(1);
    contentLayout->addSpacing(4);
    contentLayout->addWidget(m_bottomDivider);

    m_contentCenterRow->addStretch(1);
    m_contentCenterRow->addWidget(m_contentColumn, 1000);
    m_contentCenterRow->addStretch(1);
    rootLayout->addLayout(m_contentCenterRow);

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
}

void PageHeaderWidget::clear()
{
    m_suppressSignals = true;
    m_meta = PageMetadata{};
    m_fallbackTitle.clear();
    m_coverSourcePixmap = QPixmap{};
    refreshVisuals();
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
        refreshTagsUi();
        refreshPropertiesUi();
    }
}

void PageHeaderWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_coverImageLabel && m_coverImageLabel->isVisible() && m_coverBanner) {
        m_coverImageLabel->setGeometry(m_coverBanner->rect());
        updateCoverScaledPixmap();
    }
}

void PageHeaderWidget::onIconClicked()
{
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
}

void PageHeaderWidget::onAddOrChangeCover()
{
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
}

void PageHeaderWidget::onRemoveCover()
{
    if (m_meta.cover.isEmpty()) {
        return;
    }
    m_meta.cover.clear();
    m_coverSourcePixmap = QPixmap{};
    refreshVisuals();
    emit metadataChanged();
}

void PageHeaderWidget::onTitleEdited(const QString& text)
{
    if (m_suppressSignals) {
        return;
    }
    m_meta.title = text;
    emit metadataChanged();
}

void PageHeaderWidget::onAddTagClicked()
{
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
        refreshTagsUi();
        emit metadataChanged();
    }
}

void PageHeaderWidget::onAddPropertyClicked()
{
    bool okKey = false;
    const QString key = QInputDialog::getText(
        this,
        tr("Add Page Property"),
        tr("Property name (e.g. Status, Priority, Owner, Due):"),
        QLineEdit::Normal,
        QString{},
        &okKey);
    const QString cleanKey = key.trimmed();
    if (!okKey || cleanKey.isEmpty()) {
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
    refreshPropertiesUi();
    emit metadataChanged();
}

void PageHeaderWidget::refreshVisuals()
{
    refreshCoverBanner();

    const bool hasIcon = !m_meta.icon.trimmed().isEmpty();
    m_iconButton->setVisible(hasIcon);
    m_iconButton->setText(m_meta.icon.trimmed());
    m_addIconBtn->setVisible(!hasIcon);
    m_addCoverBtn->setVisible(m_meta.cover.trimmed().isEmpty());

    {
        const QSignalBlocker blocker(m_titleEdit);
        const QString displayedTitle = m_meta.title.trimmed().isEmpty() ? m_fallbackTitle : m_meta.title;
        m_titleEdit->setText(displayedTitle);
    }

    refreshTagsUi();
    refreshPropertiesUi();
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

void PageHeaderWidget::refreshTagsUi()
{
    while (QLayoutItem* item = m_tagsLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    if (m_meta.tags.isEmpty()) {
        m_tagsRow->hide();
        return;
    }

    const NotionPalette np = NotionTheme::paletteFor(palette());

    auto* label = new QLabel(tr("Tags"), m_tagsRow);
    label->setFixedWidth(124);
    label->setStyleSheet(QStringLiteral("color: %1; font-size: 12px;").arg(np.textSecondary.name()));
    m_tagsLayout->addWidget(label);

    for (qsizetype i = 0; i < m_meta.tags.size(); ++i) {
        const QString tag = m_meta.tags.at(i);
        const NotionTagColors pill = NotionTheme::tagColors(tag, np.isDark);
        auto* chipBtn = new QPushButton(QStringLiteral("%1  ×").arg(tag), m_tagsRow);
        chipBtn->setFlat(true);
        chipBtn->setCursor(Qt::PointingHandCursor);
        chipBtn->setToolTip(tr("Click to remove tag \"%1\"").arg(tag));
        chipBtn->setStyleSheet(
            QStringLiteral(
                "QPushButton { background-color: %1; color: %2; border: none; "
                "border-radius: 4px; padding: 2px 8px; font-size: 11px; font-weight: 500; }")
                .arg(pill.bg.name(), pill.fg.name()));
        connect(chipBtn, &QPushButton::clicked, this, [this, i]() {
            if (i >= 0 && i < m_meta.tags.size()) {
                m_meta.tags.removeAt(i);
                refreshTagsUi();
                emit metadataChanged();
            }
        });
        m_tagsLayout->addWidget(chipBtn);
    }

    m_tagsLayout->addStretch(1);
    m_tagsRow->show();
}

void PageHeaderWidget::refreshPropertiesUi()
{
    while (QLayoutItem* item = m_propertiesLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    if (m_meta.properties.isEmpty()) {
        m_propertiesContainer->hide();
        return;
    }

    const NotionPalette np = NotionTheme::paletteFor(palette());

    for (qsizetype i = 0; i < m_meta.properties.size(); ++i) {
        auto* rowWidget = new QWidget(m_propertiesContainer);
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        rowLayout->setSpacing(6);

        auto* keyLabel = new QLabel(m_meta.properties.at(i).key, rowWidget);
        keyLabel->setFixedWidth(124);
        keyLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 12px;").arg(np.textSecondary.name()));
        rowLayout->addWidget(keyLabel);

        auto* valueEdit = new QLineEdit(m_meta.properties.at(i).value, rowWidget);
        valueEdit->setFrame(false);
        valueEdit->setPlaceholderText(tr("Empty"));
        valueEdit->setStyleSheet(
            QStringLiteral(
                "QLineEdit { background: transparent; color: %1; padding: 3px 6px; border-radius: 4px; font-size: 12px; }"
                "QLineEdit:hover, QLineEdit:focus { background: %2; }")
                .arg(np.textPrimary.name(), np.subtleBg.name()));
        connect(valueEdit, &QLineEdit::textEdited, this, [this, i](const QString& newVal) {
            if (i >= 0 && i < m_meta.properties.size()) {
                m_meta.properties[i].value = newVal;
                emit metadataChanged();
            }
        });
        rowLayout->addWidget(valueEdit, 1);

        auto* delBtn = new QToolButton(rowWidget);
        delBtn->setText(QStringLiteral("×"));
        delBtn->setAutoRaise(true);
        delBtn->setFixedSize(22, 22);
        delBtn->setToolTip(tr("Remove property"));
        connect(delBtn, &QToolButton::clicked, this, [this, i]() {
            if (i >= 0 && i < m_meta.properties.size()) {
                m_meta.properties.removeAt(i);
                refreshPropertiesUi();
                emit metadataChanged();
            }
        });
        rowLayout->addWidget(delBtn);

        m_propertiesLayout->addWidget(rowWidget);
    }

    m_propertiesContainer->show();
}

void PageHeaderWidget::applyPaletteStyles()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());

    setStyleSheet(QStringLiteral("#PageHeaderWidget { background-color: %1; }").arg(np.canvasBg.name()));

    const QString subtleBtnCss = QStringLiteral(
        "QToolButton { color: %1; font-size: 11px; padding: 3px 7px; border-radius: 4px; background: transparent; }"
        "QToolButton:hover { background-color: %2; color: %3; }")
                                     .arg(np.textTertiary.name(), np.subtleBg.name(), np.textSecondary.name());
    m_addIconBtn->setStyleSheet(subtleBtnCss);
    m_addCoverBtn->setStyleSheet(subtleBtnCss);
    m_addTagBtn->setStyleSheet(subtleBtnCss);
    m_addPropBtn->setStyleSheet(subtleBtnCss);

    m_titleEdit->setStyleSheet(
        QStringLiteral("QLineEdit { background: transparent; color: %1; padding: 2px 0px; }")
            .arg(np.textPrimary.name()));

    m_bottomDivider->setStyleSheet(
        QStringLiteral("QFrame { background-color: %1; border: none; }").arg(np.border.name()));
}
