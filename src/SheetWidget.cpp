#include "SheetWidget.h"

#include "FormulaEvaluator.h"
#include "GalleryView.h"
#include "KanbanView.h"
#include "NotionIcons.h"
#include "NotionTheme.h"
#include "SheetCellDelegate.h"
#include "SheetIO.h"
#include "SheetModel.h"

#include <QAbstractItemView>
#include <QAction>
#include <QButtonGroup>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QEvent>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFont>
#include <QFontDatabase>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QItemSelection>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QTableView>
#include <QTimer>
#include <QUndoStack>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>

namespace {
constexpr int kExternalReloadDebounceMs = 350;
constexpr int kTableViewIndex = 0;
constexpr int kBoardViewIndex = 1;
constexpr int kGalleryViewIndex = 2;
} // namespace

SheetWidget::SheetWidget(QWidget* parent)
    : QWidget(parent)
{
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // Top row: Notion underline view tabs (Table | Board | Gallery) + Group By + inline Filter + blue "+ New".
    m_topBarContainer = new QFrame(this);
    m_topBarContainer->setObjectName(QStringLiteral("NotionDbTopBar"));
    m_topBarContainer->setAttribute(Qt::WA_StyledBackground, true);
    auto* topBarLayout = new QHBoxLayout(m_topBarContainer);
    topBarLayout->setContentsMargins(16, 4, 16, 0);
    topBarLayout->setSpacing(8);

    auto* tabsContainer = new QWidget(m_topBarContainer);
    auto* tabsLayout = new QHBoxLayout(tabsContainer);
    tabsLayout->setContentsMargins(0, 0, 0, 0);
    tabsLayout->setSpacing(2);

    m_tableModeButton = new QPushButton(tr("Table"), tabsContainer);
    m_tableModeButton->setObjectName(QStringLiteral("NotionDbTab"));
    m_tableModeButton->setCheckable(true);
    m_tableModeButton->setChecked(true);
    m_tableModeButton->setIconSize(QSize(14, 14));
    m_tableModeButton->setCursor(Qt::PointingHandCursor);
    m_tableModeButton->setToolTip(tr("Database table view (Ctrl+Shift+K)"));

    m_boardModeButton = new QPushButton(tr("Board"), tabsContainer);
    m_boardModeButton->setObjectName(QStringLiteral("NotionDbTab"));
    m_boardModeButton->setCheckable(true);
    m_boardModeButton->setIconSize(QSize(14, 14));
    m_boardModeButton->setCursor(Qt::PointingHandCursor);
    m_boardModeButton->setToolTip(tr("Kanban board view grouped by column (Ctrl+Shift+K)"));

    m_galleryModeButton = new QPushButton(tr("Gallery"), tabsContainer);
    m_galleryModeButton->setObjectName(QStringLiteral("NotionDbTab"));
    m_galleryModeButton->setCheckable(true);
    m_galleryModeButton->setIconSize(QSize(14, 14));
    m_galleryModeButton->setCursor(Qt::PointingHandCursor);
    m_galleryModeButton->setToolTip(tr("Gallery card grid view (Ctrl+Shift+K)"));

    m_viewModeGroup = new QButtonGroup(this);
    m_viewModeGroup->setExclusive(true);
    m_viewModeGroup->addButton(m_tableModeButton, kTableViewIndex);
    m_viewModeGroup->addButton(m_boardModeButton, kBoardViewIndex);
    m_viewModeGroup->addButton(m_galleryModeButton, kGalleryViewIndex);
    connect(m_viewModeGroup, &QButtonGroup::idClicked, this, &SheetWidget::onViewToggleClicked);

    tabsLayout->addWidget(m_tableModeButton);
    tabsLayout->addWidget(m_boardModeButton);
    tabsLayout->addWidget(m_galleryModeButton);
    topBarLayout->addWidget(tabsContainer);

    m_groupByLabel = new QLabel(tr("Group:"), m_topBarContainer);
    m_groupByCombo = new QComboBox(m_topBarContainer);
    m_groupByCombo->setMinimumWidth(124);
    m_groupByLabel->hide();
    m_groupByCombo->hide();
    connect(m_groupByCombo, &QComboBox::currentIndexChanged, this, &SheetWidget::onGroupByColumnChanged);

    topBarLayout->addWidget(m_groupByLabel);
    topBarLayout->addWidget(m_groupByCombo);
    topBarLayout->addStretch(1);

    m_filterInput = new QLineEdit(m_topBarContainer);
    m_filterInput->setObjectName(QStringLiteral("NotionDbFilter"));
    m_filterInput->setPlaceholderText(tr("Filter…"));
    m_filterInput->setClearButtonEnabled(true);
    m_filterInput->setMaximumWidth(220);
    m_filterInput->setMinimumWidth(140);
    m_filterSearchAction = m_filterInput->addAction(QIcon{}, QLineEdit::LeadingPosition);
    connect(m_filterInput, &QLineEdit::textChanged, this, &SheetWidget::onFilterTextChanged);
    topBarLayout->addWidget(m_filterInput);

    m_openLinkButton = new QPushButton(tr("Open Link"), m_topBarContainer);
    m_openLinkButton->setObjectName(QStringLiteral("NotionDbGhostBtn"));
    m_openLinkButton->setCursor(Qt::PointingHandCursor);
    m_openLinkButton->setEnabled(false);
    m_openLinkButton->setVisible(false);
    m_openLinkButton->setToolTip(tr("Open the [[wikilink]] in the selected cell (or Ctrl+Click cell)"));
    connect(m_openLinkButton, &QPushButton::clicked, this, &SheetWidget::onOpenLinkedNoteClicked);
    topBarLayout->addWidget(m_openLinkButton);

    m_openExternalButton = new QPushButton(tr("Calc"), m_topBarContainer);
    m_openExternalButton->setObjectName(QStringLiteral("NotionDbGhostBtn"));
    m_openExternalButton->setIconSize(QSize(14, 14));
    m_openExternalButton->setCursor(Qt::PointingHandCursor);
    m_openExternalButton->setToolTip(tr("Open this file in LibreOffice Calc or your default spreadsheet app"));
    connect(m_openExternalButton, &QPushButton::clicked, this, &SheetWidget::onOpenInExternalApp);
    topBarLayout->addWidget(m_openExternalButton);

    m_newItemButton = new QPushButton(tr("New"), m_topBarContainer);
    m_newItemButton->setObjectName(QStringLiteral("NotionDbNewBtn"));
    m_newItemButton->setIconSize(QSize(13, 13));
    m_newItemButton->setCursor(Qt::PointingHandCursor);
    m_newItemButton->setToolTip(tr("Add a new database item"));
    connect(m_newItemButton, &QPushButton::clicked, this, &SheetWidget::onNewDatabaseItem);
    topBarLayout->addWidget(m_newItemButton);

    rootLayout->addWidget(m_topBarContainer);

    // Second row (Table mode only): Slim coordinate badge + Formula bar + subtle row/column actions.
    m_formulaBarContainer = new QFrame(this);
    m_formulaBarContainer->setObjectName(QStringLiteral("NotionFormulaBar"));
    m_formulaBarContainer->setAttribute(Qt::WA_StyledBackground, true);
    auto* formulaLayout = new QHBoxLayout(m_formulaBarContainer);
    formulaLayout->setContentsMargins(16, 5, 16, 5);
    formulaLayout->setSpacing(6);

    m_coordLabel = new QLabel(QStringLiteral("A1"), m_formulaBarContainer);
    m_coordLabel->setObjectName(QStringLiteral("NotionCoordBadge"));
    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    monoFont.setBold(true);
    monoFont.setPointSizeF(9.5);
    m_coordLabel->setFont(monoFont);
    m_coordLabel->setAlignment(Qt::AlignCenter);
    m_coordLabel->setFixedWidth(48);
    formulaLayout->addWidget(m_coordLabel);

    m_formulaBar = new QLineEdit(m_formulaBarContainer);
    m_formulaBar->setObjectName(QStringLiteral("NotionFormulaInput"));
    m_formulaBar->setPlaceholderText(tr("Value or formula (e.g., =SUM(C2:C5), [ ], [[Page]])"));
    m_formulaBar->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    connect(m_formulaBar, &QLineEdit::returnPressed, this, &SheetWidget::onFormulaBarReturnPressed);
    formulaLayout->addWidget(m_formulaBar, 1);

    m_addRowButton = new QPushButton(tr("+ Row"), m_formulaBarContainer);
    m_removeRowButton = new QPushButton(tr("− Row"), m_formulaBarContainer);
    m_addColButton = new QPushButton(tr("+ Col"), m_formulaBarContainer);
    m_removeColButton = new QPushButton(tr("− Col"), m_formulaBarContainer);
    for (QPushButton* b : {m_addRowButton, m_removeRowButton, m_addColButton, m_removeColButton}) {
        b->setObjectName(QStringLiteral("NotionDbGhostBtn"));
        b->setCursor(Qt::PointingHandCursor);
    }

    connect(m_addRowButton, &QPushButton::clicked, this, &SheetWidget::onAddRow);
    connect(m_removeRowButton, &QPushButton::clicked, this, &SheetWidget::onRemoveRow);
    connect(m_addColButton, &QPushButton::clicked, this, &SheetWidget::onAddColumn);
    connect(m_removeColButton, &QPushButton::clicked, this, &SheetWidget::onRemoveColumn);

    formulaLayout->addWidget(m_addRowButton);
    formulaLayout->addWidget(m_removeRowButton);
    formulaLayout->addWidget(m_addColButton);
    formulaLayout->addWidget(m_removeColButton);

    rootLayout->addWidget(m_formulaBarContainer);

    // Model, Proxy, Delegate, QTableView, and KanbanView inside an internal QStackedWidget.
    m_model = new SheetModel(this);
    connect(m_model, &SheetModel::modifiedChanged, this, &SheetWidget::modifiedChanged);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &SheetWidget::onModelDataChanged);
    connect(m_model->undoStack(), &QUndoStack::canUndoChanged, this, &SheetWidget::undoAvailabilityChanged);
    connect(m_model->undoStack(), &QUndoStack::canRedoChanged, this, &SheetWidget::undoAvailabilityChanged);

    m_proxyModel = new QSortFilterProxyModel(this);
    m_proxyModel->setSourceModel(m_model);
    m_proxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxyModel->setFilterKeyColumn(-1);
    m_proxyModel->setFilterRole(Qt::DisplayRole);
    m_proxyModel->setSortRole(SheetModel::SortValueRole);
    m_proxyModel->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_proxyModel->setDynamicSortFilter(true);

    m_delegate = new SheetCellDelegate(this);
    connect(m_delegate, &SheetCellDelegate::wikilinkActivated, this, &SheetWidget::wikilinkActivated);

    m_viewStack = new QStackedWidget(this);

    m_tableView = new QTableView(m_viewStack);
    m_tableView->setModel(m_proxyModel);
    m_tableView->setItemDelegate(m_delegate);
    m_tableView->setFrameShape(QFrame::NoFrame);
    m_tableView->setAlternatingRowColors(true);
    m_tableView->setSortingEnabled(true);
    m_tableView->setSelectionBehavior(QAbstractItemView::SelectItems);
    m_tableView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tableView->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tableView->horizontalHeader()->setDefaultSectionSize(140);
    m_tableView->horizontalHeader()->setMinimumSectionSize(56);
    m_tableView->horizontalHeader()->setStretchLastSection(false);
    m_tableView->verticalHeader()->setDefaultSectionSize(28);
    m_tableView->installEventFilter(this);

    connect(m_tableView->selectionModel(),
            &QItemSelectionModel::currentChanged,
            this,
            &SheetWidget::onCurrentCellChanged);
    connect(m_tableView->selectionModel(),
            &QItemSelectionModel::selectionChanged,
            this,
            &SheetWidget::onSelectionChanged);
    connect(m_tableView,
            &QTableView::customContextMenuRequested,
            this,
            &SheetWidget::onTableContextMenuRequested);

    m_kanbanView = new KanbanView(m_model, m_viewStack);
    connect(m_kanbanView, &KanbanView::wikilinkActivated, this, &SheetWidget::wikilinkActivated);
    connect(m_kanbanView, &KanbanView::columnsSchemaChanged, this, [this]() {
        refreshGroupByCombo(false);
    });

    m_galleryView = new GalleryView(m_model, m_viewStack);
    connect(m_galleryView, &GalleryView::wikilinkActivated, this, &SheetWidget::wikilinkActivated);

    m_viewStack->addWidget(m_tableView);   // index 0
    m_viewStack->addWidget(m_kanbanView);  // index 1
    m_viewStack->addWidget(m_galleryView); // index 2
    m_viewStack->setCurrentIndex(kTableViewIndex);

    rootLayout->addWidget(m_viewStack, 1);
    setFocusProxy(m_tableView);

    // Watch active sheet file for external edits (e.g., LibreOffice Calc).
    m_fileWatcher = new QFileSystemWatcher(this);
    connect(m_fileWatcher, &QFileSystemWatcher::fileChanged, this, &SheetWidget::onWatchedFileChanged);

    m_externalChangeTimer = new QTimer(this);
    m_externalChangeTimer->setSingleShot(true);
    m_externalChangeTimer->setInterval(kExternalReloadDebounceMs);
    connect(m_externalChangeTimer, &QTimer::timeout, this, &SheetWidget::handleExternalFileChange);

    applyNotionStyles();
}

bool SheetWidget::loadFile(const QString& filePath, QString* errorOut)
{
    SheetData loaded;
    if (!SheetIO::loadSheet(filePath, loaded, errorOut)) {
        return false;
    }

    m_externalChangeTimer->stop();
    m_filePath = QFileInfo(filePath).canonicalFilePath();
    m_lastKnownMtimeMs = QFileInfo(m_filePath).lastModified().toMSecsSinceEpoch();

    {
        const QSignalBlocker filterBlocker(m_filterInput);
        m_filterInput->clear();
    }
    m_proxyModel->setFilterFixedString(QString{});
    m_kanbanView->setFilterText(QString{});
    m_galleryView->setFilterText(QString{});

    // Reset to original file order on load; user can click any column header to sort.
    m_proxyModel->sort(-1);
    m_tableView->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);

    m_model->loadFromSheetData(loaded);
    refreshGroupByCombo(true);
    updateWatchedSheetFile(m_filePath);

    if (m_proxyModel->rowCount() > 0 && m_proxyModel->columnCount() > 0) {
        const QModelIndex topLeft = m_proxyModel->index(0, 0);
        m_tableView->setCurrentIndex(topLeft);
    }

    syncFormulaBarFromCurrentCell();
    emit activeCellChanged(activeCellSummary());
    emit undoAvailabilityChanged();
    return true;
}

bool SheetWidget::saveFile(QString* errorOut)
{
    if (m_filePath.isEmpty()) {
        return false;
    }

    // Commit any in-progress formula bar edit before writing to disk.
    if (m_formulaBar->hasFocus()) {
        const QModelIndex src = currentSourceIndex();
        if (src.isValid()) {
            m_model->setData(src, m_formulaBar->text(), Qt::EditRole);
        }
    }

    // Pause watcher during our own atomic write so we do not trigger a false reload prompt.
    m_externalChangeTimer->stop();
    if (!m_fileWatcher->files().isEmpty()) {
        m_fileWatcher->removePaths(m_fileWatcher->files());
    }

    const SheetData snapshot = m_model->toSheetData();
    const bool ok = SheetIO::saveSheet(m_filePath, snapshot, errorOut);

    if (ok) {
        m_lastKnownMtimeMs = QFileInfo(m_filePath).lastModified().toMSecsSinceEpoch();
        m_model->markClean();
    }

    updateWatchedSheetFile(m_filePath);
    return ok;
}

void SheetWidget::clear()
{
    m_externalChangeTimer->stop();
    if (!m_fileWatcher->files().isEmpty()) {
        m_fileWatcher->removePaths(m_fileWatcher->files());
    }
    m_filePath.clear();
    m_lastKnownMtimeMs = 0;
    setViewMode(ViewMode::Table);
    m_model->clear();
    {
        const QSignalBlocker formulaBlocker(m_formulaBar);
        m_formulaBar->clear();
    }
    {
        const QSignalBlocker filterBlocker(m_filterInput);
        m_filterInput->clear();
    }
    m_proxyModel->setFilterFixedString(QString{});
    m_kanbanView->setFilterText(QString{});
    m_galleryView->setFilterText(QString{});
    m_groupByCombo->clear();
    m_coordLabel->setText(QStringLiteral("--"));
    m_openLinkButton->setEnabled(false);
    emit undoAvailabilityChanged();
}

void SheetWidget::undo()
{
    if (m_model->undoStack()->canUndo()) {
        m_model->undoStack()->undo();
        syncFormulaBarFromCurrentCell();
        emit activeCellChanged(activeCellSummary());
    }
}

void SheetWidget::redo()
{
    if (m_model->undoStack()->canRedo()) {
        m_model->undoStack()->redo();
        syncFormulaBarFromCurrentCell();
        emit activeCellChanged(activeCellSummary());
    }
}

bool SheetWidget::canUndo() const
{
    return m_model->undoStack()->canUndo();
}

bool SheetWidget::canRedo() const
{
    return m_model->undoStack()->canRedo();
}

QUndoStack* SheetWidget::undoStack() const noexcept
{
    return m_model->undoStack();
}

void SheetWidget::setViewMode(ViewMode mode)
{
    const int targetIndex = static_cast<int>(mode);
    const bool boardActive = (mode == ViewMode::Board);
    const bool galleryActive = (mode == ViewMode::Gallery);
    const bool tableActive = (mode == ViewMode::Table);

    if (m_viewStack->currentIndex() == targetIndex
        && m_kanbanView->isBoardActive() == boardActive
        && m_galleryView->isGalleryActive() == galleryActive) {
        return;
    }

    {
        const QSignalBlocker b1(m_tableModeButton);
        const QSignalBlocker b2(m_boardModeButton);
        const QSignalBlocker b3(m_galleryModeButton);
        m_tableModeButton->setChecked(tableActive);
        m_boardModeButton->setChecked(boardActive);
        m_galleryModeButton->setChecked(galleryActive);
    }

    m_groupByLabel->setVisible(boardActive);
    m_groupByCombo->setVisible(boardActive);
    m_formulaBarContainer->setVisible(tableActive);
    if (!tableActive) {
        m_openLinkButton->setVisible(false);
    }

    m_kanbanView->setBoardActive(boardActive);
    m_galleryView->setGalleryActive(galleryActive);

    if (boardActive) {
        refreshGroupByCombo(m_groupByCombo->count() == 0);
        m_viewStack->setCurrentIndex(kBoardViewIndex);
        setFocusProxy(m_kanbanView);
    } else if (galleryActive) {
        m_viewStack->setCurrentIndex(kGalleryViewIndex);
        setFocusProxy(m_galleryView);
    } else {
        m_viewStack->setCurrentIndex(kTableViewIndex);
        setFocusProxy(m_tableView);
        syncFormulaBarFromCurrentCell();
    }

    emit activeCellChanged(activeCellSummary());
    emit viewModeChanged(boardActive);
}

SheetWidget::ViewMode SheetWidget::viewMode() const noexcept
{
    const int idx = m_viewStack->currentIndex();
    if (idx == kBoardViewIndex) {
        return ViewMode::Board;
    }
    if (idx == kGalleryViewIndex) {
        return ViewMode::Gallery;
    }
    return ViewMode::Table;
}

void SheetWidget::setBoardViewActive(bool boardActive)
{
    setViewMode(boardActive ? ViewMode::Board : ViewMode::Table);
}

void SheetWidget::toggleViewMode()
{
    switch (viewMode()) {
    case ViewMode::Table:
        setViewMode(ViewMode::Board);
        break;
    case ViewMode::Board:
        setViewMode(ViewMode::Gallery);
        break;
    case ViewMode::Gallery:
        setViewMode(ViewMode::Table);
        break;
    }
}

bool SheetWidget::isBoardViewActive() const noexcept
{
    return m_viewStack->currentIndex() == kBoardViewIndex;
}

QString SheetWidget::currentFilePath() const noexcept
{
    return m_filePath;
}

bool SheetWidget::isModified() const noexcept
{
    return m_model->isModified();
}

QString SheetWidget::activeCellSummary() const
{
    if (viewMode() == ViewMode::Board) {
        const int cardCount = std::max(0, m_model->rowCount() - 1);
        return tr("Board  ·  %1 items × %2 props").arg(cardCount).arg(m_model->columnCount());
    }
    if (viewMode() == ViewMode::Gallery) {
        const int cardCount = std::max(0, m_model->rowCount() - 1);
        return tr("Gallery  ·  %1 items × %2 props").arg(cardCount).arg(m_model->columnCount());
    }

    const QModelIndex src = currentSourceIndex();
    const QString coord = src.isValid()
        ? FormulaEvaluator::cellCoordinate(src.row(), src.column())
        : QStringLiteral("--");

    QString summary = tr("Cell %1  ·  %2 rows × %3 cols")
                          .arg(coord)
                          .arg(m_model->rowCount())
                          .arg(m_model->columnCount());

    if (const QItemSelectionModel* selModel = m_tableView->selectionModel()) {
        const QModelIndexList selectedProxy = selModel->selectedIndexes();
        if (selectedProxy.size() >= 2) {
            QModelIndexList sourceIndexes;
            sourceIndexes.reserve(selectedProxy.size());
            for (const QModelIndex& proxyIdx : selectedProxy) {
                sourceIndexes.append(m_proxyModel->mapToSource(proxyIdx));
            }
            const SheetModel::NumericSelectionStats stats = m_model->computeNumericStats(sourceIndexes);
            if (stats.numericCount >= 2) {
                summary.append(
                    tr("  ·  Sum: %1  ·  Avg: %2")
                        .arg(FormulaEvaluator::formatNumber(stats.sum),
                             FormulaEvaluator::formatNumber(stats.avg)));
            }
        }
    }

    return summary;
}

bool SheetWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_tableView && event->type() == QEvent::KeyPress) {
        const auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->matches(QKeySequence::Copy)) {
            copySelectionToClipboard();
            return true;
        }
        if (keyEvent->matches(QKeySequence::Paste)) {
            pasteClipboardAtCurrentCell();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Delete || keyEvent->key() == Qt::Key_Backspace) {
            if (!m_tableView->viewport()->isAncestorOf(m_tableView->focusWidget())) {
                deleteSelectedCells();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SheetWidget::changeEvent(QEvent* event)
{
    static const void* inCall = nullptr;
    if (inCall == this) return;
    struct Guard { const void*& p; const void* prev; ~Guard() { p = prev; } } guard{inCall, inCall};
    inCall = this;

    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) {
        applyNotionStyles();
    }
}

void SheetWidget::onCurrentCellChanged(const QModelIndex& current, const QModelIndex& previous)
{
    Q_UNUSED(current);
    Q_UNUSED(previous);
    syncFormulaBarFromCurrentCell();
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::onSelectionChanged(const QItemSelection& selected, const QItemSelection& deselected)
{
    Q_UNUSED(selected);
    Q_UNUSED(deselected);
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::onModelDataChanged()
{
    syncFormulaBarFromCurrentCell();
    refreshGroupByCombo(false);
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::onFormulaBarReturnPressed()
{
    const QModelIndex src = currentSourceIndex();
    if (!src.isValid()) {
        return;
    }

    m_model->setData(src, m_formulaBar->text(), Qt::EditRole);
    m_tableView->setFocus();
}

void SheetWidget::onFilterTextChanged(const QString& text)
{
    m_proxyModel->setFilterFixedString(text);
    m_kanbanView->setFilterText(text);
    m_galleryView->setFilterText(text);
}

void SheetWidget::onViewToggleClicked(int id)
{
    if (id == kBoardViewIndex) {
        setViewMode(ViewMode::Board);
    } else if (id == kGalleryViewIndex) {
        setViewMode(ViewMode::Gallery);
    } else {
        setViewMode(ViewMode::Table);
    }
}

void SheetWidget::onGroupByColumnChanged(int index)
{
    if (index >= 0) {
        m_kanbanView->setGroupColumn(index);
    }
}

void SheetWidget::refreshGroupByCombo(bool autoSelectRecommended)
{
    const QStringList names = m_kanbanView->headerColumnNames();
    const int prevSelection = autoSelectRecommended ? m_kanbanView->recommendedGroupColumn() : m_kanbanView->groupColumn();

    const QSignalBlocker blocker(m_groupByCombo);
    m_groupByCombo->clear();
    for (int i = 0; i < names.size(); ++i) {
        m_groupByCombo->addItem(names.at(i), i);
    }

    if (!names.isEmpty()) {
        int chosen = prevSelection;
        if (chosen < 0 || chosen >= names.size()) {
            chosen = m_kanbanView->recommendedGroupColumn();
        }
        chosen = std::clamp(chosen, 0, static_cast<int>(names.size()) - 1);
        m_groupByCombo->setCurrentIndex(chosen);
        m_kanbanView->setGroupColumn(chosen);
    }
}

void SheetWidget::onAddRow()
{
    const QModelIndex src = currentSourceIndex();
    if (src.isValid()) {
        m_model->insertRowAt(src.row() + 1);
    } else {
        m_model->appendRow();
    }
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::onNewDatabaseItem()
{
    if (!m_model || m_model->columnCount() <= 0) {
        return;
    }

    if (viewMode() == ViewMode::Table) {
        onAddRow();
        return;
    }

    bool ok = false;
    const QString title = QInputDialog::getText(
        this,
        tr("New Database Item"),
        tr("Item title:"),
        QLineEdit::Normal,
        QString{},
        &ok);
    if (!ok || title.trimmed().isEmpty()) {
        return;
    }

    QVector<QString> newRow(m_model->columnCount());
    newRow[0] = title.trimmed();
    m_model->appendRowWithValues(newRow, tr("Add Database Item"));
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::onRemoveRow()
{
    const QModelIndex src = currentSourceIndex();
    const int targetRow = src.isValid() ? src.row() : (m_model->rowCount() - 1);
    m_model->removeRowAt(targetRow);
    syncFormulaBarFromCurrentCell();
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::onAddColumn()
{
    const QModelIndex src = currentSourceIndex();
    if (src.isValid()) {
        m_model->insertColumnAt(src.column() + 1);
    } else {
        m_model->appendColumn();
    }
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::onRemoveColumn()
{
    const QModelIndex src = currentSourceIndex();
    const int targetCol = src.isValid() ? src.column() : (m_model->columnCount() - 1);
    m_model->removeColumnAt(targetCol);
    syncFormulaBarFromCurrentCell();
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::onOpenLinkedNoteClicked()
{
    const QModelIndex src = currentSourceIndex();
    if (!src.isValid()) {
        return;
    }

    const QString target = m_model->data(src, SheetModel::WikilinkTargetRole).toString();
    if (!target.isEmpty()) {
        emit wikilinkActivated(target);
    }
}

void SheetWidget::onOpenInExternalApp()
{
    if (m_filePath.isEmpty()) {
        return;
    }

    if (m_model->isModified()) {
        const QMessageBox::StandardButton choice = QMessageBox::question(
            this,
            tr("Save Before Opening Externally"),
            tr("This sheet has unsaved changes. Save before launching the external spreadsheet app?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);

        if (choice == QMessageBox::Cancel) {
            return;
        }
        if (choice == QMessageBox::Save) {
            QString err;
            if (!saveFile(&err)) {
                QMessageBox::critical(this, tr("Save Failed"), err);
                return;
            }
        }
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(m_filePath));
}

void SheetWidget::onTableContextMenuRequested(const QPoint& pos)
{
    const QModelIndex proxyIdx = m_tableView->indexAt(pos);
    if (proxyIdx.isValid()) {
        m_tableView->setCurrentIndex(proxyIdx);
    }

    const QModelIndex src = currentSourceIndex();
    const QString linkTarget = src.isValid()
        ? m_model->data(src, SheetModel::WikilinkTargetRole).toString()
        : QString{};

    QMenu menu(this);

    if (!linkTarget.isEmpty()) {
        QAction* openLinkAction = menu.addAction(tr("Open Linked Note \"%1\"").arg(linkTarget));
        connect(openLinkAction, &QAction::triggered, this, &SheetWidget::onOpenLinkedNoteClicked);
        menu.addSeparator();
    }

    QAction* undoAction = menu.addAction(tr("Undo"));
    undoAction->setEnabled(canUndo());
    QAction* redoAction = menu.addAction(tr("Redo"));
    redoAction->setEnabled(canRedo());
    connect(undoAction, &QAction::triggered, this, &SheetWidget::undo);
    connect(redoAction, &QAction::triggered, this, &SheetWidget::redo);
    menu.addSeparator();

    QAction* copyAction = menu.addAction(tr("Copy (TSV)"));
    QAction* pasteAction = menu.addAction(tr("Paste (TSV)"));
    QAction* clearAction = menu.addAction(tr("Clear Selected Cells"));
    connect(copyAction, &QAction::triggered, this, &SheetWidget::copySelectionToClipboard);
    connect(pasteAction, &QAction::triggered, this, &SheetWidget::pasteClipboardAtCurrentCell);
    connect(clearAction, &QAction::triggered, this, &SheetWidget::deleteSelectedCells);

    menu.addSeparator();
    QAction* insertRowAction = menu.addAction(tr("Insert Row Below"));
    QAction* deleteRowAction = menu.addAction(tr("Remove Current Row"));
    QAction* insertColAction = menu.addAction(tr("Insert Column Right"));
    QAction* deleteColAction = menu.addAction(tr("Remove Current Column"));

    connect(insertRowAction, &QAction::triggered, this, &SheetWidget::onAddRow);
    connect(deleteRowAction, &QAction::triggered, this, &SheetWidget::onRemoveRow);
    connect(insertColAction, &QAction::triggered, this, &SheetWidget::onAddColumn);
    connect(deleteColAction, &QAction::triggered, this, &SheetWidget::onRemoveColumn);

    menu.exec(m_tableView->viewport()->mapToGlobal(pos));
}

void SheetWidget::onWatchedFileChanged(const QString& path)
{
    Q_UNUSED(path);
    if (m_filePath.isEmpty()) {
        return;
    }
    m_externalChangeTimer->start();
}

void SheetWidget::handleExternalFileChange()
{
    if (m_filePath.isEmpty() || m_promptingReload) {
        return;
    }

    const QFileInfo info(m_filePath);
    if (!info.exists()) {
        return;
    }

    // Re-register watch in case an external editor (e.g., LibreOffice Calc) replaced the inode via rename.
    updateWatchedSheetFile(m_filePath);

    const qint64 diskMtime = info.lastModified().toMSecsSinceEpoch();
    if (diskMtime == m_lastKnownMtimeMs) {
        return;
    }

    m_promptingReload = true;
    const QString message = m_model->isModified()
        ? tr("\"%1\" was modified externally (for example in LibreOffice Calc).\n"
             "Reload from disk and discard your unsaved in-app edits?")
              .arg(info.fileName())
        : tr("\"%1\" was modified externally on disk.\nReload the updated sheet now?")
              .arg(info.fileName());

    const QMessageBox::StandardButton choice = QMessageBox::question(
        this,
        tr("Sheet Modified Externally"),
        message,
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::Yes);
    m_promptingReload = false;

    if (choice == QMessageBox::Yes) {
        QString err;
        if (loadFile(m_filePath, &err)) {
            emit fileReloadedFromDisk(m_filePath);
        } else {
            QMessageBox::critical(this, tr("Reload Failed"), err);
        }
    } else {
        // Acknowledge this disk version so we do not re-prompt until another external write happens.
        m_lastKnownMtimeMs = diskMtime;
    }
}

void SheetWidget::copySelectionToClipboard()
{
    const QModelIndexList selectedProxy = m_tableView->selectionModel()->selectedIndexes();
    if (selectedProxy.isEmpty()) {
        return;
    }

    QModelIndexList sourceIndexes;
    sourceIndexes.reserve(selectedProxy.size());
    for (const QModelIndex& proxyIdx : selectedProxy) {
        sourceIndexes.append(m_proxyModel->mapToSource(proxyIdx));
    }

    const QString tsv = m_model->exportSelectionToTsv(sourceIndexes);
    if (!tsv.isEmpty()) {
        if (QClipboard* clipboard = QGuiApplication::clipboard()) {
            clipboard->setText(tsv);
        }
    }
}

void SheetWidget::pasteClipboardAtCurrentCell()
{
    const QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard) {
        return;
    }

    const QString text = clipboard->text();
    if (text.isEmpty()) {
        return;
    }

    const QModelIndex src = currentSourceIndex();
    const int startRow = src.isValid() ? src.row() : 0;
    const int startCol = src.isValid() ? src.column() : 0;

    m_model->pasteTsvAt(startRow, startCol, text);
    syncFormulaBarFromCurrentCell();
    emit activeCellChanged(activeCellSummary());
}

void SheetWidget::deleteSelectedCells()
{
    const QModelIndexList selectedProxy = m_tableView->selectionModel()->selectedIndexes();
    if (selectedProxy.isEmpty()) {
        return;
    }

    QModelIndexList sourceIndexes;
    sourceIndexes.reserve(selectedProxy.size());
    for (const QModelIndex& proxyIdx : selectedProxy) {
        sourceIndexes.append(m_proxyModel->mapToSource(proxyIdx));
    }

    m_model->clearCells(sourceIndexes);
    syncFormulaBarFromCurrentCell();
}

void SheetWidget::syncFormulaBarFromCurrentCell()
{
    const QModelIndex src = currentSourceIndex();
    if (!src.isValid()) {
        m_coordLabel->setText(QStringLiteral("--"));
        if (!m_formulaBar->hasFocus()) {
            const QSignalBlocker blocker(m_formulaBar);
            m_formulaBar->clear();
        }
        m_openLinkButton->setEnabled(false);
        m_openLinkButton->setVisible(false);
        return;
    }

    m_coordLabel->setText(FormulaEvaluator::cellCoordinate(src.row(), src.column()));
    if (!m_formulaBar->hasFocus()) {
        const QSignalBlocker blocker(m_formulaBar);
        m_formulaBar->setText(m_model->rawValue(src.row(), src.column()));
    }

    const QString target = m_model->data(src, SheetModel::WikilinkTargetRole).toString();
    const bool hasLink = !target.isEmpty();
    m_openLinkButton->setEnabled(hasLink);
    m_openLinkButton->setVisible(hasLink && viewMode() == ViewMode::Table);
}

void SheetWidget::updateWatchedSheetFile(const QString& filePath)
{
    if (!m_fileWatcher->files().isEmpty()) {
        m_fileWatcher->removePaths(m_fileWatcher->files());
    }
    if (!filePath.isEmpty() && QFileInfo::exists(filePath)) {
        m_fileWatcher->addPath(filePath);
    }
}

void SheetWidget::applyNotionStyles()
{
    const NotionPalette np = NotionTheme::paletteFor(palette());

    if (m_topBarContainer) {
        m_topBarContainer->setStyleSheet(QStringLiteral(
            "#NotionDbTopBar { background-color: %1; border-bottom: 1px solid %2; }"
            "QPushButton#NotionDbTab { background: transparent; color: %3; border: none; "
            "border-bottom: 2px solid transparent; border-radius: 0px; padding: 7px 10px 7px 8px; "
            "font-size: 13px; font-weight: 500; }"
            "QPushButton#NotionDbTab:hover { color: %4; background-color: %5; "
            "border-top-left-radius: 5px; border-top-right-radius: 5px; }"
            "QPushButton#NotionDbTab:checked { color: %4; font-weight: 600; "
            "border-bottom: 2px solid %4; }"
            "QPushButton#NotionDbGhostBtn { background: transparent; color: %3; border: none; "
            "border-radius: 5px; padding: 4px 8px; font-size: 12.5px; }"
            "QPushButton#NotionDbGhostBtn:hover { background-color: %5; color: %4; }"
            "QPushButton#NotionDbNewBtn { background-color: %6; color: #FFFFFF; border: none; "
            "border-radius: 5px; padding: 5px 11px; font-size: 12.5px; font-weight: 600; margin-bottom: 4px; }"
            "QPushButton#NotionDbNewBtn:hover { background-color: %7; }"
            "QLineEdit#NotionDbFilter { background-color: transparent; color: %4; "
            "border: 1px solid transparent; border-radius: 5px; padding: 3px 6px; font-size: 12.5px; margin-bottom: 4px; }"
            "QLineEdit#NotionDbFilter:hover { background-color: %5; }"
            "QLineEdit#NotionDbFilter:focus { background-color: %1; border: 1px solid %8; }"
            "QLabel { color: %3; font-size: 12.5px; }")
                                             .arg(np.canvasBg.name(),
                                                  np.border.name(),
                                                  np.textSecondary.name(),
                                                  np.textPrimary.name(),
                                                  np.subtleBg.name(),
                                                  np.accent.name(),
                                                  np.accentHover.name(),
                                                  np.strongBorder.name()));
    }

    if (m_formulaBarContainer) {
        m_formulaBarContainer->setStyleSheet(QStringLiteral(
            "#NotionFormulaBar { background-color: %1; border-bottom: 1px solid %2; }"
            "QLabel#NotionCoordBadge { background-color: %3; color: %4; border: 1px solid %2; "
            "border-radius: 4px; padding: 2px 4px; }"
            "QLineEdit#NotionFormulaInput { background-color: %5; color: %6; border: 1px solid %2; "
            "border-radius: 4px; padding: 3px 8px; }"
            "QLineEdit#NotionFormulaInput:focus { border: 1px solid %7; }"
            "QPushButton#NotionDbGhostBtn { background: transparent; color: %4; border: none; "
            "border-radius: 4px; padding: 3px 7px; font-size: 12px; }"
            "QPushButton#NotionDbGhostBtn:hover { background-color: %3; color: %6; }")
                                                 .arg(np.sidebarBg.name(),
                                                      np.border.name(),
                                                      np.subtleBg.name(),
                                                      np.textSecondary.name(),
                                                      np.canvasBg.name(),
                                                      np.textPrimary.name(),
                                                      np.accent.name()));
    }

    if (m_tableView) {
        m_tableView->setStyleSheet(QStringLiteral(
            "QTableView { background-color: %1; alternate-background-color: %2; color: %3; "
            "gridline-color: %4; border: none; selection-background-color: %5; selection-color: %3; }"
            "QHeaderView::section { background-color: %1; color: %6; border: none; "
            "border-bottom: 1px solid %4; border-right: 1px solid %4; padding: 5px 8px; "
            "font-size: 12px; font-weight: 500; }"
            "QTableCornerButton::section { background-color: %1; border: none; "
            "border-bottom: 1px solid %4; border-right: 1px solid %4; }")
                                       .arg(np.canvasBg.name(),
                                            np.sidebarBg.name(),
                                            np.textPrimary.name(),
                                            np.border.name(),
                                            np.activeBg.name(),
                                            np.textSecondary.name()));
    }

    if (m_tableModeButton) {
        m_tableModeButton->setIcon(NotionIcons::icon(NotionIcons::Kind::Table, np.textSecondary, 14));
    }
    if (m_boardModeButton) {
        m_boardModeButton->setIcon(NotionIcons::icon(NotionIcons::Kind::Board, np.textSecondary, 14));
    }
    if (m_galleryModeButton) {
        m_galleryModeButton->setIcon(NotionIcons::icon(NotionIcons::Kind::Gallery, np.textSecondary, 14));
    }
    if (m_filterSearchAction) {
        m_filterSearchAction->setIcon(NotionIcons::icon(NotionIcons::Kind::Search, np.textTertiary, 13));
    }
    if (m_openExternalButton) {
        m_openExternalButton->setIcon(NotionIcons::icon(NotionIcons::Kind::ExternalLink, np.textSecondary, 14));
    }
    if (m_newItemButton) {
        m_newItemButton->setIcon(NotionIcons::icon(NotionIcons::Kind::Plus, QColor(Qt::white), 13));
    }
}

QModelIndex SheetWidget::currentSourceIndex() const
{
    const QModelIndex proxyIdx = m_tableView->currentIndex();
    if (!proxyIdx.isValid()) {
        return {};
    }
    return m_proxyModel->mapToSource(proxyIdx);
}
