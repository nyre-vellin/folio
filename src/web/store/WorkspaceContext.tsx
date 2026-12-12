import React, { createContext, useCallback, useContext, useEffect, useMemo, useRef, useState } from 'react';
import type {
  DatabaseColumn,
  DatabaseSchema,
  DatabaseView,
  DatabaseViewType,
  PageRecord,
  PropertyType,
  PropertyValue,
  ThemeMode,
  WorkspaceData,
} from '../types';
import { importMarkdownToPageDraft } from '../core/markdownCodec';
import { createSeedWorkspace } from '../core/seedWorkspace';
import {
  type DirectoryHandleLike,
  isLocalFolderSyncSupported,
  loadWorkspaceFromIndexedDb,
  pickLocalSyncDirectory,
  saveWorkspaceDeltaToIndexedDb,
  saveWorkspaceToIndexedDb,
  syncWorkspaceToDirectory,
} from '../core/storage';
import { WORKSPACE_TEMPLATES } from '../core/templates';
import { collectDescendantIds, reparentOrReorderPage, type TreeDropPosition } from '../core/workspaceGraph';

function makeId(prefix: string): string {
  return `${prefix}-${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 7)}`;
}

export interface CreatePageOptions {
  parentId?: string | null;
  kind?: 'page' | 'database';
  title?: string;
  icon?: string;
  templateId?: string;
  selectAfter?: boolean;
}

export interface WorkspaceContextValue {
  workspace: WorkspaceData;
  isHydrating: boolean;
  activePage: PageRecord | null;
  sidePeekPageId: string | null;
  setSidePeekPageId: (pageId: string | null) => void;
  canGoBack: boolean;
  canGoForward: boolean;
  goBack: () => void;
  goForward: () => void;
  selectPage: (pageId: string) => void;
  movePage: (draggedId: string, targetId: string, position: TreeDropPosition) => void;
  createPage: (opts?: CreatePageOptions) => string;
  createInlineDatabase: (hostPageId: string, title?: string) => string;
  updatePage: (pageId: string, patch: Partial<PageRecord>) => void;
  duplicatePage: (pageId: string) => string | null;
  trashPage: (pageId: string) => void;
  restorePage: (pageId: string) => void;
  deletePagePermanently: (pageId: string) => void;
  emptyTrash: () => void;
  addDatabaseRow: (databaseId: string, initialValues?: Record<string, PropertyValue>, title?: string) => string;
  updateDatabaseRowValue: (rowId: string, columnId: string, value: PropertyValue) => void;
  addDatabaseColumn: (databaseId: string, name: string, type: PropertyType) => string;
  updateDatabaseColumn: (databaseId: string, columnId: string, patch: Partial<DatabaseColumn>) => void;
  deleteDatabaseColumn: (databaseId: string, columnId: string) => void;
  addDatabaseView: (databaseId: string, type: DatabaseViewType, name?: string) => string;
  updateDatabaseView: (databaseId: string, viewId: string, patch: Partial<DatabaseView>) => void;
  deleteDatabaseView: (databaseId: string, viewId: string) => void;
  setActiveDatabaseView: (databaseId: string, viewId: string) => void;
  setThemeMode: (mode: ThemeMode) => void;
  toggleThemeQuick: () => void;
  resolvedDark: boolean;
  importWorkspaceData: (data: WorkspaceData) => void;
  importMarkdownText: (filename: string, rawText: string) => string;
  resetDemoWorkspace: () => void;
  localSyncSupported: boolean;
  localSyncFolderName: string | null;
  lastSyncedAt: number | null;
  connectLocalFolder: () => Promise<void>;
  syncLocalFolderNow: () => Promise<void>;
  toastMessage: string | null;
  showToast: (message: string) => void;
}

const WorkspaceContext = createContext<WorkspaceContextValue | null>(null);

export const WorkspaceProvider: React.FC<{ children: React.ReactNode }> = ({ children }) => {
  const [workspace, setWorkspace] = useState<WorkspaceData>(() => createSeedWorkspace());
  const [isHydrating, setIsHydrating] = useState(true);
  const [sidePeekPageId, setSidePeekPageId] = useState<string | null>(null);
  const [navHistory, setNavHistory] = useState<string[]>(['page-welcome']);
  const [navIndex, setNavIndex] = useState<number>(0);
  const [systemDark, setSystemDark] = useState<boolean>(() =>
    typeof window !== 'undefined' && window.matchMedia
      ? window.matchMedia('(prefers-color-scheme: dark)').matches
      : false
  );
  const [toastMessage, setToastMessage] = useState<string | null>(null);
  const [localSyncFolderName, setLocalSyncFolderName] = useState<string | null>(null);
  const [lastSyncedAt, setLastSyncedAt] = useState<number | null>(null);

  const dirHandleRef = useRef<DirectoryHandleLike | null>(null);
  const toastTimerRef = useRef<number | null>(null);
  const saveTimerRef = useRef<number | null>(null);
  const latestWorkspaceRef = useRef<WorkspaceData>(workspace);
  const persistedSnapshotRef = useRef<WorkspaceData | null>(null);
  const needsFullReplaceRef = useRef(false);
  const hydratedRef = useRef(false);

  latestWorkspaceRef.current = workspace;

  const showToast = useCallback((message: string) => {
    setToastMessage(message);
    if (toastTimerRef.current !== null) {
      window.clearTimeout(toastTimerRef.current);
    }
    toastTimerRef.current = window.setTimeout(() => {
      setToastMessage(null);
    }, 2600);
  }, []);

  const flushIncrementalPersistence = useCallback(() => {
    if (!hydratedRef.current) return;
    const current = latestWorkspaceRef.current;
    const prev = persistedSnapshotRef.current;

    if (!prev || needsFullReplaceRef.current) {
      needsFullReplaceRef.current = false;
      persistedSnapshotRef.current = current;
      void saveWorkspaceToIndexedDb(current);
      return;
    }

    const dirtyPages: PageRecord[] = [];
    const deletedPageIds: string[] = [];
    for (const [id, page] of Object.entries(current.pages)) {
      if (prev.pages[id] !== page) dirtyPages.push(page);
    }
    for (const id of Object.keys(prev.pages)) {
      if (!(id in current.pages)) deletedPageIds.push(id);
    }

    const dirtyDatabases: DatabaseSchema[] = [];
    const deletedDatabaseIds: string[] = [];
    for (const [id, db] of Object.entries(current.databases)) {
      if (prev.databases[id] !== db) dirtyDatabases.push(db);
    }
    for (const id of Object.keys(prev.databases)) {
      if (!(id in current.databases)) deletedDatabaseIds.push(id);
    }

    const metaChanged =
      prev.activePageId !== current.activePageId ||
      prev.themeMode !== current.themeMode ||
      prev.workspaceName !== current.workspaceName ||
      prev.version !== current.version;

    persistedSnapshotRef.current = current;

    if (
      dirtyPages.length === 0 &&
      deletedPageIds.length === 0 &&
      dirtyDatabases.length === 0 &&
      deletedDatabaseIds.length === 0 &&
      !metaChanged
    ) {
      return;
    }

    void saveWorkspaceDeltaToIndexedDb(
      {
        dirtyPages,
        deletedPageIds,
        dirtyDatabases,
        deletedDatabaseIds,
        meta: {
          version: current.version,
          workspaceName: current.workspaceName,
          activePageId: current.activePageId,
          themeMode: current.themeMode,
        },
      },
      current
    );
  }, []);

  // Hydrate from IndexedDB on startup
  useEffect(() => {
    let active = true;
    loadWorkspaceFromIndexedDb()
      .then((loaded) => {
        if (!active) return;
        if (loaded) {
          persistedSnapshotRef.current = loaded;
          setWorkspace(loaded);
          setNavHistory([loaded.activePageId]);
          setNavIndex(0);
        } else {
          // Persist initial starter workspace cleanly once
          needsFullReplaceRef.current = true;
        }
      })
      .finally(() => {
        if (active) {
          hydratedRef.current = true;
          setIsHydrating(false);
        }
      });
    return () => {
      active = false;
    };
  }, []);

  // Incremental per-page debounced IndexedDB persistence (300ms)
  useEffect(() => {
    if (!hydratedRef.current) return;
    if (saveTimerRef.current !== null) {
      window.clearTimeout(saveTimerRef.current);
    }
    saveTimerRef.current = window.setTimeout(() => {
      flushIncrementalPersistence();
    }, 300);

    return () => {
      if (saveTimerRef.current !== null) {
        window.clearTimeout(saveTimerRef.current);
      }
    };
  }, [workspace, flushIncrementalPersistence]);

  useEffect(() => {
    const onVisibility = () => {
      if (document.visibilityState === 'hidden') flushIncrementalPersistence();
    };
    window.addEventListener('beforeunload', flushIncrementalPersistence);
    document.addEventListener('visibilitychange', onVisibility);
    return () => {
      window.removeEventListener('beforeunload', flushIncrementalPersistence);
      document.removeEventListener('visibilitychange', onVisibility);
    };
  }, [flushIncrementalPersistence]);

  // Sync system dark-mode media query (Breeze Light/Dark on KDE Plasma)
  useEffect(() => {
    if (typeof window === 'undefined' || !window.matchMedia) return;
    const mq = window.matchMedia('(prefers-color-scheme: dark)');
    const onChange = (e: MediaQueryListEvent) => setSystemDark(e.matches);
    mq.addEventListener('change', onChange);
    return () => mq.removeEventListener('change', onChange);
  }, []);

  const resolvedDark =
    workspace.themeMode === 'dark' || (workspace.themeMode === 'auto' && systemDark);

  useEffect(() => {
    const root = document.documentElement;
    if (resolvedDark) {
      root.classList.add('dark');
    } else {
      root.classList.remove('dark');
    }
    const themeMeta = document.querySelector<HTMLMetaElement>('meta[name="theme-color"]');
    if (themeMeta) {
      themeMeta.content = resolvedDark ? '#191919' : '#FFFFFF';
    }
  }, [resolvedDark]);

  // Update browser tab title dynamically
  const activePage = workspace.pages[workspace.activePageId] ?? null;
  useEffect(() => {
    if (activePage) {
      document.title = `${activePage.title || 'Untitled'} — Folio`;
    } else {
      document.title = 'Folio — Offline Notion Workspace';
    }
  }, [activePage?.title]);

  const selectPage = useCallback((pageId: string) => {
    setWorkspace((prev) => {
      const target = prev.pages[pageId];
      if (!target || target.trashedAt !== null) return prev;
      if (prev.activePageId === pageId) return prev;
      return { ...prev, activePageId: pageId };
    });
    setSidePeekPageId(null);
    setNavHistory((prev) => {
      if (prev[navIndex] === pageId) return prev;
      const truncated = prev.slice(0, navIndex + 1);
      const next = [...truncated, pageId].slice(-60);
      setNavIndex(next.length - 1);
      return next;
    });
  }, [navIndex]);

  const goBack = useCallback(() => {
    if (navIndex <= 0) return;
    const targetId = navHistory[navIndex - 1];
    if (!targetId || !latestWorkspaceRef.current.pages[targetId]) return;
    setNavIndex((i) => Math.max(0, i - 1));
    setWorkspace((prev) => ({ ...prev, activePageId: targetId }));
    setSidePeekPageId(null);
  }, [navHistory, navIndex]);

  const goForward = useCallback(() => {
    if (navIndex >= navHistory.length - 1) return;
    const targetId = navHistory[navIndex + 1];
    if (!targetId || !latestWorkspaceRef.current.pages[targetId]) return;
    setNavIndex((i) => Math.min(navHistory.length - 1, i + 1));
    setWorkspace((prev) => ({ ...prev, activePageId: targetId }));
    setSidePeekPageId(null);
  }, [navHistory, navIndex]);

  const movePage = useCallback((draggedId: string, targetId: string, position: TreeDropPosition) => {
    setWorkspace((prev) => {
      const nextPages = reparentOrReorderPage(prev.pages, draggedId, targetId, position);
      if (nextPages === prev.pages) return prev;
      return { ...prev, pages: nextPages };
    });
  }, []);

  const createPage = useCallback((opts: CreatePageOptions = {}): string => {
    const now = Date.now();
    const tpl = opts.templateId
      ? WORKSPACE_TEMPLATES.find((t) => t.id === opts.templateId)
      : undefined;
    const kind = opts.kind ?? tpl?.kind ?? 'page';
    const pageId = makeId('page');

    setWorkspace((prev) => {
      const nextPages = { ...prev.pages };
      const nextDatabases = { ...prev.databases };
      const siblingCount = Object.values(prev.pages).filter(
        (p) => p.parentId === (opts.parentId ?? null) && p.databaseId === null && p.trashedAt === null
      ).length;

      let linkedDbId: string | undefined;

      if (kind === 'database') {
        const dbId = makeId('db');
        linkedDbId = dbId;
        const columns: DatabaseColumn[] = tpl?.databaseColumns
          ? structuredClone(tpl.databaseColumns)
          : [
              { id: 'title', name: 'Name', type: 'title', width: 240 },
              {
                id: 'status',
                name: 'Status',
                type: 'status',
                width: 140,
                options: [
                  { id: makeId('opt'), name: 'Not Started', color: 'gray' },
                  { id: makeId('opt'), name: 'In Progress', color: 'blue' },
                  { id: makeId('opt'), name: 'Done', color: 'green' },
                ],
              },
              {
                id: 'tags',
                name: 'Tags',
                type: 'multiSelect',
                width: 160,
                options: [
                  { id: makeId('opt'), name: 'General', color: 'purple' },
                  { id: makeId('opt'), name: 'Priority', color: 'orange' },
                ],
              },
              { id: 'due', name: 'Date', type: 'date', width: 130 },
              { id: 'done', name: 'Done', type: 'checkbox', width: 85 },
            ];

        const statusCol = columns.find((c) => c.type === 'status' || c.type === 'select');
        const rowIds: string[] = [];
        const samples = tpl?.sampleRows ?? [
          { title: 'First Item', icon: '📄', dbValues: { status: 'Not Started', done: false } },
          { title: 'Second Item', icon: '📄', dbValues: { status: 'In Progress', done: false } },
        ];

        samples.forEach((sample, idx) => {
          const rowId = makeId('row');
          rowIds.push(rowId);
          nextPages[rowId] = {
            id: rowId,
            parentId: pageId,
            databaseId: dbId,
            kind: 'page',
            title: sample.title,
            icon: sample.icon,
            cover: null,
            favorite: false,
            locked: false,
            fontStyle: 'default',
            smallText: false,
            fullWidth: false,
            pageProperties: [],
            dbValues: { ...sample.dbValues },
            content: { type: 'doc', content: [{ type: 'paragraph' }] },
            trashedAt: null,
            createdAt: now + idx,
            updatedAt: now + idx,
            order: idx,
          };
        });

        const tableViewId = makeId('view');
        const boardViewId = makeId('view');
        const galleryViewId = makeId('view');

        nextDatabases[dbId] = {
          id: dbId,
          title: opts.title ?? tpl?.name ?? 'Untitled Database',
          columns,
          views: [
            {
              id: tableViewId,
              name: 'Table',
              type: 'table',
              filters: [],
              sorts: [],
              visiblePropertyIds: columns.map((c) => c.id),
              aggregations: { title: 'count' },
            },
            {
              id: boardViewId,
              name: 'Board',
              type: 'board',
              filters: [],
              sorts: [],
              groupByColumnId: statusCol?.id,
              visiblePropertyIds: columns.filter((c) => c.id !== 'title' && c.id !== statusCol?.id).slice(0, 3).map((c) => c.id),
            },
            {
              id: galleryViewId,
              name: 'Gallery',
              type: 'gallery',
              filters: [],
              sorts: [],
              visiblePropertyIds: columns.filter((c) => c.id !== 'title').slice(0, 3).map((c) => c.id),
              cardCover: 'cover',
            },
          ],
          activeViewId: tableViewId,
          rowIds,
        };
      }

      nextPages[pageId] = {
        id: pageId,
        parentId: opts.parentId ?? null,
        databaseId: null,
        kind,
        title: opts.title ?? tpl?.name ?? (kind === 'database' ? 'Untitled Database' : 'Untitled'),
        icon: opts.icon ?? tpl?.icon ?? (kind === 'database' ? '🗂️' : ''),
        cover: tpl?.cover ? structuredClone(tpl.cover) : null,
        favorite: false,
        locked: false,
        fontStyle: tpl?.fontStyle ?? 'default',
        smallText: false,
        fullWidth: kind === 'database',
        pageProperties: tpl?.pageProperties ? structuredClone(tpl.pageProperties) : [],
        dbValues: linkedDbId ? { _linkedDatabaseId: linkedDbId } : {},
        content: tpl?.content
          ? structuredClone(tpl.content)
          : { type: 'doc', content: [{ type: 'paragraph' }] },
        trashedAt: null,
        createdAt: now,
        updatedAt: now,
        order: siblingCount,
      };

      return {
        ...prev,
        pages: nextPages,
        databases: nextDatabases,
        activePageId: opts.selectAfter === false ? prev.activePageId : pageId,
      };
    });

    if (opts.selectAfter !== false) {
      setSidePeekPageId(null);
      setNavHistory((prev) => {
        const next = [...prev.slice(0, navIndex + 1), pageId].slice(-60);
        setNavIndex(next.length - 1);
        return next;
      });
    }

    return pageId;
  }, [navIndex]);

  const createInlineDatabase = useCallback((hostPageId: string, title = 'Inline Database'): string => {
    const now = Date.now();
    const dbId = makeId('db');
    const row1Id = makeId('row');
    const row2Id = makeId('row');
    const tableViewId = makeId('view');
    const boardViewId = makeId('view');

    const schema: DatabaseSchema = {
      id: dbId,
      title,
      columns: [
        { id: 'title', name: 'Name', type: 'title', width: 220 },
        {
          id: 'status',
          name: 'Status',
          type: 'status',
          width: 135,
          options: [
            { id: makeId('opt'), name: 'To Do', color: 'gray' },
            { id: makeId('opt'), name: 'In Progress', color: 'blue' },
            { id: makeId('opt'), name: 'Done', color: 'green' },
          ],
        },
        { id: 'done', name: 'Done', type: 'checkbox', width: 85 },
      ],
      views: [
        {
          id: tableViewId,
          name: 'Table',
          type: 'table',
          filters: [],
          sorts: [],
          visiblePropertyIds: ['title', 'status', 'done'],
          aggregations: { title: 'count', done: 'percentChecked' },
        },
        {
          id: boardViewId,
          name: 'Board',
          type: 'board',
          filters: [],
          sorts: [],
          groupByColumnId: 'status',
          visiblePropertyIds: ['done'],
        },
      ],
      activeViewId: tableViewId,
      rowIds: [row1Id, row2Id],
    };

    setWorkspace((prev) => ({
      ...prev,
      databases: { ...prev.databases, [dbId]: schema },
      pages: {
        ...prev.pages,
        [row1Id]: {
          id: row1Id,
          parentId: hostPageId,
          databaseId: dbId,
          kind: 'page',
          title: 'First entry',
          icon: '📄',
          cover: null,
          favorite: false,
          locked: false,
          fontStyle: 'default',
          smallText: false,
          fullWidth: false,
          pageProperties: [],
          dbValues: { status: 'To Do', done: false },
          content: { type: 'doc', content: [{ type: 'paragraph' }] },
          trashedAt: null,
          createdAt: now,
          updatedAt: now,
          order: 0,
        },
        [row2Id]: {
          id: row2Id,
          parentId: hostPageId,
          databaseId: dbId,
          kind: 'page',
          title: 'Second entry',
          icon: '📄',
          cover: null,
          favorite: false,
          locked: false,
          fontStyle: 'default',
          smallText: false,
          fullWidth: false,
          pageProperties: [],
          dbValues: { status: 'In Progress', done: false },
          content: { type: 'doc', content: [{ type: 'paragraph' }] },
          trashedAt: null,
          createdAt: now + 1,
          updatedAt: now + 1,
          order: 1,
        },
      },
    }));

    return dbId;
  }, []);

  const updatePage = useCallback((pageId: string, patch: Partial<PageRecord>) => {
    setWorkspace((prev) => {
      const existing = prev.pages[pageId];
      if (!existing) return prev;
      const updated: PageRecord = {
        ...existing,
        ...patch,
        updatedAt: Date.now(),
      };
      const nextDatabases = { ...prev.databases };
      // Keep full-page database title synced with page title
      const linkedDbId = existing.dbValues._linkedDatabaseId;
      if (typeof linkedDbId === 'string' && patch.title !== undefined && nextDatabases[linkedDbId]) {
        nextDatabases[linkedDbId] = {
          ...nextDatabases[linkedDbId],
          title: patch.title || 'Untitled Database',
        };
      }
      return {
        ...prev,
        pages: { ...prev.pages, [pageId]: updated },
        databases: nextDatabases,
      };
    });
  }, []);

  const duplicatePage = useCallback((pageId: string): string | null => {
    const src = latestWorkspaceRef.current.pages[pageId];
    if (!src) return null;
    const copyId = makeId('page');
    const now = Date.now();
    setWorkspace((prev) => {
      const original = prev.pages[pageId];
      if (!original) return prev;
      const copy: PageRecord = {
        ...structuredClone(original),
        id: copyId,
        title: `${original.title || 'Untitled'} (Copy)`,
        favorite: false,
        locked: false,
        createdAt: now,
        updatedAt: now,
        order: original.order + 1,
      };
      return {
        ...prev,
        pages: { ...prev.pages, [copyId]: copy },
        activePageId: copyId,
      };
    });
    showToast('Page duplicated');
    return copyId;
  }, [showToast]);

  const trashPage = useCallback((pageId: string) => {
    const now = Date.now();
    setWorkspace((prev) => {
      const target = prev.pages[pageId];
      if (!target) return prev;

      const descendants = collectDescendantIds(prev.pages, pageId);
      const toTrash = new Set([pageId, ...descendants]);
      const nextPages = { ...prev.pages };
      for (const id of toTrash) {
        if (nextPages[id]) {
          nextPages[id] = { ...nextPages[id], trashedAt: now, favorite: false };
        }
      }

      let nextActive = prev.activePageId;
      if (toTrash.has(prev.activePageId)) {
        const remaining = Object.values(nextPages).find(
          (p) => p.trashedAt === null && p.databaseId === null
        );
        nextActive = remaining ? remaining.id : '';
      }

      return { ...prev, pages: nextPages, activePageId: nextActive };
    });

    if (sidePeekPageId === pageId) {
      setSidePeekPageId(null);
    }
    showToast('Moved to Trash');
  }, [sidePeekPageId, showToast]);

  const restorePage = useCallback((pageId: string) => {
    setWorkspace((prev) => {
      const target = prev.pages[pageId];
      if (!target) return prev;
      const descendants = collectDescendantIds(prev.pages, pageId);
      const nextPages = { ...prev.pages };
      for (const id of [pageId, ...descendants]) {
        if (nextPages[id]) {
          nextPages[id] = { ...nextPages[id], trashedAt: null };
        }
      }
      // If parent is still trashed, detach to root
      if (target.parentId && nextPages[target.parentId]?.trashedAt !== null) {
        nextPages[pageId] = { ...nextPages[pageId], parentId: null };
      }
      return { ...prev, pages: nextPages, activePageId: pageId };
    });
    showToast('Page restored');
  }, [showToast]);

  const deletePagePermanently = useCallback((pageId: string) => {
    setWorkspace((prev) => {
      const descendants = collectDescendantIds(prev.pages, pageId);
      const toRemove = new Set([pageId, ...descendants]);
      const nextPages = { ...prev.pages };
      const nextDbs = { ...prev.databases };

      for (const id of toRemove) {
        const p = nextPages[id];
        if (p?.databaseId && nextDbs[p.databaseId]) {
          nextDbs[p.databaseId] = {
            ...nextDbs[p.databaseId],
            rowIds: nextDbs[p.databaseId].rowIds.filter((r) => r !== id),
          };
        }
        delete nextPages[id];
      }
      return { ...prev, pages: nextPages, databases: nextDbs };
    });
    showToast('Deleted permanently');
  }, [showToast]);

  const emptyTrash = useCallback(() => {
    setWorkspace((prev) => {
      const nextPages = { ...prev.pages };
      const nextDbs = { ...prev.databases };
      for (const [id, page] of Object.entries(nextPages)) {
        if (page.trashedAt !== null) {
          if (page.databaseId && nextDbs[page.databaseId]) {
            nextDbs[page.databaseId] = {
              ...nextDbs[page.databaseId],
              rowIds: nextDbs[page.databaseId].rowIds.filter((r) => r !== id),
            };
          }
          delete nextPages[id];
        }
      }
      return { ...prev, pages: nextPages, databases: nextDbs };
    });
    showToast('Trash emptied');
  }, [showToast]);

  const addDatabaseRow = useCallback(
    (databaseId: string, initialValues: Record<string, PropertyValue> = {}, title = 'Untitled'): string => {
      const rowId = makeId('row');
      const now = Date.now();
      setWorkspace((prev) => {
        const db = prev.databases[databaseId];
        if (!db) return prev;
        const ownerPage = Object.values(prev.pages).find(
          (p) => p.dbValues._linkedDatabaseId === databaseId
        );
        const newRow: PageRecord = {
          id: rowId,
          parentId: ownerPage?.id ?? prev.activePageId ?? null,
          databaseId,
          kind: 'page',
          title,
          icon: '📄',
          cover: null,
          favorite: false,
          locked: false,
          fontStyle: 'default',
          smallText: false,
          fullWidth: false,
          pageProperties: [],
          dbValues: { ...initialValues },
          content: { type: 'doc', content: [{ type: 'paragraph' }] },
          trashedAt: null,
          createdAt: now,
          updatedAt: now,
          order: db.rowIds.length,
        };
        return {
          ...prev,
          pages: { ...prev.pages, [rowId]: newRow },
          databases: {
            ...prev.databases,
            [databaseId]: { ...db, rowIds: [...db.rowIds, rowId] },
          },
        };
      });
      return rowId;
    },
    []
  );

  const updateDatabaseRowValue = useCallback(
    (rowId: string, columnId: string, value: PropertyValue) => {
      setWorkspace((prev) => {
        const row = prev.pages[rowId];
        if (!row) return prev;
        if (columnId === 'title') {
          return {
            ...prev,
            pages: {
              ...prev.pages,
              [rowId]: { ...row, title: String(value ?? ''), updatedAt: Date.now() },
            },
          };
        }
        return {
          ...prev,
          pages: {
            ...prev.pages,
            [rowId]: {
              ...row,
              dbValues: { ...row.dbValues, [columnId]: value },
              updatedAt: Date.now(),
            },
          },
        };
      });
    },
    []
  );

  const addDatabaseColumn = useCallback(
    (databaseId: string, name: string, type: PropertyType): string => {
      const colId = makeId('col');
      const newCol: DatabaseColumn = {
        id: colId,
        name: name.trim() || 'Property',
        type,
        width: type === 'checkbox' ? 90 : type === 'number' ? 110 : 145,
        options:
          type === 'select' || type === 'multiSelect' || type === 'status'
            ? [
                { id: makeId('opt'), name: 'Option 1', color: 'blue' },
                { id: makeId('opt'), name: 'Option 2', color: 'green' },
              ]
            : undefined,
      };

      setWorkspace((prev) => {
        const db = prev.databases[databaseId];
        if (!db) return prev;
        return {
          ...prev,
          databases: {
            ...prev.databases,
            [databaseId]: {
              ...db,
              columns: [...db.columns, newCol],
              views: db.views.map((v) => ({
                ...v,
                visiblePropertyIds: [...v.visiblePropertyIds, colId],
              })),
            },
          },
        };
      });
      return colId;
    },
    []
  );

  const updateDatabaseColumn = useCallback(
    (databaseId: string, columnId: string, patch: Partial<DatabaseColumn>) => {
      setWorkspace((prev) => {
        const db = prev.databases[databaseId];
        if (!db) return prev;
        return {
          ...prev,
          databases: {
            ...prev.databases,
            [databaseId]: {
              ...db,
              columns: db.columns.map((c) => (c.id === columnId ? { ...c, ...patch } : c)),
            },
          },
        };
      });
    },
    []
  );

  const deleteDatabaseColumn = useCallback((databaseId: string, columnId: string) => {
    setWorkspace((prev) => {
      const db = prev.databases[databaseId];
      if (!db || columnId === 'title') return prev;
      return {
        ...prev,
        databases: {
          ...prev.databases,
          [databaseId]: {
            ...db,
            columns: db.columns.filter((c) => c.id !== columnId),
            views: db.views.map((v) => ({
              ...v,
              visiblePropertyIds: v.visiblePropertyIds.filter((id) => id !== columnId),
              filters: v.filters.filter((f) => f.columnId !== columnId),
              sorts: v.sorts.filter((s) => s.columnId !== columnId),
            })),
          },
        },
      };
    });
  }, []);

  const addDatabaseView = useCallback(
    (databaseId: string, type: DatabaseViewType, name?: string): string => {
      const viewId = makeId('view');
      setWorkspace((prev) => {
        const db = prev.databases[databaseId];
        if (!db) return prev;
        const groupCol = db.columns.find((c) => c.type === 'status' || c.type === 'select');
        const defaultName =
          name || (type === 'table' ? 'Table' : type === 'board' ? 'Board' : 'Gallery');
        const newView: DatabaseView = {
          id: viewId,
          name: defaultName,
          type,
          filters: [],
          sorts: [],
          groupByColumnId: type === 'board' ? groupCol?.id : undefined,
          visiblePropertyIds:
            type === 'table'
              ? db.columns.map((c) => c.id)
              : db.columns.filter((c) => c.id !== 'title').slice(0, 3).map((c) => c.id),
          aggregations: type === 'table' ? { title: 'count' } : undefined,
          cardCover: type === 'gallery' ? 'cover' : undefined,
        };
        return {
          ...prev,
          databases: {
            ...prev.databases,
            [databaseId]: {
              ...db,
              views: [...db.views, newView],
              activeViewId: viewId,
            },
          },
        };
      });
      return viewId;
    },
    []
  );

  const updateDatabaseView = useCallback(
    (databaseId: string, viewId: string, patch: Partial<DatabaseView>) => {
      setWorkspace((prev) => {
        const db = prev.databases[databaseId];
        if (!db) return prev;
        return {
          ...prev,
          databases: {
            ...prev.databases,
            [databaseId]: {
              ...db,
              views: db.views.map((v) => (v.id === viewId ? { ...v, ...patch } : v)),
            },
          },
        };
      });
    },
    []
  );

  const deleteDatabaseView = useCallback((databaseId: string, viewId: string) => {
    setWorkspace((prev) => {
      const db = prev.databases[databaseId];
      if (!db || db.views.length <= 1) return prev;
      const nextViews = db.views.filter((v) => v.id !== viewId);
      const nextActive = db.activeViewId === viewId ? nextViews[0].id : db.activeViewId;
      return {
        ...prev,
        databases: {
          ...prev.databases,
          [databaseId]: { ...db, views: nextViews, activeViewId: nextActive },
        },
      };
    });
  }, []);

  const setActiveDatabaseView = useCallback((databaseId: string, viewId: string) => {
    setWorkspace((prev) => {
      const db = prev.databases[databaseId];
      if (!db) return prev;
      return {
        ...prev,
        databases: {
          ...prev.databases,
          [databaseId]: { ...db, activeViewId: viewId },
        },
      };
    });
  }, []);

  const setThemeMode = useCallback((mode: ThemeMode) => {
    setWorkspace((prev) => ({ ...prev, themeMode: mode }));
  }, []);

  const toggleThemeQuick = useCallback(() => {
    setWorkspace((prev) => {
      const currentlyDark = prev.themeMode === 'dark' || (prev.themeMode === 'auto' && systemDark);
      return { ...prev, themeMode: currentlyDark ? 'light' : 'dark' };
    });
  }, [systemDark]);

  const importWorkspaceData = useCallback((data: WorkspaceData) => {
    needsFullReplaceRef.current = true;
    setWorkspace(data);
    setSidePeekPageId(null);
    setNavHistory([data.activePageId]);
    setNavIndex(0);
    showToast('Workspace restored from backup');
  }, [showToast]);

  const importMarkdownText = useCallback(
    (filename: string, rawText: string): string => {
      const fallbackTitle = filename.replace(/\.(md|markdown|txt)$/i, '') || 'Imported Page';
      const draft = importMarkdownToPageDraft(rawText, fallbackTitle);
      const pageId = makeId('page');
      const now = Date.now();
      setWorkspace((prev) => ({
        ...prev,
        pages: {
          ...prev.pages,
          [pageId]: {
            id: pageId,
            parentId: null,
            databaseId: null,
            kind: 'page',
            title: draft.title,
            icon: draft.icon,
            cover: null,
            favorite: draft.favorite,
            locked: draft.locked,
            fontStyle: 'default',
            smallText: false,
            fullWidth: false,
            pageProperties: [],
            dbValues: {},
            content: draft.content,
            trashedAt: null,
            createdAt: now,
            updatedAt: now,
            order: Object.keys(prev.pages).length,
          },
        },
        activePageId: pageId,
      }));
      showToast(`Imported "${draft.title}"`);
      return pageId;
    },
    [showToast]
  );

  const resetDemoWorkspace = useCallback(() => {
    needsFullReplaceRef.current = true;
    const fresh = createSeedWorkspace();
    setWorkspace(fresh);
    setSidePeekPageId(null);
    setNavHistory([fresh.activePageId]);
    setNavIndex(0);
    showToast('Workspace reset to starter pages');
  }, [showToast]);

  const connectLocalFolder = useCallback(async () => {
    const handle = await pickLocalSyncDirectory();
    dirHandleRef.current = handle;
    setLocalSyncFolderName(handle.name);
    const { pagesWritten } = await syncWorkspaceToDirectory(handle, latestWorkspaceRef.current);
    setLastSyncedAt(Date.now());
    showToast(`Synced ${pagesWritten} pages to "${handle.name}"`);
  }, [showToast]);

  const syncLocalFolderNow = useCallback(async () => {
    if (!dirHandleRef.current) {
      await connectLocalFolder();
      return;
    }
    const { pagesWritten } = await syncWorkspaceToDirectory(
      dirHandleRef.current,
      latestWorkspaceRef.current
    );
    setLastSyncedAt(Date.now());
    showToast(`Synced ${pagesWritten} pages to "${dirHandleRef.current.name}"`);
  }, [connectLocalFolder, showToast]);

  const value = useMemo<WorkspaceContextValue>(
    () => ({
      workspace,
      isHydrating,
      activePage,
      sidePeekPageId,
      setSidePeekPageId,
      canGoBack: navIndex > 0,
      canGoForward: navIndex < navHistory.length - 1,
      goBack,
      goForward,
      selectPage,
      movePage,
      createPage,
      createInlineDatabase,
      updatePage,
      duplicatePage,
      trashPage,
      restorePage,
      deletePagePermanently,
      emptyTrash,
      addDatabaseRow,
      updateDatabaseRowValue,
      addDatabaseColumn,
      updateDatabaseColumn,
      deleteDatabaseColumn,
      addDatabaseView,
      updateDatabaseView,
      deleteDatabaseView,
      setActiveDatabaseView,
      setThemeMode,
      toggleThemeQuick,
      resolvedDark,
      importWorkspaceData,
      importMarkdownText,
      resetDemoWorkspace,
      localSyncSupported: isLocalFolderSyncSupported(),
      localSyncFolderName,
      lastSyncedAt,
      connectLocalFolder,
      syncLocalFolderNow,
      toastMessage,
      showToast,
    }),
    [
      workspace,
      isHydrating,
      activePage,
      sidePeekPageId,
      navIndex,
      navHistory.length,
      goBack,
      goForward,
      selectPage,
      movePage,
      createPage,
      createInlineDatabase,
      updatePage,
      duplicatePage,
      trashPage,
      restorePage,
      deletePagePermanently,
      emptyTrash,
      addDatabaseRow,
      updateDatabaseRowValue,
      addDatabaseColumn,
      updateDatabaseColumn,
      deleteDatabaseColumn,
      addDatabaseView,
      updateDatabaseView,
      deleteDatabaseView,
      setActiveDatabaseView,
      setThemeMode,
      toggleThemeQuick,
      resolvedDark,
      importWorkspaceData,
      importMarkdownText,
      resetDemoWorkspace,
      localSyncFolderName,
      lastSyncedAt,
      connectLocalFolder,
      syncLocalFolderNow,
      toastMessage,
      showToast,
    ]
  );

  return <WorkspaceContext.Provider value={value}>{children}</WorkspaceContext.Provider>;
};

export function useWorkspace(): WorkspaceContextValue {
  const ctx = useContext(WorkspaceContext);
  if (!ctx) {
    throw new Error('useWorkspace must be used within WorkspaceProvider');
  }
  return ctx;
}
