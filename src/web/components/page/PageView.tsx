import React, { useCallback, useMemo, useRef } from 'react';
import { Database, FilePlus2 } from 'lucide-react';
import { computeBacklinks } from '../../core/workspaceGraph';
import { EditorBridgeProvider } from '../../editor/EditorBridgeContext';
import { NotionEditor } from '../../editor/NotionEditor';
import { useWorkspace } from '../../store/WorkspaceContext';
import { DatabaseSurface } from '../database/DatabaseSurface';
import { PageHeader } from './PageHeader';

export const PageView: React.FC = () => {
  const { workspace, activePage, updatePage, createPage } = useWorkspace();
  const editorContainerRef = useRef<HTMLDivElement | null>(null);

  const backlinks = useMemo(
    () => (activePage ? computeBacklinks(workspace.pages, activePage.id) : []),
    [workspace.pages, activePage]
  );

  const focusEditor = useCallback(() => {
    const editable = editorContainerRef.current?.querySelector<HTMLElement>('.ProseMirror');
    editable?.focus();
  }, []);

  const renderInlineDatabase = useCallback(
    (databaseId: string) => (
      <DatabaseSurface
        databaseId={databaseId}
        inline
        readOnly={activePage?.locked ?? false}
      />
    ),
    [activePage?.locked]
  );

  if (!activePage || activePage.trashedAt !== null) {
    return (
      <main className="flex flex-1 flex-col items-center justify-center bg-[var(--background)] px-6 text-center">
        <div className="max-w-sm space-y-3">
          <h1 className="text-xl font-semibold text-[var(--foreground)]">No page selected</h1>
          <p className="text-sm text-[var(--muted-foreground)]">
            Create a fresh page or multi-view database to start organizing locally.
          </p>
          <div className="flex items-center justify-center gap-2 pt-2">
            <button
              type="button"
              onClick={() => createPage({ kind: 'page', title: '' })}
              className="inline-flex items-center gap-1.5 rounded-md bg-[var(--accent)] px-3.5 py-2 text-xs font-medium text-white hover:bg-[var(--accent-hover)]"
            >
              <FilePlus2 className="h-3.5 w-3.5" />
              <span>New page</span>
            </button>
            <button
              type="button"
              onClick={() => createPage({ kind: 'database', title: 'Untitled Database' })}
              className="inline-flex items-center gap-1.5 rounded-md border border-[var(--border)] px-3.5 py-2 text-xs font-medium text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
            >
              <Database className="h-3.5 w-3.5" />
              <span>New database</span>
            </button>
          </div>
        </div>
      </main>
    );
  }

  const linkedDbId =
    activePage.kind === 'database' && typeof activePage.dbValues._linkedDatabaseId === 'string'
      ? activePage.dbValues._linkedDatabaseId
      : null;

  const isWide = activePage.fullWidth || activePage.kind === 'database';
  const columnWidthClass = isWide
    ? 'max-w-none px-6 sm:px-[96px]'
    : 'max-w-[708px] mx-auto px-6 sm:px-0';

  return (
    <EditorBridgeProvider renderInlineDatabase={renderInlineDatabase}>
      <main className="flex-1 overflow-y-auto bg-[var(--background)]">
        {/* Single-sheet unified Notion scroll: Cover -> Icon -> Title -> Properties -> Backlinks -> Body */}
        <PageHeader page={activePage} backlinks={backlinks} onTitleEnter={focusEditor} />

        {linkedDbId ? (
          <div className={`${columnWidthClass} mt-5 pb-[30vh]`}>
            <DatabaseSurface databaseId={linkedDbId} readOnly={activePage.locked} />
          </div>
        ) : (
          <div ref={editorContainerRef} className={`${columnWidthClass} mt-4`}>
            <NotionEditor
              key={activePage.id}
              pageId={activePage.id}
              content={activePage.content}
              readOnly={activePage.locked}
              fontStyle={activePage.fontStyle}
              smallText={activePage.smallText}
              onChange={(nextDoc) => updatePage(activePage.id, { content: nextDoc })}
            />
            {/* Signature Notion 30vh clickable bottom breathing space */}
            <div
              role="presentation"
              onClick={focusEditor}
              className="h-[30vh] w-full cursor-text"
            />
          </div>
        )}
      </main>
    </EditorBridgeProvider>
  );
};
