#include "PageOptionsPopover.h"

#include "NotionIcons.h"

#include <QAbstractButton>
#include <QApplication>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPoint>
#include <QPushButton>
#include <QRect>
#include <QScreen>
#include <QSignalBlocker>
#include <QSize>
#include <QSizePolicy>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>

class NotionToggleSwitch final : public QAbstractButton
{
public:
    explicit NotionToggleSwitch(QWidget* parent = nullptr)
        : QAbstractButton(parent)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(32, 18);
        setFocusPolicy(Qt::NoFocus);
    }

    QSize sizeHint() const override { return QSize(32, 18); }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        const NotionPalette np = NotionTheme::paletteFor(palette());

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF trackRect(0.5, 0.5, width() - 1.0, height() - 1.0);
        const qreal radius = trackRect.height() / 2.0;

        QColor trackColor;
        if (!isEnabled()) {
            trackColor = np.border;
        } else if (isChecked()) {
            trackColor = np.accent;
        } else {
            trackColor = np.isDark ? QColor(QStringLiteral("#4A4A48")) : QColor(QStringLiteral("#D3D1CB"));
        }

        p.setPen(Qt::NoPen);
        p.setBrush(trackColor);
        p.drawRoundedRect(trackRect, radius, radius);

        const qreal knobDiameter = height() - 4.0;
        const qreal knobX = isChecked() ? (width() - knobDiameter - 2.0) : 2.0;
        const QRectF knobRect(knobX, 2.0, knobDiameter, knobDiameter);
        p.setBrush(isEnabled() ? QColor(Qt::white) : np.elevatedBg);
        p.drawEllipse(knobRect);
    }
};

namespace {

QFrame* makeDivider(QWidget* parent)
{
    auto* line = new QFrame(parent);
    line->setObjectName(QStringLiteral("PopoverDivider"));
    line->setFrameShape(QFrame::HLine);
    line->setFixedHeight(1);
    return line;
}

class ClickableToggleRow final : public QFrame
{
public:
    ClickableToggleRow(const QString& labelText, NotionToggleSwitch* toggle, QWidget* parent)
        : QFrame(parent)
        , m_toggle(toggle)
    {
        setObjectName(QStringLiteral("PopoverToggleRow"));
        setCursor(Qt::PointingHandCursor);
        auto* row = new QHBoxLayout(this);
        row->setContentsMargins(8, 5, 8, 5);
        row->setSpacing(8);

        m_label = new QLabel(labelText, this);
        m_label->setObjectName(QStringLiteral("PopoverRowLabel"));
        row->addWidget(m_label, 1);
        row->addWidget(m_toggle, 0, Qt::AlignVCenter);
    }

protected:
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (m_toggle && m_toggle->isEnabled() && rect().contains(event->position().toPoint())) {
            m_toggle->click();
            event->accept();
            return;
        }
        QFrame::mouseReleaseEvent(event);
    }

private:
    QLabel* m_label{nullptr};
    NotionToggleSwitch* m_toggle{nullptr};
};

} // namespace

PageOptionsPopover::PageOptionsPopover(QWidget* parent)
    : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setObjectName(QStringLiteral("PageOptionsPopover"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(256);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(4);

    // 1. Style header + 3-button Font Family picker (Default / Serif / Mono)
    m_styleHeader = new QLabel(tr("STYLE"), this);
    m_styleHeader->setObjectName(QStringLiteral("PopoverSectionHeader"));
    root->addWidget(m_styleHeader);

    auto* fontRow = new QHBoxLayout();
    fontRow->setContentsMargins(0, 2, 0, 4);
    fontRow->setSpacing(6);

    auto makeFontCard = [this](const QString& label, const QString& family, NotionTheme::PageFontStyle style) {
        auto* btn = new QToolButton(this);
        btn->setObjectName(QStringLiteral("PopoverFontCard"));
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setFixedHeight(54);
        btn->setText(QStringLiteral("Ag\n%1").arg(label));

        QFont f(family);
        f.setPointSizeF(11.0);
        btn->setFont(f);

        connect(btn, &QToolButton::clicked, this, [this, style]() {
            if (m_suppressSignals) {
                return;
            }
            updateFontCardSelection(style);
            emit fontStyleSelected(style);
        });
        return btn;
    };

    m_fontDefaultBtn = makeFontCard(
        tr("Default"), NotionTheme::preferredProseFontFamily(), NotionTheme::PageFontStyle::Default);
    m_fontSerifBtn = makeFontCard(
        tr("Serif"), NotionTheme::preferredSerifFontFamily(), NotionTheme::PageFontStyle::Serif);
    m_fontMonoBtn = makeFontCard(
        tr("Mono"), NotionTheme::preferredMonoFontFamily(), NotionTheme::PageFontStyle::Mono);

    fontRow->addWidget(m_fontDefaultBtn, 1);
    fontRow->addWidget(m_fontSerifBtn, 1);
    fontRow->addWidget(m_fontMonoBtn, 1);
    root->addLayout(fontRow);

    // 2. Page typography & lock toggle switches
    m_smallTextToggle = new NotionToggleSwitch(this);
    m_smallTextRow = new ClickableToggleRow(tr("Small text"), m_smallTextToggle, this);
    connect(m_smallTextToggle, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_suppressSignals) {
            emit smallTextToggled(on);
        }
    });

    m_fullWidthToggle = new NotionToggleSwitch(this);
    m_fullWidthRow = new ClickableToggleRow(tr("Full width"), m_fullWidthToggle, this);
    connect(m_fullWidthToggle, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_suppressSignals) {
            emit fullWidthToggled(on);
        }
    });

    m_lockPageToggle = new NotionToggleSwitch(this);
    m_lockPageRow = new ClickableToggleRow(tr("Lock page"), m_lockPageToggle, this);
    connect(m_lockPageToggle, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_suppressSignals) {
            emit pageLockedToggled(on);
        }
    });

    root->addWidget(m_smallTextRow);
    root->addWidget(m_fullWidthRow);
    root->addWidget(m_lockPageRow);
    root->addWidget(makeDivider(this));

    // 3. View & workspace preferences
    m_previewToggle = new NotionToggleSwitch(this);
    m_previewRow = new ClickableToggleRow(tr("Split preview"), m_previewToggle, this);
    connect(m_previewToggle, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_suppressSignals) {
            emit previewToggled(on);
        }
    });

    m_backlinksToggle = new NotionToggleSwitch(this);
    m_backlinksRow = new ClickableToggleRow(tr("Backlinks sidebar"), m_backlinksToggle, this);
    connect(m_backlinksToggle, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_suppressSignals) {
            emit backlinksToggled(on);
        }
    });

    m_autoSaveToggle = new NotionToggleSwitch(this);
    m_autoSaveRow = new ClickableToggleRow(tr("Auto-save"), m_autoSaveToggle, this);
    connect(m_autoSaveToggle, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_suppressSignals) {
            emit autoSaveToggled(on);
        }
    });

    m_menuBarToggle = new NotionToggleSwitch(this);
    m_menuBarRow = new ClickableToggleRow(tr("Menu bar"), m_menuBarToggle, this);
    connect(m_menuBarToggle, &QAbstractButton::toggled, this, [this](bool on) {
        if (!m_suppressSignals) {
            emit menuBarToggled(on);
        }
    });

    root->addWidget(m_previewRow);
    root->addWidget(m_backlinksRow);
    root->addWidget(m_autoSaveRow);
    root->addWidget(m_menuBarRow);

    // Compact Appearance segmented control (System | Light | Dark)
    auto* appearanceRow = new QHBoxLayout();
    appearanceRow->setContentsMargins(8, 4, 8, 4);
    appearanceRow->setSpacing(4);

    auto* appLabel = new QLabel(tr("Theme"), this);
    appLabel->setObjectName(QStringLiteral("PopoverRowLabel"));
    appearanceRow->addWidget(appLabel, 1);

    auto makeThemeSeg = [this](const QString& text, NotionTheme::ThemeMode mode) {
        auto* btn = new QPushButton(text, this);
        btn->setObjectName(QStringLiteral("PopoverThemeSeg"));
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFlat(true);
        connect(btn, &QPushButton::clicked, this, [this, mode]() {
            if (m_suppressSignals) {
                return;
            }
            updateThemeSelection(mode);
            emit themeModeSelected(mode);
        });
        return btn;
    };

    m_themeSystemBtn = makeThemeSeg(tr("Auto"), NotionTheme::ThemeMode::System);
    m_themeLightBtn = makeThemeSeg(tr("Light"), NotionTheme::ThemeMode::Light);
    m_themeDarkBtn = makeThemeSeg(tr("Dark"), NotionTheme::ThemeMode::Dark);
    appearanceRow->addWidget(m_themeSystemBtn);
    appearanceRow->addWidget(m_themeLightBtn);
    appearanceRow->addWidget(m_themeDarkBtn);
    root->addLayout(appearanceRow);

    root->addWidget(makeDivider(this));

    // 4. Page & Workspace Actions
    auto makeActionBtn = [this](const QString& label, const QString& objName, auto signalFn) {
        auto* btn = new QPushButton(label, this);
        btn->setObjectName(objName);
        btn->setFlat(true);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QPushButton::clicked, this, [this, signalFn]() {
            hide();
            (this->*signalFn)();
        });
        return btn;
    };

    m_saveBtn = makeActionBtn(tr("Save changes"), QStringLiteral("PopoverActionBtn"), &PageOptionsPopover::saveRequested);
    m_duplicateBtn = makeActionBtn(tr("Duplicate"), QStringLiteral("PopoverActionBtn"), &PageOptionsPopover::duplicateRequested);
    m_exportHtmlBtn = makeActionBtn(tr("Export HTML…"), QStringLiteral("PopoverActionBtn"), &PageOptionsPopover::exportHtmlRequested);
    m_exportPdfBtn = makeActionBtn(tr("Export PDF…"), QStringLiteral("PopoverActionBtn"), &PageOptionsPopover::exportPdfRequested);
    m_trashBtn = makeActionBtn(tr("Move to Trash"), QStringLiteral("PopoverDangerBtn"), &PageOptionsPopover::moveToTrashRequested);
    m_openTrashBtn = makeActionBtn(tr("Open Trash…"), QStringLiteral("PopoverActionBtn"), &PageOptionsPopover::openTrashRequested);
    m_openVaultBtn = makeActionBtn(tr("Open Workspace Folder…"), QStringLiteral("PopoverActionBtn"), &PageOptionsPopover::openVaultRequested);

    root->addWidget(m_saveBtn);
    root->addWidget(m_duplicateBtn);
    root->addWidget(m_exportHtmlBtn);
    root->addWidget(m_exportPdfBtn);
    root->addWidget(m_trashBtn);
    root->addWidget(makeDivider(this));
    root->addWidget(m_openTrashBtn);
    root->addWidget(m_openVaultBtn);
    root->addWidget(makeDivider(this));

    // 5. Notion-authentic Footer Stats (Word count, read time, edited timestamp, local path)
    auto* footerLayout = new QVBoxLayout();
    footerLayout->setContentsMargins(8, 4, 8, 2);
    footerLayout->setSpacing(2);

    m_wordCountLabel = new QLabel(this);
    m_wordCountLabel->setObjectName(QStringLiteral("PopoverFooterLabel"));

    m_editedLabel = new QLabel(this);
    m_editedLabel->setObjectName(QStringLiteral("PopoverFooterLabel"));

    m_pathLabel = new QLabel(this);
    m_pathLabel->setObjectName(QStringLiteral("PopoverFooterMuted"));

    footerLayout->addWidget(m_wordCountLabel);
    footerLayout->addWidget(m_editedLabel);
    footerLayout->addWidget(m_pathLabel);
    root->addLayout(footerLayout);

    applyNotionStyle();
}

void PageOptionsPopover::setState(const State& state)
{
    m_suppressSignals = true;

    updateFontCardSelection(state.fontStyle);
    m_fontDefaultBtn->setEnabled(state.isMarkdownPage);
    m_fontSerifBtn->setEnabled(state.isMarkdownPage);
    m_fontMonoBtn->setEnabled(state.isMarkdownPage);

    m_smallTextToggle->setChecked(state.smallText);
    m_smallTextToggle->setEnabled(state.isMarkdownPage);

    m_fullWidthToggle->setChecked(state.fullWidth);
    m_fullWidthToggle->setEnabled(state.isMarkdownPage);

    m_lockPageToggle->setChecked(state.pageLocked);
    m_lockPageToggle->setEnabled(state.isMarkdownPage);

    m_previewToggle->setChecked(state.previewVisible);
    m_previewToggle->setEnabled(state.isMarkdownPage);

    m_backlinksToggle->setChecked(state.backlinksVisible);
    m_autoSaveToggle->setChecked(state.autoSaveEnabled);
    m_menuBarToggle->setChecked(state.menuBarVisible);
    updateThemeSelection(state.themeMode);

    m_saveBtn->setEnabled(state.canSave);
    m_duplicateBtn->setEnabled(state.hasDocument);
    m_exportHtmlBtn->setEnabled(state.isMarkdownPage);
    m_exportPdfBtn->setEnabled(state.isMarkdownPage);
    m_trashBtn->setEnabled(state.hasDocument && state.hasVault);
    m_openTrashBtn->setEnabled(state.hasVault);

    if (state.isMarkdownPage) {
        const int mins = std::max(1, static_cast<int>(std::ceil(static_cast<double>(state.wordCount) / 220.0)));
        m_wordCountLabel->setText(
            tr("Word count: %1 words · %2 min read")
                .arg(state.wordCount)
                .arg(state.wordCount == 0 ? 0 : mins));
        m_wordCountLabel->show();
    } else if (state.hasDocument && !state.sheetSummary.isEmpty()) {
        m_wordCountLabel->setText(state.sheetSummary);
        m_wordCountLabel->show();
    } else {
        m_wordCountLabel->setText(tr("Offline · Local Files"));
        m_wordCountLabel->show();
    }

    if (!state.lastEditedText.isEmpty()) {
        m_editedLabel->setText(state.lastEditedText);
        m_editedLabel->show();
    } else {
        m_editedLabel->hide();
    }

    if (!state.relativeFilePath.isEmpty()) {
        const QFontMetrics fm(m_pathLabel->font());
        m_pathLabel->setText(fm.elidedText(state.relativeFilePath, Qt::ElideMiddle, 224));
        m_pathLabel->setToolTip(state.fullFilePath.isEmpty() ? state.relativeFilePath : state.fullFilePath);
        m_pathLabel->show();
    } else {
        m_pathLabel->setText(tr("No page open"));
        m_pathLabel->setToolTip(QString{});
        m_pathLabel->show();
    }

    m_suppressSignals = false;
    adjustSize();
}

void PageOptionsPopover::popupBelow(QWidget* anchor)
{
    applyNotionStyle();
    adjustSize();

    QPoint pos(0, 0);
    if (anchor) {
        const QPoint bottomRight = anchor->mapToGlobal(QPoint(anchor->width(), anchor->height() + 6));
        pos = QPoint(bottomRight.x() - width(), bottomRight.y());

        if (QScreen* screen = QGuiApplication::screenAt(bottomRight)) {
            const QRect avail = screen->availableGeometry();
            if (pos.x() < avail.left() + 8) {
                pos.setX(avail.left() + 8);
            }
            if (pos.x() + width() > avail.right() - 8) {
                pos.setX(avail.right() - width() - 8);
            }
            if (pos.y() + height() > avail.bottom() - 8) {
                pos.setY(std::max(avail.top() + 8, anchor->mapToGlobal(QPoint(0, 0)).y() - height() - 6));
            }
        }
    }

    move(pos);
    show();
    raise();
}

void PageOptionsPopover::changeEvent(QEvent* event)
{
    if (m_inChangeEvent) {
        return;
    }
    m_inChangeEvent = true;
    struct Guard {
        bool& f;
        ~Guard() { f = false; }
    } guard{m_inChangeEvent};

    QFrame::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        applyNotionStyle();
    }
}

void PageOptionsPopover::updateFontCardSelection(NotionTheme::PageFontStyle style)
{
    m_fontStyle = style;
    const QSignalBlocker b1(m_fontDefaultBtn);
    const QSignalBlocker b2(m_fontSerifBtn);
    const QSignalBlocker b3(m_fontMonoBtn);
    m_fontDefaultBtn->setChecked(style == NotionTheme::PageFontStyle::Default);
    m_fontSerifBtn->setChecked(style == NotionTheme::PageFontStyle::Serif);
    m_fontMonoBtn->setChecked(style == NotionTheme::PageFontStyle::Mono);
}

void PageOptionsPopover::updateThemeSelection(NotionTheme::ThemeMode mode)
{
    m_themeMode = mode;
    const QSignalBlocker b1(m_themeSystemBtn);
    const QSignalBlocker b2(m_themeLightBtn);
    const QSignalBlocker b3(m_themeDarkBtn);
    m_themeSystemBtn->setChecked(mode == NotionTheme::ThemeMode::System);
    m_themeLightBtn->setChecked(mode == NotionTheme::ThemeMode::Light);
    m_themeDarkBtn->setChecked(mode == NotionTheme::ThemeMode::Dark);
}

void PageOptionsPopover::applyNotionStyle()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());

    setStyleSheet(QStringLiteral(
        "QFrame#PageOptionsPopover { background-color: %1; border: 1px solid %2; border-radius: 10px; }"
        "QFrame#PopoverDivider { background-color: %3; border: none; margin: 3px 2px; }"
        "QLabel#PopoverSectionHeader { color: %4; font-size: 10px; font-weight: 600; padding: 0px 6px; }"
        "QLabel#PopoverRowLabel { color: %5; font-size: 12.5px; }"
        "QFrame#PopoverToggleRow { border-radius: 5px; background: transparent; }"
        "QFrame#PopoverToggleRow:hover { background-color: %6; }"
        "QToolButton#PopoverFontCard { background: transparent; color: %5; border: 1px solid transparent; "
        "border-radius: 7px; padding: 5px 4px; }"
        "QToolButton#PopoverFontCard:hover { background-color: %6; }"
        "QToolButton#PopoverFontCard:checked { background-color: %7; color: %8; border: 1px solid %3; font-weight: 600; }"
        "QToolButton#PopoverFontCard:disabled { color: %4; }"
        "QPushButton#PopoverThemeSeg { background: transparent; color: %9; border: none; border-radius: 4px; "
        "padding: 3px 6px; font-size: 11px; }"
        "QPushButton#PopoverThemeSeg:hover { background-color: %6; color: %5; }"
        "QPushButton#PopoverThemeSeg:checked { background-color: %7; color: %5; font-weight: 600; }"
        "QPushButton#PopoverActionBtn { text-align: left; background: transparent; color: %5; border: none; "
        "border-radius: 5px; padding: 6px 8px; font-size: 12.5px; }"
        "QPushButton#PopoverActionBtn:hover { background-color: %6; }"
        "QPushButton#PopoverActionBtn:disabled { color: %4; }"
        "QPushButton#PopoverDangerBtn { text-align: left; background: transparent; color: %10; border: none; "
        "border-radius: 5px; padding: 6px 8px; font-size: 12.5px; }"
        "QPushButton#PopoverDangerBtn:hover { background-color: %6; }"
        "QPushButton#PopoverDangerBtn:disabled { color: %4; }"
        "QLabel#PopoverFooterLabel { color: %9; font-size: 11px; }"
        "QLabel#PopoverFooterMuted { color: %4; font-size: 10.5px; }")
                      .arg(np.elevatedBg.name(),
                           np.strongBorder.name(),
                           np.border.name(),
                           np.textTertiary.name(),
                           np.textPrimary.name(),
                           np.subtleBg.name(),
                           np.activeBg.name(),
                           np.accent.name(),
                           np.textSecondary.name(),
                           np.danger.name()));
}
