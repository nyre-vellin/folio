import React, { useState } from 'react';
import { ChevronsRight, Maximize2, Trash2 } from 'lucide-react';
import { CURATED_EMOJIS } from '../../core/palette';
import { getRowCellValue } from '../../core/databaseEngine';
import { useWorkspace } from '../../store/WorkspaceContext';
import { NotionEditor } from '../../editor/NotionEditor';
import { AssetImage } from '../common/AssetImage';
import { PropertyCell } from './PropertyCell';

export const SidePeekDrawer: React.FC = () => {
  const {
    workspace,
    sidePeekPageId,
    setSidePeekPageId,
    selectPage,
    updatePage,
    updateDatabaseRowValue,
    updateDatabaseColumn,
    trashPage,
  } = useWorkspace();

  const [emojiOpen, setEmojiOpen] = useState(false);

  if (!sidePeekPageId) return null;
  const page = workspace.pages[sidePeekPageId];
  if (!page || page.trashedAt !== null) return null;

  const db = page.databaseId ? workspace.databases[page.databaseId] : null;

  return (
    <div
      className="fixed inset-0 z-40 flex justify-end bg-black/20 dark:bg-black/45"
      onClick={() => setSidePeekPageId(null)}
    >
      <aside
        aria-label="Page side-peek"
        onClick={(e) => e.stopPropagation()}
        className="flex h-full w-full max-w-[580px] flex-col border-l border-[var(--border)] bg-[var(--background)] notion-popover"
      >
        {/* Top bar */}
        <div className="flex h-11 shrink-0 items-center justify-between border-b border-[var(--border)] px-3">
          <div className="flex items-center gap-1">
            <button
              type="button"
              aria-label="Close side-peek"
              onClick={() => setSidePeekPageId(null)}
              className="flex h-7 w-7 items-center justify-center rounded text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
            >
              <ChevronsRight className="h-4 w-4" />
            </button>
            <button
              type="button"
              aria-label="Open as full page"
              onClick={() => selectPage(page.id)}
              className="flex h-7 w-7 items-center justify-center rounded text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
            >
              <Maximize2 className="h-3.5 w-3.5" />
            </button>
          </div>

          <button
            type="button"
            aria-label="Move item to trash"
            onClick={() => trashPage(page.id)}
            className="inline-flex items-center gap-1 rounded px-2 py-1 text-xs text-[var(--muted-foreground)] hover:bg-[#FDEBEC] hover:text-[#D44C47] dark:hover:bg-[#3A2222]"
          >
            <Trash2 className="h-3.5 w-3.5" />
            <span>Delete</span>
          </button>
        </div>

        {/* Scrollable Sheet */}
        <div className="flex-1 overflow-y-auto">
          {page.cover && (
            <div className="h-36 w-full overflow-hidden border-b border-[var(--border)]/60">
              {page.cover.type === 'image' ? (
                <AssetImage
                  src={page.cover.value}
                  alt={page.title || 'Page cover'}
                  className="h-full w-full object-cover"
                />
              ) : (
                <div className="h-full w-full" style={{ background: page.cover.value }} />
              )}
            </div>
          )}

          <div className="px-8 pb-24 pt-6">
            {/* Icon + Title */}
            <div className="relative mb-4">
              <button
                type="button"
                aria-label="Change item icon"
                onClick={() => setEmojiOpen((v) => !v)}
                className="mb-2 flex h-12 w-12 items-center justify-center rounded-lg text-3xl hover:bg-[var(--surface-hover)]"
              >
                {page.icon || '📄'}
              </button>
              {emojiOpen && (
                <>
                  <div className="fixed inset-0 z-20" onClick={() => setEmojiOpen(false)} />
                  <div className="absolute left-0 top-13 z-30 w-64 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-2 notion-popover">
                    <div className="grid grid-cols-8 gap-0.5">
                      {CURATED_EMOJIS.map((em) => (
                        <button
                          key={em}
                          type="button"
                          onClick={() => {
                            updatePage(page.id, { icon: em });
                            setEmojiOpen(false);
                          }}
                          className="flex h-7 w-7 items-center justify-center rounded text-base hover:bg-[var(--surface-hover)]"
                        >
                          {em}
                        </button>
                      ))}
                    </div>
                  </div>
                </>
              )}

              <textarea
                rows={2}
                value={page.title}
                disabled={page.locked}
                onChange={(e) => updatePage(page.id, { title: e.target.value.replace(/\n/g, '') })}
                placeholder="Untitled"
                className="w-full resize-none bg-transparent text-[26px] font-bold leading-snug tracking-tight text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/40 focus:outline-none"
              />
            </div>

            {/* Database Property Table */}
            {db && (
              <div className="mb-6 space-y-1 border-b border-[var(--border)] pb-5">
                {db.columns
                  .filter((c) => c.type !== 'title')
                  .map((col) => (
                    <div key={col.id} className="flex items-center gap-3 py-1">
                      <div className="w-36 shrink-0 truncate text-[13px] text-[var(--muted-foreground)]">
                        {col.name}
                      </div>
                      <div className="min-w-0 flex-1">
                        <PropertyCell
                          column={col}
                          value={getRowCellValue(page, col)}
                          readOnly={page.locked}
                          onChange={(next) => updateDatabaseRowValue(page.id, col.id, next)}
                          onAddOption={(opt) =>
                            updateDatabaseColumn(db.id, col.id, {
                              options: [...(col.options ?? []), opt],
                            })
                          }
                        />
                      </div>
                    </div>
                  ))}
              </div>
            )}

            {/* Rich-Text Body */}
            <div>
              <NotionEditor
                key={page.id}
                pageId={page.id}
                content={page.content}
                readOnly={page.locked}
                fontStyle={page.fontStyle}
                smallText={page.smallText}
                onChange={(nextDoc) => updatePage(page.id, { content: nextDoc })}
              />
            </div>
          </div>
        </div>
      </aside>
    </div>
  );
};
