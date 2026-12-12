import React, { useMemo, useState } from 'react';
import { RotateCcw, Search, Trash2, X } from 'lucide-react';
import { useWorkspace } from '../../store/WorkspaceContext';

interface TrashModalProps {
  open: boolean;
  onClose: () => void;
}

export const TrashModal: React.FC<TrashModalProps> = ({ open, onClose }) => {
  const { workspace, restorePage, deletePagePermanently, emptyTrash } = useWorkspace();
  const [filter, setFilter] = useState('');
  const [confirmEmpty, setConfirmEmpty] = useState(false);

  const trashedPages = useMemo(() => {
    const q = filter.trim().toLowerCase();
    return Object.values(workspace.pages)
      .filter((p) => p.trashedAt !== null)
      .filter((p) => !q || (p.title || 'Untitled').toLowerCase().includes(q))
      .sort((a, b) => (b.trashedAt ?? 0) - (a.trashedAt ?? 0));
  }, [workspace.pages, filter]);

  if (!open) return null;

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/35 p-4 dark:bg-black/60"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Trash"
        onClick={(e) => e.stopPropagation()}
        className="flex max-h-[75vh] w-full max-w-[500px] flex-col overflow-hidden rounded-xl bg-[var(--popover-bg)] notion-popover"
      >
        <div className="flex items-center justify-between border-b border-[var(--border)] px-4 py-3">
          <div className="flex items-center gap-2">
            <Trash2 className="h-4 w-4 text-[var(--muted-foreground)]" />
            <h2 className="text-[14.5px] font-semibold text-[var(--foreground)]">Trash</h2>
          </div>
          <button
            type="button"
            aria-label="Close trash"
            onClick={onClose}
            className="flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <X className="h-4 w-4" />
          </button>
        </div>

        {/* Filter input */}
        <div className="flex items-center gap-2 border-b border-[var(--border)] px-4 py-2">
          <Search className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
          <input
            type="text"
            value={filter}
            onChange={(e) => setFilter(e.target.value)}
            placeholder="Filter trashed pages..."
            className="w-full bg-transparent text-xs text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/60 focus:outline-none"
          />
        </div>

        {/* Trashed list */}
        <div className="flex-1 overflow-y-auto p-2">
          {trashedPages.length === 0 ? (
            <div className="py-12 text-center text-xs text-[var(--muted-foreground)]">
              Trash is empty.
            </div>
          ) : (
            <div className="space-y-0.5">
              {trashedPages.map((page) => (
                <div
                  key={page.id}
                  className="flex items-center justify-between gap-2 rounded-lg px-2.5 py-2 hover:bg-[var(--surface-hover)]"
                >
                  <div className="flex min-w-0 items-center gap-2">
                    <span className="text-sm">{page.icon || '📄'}</span>
                    <div className="min-w-0">
                      <div className="truncate text-[13px] font-medium text-[var(--foreground)]">
                        {page.title || 'Untitled'}
                      </div>
                      <div className="text-[11px] tabular-nums text-[var(--muted-foreground)]">
                        Trashed{' '}
                        {page.trashedAt
                          ? new Date(page.trashedAt).toLocaleDateString(undefined, {
                              month: 'short',
                              day: 'numeric',
                            })
                          : ''}
                      </div>
                    </div>
                  </div>

                  <div className="flex shrink-0 items-center gap-1">
                    <button
                      type="button"
                      aria-label={`Restore ${page.title || 'Untitled'}`}
                      onClick={() => restorePage(page.id)}
                      className="inline-flex items-center gap-1 rounded px-2 py-1 text-xs text-[var(--foreground)] hover:bg-[var(--background)] border border-[var(--border)]"
                    >
                      <RotateCcw className="h-3 w-3" />
                      <span>Restore</span>
                    </button>
                    <button
                      type="button"
                      aria-label={`Permanently delete ${page.title || 'Untitled'}`}
                      onClick={() => deletePagePermanently(page.id)}
                      className="flex h-7 w-7 items-center justify-center rounded text-[var(--muted-foreground)] hover:bg-[#FDEBEC] hover:text-[#D44C47] dark:hover:bg-[#3A2222]"
                    >
                      <Trash2 className="h-3.5 w-3.5" />
                    </button>
                  </div>
                </div>
              ))}
            </div>
          )}
        </div>

        {/* Footer */}
        {trashedPages.length > 0 && (
          <div className="flex items-center justify-between border-t border-[var(--border)] bg-[var(--sidebar-bg)] px-4 py-2.5">
            <span className="text-[11px] text-[var(--muted-foreground)]">
              Items stay in Trash until permanently removed.
            </span>
            {!confirmEmpty ? (
              <button
                type="button"
                onClick={() => setConfirmEmpty(true)}
                className="rounded px-2.5 py-1 text-xs font-medium text-[#D44C47] hover:bg-[#FDEBEC] dark:hover:bg-[#3A2222]"
              >
                Empty Trash
              </button>
            ) : (
              <div className="flex items-center gap-1.5">
                <button
                  type="button"
                  onClick={() => {
                    emptyTrash();
                    setConfirmEmpty(false);
                  }}
                  className="rounded bg-[#D44C47] px-2.5 py-1 text-xs font-medium text-white hover:opacity-90"
                >
                  Confirm Empty
                </button>
                <button
                  type="button"
                  onClick={() => setConfirmEmpty(false)}
                  className="rounded px-2 py-1 text-xs text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]"
                >
                  Cancel
                </button>
              </div>
            )}
          </div>
        )}
      </div>
    </div>
  );
};
