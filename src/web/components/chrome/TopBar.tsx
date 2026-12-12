import React, { useMemo, useState } from 'react';
import {
  ChevronLeft,
  ChevronRight,
  Lock,
  Menu,
  MoreHorizontal,
  Star,
} from 'lucide-react';
import { getBreadcrumbChain } from '../../core/workspaceGraph';
import { useWorkspace } from '../../store/WorkspaceContext';
import { PageOptionsPopover } from './PageOptionsPopover';

interface TopBarProps {
  sidebarOpen: boolean;
  onToggleSidebar: () => void;
}

function formatEditedShort(ts: number): string {
  const d = new Date(ts);
  const now = new Date();
  const sameDay =
    d.getFullYear() === now.getFullYear() &&
    d.getMonth() === now.getMonth() &&
    d.getDate() === now.getDate();

  if (sameDay) {
    return `Edited ${d.toLocaleTimeString(undefined, { hour: '2-digit', minute: '2-digit' })}`;
  }
  return `Edited ${d.toLocaleDateString(undefined, { month: 'short', day: 'numeric' })}`;
}

export const TopBar: React.FC<TopBarProps> = ({ sidebarOpen, onToggleSidebar }) => {
  const {
    workspace,
    activePage,
    canGoBack,
    canGoForward,
    goBack,
    goForward,
    selectPage,
    updatePage,
    showToast,
  } = useWorkspace();

  const [menuOpen, setMenuOpen] = useState(false);

  const breadcrumbs = useMemo(
    () => (activePage ? getBreadcrumbChain(workspace.pages, activePage.id) : []),
    [workspace.pages, activePage]
  );

  return (
    <header className="relative flex h-[45px] shrink-0 items-center justify-between gap-4 border-b border-[var(--border)]/70 bg-[var(--background)] px-3 select-none">
      {/* Left Zone: Sidebar toggle + History + Breadcrumbs */}
      <div className="flex min-w-0 items-center gap-1">
        {!sidebarOpen && (
          <button
            type="button"
            aria-label="Open sidebar"
            onClick={onToggleSidebar}
            className="flex h-7 w-7 shrink-0 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <Menu className="h-4 w-4" />
          </button>
        )}

        <div className="hidden sm:flex items-center gap-0.5 mr-1">
          <button
            type="button"
            disabled={!canGoBack}
            aria-label="Navigate back"
            onClick={goBack}
            className="flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] disabled:opacity-30"
          >
            <ChevronLeft className="h-4 w-4" />
          </button>
          <button
            type="button"
            disabled={!canGoForward}
            aria-label="Navigate forward"
            onClick={goForward}
            className="flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] disabled:opacity-30"
          >
            <ChevronRight className="h-4 w-4" />
          </button>
        </div>

        {/* Clickable Breadcrumb Trail */}
        <nav aria-label="Page breadcrumb" className="flex min-w-0 items-center gap-1 text-[13px]">
          {breadcrumbs.map((crumb, idx) => {
            const isLast = idx === breadcrumbs.length - 1;
            return (
              <React.Fragment key={crumb.id}>
                {idx > 0 && (
                  <span aria-hidden="true" className="text-[var(--muted-foreground)]/50">
                    /
                  </span>
                )}
                <button
                  type="button"
                  onClick={() => selectPage(crumb.id)}
                  className={`inline-flex max-w-[180px] items-center gap-1 rounded px-1.5 py-0.5 truncate whitespace-nowrap transition-colors ${
                    isLast
                      ? 'font-medium text-[var(--foreground)]'
                      : 'text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]'
                  }`}
                >
                  {crumb.icon && <span className="text-xs leading-none">{crumb.icon}</span>}
                  <span className="truncate">{crumb.title || 'Untitled'}</span>
                </button>
              </React.Fragment>
            );
          })}
        </nav>
      </div>

      {/* Right Zone: Locked indicator, Edited timestamp, Favorite star, ••• menu */}
      {activePage && (
        <div className="flex shrink-0 items-center gap-1">
          {activePage.locked && (
            <button
              type="button"
              onClick={() => {
                updatePage(activePage.id, { locked: false });
                showToast('Page unlocked');
              }}
              className="inline-flex items-center gap-1 rounded-md border border-[var(--border)] bg-[var(--sidebar-bg)] px-2 py-0.5 text-xs font-medium text-[var(--muted-foreground)] hover:text-[var(--foreground)] whitespace-nowrap shrink-0"
            >
              <Lock className="h-3 w-3" />
              <span>Locked</span>
            </button>
          )}

          <span className="hidden md:inline px-1.5 text-[12px] tabular-nums text-[var(--muted-foreground)] whitespace-nowrap shrink-0">
            {formatEditedShort(activePage.updatedAt)}
          </span>

          <button
            type="button"
            aria-label={activePage.favorite ? 'Remove from favorites' : 'Add to favorites'}
            onClick={() => updatePage(activePage.id, { favorite: !activePage.favorite })}
            className="flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <Star
              className={`h-4 w-4 ${
                activePage.favorite ? 'fill-[#EAB308] text-[#EAB308]' : ''
              }`}
            />
          </button>

          <button
            type="button"
            aria-label="Page options"
            aria-expanded={menuOpen}
            onClick={() => setMenuOpen((v) => !v)}
            className="flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <MoreHorizontal className="h-4 w-4" />
          </button>
        </div>
      )}

      {/* Click-outside backdrop + Page Options Popover */}
      {menuOpen && activePage && (
        <>
          <div className="fixed inset-0 z-40" onClick={() => setMenuOpen(false)} />
          <PageOptionsPopover page={activePage} onClose={() => setMenuOpen(false)} />
        </>
      )}
    </header>
  );
};
