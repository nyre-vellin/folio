import React, { useMemo, useState } from 'react';
import {
  ChevronRight,
  ChevronsLeft,
  Copy,
  Database,
  FilePlus2,
  FileText,
  FolderSync,
  LayoutTemplate,
  MoreHorizontal,
  Plus,
  Search,
  Star,
  Table2,
  Trash2,
} from 'lucide-react';
import { buildSidebarTree, type SidebarTreeNode } from '../../core/workspaceGraph';
import { useWorkspace } from '../../store/WorkspaceContext';
import { PWAInstallButton } from './PWAInstallButton';

interface SidebarProps {
  open: boolean;
  onClose: () => void;
  onOpenSearch: () => void;
  onOpenTemplates: () => void;
  onOpenTrash: () => void;
  onOpenLocalSync: () => void;
}

export const Sidebar: React.FC<SidebarProps> = ({
  open,
  onClose,
  onOpenSearch,
  onOpenTemplates,
  onOpenTrash,
  onOpenLocalSync,
}) => {
  const {
    workspace,
    selectPage,
    createPage,
    duplicatePage,
    trashPage,
    updatePage,
    movePage,
  } = useWorkspace();

  const [expandedIds, setExpandedIds] = useState<Record<string, boolean>>({
    'page-eng': true,
  });
  const [menuPageId, setMenuPageId] = useState<string | null>(null);
  const [draggedPageId, setDraggedPageId] = useState<string | null>(null);
  const [dropTarget, setDropTarget] = useState<{
    pageId: string;
    position: 'before' | 'inside' | 'after';
  } | null>(null);

  const tree = useMemo(() => buildSidebarTree(workspace.pages), [workspace.pages]);

  const favoritePages = useMemo(
    () =>
      Object.values(workspace.pages)
        .filter((p) => p.trashedAt === null && p.favorite)
        .sort((a, b) => a.title.localeCompare(b.title)),
    [workspace.pages]
  );

  const trashedCount = useMemo(
    () => Object.values(workspace.pages).filter((p) => p.trashedAt !== null).length,
    [workspace.pages]
  );

  const toggleExpand = (pageId: string) => {
    setExpandedIds((prev) => ({ ...prev, [pageId]: !prev[pageId] }));
  };

  const handleSelectAndMaybeClose = (pageId: string) => {
    selectPage(pageId);
    setMenuPageId(null);
    if (typeof window !== 'undefined' && window.innerWidth < 768) {
      onClose();
    }
  };

  const handleCreateChild = (parentId: string) => {
    setExpandedIds((prev) => ({ ...prev, [parentId]: true }));
    createPage({ parentId, kind: 'page', title: '' });
    setMenuPageId(null);
  };

  const renderTreeNodes = (nodes: SidebarTreeNode[], depth: number): React.ReactNode => {
    return nodes.map((node) => {
      const { page, children } = node;
      const isActive = workspace.activePageId === page.id;
      const isExpanded = Boolean(expandedIds[page.id]);
      const hasChildren = children.length > 0;
      const isMenuOpen = menuPageId === page.id;
      const isDraggingSelf = draggedPageId === page.id;
      const isDropBefore = dropTarget?.pageId === page.id && dropTarget.position === 'before';
      const isDropInside = dropTarget?.pageId === page.id && dropTarget.position === 'inside';
      const isDropAfter = dropTarget?.pageId === page.id && dropTarget.position === 'after';

      return (
        <div key={page.id} className="relative">
          {isDropBefore && (
            <div className="pointer-events-none absolute left-2 right-2 top-0 z-20 h-[2px] rounded-full bg-[#2383E2]" />
          )}
          <div
            draggable
            onDragStart={(e) => {
              setDraggedPageId(page.id);
              setMenuPageId(null);
              e.dataTransfer.effectAllowed = 'move';
              e.dataTransfer.setData('application/x-folio-page-id', page.id);
              e.dataTransfer.setData('text/plain', page.id);
            }}
            onDragEnd={() => {
              setDraggedPageId(null);
              setDropTarget(null);
            }}
            onDragOver={(e) => {
              if (!draggedPageId || draggedPageId === page.id) return;
              e.preventDefault();
              e.dataTransfer.dropEffect = 'move';
              const rect = e.currentTarget.getBoundingClientRect();
              const ratio = (e.clientY - rect.top) / Math.max(1, rect.height);
              const position: 'before' | 'inside' | 'after' =
                ratio < 0.25 ? 'before' : ratio > 0.75 ? 'after' : 'inside';
              if (
                !dropTarget ||
                dropTarget.pageId !== page.id ||
                dropTarget.position !== position
              ) {
                setDropTarget({ pageId: page.id, position });
              }
            }}
            onDragLeave={() => {
              if (dropTarget?.pageId === page.id) {
                setDropTarget(null);
              }
            }}
            onDrop={(e) => {
              if (!draggedPageId || draggedPageId === page.id) return;
              e.preventDefault();
              e.stopPropagation();
              const pos = dropTarget?.pageId === page.id ? dropTarget.position : 'inside';
              movePage(draggedPageId, page.id, pos);
              if (pos === 'inside') {
                setExpandedIds((prev) => ({ ...prev, [page.id]: true }));
              }
              setDraggedPageId(null);
              setDropTarget(null);
            }}
            style={{ paddingLeft: `${8 + depth * 14}px` }}
            className={`group/row flex h-[30px] items-center gap-1 rounded-md pr-1.5 text-[13.5px] transition-colors ${
              isDraggingSelf ? 'opacity-45' : ''
            } ${
              isDropInside
                ? 'bg-[#2383E2]/12 ring-1 ring-[#2383E2] text-[var(--foreground)]'
                : isActive
                ? 'bg-[var(--surface-hover)] font-medium text-[var(--foreground)]'
                : 'text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]/75 hover:text-[var(--foreground)]'
            }`}
          >
            {/* Expand/Collapse chevron */}
            <button
              type="button"
              aria-label={isExpanded ? `Collapse ${page.title || 'Untitled'}` : `Expand ${page.title || 'Untitled'}`}
              onClick={(e) => {
                e.stopPropagation();
                toggleExpand(page.id);
              }}
              className="flex h-5 w-5 shrink-0 items-center justify-center rounded text-[var(--muted-foreground)]/70 hover:bg-black/5 dark:hover:bg-white/10"
            >
              <ChevronRight
                className={`h-3 w-3 transition-transform duration-150 ${
                  isExpanded ? 'rotate-90' : ''
                } ${hasChildren ? 'opacity-100' : 'opacity-35 group-hover/row:opacity-80'}`}
              />
            </button>

            {/* Page select button */}
            <button
              type="button"
              onClick={() => handleSelectAndMaybeClose(page.id)}
              className="flex min-w-0 flex-1 items-center gap-1.5 text-left"
            >
              <span className="flex h-4 w-4 shrink-0 items-center justify-center text-[13.5px] leading-none">
                {page.icon ? (
                  page.icon
                ) : page.kind === 'database' ? (
                  <Table2 className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                ) : (
                  <FileText className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                )}
              </span>
              <span className="truncate">{page.title || 'Untitled'}</span>
            </button>

            {/* Hover quick actions: ••• and + subpage */}
            <div
              className={`flex shrink-0 items-center gap-0.5 transition-opacity ${
                isMenuOpen
                  ? 'opacity-100'
                  : 'opacity-0 group-hover/row:opacity-100 focus-within:opacity-100'
              }`}
            >
              <button
                type="button"
                aria-label={`More actions for ${page.title || 'Untitled'}`}
                onClick={(e) => {
                  e.stopPropagation();
                  setMenuPageId((cur) => (cur === page.id ? null : page.id));
                }}
                className="flex h-5 w-5 items-center justify-center rounded text-[var(--muted-foreground)] hover:bg-black/10 hover:text-[var(--foreground)] dark:hover:bg-white/10"
              >
                <MoreHorizontal className="h-3.5 w-3.5" />
              </button>
              <button
                type="button"
                aria-label={`Add sub-page inside ${page.title || 'Untitled'}`}
                onClick={(e) => {
                  e.stopPropagation();
                  handleCreateChild(page.id);
                }}
                className="flex h-5 w-5 items-center justify-center rounded text-[var(--muted-foreground)] hover:bg-black/10 hover:text-[var(--foreground)] dark:hover:bg-white/10"
              >
                <Plus className="h-3.5 w-3.5" />
              </button>
            </div>
          </div>

          {isDropAfter && (
            <div className="pointer-events-none absolute bottom-0 left-2 right-2 z-20 h-[2px] rounded-full bg-[#2383E2]" />
          )}

          {/* Per-item mini context popover */}
          {isMenuOpen && (
            <>
              <div className="fixed inset-0 z-30" onClick={() => setMenuPageId(null)} />
              <div className="absolute right-2 top-8 z-40 w-44 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-1 text-xs notion-popover">
                <button
                  type="button"
                  onClick={() => {
                    updatePage(page.id, { favorite: !page.favorite });
                    setMenuPageId(null);
                  }}
                  className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
                >
                  <Star className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                  <span>{page.favorite ? 'Remove favorite' : 'Add to Favorites'}</span>
                </button>
                <button
                  type="button"
                  onClick={() => {
                    duplicatePage(page.id);
                    setMenuPageId(null);
                  }}
                  className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
                >
                  <Copy className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                  <span>Duplicate</span>
                </button>
                <button
                  type="button"
                  onClick={() => handleCreateChild(page.id)}
                  className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
                >
                  <FilePlus2 className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                  <span>Add sub-page</span>
                </button>
                <div className="my-1 border-t border-[var(--border)]" />
                <button
                  type="button"
                  onClick={() => {
                    trashPage(page.id);
                    setMenuPageId(null);
                  }}
                  className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[#D44C47] hover:bg-[#FDEBEC] dark:hover:bg-[#3A2222]"
                >
                  <Trash2 className="h-3.5 w-3.5" />
                  <span>Move to Trash</span>
                </button>
              </div>
            </>
          )}

          {/* Nested Children */}
          {isExpanded && (
            <div>
              {hasChildren ? (
                renderTreeNodes(children, depth + 1)
              ) : (
                <div
                  style={{ paddingLeft: `${28 + depth * 14}px` }}
                  className="py-1 text-[12px] text-[var(--muted-foreground)]/60"
                >
                  No pages inside
                </div>
              )}
            </div>
          )}
        </div>
      );
    });
  };

  if (!open) return null;

  const sidebarContent = (
    <aside
      aria-label="Workspace navigation"
      className="flex h-full w-[256px] shrink-0 flex-col border-r border-[var(--border)] bg-[var(--sidebar-bg)] select-none"
    >
      {/* Workspace Brand Row */}
      <div className="flex h-[45px] shrink-0 items-center justify-between px-3">
        <button
          type="button"
          onClick={() => handleSelectAndMaybeClose(tree[0]?.page.id ?? workspace.activePageId)}
          className="flex min-w-0 items-center gap-2 rounded-md px-1.5 py-1 hover:bg-[var(--surface-hover)] transition-colors"
        >
          <span className="flex h-5 w-5 shrink-0 items-center justify-center rounded-[5px] bg-[#37352F] text-[11px] font-bold text-white dark:bg-[#EBEBEB] dark:text-[#191919]">
            F
          </span>
          <span className="truncate text-[13.5px] font-semibold tracking-tight text-[var(--foreground)]">
            {workspace.workspaceName}
          </span>
        </button>

        <button
          type="button"
          aria-label="Collapse sidebar"
          onClick={onClose}
          className="flex h-7 w-7 shrink-0 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
        >
          <ChevronsLeft className="h-4 w-4" />
        </button>
      </div>

      {/* Primary Quick Triggers */}
      <div className="space-y-0.5 px-2 pb-2">
        <button
          type="button"
          onClick={onOpenSearch}
          className="flex h-[30px] w-full items-center justify-between rounded-md px-2 text-[13.5px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
        >
          <span className="flex items-center gap-2">
            <Search className="h-3.5 w-3.5" />
            <span>Search</span>
          </span>
          <kbd className="rounded border border-[var(--border)] bg-[var(--background)] px-1 py-0.2 font-mono text-[10px] text-[var(--muted-foreground)]">
            {typeof navigator !== 'undefined' && /mac|iphone|ipad/i.test(navigator.platform || navigator.userAgent)
              ? '⌘K'
              : 'Ctrl+K'}
          </kbd>
        </button>

        <button
          type="button"
          onClick={() => {
            createPage({ kind: 'page', title: '' });
            if (typeof window !== 'undefined' && window.innerWidth < 768) onClose();
          }}
          className="flex h-[30px] w-full items-center gap-2 rounded-md px-2 text-[13.5px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
        >
          <FilePlus2 className="h-3.5 w-3.5" />
          <span>New page</span>
        </button>

        <button
          type="button"
          onClick={() => {
            createPage({ kind: 'database', title: 'Untitled Database' });
            if (typeof window !== 'undefined' && window.innerWidth < 768) onClose();
          }}
          className="flex h-[30px] w-full items-center gap-2 rounded-md px-2 text-[13.5px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
        >
          <Database className="h-3.5 w-3.5" />
          <span>New database</span>
        </button>
      </div>

      {/* Scrollable Page Tree */}
      <div className="flex-1 overflow-y-auto px-2 py-1 space-y-4">
        {/* Favorites Section */}
        {favoritePages.length > 0 && (
          <div>
            <div className="mb-1 px-2 text-[11px] font-semibold tracking-wide text-[var(--muted-foreground)]/80">
              Favorites
            </div>
            <div className="space-y-0.5">
              {favoritePages.map((page) => {
                const isActive = workspace.activePageId === page.id;
                return (
                  <button
                    key={page.id}
                    type="button"
                    onClick={() => handleSelectAndMaybeClose(page.id)}
                    className={`flex h-[30px] w-full items-center gap-2 rounded-md px-2 text-left text-[13.5px] transition-colors ${
                      isActive
                        ? 'bg-[var(--surface-hover)] font-medium text-[var(--foreground)]'
                        : 'text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]/75 hover:text-[var(--foreground)]'
                    }`}
                  >
                    <span className="flex h-4 w-4 shrink-0 items-center justify-center text-[13.5px] leading-none">
                      {page.icon ? (
                        page.icon
                      ) : page.kind === 'database' ? (
                        <Table2 className="h-3.5 w-3.5" />
                      ) : (
                        <FileText className="h-3.5 w-3.5" />
                      )}
                    </span>
                    <span className="truncate">{page.title || 'Untitled'}</span>
                  </button>
                );
              })}
            </div>
          </div>
        )}

        {/* Private Hierarchical Page Tree */}
        <div>
          <div className="group/sec mb-1 flex items-center justify-between px-2">
            <span className="text-[11px] font-semibold tracking-wide text-[var(--muted-foreground)]/80">
              Private
            </span>
            <button
              type="button"
              aria-label="Add root page"
              onClick={() => createPage({ kind: 'page', title: '' })}
              className="flex h-5 w-5 items-center justify-center rounded text-[var(--muted-foreground)] opacity-0 group-hover/sec:opacity-100 hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
            >
              <Plus className="h-3.5 w-3.5" />
            </button>
          </div>
          <div className="space-y-0.5">
            {tree.length > 0 ? (
              renderTreeNodes(tree, 0)
            ) : (
              <div className="px-2 py-2 text-xs text-[var(--muted-foreground)]">
                No pages yet. Click New page above.
              </div>
            )}
          </div>
        </div>
      </div>

      {/* Bottom Utility Rows */}
      <div className="shrink-0 space-y-0.5 border-t border-[var(--border)] px-2 py-2">
        <PWAInstallButton />

        <button
          type="button"
          onClick={onOpenTemplates}
          className="flex h-[30px] w-full items-center gap-2 rounded-md px-2 text-[13px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
        >
          <LayoutTemplate className="h-3.5 w-3.5" />
          <span>Templates</span>
        </button>

        <button
          type="button"
          onClick={onOpenLocalSync}
          className="flex h-[30px] w-full items-center gap-2 rounded-md px-2 text-[13px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
        >
          <FolderSync className="h-3.5 w-3.5" />
          <span>Local Sync &amp; Backup</span>
        </button>

        <button
          type="button"
          onClick={onOpenTrash}
          className="flex h-[30px] w-full items-center justify-between rounded-md px-2 text-[13px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
        >
          <span className="flex items-center gap-2">
            <Trash2 className="h-3.5 w-3.5" />
            <span>Trash</span>
          </span>
          {trashedCount > 0 && (
            <span className="rounded bg-[var(--surface-hover)] px-1.5 py-0.2 text-[11px] font-medium tabular-nums text-[var(--muted-foreground)]">
              {trashedCount}
            </span>
          )}
        </button>
      </div>
    </aside>
  );

  return (
    <>
      {/* Desktop docked rail */}
      <div className="hidden md:flex h-full shrink-0">{sidebarContent}</div>

      {/* Mobile slide-over drawer */}
      <div
        className="fixed inset-0 z-40 flex md:hidden bg-black/30 dark:bg-black/55"
        onClick={onClose}
      >
        <div className="h-full" onClick={(e) => e.stopPropagation()}>
          {sidebarContent}
        </div>
      </div>
    </>
  );
};
