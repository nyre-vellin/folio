import React, { useMemo, useState } from 'react';
import {
  ArrowDownUp,
  ArrowUpRight,
  Calendar,
  CheckSquare,
  FileText,
  Filter,
  Hash,
  Kanban,
  LayoutGrid,
  Link2,
  ListChecks,
  Plus,
  Search,
  Table2,
  Tag,
  Trash2,
  Type,
  X,
} from 'lucide-react';
import type {
  ColumnAggregation,
  DatabaseColumn,
  DatabaseFilter,
  DatabaseSort,
  DatabaseViewType,
  FilterOperator,
  PageRecord,
  PropertyOption,
  PropertyType,
} from '../../types';
import {
  applyFilters,
  applySorts,
  computeColumnAggregation,
  getRowCellValue,
  groupRowsByColumn,
} from '../../core/databaseEngine';
import { NOTION_COLORS } from '../../core/palette';
import { useWorkspace } from '../../store/WorkspaceContext';
import { AssetImage } from '../common/AssetImage';
import { PropertyCell } from './PropertyCell';

interface DatabaseSurfaceProps {
  databaseId: string;
  inline?: boolean;
  readOnly?: boolean;
}

const PROPERTY_TYPE_OPTIONS: Array<{ type: PropertyType; label: string; icon: React.ReactNode }> = [
  { type: 'text', label: 'Text', icon: <Type className="h-3.5 w-3.5" /> },
  { type: 'number', label: 'Number', icon: <Hash className="h-3.5 w-3.5" /> },
  { type: 'select', label: 'Select', icon: <Tag className="h-3.5 w-3.5" /> },
  { type: 'multiSelect', label: 'Multi-select', icon: <ListChecks className="h-3.5 w-3.5" /> },
  { type: 'status', label: 'Status', icon: <Kanban className="h-3.5 w-3.5" /> },
  { type: 'date', label: 'Date', icon: <Calendar className="h-3.5 w-3.5" /> },
  { type: 'checkbox', label: 'Checkbox', icon: <CheckSquare className="h-3.5 w-3.5" /> },
  { type: 'url', label: 'URL', icon: <Link2 className="h-3.5 w-3.5" /> },
];

const AGGREGATION_LABELS: Record<ColumnAggregation, string> = {
  none: 'None',
  count: 'Count all',
  empty: 'Empty',
  notEmpty: 'Not empty',
  sum: 'Sum',
  avg: 'Average',
  min: 'Min',
  max: 'Max',
  percentChecked: '% Checked',
};

function columnIcon(type: PropertyType): React.ReactNode {
  switch (type) {
    case 'title':
      return <Type className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />;
    case 'number':
      return <Hash className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />;
    case 'select':
    case 'multiSelect':
      return <Tag className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />;
    case 'status':
      return <Kanban className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />;
    case 'date':
      return <Calendar className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />;
    case 'checkbox':
      return <CheckSquare className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />;
    case 'url':
      return <Link2 className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />;
    default:
      return <Type className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />;
  }
}

function viewIcon(type: DatabaseViewType): React.ReactNode {
  if (type === 'board') return <Kanban className="h-3.5 w-3.5" />;
  if (type === 'gallery') return <LayoutGrid className="h-3.5 w-3.5" />;
  return <Table2 className="h-3.5 w-3.5" />;
}

export const DatabaseSurface: React.FC<DatabaseSurfaceProps> = ({
  databaseId,
  inline = false,
  readOnly = false,
}) => {
  const {
    workspace,
    setSidePeekPageId,
    addDatabaseRow,
    updateDatabaseRowValue,
    addDatabaseColumn,
    updateDatabaseColumn,
    addDatabaseView,
    updateDatabaseView,
    setActiveDatabaseView,
    trashPage,
  } = useWorkspace();

  const db = workspace.databases[databaseId];
  const [searchOpen, setSearchOpen] = useState(false);
  const [quickSearch, setQuickSearch] = useState('');
  const [filterBarOpen, setFilterBarOpen] = useState(false);
  const [sortBarOpen, setSortBarOpen] = useState(false);
  const [addViewMenuOpen, setAddViewMenuOpen] = useState(false);
  const [addColMenuOpen, setAddColMenuOpen] = useState(false);
  const [newColName, setNewColName] = useState('');
  const [newColType, setNewColType] = useState<PropertyType>('select');
  const [draggedRowId, setDraggedRowId] = useState<string | null>(null);
  const [dragOverGroupKey, setDragOverGroupKey] = useState<string | null>(null);

  const activeView = useMemo(() => {
    if (!db) return null;
    return db.views.find((v) => v.id === db.activeViewId) ?? db.views[0] ?? null;
  }, [db]);

  const rawRows = useMemo<PageRecord[]>(() => {
    if (!db) return [];
    return db.rowIds
      .map((id) => workspace.pages[id])
      .filter((p): p is PageRecord => Boolean(p && p.trashedAt === null));
  }, [db, workspace.pages]);

  const processedRows = useMemo(() => {
    if (!db || !activeView) return rawRows;
    const filtered = applyFilters(rawRows, db.columns, activeView.filters, quickSearch);
    return applySorts(filtered, db.columns, activeView.sorts);
  }, [db, activeView, rawRows, quickSearch]);

  if (!db || !activeView) {
    return (
      <div className="rounded-md border border-[var(--border)] p-4 text-sm text-[var(--muted-foreground)]">
        Database not found.
      </div>
    );
  }

  const groupableColumns = db.columns.filter((c) => c.type === 'status' || c.type === 'select');
  const activeGroupColumn =
    db.columns.find((c) => c.id === activeView.groupByColumnId) ?? groupableColumns[0];

  const handleAddOptionToColumn = (col: DatabaseColumn, option: PropertyOption) => {
    updateDatabaseColumn(db.id, col.id, {
      options: [...(col.options ?? []), option],
    });
  };

  const handleAddFilter = () => {
    const firstCol = db.columns.find((c) => c.type !== 'title') ?? db.columns[0];
    const nextFilter: DatabaseFilter = {
      id: `flt-${Date.now().toString(36)}`,
      columnId: firstCol.id,
      operator: firstCol.type === 'checkbox' ? 'isChecked' : 'contains',
      value: '',
    };
    updateDatabaseView(db.id, activeView.id, {
      filters: [...activeView.filters, nextFilter],
    });
    setFilterBarOpen(true);
  };

  const handleUpdateFilter = (filterId: string, patch: Partial<DatabaseFilter>) => {
    updateDatabaseView(db.id, activeView.id, {
      filters: activeView.filters.map((f) => (f.id === filterId ? { ...f, ...patch } : f)),
    });
  };

  const handleRemoveFilter = (filterId: string) => {
    updateDatabaseView(db.id, activeView.id, {
      filters: activeView.filters.filter((f) => f.id !== filterId),
    });
  };

  const handleAddSort = () => {
    const col = db.columns[0];
    const nextSort: DatabaseSort = {
      id: `srt-${Date.now().toString(36)}`,
      columnId: col.id,
      direction: 'asc',
    };
    updateDatabaseView(db.id, activeView.id, {
      sorts: [...activeView.sorts, nextSort],
    });
    setSortBarOpen(true);
  };

  const handleUpdateSort = (sortId: string, patch: Partial<DatabaseSort>) => {
    updateDatabaseView(db.id, activeView.id, {
      sorts: activeView.sorts.map((s) => (s.id === sortId ? { ...s, ...patch } : s)),
    });
  };

  const handleRemoveSort = (sortId: string) => {
    updateDatabaseView(db.id, activeView.id, {
      sorts: activeView.sorts.filter((s) => s.id !== sortId),
    });
  };

  const handleCreateColumn = () => {
    if (!newColName.trim()) return;
    addDatabaseColumn(db.id, newColName.trim(), newColType);
    setNewColName('');
    setAddColMenuOpen(false);
  };

  const boardGroups = useMemo(
    () => (activeView.type === 'board' ? groupRowsByColumn(processedRows, activeGroupColumn) : []),
    [activeView.type, processedRows, activeGroupColumn]
  );

  return (
    <div className={inline ? 'my-3' : ''}>
      {/* Inline title */}
      {inline && (
        <div className="mb-1.5 flex items-center justify-between gap-2">
          <div className="flex items-center gap-1.5 text-[15px] font-semibold tracking-[-0.01em] text-[var(--foreground)]">
            <Table2 className="h-4 w-4 text-[var(--muted-foreground)]" />
            <span>{db.title}</span>
          </div>
          <span className="text-[12px] text-[var(--muted-foreground)] tabular-nums">
            {processedRows.length} {processedRows.length === 1 ? 'item' : 'items'}
          </span>
        </div>
      )}

      {/* Notion Database View Tabs + Toolbar */}
      <div className="flex flex-wrap items-center justify-between gap-2 border-b border-[var(--border)] pb-2">
        {/* Left: View Switcher Tabs */}
        <div className="flex items-center gap-1 overflow-x-auto">
          {db.views.map((view) => {
            const isActive = view.id === activeView.id;
            return (
              <button
                key={view.id}
                type="button"
                onClick={() => setActiveDatabaseView(db.id, view.id)}
                className={`relative inline-flex items-center gap-1.5 rounded-md px-2.5 py-1 text-[13px] whitespace-nowrap shrink-0 transition-colors ${
                  isActive
                    ? 'bg-[var(--surface-hover)] font-medium text-[var(--foreground)]'
                    : 'text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]/60 hover:text-[var(--foreground)]'
                }`}
              >
                {viewIcon(view.type)}
                <span>{view.name}</span>
              </button>
            );
          })}

          {!readOnly && (
            <div className="relative">
              <button
                type="button"
                aria-label="Add database view"
                onClick={() => setAddViewMenuOpen((v) => !v)}
                className="inline-flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
              >
                <Plus className="h-3.5 w-3.5" />
              </button>
              {addViewMenuOpen && (
                <>
                  <div className="fixed inset-0 z-20" onClick={() => setAddViewMenuOpen(false)} />
                  <div className="absolute left-0 top-8 z-30 w-40 rounded-lg bg-[var(--popover-bg)] p-1 notion-popover text-xs">
                    {(
                      [
                        ['table', 'Table view', <Table2 key="t" className="h-3.5 w-3.5" />],
                        ['board', 'Kanban Board', <Kanban key="b" className="h-3.5 w-3.5" />],
                        ['gallery', 'Gallery view', <LayoutGrid key="g" className="h-3.5 w-3.5" />],
                      ] as const
                    ).map(([type, label, icon]) => (
                      <button
                        key={type}
                        type="button"
                        onClick={() => {
                          addDatabaseView(db.id, type);
                          setAddViewMenuOpen(false);
                        }}
                        className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
                      >
                        <span className="text-[var(--muted-foreground)]">{icon}</span>
                        <span>{label}</span>
                      </button>
                    ))}
                  </div>
                </>
              )}
            </div>
          )}
        </div>

        {/* Right: Filter, Sort, Search, Group-By, + New */}
        <div className="flex items-center gap-1.5">
          {activeView.type === 'board' && groupableColumns.length > 1 && (
            <label className="inline-flex items-center gap-1 text-xs text-[var(--muted-foreground)]">
              <span className="hidden sm:inline">Group:</span>
              <select
                aria-label="Group board by column"
                value={activeGroupColumn?.id ?? ''}
                onChange={(e) =>
                  updateDatabaseView(db.id, activeView.id, { groupByColumnId: e.target.value })
                }
                className="rounded border border-[var(--border)] bg-[var(--background)] px-1.5 py-1 text-xs text-[var(--foreground)] focus:outline-none"
              >
                {groupableColumns.map((col) => (
                  <option key={col.id} value={col.id}>
                    {col.name}
                  </option>
                ))}
              </select>
            </label>
          )}

          <button
            type="button"
            onClick={() => {
              if (activeView.filters.length === 0) handleAddFilter();
              else setFilterBarOpen((v) => !v);
            }}
            className={`inline-flex items-center gap-1 rounded-md px-2 py-1 text-[12.5px] whitespace-nowrap shrink-0 transition-colors ${
              activeView.filters.length > 0
                ? 'text-[var(--accent)] bg-[var(--accent)]/10 font-medium'
                : 'text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]'
            }`}
          >
            <Filter className="h-3.5 w-3.5" />
            <span>Filter{activeView.filters.length > 0 ? ` (${activeView.filters.length})` : ''}</span>
          </button>

          <button
            type="button"
            onClick={() => {
              if (activeView.sorts.length === 0) handleAddSort();
              else setSortBarOpen((v) => !v);
            }}
            className={`inline-flex items-center gap-1 rounded-md px-2 py-1 text-[12.5px] whitespace-nowrap shrink-0 transition-colors ${
              activeView.sorts.length > 0
                ? 'text-[var(--accent)] bg-[var(--accent)]/10 font-medium'
                : 'text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]'
            }`}
          >
            <ArrowDownUp className="h-3.5 w-3.5" />
            <span>Sort{activeView.sorts.length > 0 ? ` (${activeView.sorts.length})` : ''}</span>
          </button>

          {searchOpen ? (
            <div className="flex items-center gap-1 rounded-md border border-[var(--border)] bg-[var(--background)] px-2 py-0.5">
              <Search className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
              <input
                type="text"
                autoFocus
                value={quickSearch}
                onChange={(e) => setQuickSearch(e.target.value)}
                placeholder="Type to search..."
                className="w-28 sm:w-36 bg-transparent text-xs text-[var(--foreground)] focus:outline-none"
              />
              <button
                type="button"
                aria-label="Close database search"
                onClick={() => {
                  setQuickSearch('');
                  setSearchOpen(false);
                }}
                className="text-[var(--muted-foreground)] hover:text-[var(--foreground)]"
              >
                <X className="h-3 w-3" />
              </button>
            </div>
          ) : (
            <button
              type="button"
              aria-label="Search database"
              onClick={() => setSearchOpen(true)}
              className="inline-flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
            >
              <Search className="h-3.5 w-3.5" />
            </button>
          )}

          {!readOnly && (
            <button
              type="button"
              onClick={() => {
                const statusCol = db.columns.find((c) => c.type === 'status' || c.type === 'select');
                const defaultStatus = statusCol?.options?.[0]?.name;
                const rowId = addDatabaseRow(
                  db.id,
                  statusCol && defaultStatus ? { [statusCol.id]: defaultStatus } : {}
                );
                setSidePeekPageId(rowId);
              }}
              className="inline-flex items-center gap-1 rounded-md bg-[var(--accent)] px-2.5 py-1 text-[12.5px] font-medium text-white hover:bg-[var(--accent-hover)] whitespace-nowrap shrink-0 transition-colors"
            >
              <Plus className="h-3.5 w-3.5" />
              <span>New</span>
            </button>
          )}
        </div>
      </div>

      {/* Filter Builder Bar */}
      {(filterBarOpen || activeView.filters.length > 0) && (
        <div className="flex flex-wrap items-center gap-2 border-b border-[var(--border)] py-2 text-xs">
          {activeView.filters.map((flt) => {
            const col = db.columns.find((c) => c.id === flt.columnId) ?? db.columns[0];
            const needsValue = !['isEmpty', 'isNotEmpty', 'isChecked', 'isUnchecked'].includes(
              flt.operator
            );
            return (
              <div
                key={flt.id}
                className="flex items-center gap-1 rounded-md border border-[var(--border)] bg-[var(--sidebar-bg)] px-2 py-1"
              >
                <select
                  aria-label="Filter property"
                  value={flt.columnId}
                  onChange={(e) => handleUpdateFilter(flt.id, { columnId: e.target.value })}
                  className="bg-transparent font-medium text-[var(--foreground)] focus:outline-none"
                >
                  {db.columns.map((c) => (
                    <option key={c.id} value={c.id} className="bg-[var(--popover-bg)]">
                      {c.name}
                    </option>
                  ))}
                </select>
                <select
                  aria-label="Filter operator"
                  value={flt.operator}
                  onChange={(e) =>
                    handleUpdateFilter(flt.id, { operator: e.target.value as FilterOperator })
                  }
                  className="bg-transparent text-[var(--muted-foreground)] focus:outline-none"
                >
                  <option value="contains" className="bg-[var(--popover-bg)]">contains</option>
                  <option value="is" className="bg-[var(--popover-bg)]">is</option>
                  <option value="isNot" className="bg-[var(--popover-bg)]">is not</option>
                  <option value="isChecked" className="bg-[var(--popover-bg)]">is checked</option>
                  <option value="isUnchecked" className="bg-[var(--popover-bg)]">is unchecked</option>
                  <option value="isEmpty" className="bg-[var(--popover-bg)]">is empty</option>
                  <option value="isNotEmpty" className="bg-[var(--popover-bg)]">is not empty</option>
                  <option value="gt" className="bg-[var(--popover-bg)]">&gt;</option>
                  <option value="lt" className="bg-[var(--popover-bg)]">&lt;</option>
                </select>
                {needsValue && (
                  col.options && col.options.length > 0 ? (
                    <select
                      aria-label="Filter value"
                      value={flt.value}
                      onChange={(e) => handleUpdateFilter(flt.id, { value: e.target.value })}
                      className="rounded border border-[var(--border)] bg-[var(--background)] px-1.5 py-0.5 text-[var(--foreground)] focus:outline-none"
                    >
                      <option value="">Any</option>
                      {col.options.map((o) => (
                        <option key={o.id} value={o.name}>
                          {o.name}
                        </option>
                      ))}
                    </select>
                  ) : (
                    <input
                      type="text"
                      aria-label="Filter value"
                      value={flt.value}
                      onChange={(e) => handleUpdateFilter(flt.id, { value: e.target.value })}
                      placeholder="Value..."
                      className="w-24 rounded border border-[var(--border)] bg-[var(--background)] px-1.5 py-0.5 text-[var(--foreground)] focus:outline-none"
                    />
                  )
                )}
                <button
                  type="button"
                  aria-label="Remove filter"
                  onClick={() => handleRemoveFilter(flt.id)}
                  className="ml-0.5 text-[var(--muted-foreground)] hover:text-[var(--foreground)]"
                >
                  <X className="h-3 w-3" />
                </button>
              </div>
            );
          })}
          <button
            type="button"
            onClick={handleAddFilter}
            className="inline-flex items-center gap-1 rounded px-2 py-1 text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <Plus className="h-3 w-3" />
            <span>Add filter</span>
          </button>
        </div>
      )}

      {/* Sort Builder Bar */}
      {(sortBarOpen || activeView.sorts.length > 0) && (
        <div className="flex flex-wrap items-center gap-2 border-b border-[var(--border)] py-2 text-xs">
          {activeView.sorts.map((srt) => (
            <div
              key={srt.id}
              className="flex items-center gap-1.5 rounded-md border border-[var(--border)] bg-[var(--sidebar-bg)] px-2 py-1"
            >
              <select
                aria-label="Sort column"
                value={srt.columnId}
                onChange={(e) => handleUpdateSort(srt.id, { columnId: e.target.value })}
                className="bg-transparent font-medium text-[var(--foreground)] focus:outline-none"
              >
                {db.columns.map((c) => (
                  <option key={c.id} value={c.id} className="bg-[var(--popover-bg)]">
                    {c.name}
                  </option>
                ))}
              </select>
              <select
                aria-label="Sort direction"
                value={srt.direction}
                onChange={(e) =>
                  handleUpdateSort(srt.id, { direction: e.target.value as 'asc' | 'desc' })
                }
                className="bg-transparent text-[var(--muted-foreground)] focus:outline-none"
              >
                <option value="asc" className="bg-[var(--popover-bg)]">Ascending</option>
                <option value="desc" className="bg-[var(--popover-bg)]">Descending</option>
              </select>
              <button
                type="button"
                aria-label="Remove sort"
                onClick={() => handleRemoveSort(srt.id)}
                className="text-[var(--muted-foreground)] hover:text-[var(--foreground)]"
              >
                <X className="h-3 w-3" />
              </button>
            </div>
          ))}
          <button
            type="button"
            onClick={handleAddSort}
            className="inline-flex items-center gap-1 rounded px-2 py-1 text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <Plus className="h-3 w-3" />
            <span>Add sort</span>
          </button>
        </div>
      )}

      {/* ===================================================================== */}
      {/* VIEW 1: TABLE VIEW                                                    */}
      {/* ===================================================================== */}
      {activeView.type === 'table' && (
        <div className="mt-1 overflow-x-auto">
          <table className="w-full border-collapse text-left">
            <thead>
              <tr className="border-b border-[var(--border)] text-[12px] font-medium text-[var(--muted-foreground)]">
                {db.columns.map((col) => (
                  <th
                    key={col.id}
                    style={{ minWidth: col.width ?? 140 }}
                    className={`border-r border-[var(--border)]/70 px-2.5 py-2 font-normal last:border-r-0 ${
                      col.type === 'number' ? 'text-right' : 'text-left'
                    }`}
                  >
                    <div
                      className={`inline-flex items-center gap-1.5 ${
                        col.type === 'number' ? 'flex-row-reverse' : ''
                      }`}
                    >
                      {columnIcon(col.type)}
                      <span>{col.name}</span>
                    </div>
                  </th>
                ))}
                {!readOnly && (
                  <th className="w-10 px-2 py-2 text-center font-normal">
                    <div className="relative inline-block">
                      <button
                        type="button"
                        aria-label="Add property column"
                        onClick={() => setAddColMenuOpen((v) => !v)}
                        className="flex h-6 w-6 items-center justify-center rounded text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
                      >
                        <Plus className="h-3.5 w-3.5" />
                      </button>

                      {addColMenuOpen && (
                        <>
                          <div className="fixed inset-0 z-30" onClick={() => setAddColMenuOpen(false)} />
                          <div className="absolute right-0 top-7 z-40 w-56 rounded-lg bg-[var(--popover-bg)] p-2.5 text-left notion-popover">
                            <div className="mb-1.5 text-[11px] font-medium text-[var(--muted-foreground)]">
                              New property
                            </div>
                            <input
                              type="text"
                              autoFocus
                              value={newColName}
                              onChange={(e) => setNewColName(e.target.value)}
                              onKeyDown={(e) => {
                                if (e.key === 'Enter') handleCreateColumn();
                              }}
                              placeholder="Property name..."
                              className="mb-2 w-full rounded border border-[var(--border)] bg-[var(--background)] px-2 py-1 text-xs text-[var(--foreground)] focus:border-[var(--accent)] focus:outline-none"
                            />
                            <div className="mb-2 grid grid-cols-2 gap-1">
                              {PROPERTY_TYPE_OPTIONS.map((opt) => (
                                <button
                                  key={opt.type}
                                  type="button"
                                  onClick={() => setNewColType(opt.type)}
                                  className={`flex items-center gap-1.5 rounded px-2 py-1 text-[11.5px] ${
                                    newColType === opt.type
                                      ? 'bg-[var(--accent)]/15 text-[var(--accent)] font-medium'
                                      : 'text-[var(--foreground)] hover:bg-[var(--surface-hover)]'
                                  }`}
                                >
                                  {opt.icon}
                                  <span>{opt.label}</span>
                                </button>
                              ))}
                            </div>
                            <button
                              type="button"
                              onClick={handleCreateColumn}
                              className="w-full rounded bg-[var(--accent)] py-1 text-xs font-medium text-white hover:bg-[var(--accent-hover)]"
                            >
                              Add property
                            </button>
                          </div>
                        </>
                      )}
                    </div>
                  </th>
                )}
              </tr>
            </thead>
            <tbody>
              {processedRows.length === 0 ? (
                <tr>
                  <td
                    colSpan={db.columns.length + (readOnly ? 0 : 1)}
                    className="py-8 text-center text-sm text-[var(--muted-foreground)]"
                  >
                    No rows match your current filter.
                  </td>
                </tr>
              ) : (
                processedRows.map((row) => (
                  <tr
                    key={row.id}
                    className="group/row h-[32px] border-b border-[var(--border)] hover:bg-[var(--surface-hover)]/60 transition-colors"
                  >
                    {db.columns.map((col) => (
                      <td
                        key={col.id}
                        className="h-[32px] border-r border-[var(--border)] px-2 py-0.5 align-middle last:border-r-0 focus-within:ring-1 focus-within:ring-inset focus-within:ring-[#2383E2]"
                      >
                        {col.type === 'title' ? (
                          <div className="relative flex items-center gap-1.5 pr-1">
                            <span className="shrink-0 text-sm">{row.icon || '📄'}</span>
                            <input
                              type="text"
                              disabled={readOnly}
                              value={row.title}
                              onChange={(e) =>
                                updateDatabaseRowValue(row.id, 'title', e.target.value)
                              }
                              placeholder="Untitled"
                              className="min-w-0 flex-1 bg-transparent text-[13.5px] font-medium text-[var(--foreground)] focus:outline-none"
                            />
                            <button
                              type="button"
                              onClick={() => setSidePeekPageId(row.id)}
                              className="absolute right-0 top-1/2 -translate-y-1/2 inline-flex items-center gap-0.5 rounded border border-[var(--border-strong)] bg-[var(--background)] px-1.5 py-0.5 text-[10.5px] font-medium tracking-wide text-[var(--muted-foreground)] opacity-0 group-hover/row:opacity-100 focus:opacity-100 hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-opacity shrink-0"
                            >
                              <span>OPEN</span>
                              <ArrowUpRight className="h-3 w-3" />
                            </button>
                          </div>
                        ) : (
                          <PropertyCell
                            column={col}
                            value={getRowCellValue(row, col)}
                            readOnly={readOnly}
                            onChange={(next) => updateDatabaseRowValue(row.id, col.id, next)}
                            onAddOption={(opt) => handleAddOptionToColumn(col, opt)}
                          />
                        )}
                      </td>
                    ))}
                    {!readOnly && (
                      <td className="h-[32px] px-1.5 py-0.5 text-center">
                        <button
                          type="button"
                          aria-label={`Move ${row.title || 'row'} to trash`}
                          onClick={() => trashPage(row.id)}
                          className="rounded p-1 text-[var(--muted-foreground)] opacity-0 group-hover/row:opacity-100 hover:bg-[var(--surface-hover)] hover:text-[#D44C47] transition-opacity"
                        >
                          <Trash2 className="h-3.5 w-3.5" />
                        </button>
                      </td>
                    )}
                  </tr>
                ))
              )}
            </tbody>
            <tfoot>
              {/* Add Row Line */}
              {!readOnly && (
                <tr className="border-b border-[var(--border)]/60">
                  <td colSpan={db.columns.length + 1} className="px-2.5 py-1.5">
                    <button
                      type="button"
                      onClick={() => addDatabaseRow(db.id, {}, 'New item')}
                      className="inline-flex items-center gap-1.5 text-[13px] text-[var(--muted-foreground)] hover:text-[var(--foreground)]"
                    >
                      <Plus className="h-3.5 w-3.5" />
                      <span>New page</span>
                    </button>
                  </td>
                </tr>
              )}
              {/* Column Aggregation Math Row */}
              <tr className="text-[11.5px] text-[var(--muted-foreground)]">
                {db.columns.map((col) => {
                  const agg: ColumnAggregation = activeView.aggregations?.[col.id] ?? 'none';
                  const computed = computeColumnAggregation(processedRows, col, agg);
                  const allowedAggs: ColumnAggregation[] =
                    col.type === 'number'
                      ? ['none', 'count', 'sum', 'avg', 'min', 'max']
                      : col.type === 'checkbox'
                      ? ['none', 'count', 'percentChecked']
                      : ['none', 'count', 'notEmpty', 'empty'];
                  return (
                    <td
                      key={`agg-${col.id}`}
                      className={`px-2.5 py-2 ${col.type === 'number' ? 'text-right' : 'text-left'}`}
                    >
                      <div
                        className={`inline-flex items-center gap-1.5 ${
                          col.type === 'number' ? 'flex-row-reverse' : ''
                        }`}
                      >
                        <select
                          aria-label={`Calculation for ${col.name}`}
                          value={agg}
                          onChange={(e) =>
                            updateDatabaseView(db.id, activeView.id, {
                              aggregations: {
                                ...(activeView.aggregations ?? {}),
                                [col.id]: e.target.value as ColumnAggregation,
                              },
                            })
                          }
                          className="cursor-pointer bg-transparent text-[11px] uppercase tracking-wide text-[var(--muted-foreground)]/80 hover:text-[var(--foreground)] focus:outline-none"
                        >
                          {allowedAggs.map((a) => (
                            <option key={a} value={a} className="bg-[var(--popover-bg)]">
                              {a === 'none' ? 'Calculate' : AGGREGATION_LABELS[a]}
                            </option>
                          ))}
                        </select>
                        {agg !== 'none' && (
                          <span className="font-mono font-medium tabular-nums text-[var(--foreground)]">
                            {computed}
                          </span>
                        )}
                      </div>
                    </td>
                  );
                })}
                {!readOnly && <td />}
              </tr>
            </tfoot>
          </table>
        </div>
      )}

      {/* ===================================================================== */}
      {/* VIEW 2: KANBAN BOARD VIEW (Drag & Drop + Side-Peek)                   */}
      {/* ===================================================================== */}
      {activeView.type === 'board' && (
        <div className="mt-4 flex items-start gap-3.5 overflow-x-auto pb-4">
          {boardGroups.map((group) => {
            const st = NOTION_COLORS[group.option?.color ?? 'default'];
            const isOver = dragOverGroupKey === group.key;
            return (
              <div
                key={group.key}
                onDragOver={(e) => {
                  if (readOnly || !draggedRowId) return;
                  e.preventDefault();
                  setDragOverGroupKey(group.key);
                }}
                onDragLeave={() => {
                  if (dragOverGroupKey === group.key) setDragOverGroupKey(null);
                }}
                onDrop={(e) => {
                  e.preventDefault();
                  if (!readOnly && draggedRowId && activeGroupColumn) {
                    const nextVal = group.key === '__empty__' ? null : group.key;
                    updateDatabaseRowValue(draggedRowId, activeGroupColumn.id, nextVal);
                  }
                  setDraggedRowId(null);
                  setDragOverGroupKey(null);
                }}
                className={`flex w-[272px] shrink-0 flex-col rounded-lg p-2 transition-colors ${
                  isOver
                    ? 'bg-[var(--accent)]/10 ring-1 ring-[var(--accent)]'
                    : 'bg-[var(--sidebar-bg)]/70'
                }`}
              >
                {/* Column Header */}
                <div className="mb-2.5 flex items-center justify-between px-1">
                  <div className="flex items-center gap-2">
                    <span
                      className={`inline-flex items-center gap-1.5 rounded-[4px] px-2 py-0.5 text-[12px] font-medium ${st.pillClass}`}
                    >
                      {activeGroupColumn?.type === 'status' && (
                        <span className={`h-1.5 w-1.5 rounded-full ${st.dotClass}`} />
                      )}
                      {group.label}
                    </span>
                    <span className="font-mono text-xs tabular-nums text-[var(--muted-foreground)]">
                      {group.rows.length}
                    </span>
                  </div>
                  {!readOnly && activeGroupColumn && (
                    <button
                      type="button"
                      aria-label={`Add card to ${group.label}`}
                      onClick={() => {
                        const val = group.key === '__empty__' ? null : group.key;
                        const rowId = addDatabaseRow(db.id, { [activeGroupColumn.id]: val });
                        setSidePeekPageId(rowId);
                      }}
                      className="rounded p-1 text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
                    >
                      <Plus className="h-3.5 w-3.5" />
                    </button>
                  )}
                </div>

                {/* Cards */}
                <div className="space-y-2">
                  {group.rows.map((row) => (
                    <div
                      key={row.id}
                      draggable={!readOnly}
                      onDragStart={(e) => {
                        setDraggedRowId(row.id);
                        e.dataTransfer.effectAllowed = 'move';
                        e.dataTransfer.setData('text/plain', row.id);
                      }}
                      onDragEnd={() => {
                        setDraggedRowId(null);
                        setDragOverGroupKey(null);
                      }}
                      className="group/card rounded-md border border-[var(--border)] bg-[var(--background)] p-2.5 shadow-[0_1px_2px_rgba(0,0,0,0.04)] hover:border-[var(--border-strong)] transition-colors"
                    >
                      <button
                        type="button"
                        onClick={() => setSidePeekPageId(row.id)}
                        className="mb-2 flex w-full items-start gap-1.5 text-left"
                      >
                        <span className="mt-0.5 shrink-0 text-sm">{row.icon || '📄'}</span>
                        <span className="text-[13.5px] font-medium leading-snug text-[var(--foreground)] group-hover/card:text-[var(--accent)] transition-colors">
                          {row.title || 'Untitled'}
                        </span>
                      </button>

                      {/* Card Preview Properties */}
                      <div className="space-y-1.5">
                        {activeView.visiblePropertyIds
                          .filter((id) => id !== 'title' && id !== activeGroupColumn?.id)
                          .map((propId) => {
                            const col = db.columns.find((c) => c.id === propId);
                            if (!col) return null;
                            const val = getRowCellValue(row, col);
                            if (val === null || val === '' || (Array.isArray(val) && val.length === 0)) {
                              return null;
                            }
                            return (
                              <div key={col.id} className="flex items-center justify-between gap-2 text-xs">
                                <span className="text-[11px] text-[var(--muted-foreground)]">
                                  {col.name}
                                </span>
                                <PropertyCell
                                  column={col}
                                  value={val}
                                  compact
                                  readOnly={readOnly}
                                  onChange={(next) => updateDatabaseRowValue(row.id, col.id, next)}
                                  onAddOption={(opt) => handleAddOptionToColumn(col, opt)}
                                />
                              </div>
                            );
                          })}
                      </div>
                    </div>
                  ))}
                </div>

                {!readOnly && activeGroupColumn && (
                  <button
                    type="button"
                    onClick={() => {
                      const val = group.key === '__empty__' ? null : group.key;
                      const rowId = addDatabaseRow(db.id, { [activeGroupColumn.id]: val });
                      setSidePeekPageId(rowId);
                    }}
                    className="mt-2 flex items-center gap-1.5 rounded-md px-2 py-1.5 text-[12.5px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
                  >
                    <Plus className="h-3.5 w-3.5" />
                    <span>New</span>
                  </button>
                )}
              </div>
            );
          })}
        </div>
      )}

      {/* ===================================================================== */}
      {/* VIEW 3: GALLERY VIEW (Cover Art Cards)                                */}
      {/* ===================================================================== */}
      {activeView.type === 'gallery' && (
        <div className="mt-4 grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-3">
          {processedRows.map((row) => (
            <button
              key={row.id}
              type="button"
              onClick={() => setSidePeekPageId(row.id)}
              className="group/gal flex flex-col overflow-hidden rounded-lg border border-[var(--border)] bg-[var(--background)] text-left hover:border-[var(--border-strong)] transition-colors"
            >
              {/* Card Cover Preview */}
              <div className="relative h-36 w-full overflow-hidden border-b border-[var(--border)]/60 bg-[var(--sidebar-bg)]">
                {row.cover?.type === 'image' ? (
                  <AssetImage
                    src={row.cover.value}
                    alt={row.title || 'Card cover'}
                    className="h-full w-full object-cover transition-transform duration-200 group-hover/gal:scale-[1.02]"
                  />
                ) : row.cover?.type === 'gradient' ? (
                  <div className="h-full w-full" style={{ background: row.cover.value }} />
                ) : (
                  <div className="flex h-full w-full items-center justify-center p-4 text-[var(--muted-foreground)]/40">
                    <FileText className="h-8 w-8 stroke-[1.25]" />
                  </div>
                )}
              </div>

              {/* Card Title + Properties */}
              <div className="flex flex-1 flex-col gap-2 p-3">
                <div className="flex items-center gap-1.5">
                  <span className="shrink-0 text-sm">{row.icon || '📄'}</span>
                  <span className="truncate text-[14px] font-medium text-[var(--foreground)] group-hover/gal:text-[var(--accent)] transition-colors">
                    {row.title || 'Untitled'}
                  </span>
                </div>
                <div className="flex flex-wrap items-center gap-1.5 text-xs">
                  {activeView.visiblePropertyIds
                    .filter((id) => id !== 'title')
                    .map((propId) => {
                      const col = db.columns.find((c) => c.id === propId);
                      if (!col) return null;
                      const val = getRowCellValue(row, col);
                      if (val === null || val === '' || (Array.isArray(val) && val.length === 0)) {
                        return null;
                      }
                      if (col.type === 'select' || col.type === 'status') {
                        const opt = col.options?.find((o) => o.name === val);
                        const st = NOTION_COLORS[opt?.color ?? 'default'];
                        return (
                          <span
                            key={col.id}
                            className={`inline-flex items-center gap-1 rounded-[4px] px-1.5 py-0.5 text-[11px] font-medium ${st.pillClass}`}
                          >
                            {col.type === 'status' && (
                              <span className={`h-1.5 w-1.5 rounded-full ${st.dotClass}`} />
                            )}
                            {String(val)}
                          </span>
                        );
                      }
                      return (
                        <span
                          key={col.id}
                          className="font-mono text-[11.5px] tabular-nums text-[var(--muted-foreground)]"
                        >
                          {String(val)}
                        </span>
                      );
                    })}
                </div>
              </div>
            </button>
          ))}

          {!readOnly && (
            <button
              type="button"
              onClick={() => {
                const rowId = addDatabaseRow(db.id, {});
                setSidePeekPageId(rowId);
              }}
              className="flex min-h-[210px] flex-col items-center justify-center gap-2 rounded-lg border border-dashed border-[var(--border-strong)] text-sm text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]/60 hover:text-[var(--foreground)] transition-colors"
            >
              <Plus className="h-5 w-5" />
              <span>New page</span>
            </button>
          )}
        </div>
      )}
    </div>
  );
};
