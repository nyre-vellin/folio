import type { DatabaseSchema, PageRecord, ThemeMode, WorkspaceData } from '../types';
import { exportPageToMarkdown } from './markdownCodec';

const DB_NAME = 'folio_offline_notion_db';
const DB_VERSION = 2;
const LEGACY_STORE = 'workspace_state';
const PAGES_STORE = 'pages';
const DATABASES_STORE = 'databases';
const ASSETS_STORE = 'assets';
const META_STORE = 'meta';
const LEGACY_RECORD_KEY = 'primary_workspace';
const LS_FALLBACK_KEY = 'folio_offline_workspace_v1';

export const FOLIO_ASSET_PREFIX = 'folio-asset://';

export interface WorkspaceMetaRecord {
  version: number;
  workspaceName: string;
  activePageId: string;
  themeMode: ThemeMode;
}

export interface DirtyWorkspaceDelta {
  dirtyPages: PageRecord[];
  deletedPageIds: string[];
  dirtyDatabases: DatabaseSchema[];
  deletedDatabaseIds: string[];
  meta: WorkspaceMetaRecord;
}

const objectUrlCache = new Map<string, string>();

function openIndexedDb(): Promise<IDBDatabase> {
  return new Promise((resolve, reject) => {
    if (typeof indexedDB === 'undefined') {
      reject(new Error('IndexedDB is unavailable'));
      return;
    }
    const req = indexedDB.open(DB_NAME, DB_VERSION);
    req.onupgradeneeded = () => {
      const db = req.result;
      if (!db.objectStoreNames.contains(PAGES_STORE)) {
        db.createObjectStore(PAGES_STORE, { keyPath: 'id' });
      }
      if (!db.objectStoreNames.contains(DATABASES_STORE)) {
        db.createObjectStore(DATABASES_STORE, { keyPath: 'id' });
      }
      if (!db.objectStoreNames.contains(ASSETS_STORE)) {
        db.createObjectStore(ASSETS_STORE);
      }
      if (!db.objectStoreNames.contains(META_STORE)) {
        db.createObjectStore(META_STORE);
      }
    };
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error ?? new Error('Failed to open IndexedDB'));
  });
}

function idbReq<T>(req: IDBRequest<T>): Promise<T> {
  return new Promise((resolve, reject) => {
    req.onsuccess = () => resolve(req.result);
    req.onerror = () => reject(req.error);
  });
}

function txComplete(tx: IDBTransaction): Promise<void> {
  return new Promise((resolve, reject) => {
    tx.oncomplete = () => resolve();
    tx.onerror = () => reject(tx.error);
    tx.onabort = () => reject(tx.error ?? new Error('Transaction aborted'));
  });
}

export async function loadWorkspaceFromIndexedDb(): Promise<WorkspaceData | null> {
  try {
    const db = await openIndexedDb();

    // 1. Read from v2 multi-store schema first
    const tx = db.transaction([PAGES_STORE, DATABASES_STORE, META_STORE], 'readonly');
    const [pagesArr, dbsArr, meta] = await Promise.all([
      idbReq<PageRecord[]>(tx.objectStore(PAGES_STORE).getAll()),
      idbReq<DatabaseSchema[]>(tx.objectStore(DATABASES_STORE).getAll()),
      idbReq<WorkspaceMetaRecord | undefined>(tx.objectStore(META_STORE).get('workspace')),
    ]);

    if (pagesArr.length > 0 && meta) {
      const pages: Record<string, PageRecord> = {};
      for (const p of pagesArr) pages[p.id] = p;
      const databases: Record<string, DatabaseSchema> = {};
      for (const d of dbsArr) databases[d.id] = d;
      db.close();
      return {
        version: meta.version ?? 1,
        workspaceName: meta.workspaceName ?? 'Folio Workspace',
        activePageId: pages[meta.activePageId] ? meta.activePageId : pagesArr[0].id,
        themeMode: meta.themeMode ?? 'auto',
        pages,
        databases,
      };
    }

    // 2. Seamless migration from legacy v1 single-blob store if present
    if (db.objectStoreNames.contains(LEGACY_STORE)) {
      const legacyTx = db.transaction(LEGACY_STORE, 'readonly');
      const legacyData = await idbReq<WorkspaceData | undefined>(
        legacyTx.objectStore(LEGACY_STORE).get(LEGACY_RECORD_KEY)
      );
      if (legacyData && legacyData.pages && legacyData.databases) {
        db.close();
        await saveWorkspaceToIndexedDb(legacyData);
        return legacyData;
      }
    }

    db.close();
  } catch {
    // Fallback to localStorage below
  }

  try {
    const raw = localStorage.getItem(LS_FALLBACK_KEY);
    if (!raw) return null;
    const parsed = JSON.parse(raw) as WorkspaceData;
    if (parsed && parsed.pages && parsed.databases) {
      return parsed;
    }
  } catch {
    return null;
  }

  return null;
}

/**
 * Full replace write (used on seed init, JSON backup import, or workspace reset).
 */
export async function saveWorkspaceToIndexedDb(workspace: WorkspaceData): Promise<void> {
  try {
    const db = await openIndexedDb();
    const tx = db.transaction([PAGES_STORE, DATABASES_STORE, META_STORE], 'readwrite');
    const pageStore = tx.objectStore(PAGES_STORE);
    const dbStore = tx.objectStore(DATABASES_STORE);
    const metaStore = tx.objectStore(META_STORE);

    pageStore.clear();
    for (const page of Object.values(workspace.pages)) {
      pageStore.put(page);
    }

    dbStore.clear();
    for (const schema of Object.values(workspace.databases)) {
      dbStore.put(schema);
    }

    const meta: WorkspaceMetaRecord = {
      version: workspace.version,
      workspaceName: workspace.workspaceName,
      activePageId: workspace.activePageId,
      themeMode: workspace.themeMode,
    };
    metaStore.put(meta, 'workspace');

    await txComplete(tx);
    db.close();
  } catch {
    try {
      localStorage.setItem(LS_FALLBACK_KEY, JSON.stringify(workspace));
    } catch {
      // Storage quota full; ignore silently
    }
  }
}

/**
 * Incremental dirty-only write: updates ONLY changed pages/databases + meta,
 * preventing micro-stutters on large workspaces (100+ pages).
 */
export async function saveWorkspaceDeltaToIndexedDb(
  delta: DirtyWorkspaceDelta,
  fullFallback?: WorkspaceData
): Promise<void> {
  try {
    const db = await openIndexedDb();
    const tx = db.transaction([PAGES_STORE, DATABASES_STORE, META_STORE], 'readwrite');
    const pageStore = tx.objectStore(PAGES_STORE);
    const dbStore = tx.objectStore(DATABASES_STORE);
    const metaStore = tx.objectStore(META_STORE);

    for (const page of delta.dirtyPages) {
      pageStore.put(page);
    }
    for (const delId of delta.deletedPageIds) {
      pageStore.delete(delId);
    }
    for (const schema of delta.dirtyDatabases) {
      dbStore.put(schema);
    }
    for (const delDbId of delta.deletedDatabaseIds) {
      dbStore.delete(delDbId);
    }
    metaStore.put(delta.meta, 'workspace');

    await txComplete(tx);
    db.close();
  } catch {
    if (fullFallback) {
      try {
        localStorage.setItem(LS_FALLBACK_KEY, JSON.stringify(fullFallback));
      } catch {
        // Ignore quota errors
      }
    }
  }
}

/**
 * Binary Asset Store: saves pasted screenshots / uploaded images as Blobs in
 * IndexedDB `assets` store instead of bloating document JSON with huge base64 strings.
 */
export async function saveAssetBlob(blob: Blob): Promise<string> {
  const assetId = `asset-${Date.now().toString(36)}-${Math.random().toString(36).slice(2, 8)}`;
  try {
    const db = await openIndexedDb();
    const tx = db.transaction(ASSETS_STORE, 'readwrite');
    tx.objectStore(ASSETS_STORE).put(blob, assetId);
    await txComplete(tx);
    db.close();
    const objectUrl = URL.createObjectURL(blob);
    objectUrlCache.set(assetId, objectUrl);
    return `${FOLIO_ASSET_PREFIX}${assetId}`;
  } catch {
    // Graceful fallback to Data URL if IndexedDB is unavailable
    return new Promise<string>((resolve, reject) => {
      const reader = new FileReader();
      reader.onload = () => resolve(String(reader.result ?? ''));
      reader.onerror = () => reject(reader.error ?? new Error('Failed to read asset'));
      reader.readAsDataURL(blob);
    });
  }
}

export async function resolveAssetUrl(src: string): Promise<string> {
  if (!src.startsWith(FOLIO_ASSET_PREFIX)) return src;
  const assetId = src.slice(FOLIO_ASSET_PREFIX.length);
  const cached = objectUrlCache.get(assetId);
  if (cached) return cached;

  try {
    const db = await openIndexedDb();
    const tx = db.transaction(ASSETS_STORE, 'readonly');
    const blob = await idbReq<Blob | undefined>(tx.objectStore(ASSETS_STORE).get(assetId));
    db.close();
    if (blob instanceof Blob) {
      const url = URL.createObjectURL(blob);
      objectUrlCache.set(assetId, url);
      return url;
    }
  } catch {
    // Fall through
  }
  return '';
}

export interface DirectoryHandleLike {
  name: string;
  getFileHandle(name: string, options?: { create?: boolean }): Promise<{
    createWritable(): Promise<{
      write(data: string): Promise<void>;
      close(): Promise<void>;
    }>;
  }>;
}

export function isLocalFolderSyncSupported(): boolean {
  if (typeof window === 'undefined' || !('showDirectoryPicker' in window)) {
    return false;
  }
  try {
    return window.self === window.top;
  } catch {
    return false;
  }
}

function sanitizeFileName(raw: string): string {
  const cleaned = raw
    .replace(/[<>:"/\\|?*\x00-\x1F]/g, '')
    .replace(/\s+/g, ' ')
    .trim();
  return cleaned.slice(0, 80) || 'Untitled';
}

export async function pickLocalSyncDirectory(): Promise<DirectoryHandleLike> {
  const win = window as unknown as {
    showDirectoryPicker?: (opts?: { mode?: string }) => Promise<DirectoryHandleLike>;
  };
  if (!win.showDirectoryPicker) {
    throw new Error('Your browser does not support the File System Access API. Use Export JSON/Markdown instead.');
  }
  try {
    return await win.showDirectoryPicker({ mode: 'readwrite' });
  } catch (err) {
    if (err instanceof DOMException && err.name === 'SecurityError') {
      throw new Error(
        'Direct folder picking is blocked inside embedded frames. Open Folio in a standalone tab, or use Export/Import JSON & Markdown below.'
      );
    }
    throw err;
  }
}

export async function syncWorkspaceToDirectory(
  dirHandle: DirectoryHandleLike,
  workspace: WorkspaceData
): Promise<{ pagesWritten: number }> {
  const manifestHandle = await dirHandle.getFileHandle('.folio-workspace.json', { create: true });
  const manifestWritable = await manifestHandle.createWritable();
  await manifestWritable.write(JSON.stringify(workspace, null, 2));
  await manifestWritable.close();

  const usedNames = new Set<string>();
  let pagesWritten = 0;

  for (const page of Object.values(workspace.pages)) {
    if (page.trashedAt !== null) continue;
    const base = sanitizeFileName(page.title || 'Untitled');
    let fileName = `${base}.md`;
    let suffix = 2;
    while (usedNames.has(fileName.toLowerCase())) {
      fileName = `${base} (${suffix}).md`;
      suffix++;
    }
    usedNames.add(fileName.toLowerCase());

    const fh = await dirHandle.getFileHandle(fileName, { create: true });
    const writable = await fh.createWritable();
    await writable.write(exportPageToMarkdown(page));
    await writable.close();
    pagesWritten++;
  }

  return { pagesWritten };
}

export function triggerFileDownload(filename: string, content: string, mimeType: string): void {
  const blob = new Blob([content], { type: mimeType });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

export function exportWorkspaceAsJsonFile(workspace: WorkspaceData): void {
  const stamp = new Date().toISOString().slice(0, 10);
  triggerFileDownload(
    `folio-workspace-${stamp}.json`,
    JSON.stringify(workspace, null, 2),
    'application/json;charset=utf-8'
  );
}

export function validateWorkspaceJsonImport(rawText: string): WorkspaceData {
  const parsed = JSON.parse(rawText) as Partial<WorkspaceData>;
  if (!parsed || typeof parsed !== 'object' || !parsed.pages || !parsed.databases) {
    throw new Error('Invalid Folio backup JSON: missing pages or databases.');
  }
  const pageIds = Object.keys(parsed.pages);
  if (pageIds.length === 0) {
    throw new Error('Backup contains no pages.');
  }
  return {
    version: parsed.version ?? 1,
    workspaceName: parsed.workspaceName ?? 'Folio Workspace',
    pages: parsed.pages,
    databases: parsed.databases,
    activePageId:
      parsed.activePageId && parsed.pages[parsed.activePageId]
        ? parsed.activePageId
        : pageIds[0],
    themeMode: parsed.themeMode ?? 'auto',
  };
}
