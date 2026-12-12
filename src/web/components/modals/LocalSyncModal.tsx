import React, { useRef, useState } from 'react';
import {
  Check,
  Copy,
  Download,
  FileUp,
  FolderOpen,
  HardDrive,
  RefreshCw,
  RotateCcw,
  Terminal,
  Upload,
  X,
} from 'lucide-react';
import { exportWorkspaceAsJsonFile, validateWorkspaceJsonImport } from '../../core/storage';
import { useWorkspace } from '../../store/WorkspaceContext';

interface LocalSyncModalProps {
  open: boolean;
  onClose: () => void;
}

export const LocalSyncModal: React.FC<LocalSyncModalProps> = ({ open, onClose }) => {
  const {
    workspace,
    importWorkspaceData,
    importMarkdownText,
    resetDemoWorkspace,
    localSyncSupported,
    localSyncFolderName,
    lastSyncedAt,
    connectLocalFolder,
    syncLocalFolderNow,
    showToast,
  } = useWorkspace();

  const jsonInputRef = useRef<HTMLInputElement | null>(null);
  const mdInputRef = useRef<HTMLInputElement | null>(null);
  const [syncBusy, setSyncBusy] = useState(false);
  const [errorMsg, setErrorMsg] = useState<string | null>(null);
  const [confirmReset, setConfirmReset] = useState(false);
  const [showKdeDesktop, setShowKdeDesktop] = useState(false);
  const [copiedDesktop, setCopiedDesktop] = useState(false);

  if (!open) return null;

  const appOrigin =
    typeof window !== 'undefined' && window.location.origin
      ? window.location.origin
      : 'http://localhost:3000';

  const kdeDesktopSnippet = `[Desktop Entry]
Name=Folio
Comment=Offline Notion-style Workspace
Exec=chromium --app=${appOrigin} --class=FolioWorkspace --ozone-platform-hint=auto
Terminal=false
Type=Application
Categories=Office;Utility;
StartupWMClass=FolioWorkspace`;

  const activePageCount = Object.values(workspace.pages).filter((p) => p.trashedAt === null).length;
  const dbCount = Object.keys(workspace.databases).length;

  const handleConnectFolder = async () => {
    setErrorMsg(null);
    setSyncBusy(true);
    try {
      await connectLocalFolder();
    } catch (err) {
      if (err instanceof Error && err.name !== 'AbortError') {
        setErrorMsg(err.message);
      }
    } finally {
      setSyncBusy(false);
    }
  };

  const handleSyncNow = async () => {
    setErrorMsg(null);
    setSyncBusy(true);
    try {
      await syncLocalFolderNow();
    } catch (err) {
      if (err instanceof Error && err.name !== 'AbortError') {
        setErrorMsg(err.message);
      }
    } finally {
      setSyncBusy(false);
    }
  };

  const handleImportJson = async (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    e.target.value = '';
    if (!file) return;
    setErrorMsg(null);
    try {
      const text = await file.text();
      const validated = validateWorkspaceJsonImport(text);
      importWorkspaceData(validated);
      onClose();
    } catch (err) {
      setErrorMsg(err instanceof Error ? err.message : 'Failed to import JSON backup.');
    }
  };

  const handleImportMarkdown = async (e: React.ChangeEvent<HTMLInputElement>) => {
    const files = Array.from(e.target.files ?? []);
    e.target.value = '';
    if (files.length === 0) return;
    setErrorMsg(null);
    try {
      for (const file of files) {
        const text = await file.text();
        importMarkdownText(file.name, text);
      }
      onClose();
    } catch (err) {
      setErrorMsg(err instanceof Error ? err.message : 'Failed to import Markdown file.');
    }
  };

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/35 p-4 dark:bg-black/60"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Local sync and backup"
        onClick={(e) => e.stopPropagation()}
        className="w-full max-w-[540px] max-h-[90vh] overflow-y-auto rounded-xl border border-[var(--border)] bg-[var(--popover-bg)] notion-popover"
      >
        <input
          ref={jsonInputRef}
          type="file"
          accept=".json,application/json"
          onChange={handleImportJson}
          className="hidden"
        />
        <input
          ref={mdInputRef}
          type="file"
          accept=".md,.markdown,.txt"
          multiple
          onChange={handleImportMarkdown}
          className="hidden"
        />

        {/* Header */}
        <div className="flex items-center justify-between border-b border-[var(--border)] px-5 py-3.5">
          <div>
            <h2 className="text-[15px] font-semibold text-[var(--foreground)]">
              Local Storage &amp; Sync
            </h2>
            <p className="text-xs text-[var(--muted-foreground)]">
              100% offline. All data lives privately on your device — no accounts or servers.
            </p>
          </div>
          <button
            type="button"
            aria-label="Close local storage modal"
            onClick={onClose}
            className="flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <X className="h-4 w-4" />
          </button>
        </div>

        <div className="space-y-4 p-5">
          {errorMsg && (
            <div className="rounded-lg border border-[#D44C47]/40 bg-[#FDEBEC] px-3 py-2 text-xs text-[#D44C47] dark:bg-[#3A2222] dark:text-[#FF7369]">
              {errorMsg}
            </div>
          )}

          {/* Browser IndexedDB Summary */}
          <div className="rounded-lg border border-[var(--border)] bg-[var(--background)] p-3.5">
            <div className="flex items-center justify-between">
              <div className="flex items-center gap-2 text-[13.5px] font-medium text-[var(--foreground)]">
                <HardDrive className="h-4 w-4 text-[var(--muted-foreground)]" />
                <span>Browser IndexedDB Auto-Save</span>
              </div>
              <span className="text-[11.5px] tabular-nums text-[var(--muted-foreground)]">
                {activePageCount} pages · {dbCount} databases
              </span>
            </div>
            <p className="mt-1 text-xs text-[var(--muted-foreground)]">
              Decoupled multi-store IndexedDB (
              <code className="rounded bg-[var(--sidebar-bg)] px-1 py-0.5 font-mono text-[11px]">pages</code>,{' '}
              <code className="rounded bg-[var(--sidebar-bg)] px-1 py-0.5 font-mono text-[11px]">databases</code>,{' '}
              <code className="rounded bg-[var(--sidebar-bg)] px-1 py-0.5 font-mono text-[11px]">assets</code>
              ) persists only edited records on a 300ms debounce, storing images as binary Blobs offline.
            </p>
          </div>

          {/* Local Folder Sync (File System Access API) */}
          <div className="rounded-lg border border-[var(--border)] bg-[var(--background)] p-3.5">
            <div className="flex items-center justify-between gap-2">
              <div className="flex items-center gap-2 text-[13.5px] font-medium text-[var(--foreground)]">
                <FolderOpen className="h-4 w-4 text-[var(--muted-foreground)]" />
                <span>Local Folder Mirror</span>
              </div>
              {localSyncFolderName && (
                <span className="rounded bg-[var(--surface-hover)] px-2 py-0.5 font-mono text-[11px] text-[var(--foreground)]">
                  {localSyncFolderName}
                </span>
              )}
            </div>
            <p className="mt-1 text-xs text-[var(--muted-foreground)]">
              Mirror your workspace directly to a folder on disk as clean Markdown (
              <code className="rounded bg-[var(--sidebar-bg)] px-1 py-0.5 font-mono text-[11px]">.md</code>
              ) files plus a lossless{' '}
              <code className="rounded bg-[var(--sidebar-bg)] px-1 py-0.5 font-mono text-[11px]">
                .folio-workspace.json
              </code>{' '}
              snapshot.
            </p>

            {localSyncSupported ? (
              <div className="mt-3 flex flex-wrap items-center gap-2">
                <button
                  type="button"
                  disabled={syncBusy}
                  onClick={handleConnectFolder}
                  className="inline-flex items-center gap-1.5 rounded-md bg-[var(--accent)] px-3 py-1.5 text-xs font-medium text-white hover:bg-[var(--accent-hover)] disabled:opacity-50"
                >
                  <FolderOpen className="h-3.5 w-3.5" />
                  <span>{localSyncFolderName ? 'Change folder' : 'Choose local folder'}</span>
                </button>
                {localSyncFolderName && (
                  <button
                    type="button"
                    disabled={syncBusy}
                    onClick={handleSyncNow}
                    className="inline-flex items-center gap-1.5 rounded-md border border-[var(--border)] px-3 py-1.5 text-xs font-medium text-[var(--foreground)] hover:bg-[var(--surface-hover)] disabled:opacity-50"
                  >
                    <RefreshCw className={`h-3.5 w-3.5 ${syncBusy ? 'animate-spin' : ''}`} />
                    <span>Sync now</span>
                  </button>
                )}
                {lastSyncedAt && (
                  <span className="text-[11px] tabular-nums text-[var(--muted-foreground)]">
                    Last synced{' '}
                    {new Date(lastSyncedAt).toLocaleTimeString(undefined, {
                      hour: '2-digit',
                      minute: '2-digit',
                    })}
                  </span>
                )}
              </div>
            ) : (
              <p className="mt-2 rounded bg-[var(--sidebar-bg)] px-2.5 py-1.5 text-[11.5px] text-[var(--muted-foreground)]">
                Direct folder picker requires a Chromium-based browser in a top-level window. Use
                universal JSON &amp; Markdown export/import below in any browser.
              </p>
            )}
          </div>

          {/* Portable JSON & Markdown Backup/Import */}
          <div className="grid grid-cols-1 gap-2 sm:grid-cols-3">
            <button
              type="button"
              onClick={() => {
                exportWorkspaceAsJsonFile(workspace);
                showToast('Exported workspace JSON backup');
              }}
              className="flex items-center justify-center gap-1.5 rounded-lg border border-[var(--border)] bg-[var(--background)] px-3 py-2 text-xs font-medium text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
            >
              <Download className="h-3.5 w-3.5" />
              <span>Export JSON</span>
            </button>

            <button
              type="button"
              onClick={() => jsonInputRef.current?.click()}
              className="flex items-center justify-center gap-1.5 rounded-lg border border-[var(--border)] bg-[var(--background)] px-3 py-2 text-xs font-medium text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
            >
              <Upload className="h-3.5 w-3.5" />
              <span>Import JSON</span>
            </button>

            <button
              type="button"
              onClick={() => mdInputRef.current?.click()}
              className="flex items-center justify-center gap-1.5 rounded-lg border border-[var(--border)] bg-[var(--background)] px-3 py-2 text-xs font-medium text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
            >
              <FileUp className="h-3.5 w-3.5" />
              <span>Import .md</span>
            </button>
          </div>

          {/* Fedora KDE Plasma 6 / Wayland Standalone Launcher (.desktop) */}
          <div className="rounded-lg border border-[var(--border)] bg-[var(--background)] p-3">
            <button
              type="button"
              onClick={() => setShowKdeDesktop((v) => !v)}
              className="flex w-full items-center justify-between text-left text-[12.5px] font-medium text-[var(--foreground)]"
            >
              <span className="inline-flex items-center gap-2">
                <Terminal className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                <span>Fedora KDE / Wayland Standalone Launcher (.desktop)</span>
              </span>
              <span className="text-[11px] text-[var(--muted-foreground)]">
                {showKdeDesktop ? 'Hide' : 'Show'}
              </span>
            </button>
            {showKdeDesktop && (
              <div className="mt-2.5 space-y-2">
                <p className="text-[11.5px] text-[var(--muted-foreground)]">
                  Save to{' '}
                  <code className="rounded bg-[var(--sidebar-bg)] px-1 py-0.5 font-mono text-[11px]">
                    ~/.local/share/applications/folio.desktop
                  </code>{' '}
                  to pin Folio to your Plasma 6 Task Manager as a chromeless app window.
                </p>
                <div className="relative rounded-md border border-[var(--border)] bg-[var(--sidebar-bg)] p-2.5">
                  <pre className="overflow-x-auto font-mono text-[11px] leading-relaxed text-[var(--foreground)]">
                    {kdeDesktopSnippet}
                  </pre>
                  <button
                    type="button"
                    onClick={() => {
                      if (navigator.clipboard) {
                        void navigator.clipboard.writeText(kdeDesktopSnippet);
                      }
                      setCopiedDesktop(true);
                      showToast('Copied .desktop launcher snippet');
                      window.setTimeout(() => setCopiedDesktop(false), 1800);
                    }}
                    className="absolute right-2 top-2 inline-flex items-center gap-1 rounded border border-[var(--border)] bg-[var(--background)] px-2 py-0.5 text-[11px] text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
                  >
                    {copiedDesktop ? (
                      <Check className="h-3 w-3 text-[#448361]" />
                    ) : (
                      <Copy className="h-3 w-3" />
                    )}
                    <span>{copiedDesktop ? 'Copied' : 'Copy'}</span>
                  </button>
                </div>
              </div>
            )}
          </div>

          {/* Reset Demo Workspace */}
          <div className="flex items-center justify-between border-t border-[var(--border)] pt-3">
            <span className="text-xs text-[var(--muted-foreground)]">
              Restore starter pages &amp; roadmap database
            </span>
            {!confirmReset ? (
              <button
                type="button"
                onClick={() => setConfirmReset(true)}
                className="inline-flex items-center gap-1 rounded px-2.5 py-1 text-xs font-medium text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
              >
                <RotateCcw className="h-3 w-3" />
                <span>Reset workspace</span>
              </button>
            ) : (
              <div className="flex items-center gap-1.5">
                <button
                  type="button"
                  onClick={() => {
                    resetDemoWorkspace();
                    setConfirmReset(false);
                    onClose();
                  }}
                  className="rounded bg-[#D44C47] px-2.5 py-1 text-xs font-medium text-white hover:opacity-90"
                >
                  Confirm reset
                </button>
                <button
                  type="button"
                  onClick={() => setConfirmReset(false)}
                  className="rounded px-2 py-1 text-xs text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]"
                >
                  Cancel
                </button>
              </div>
            )}
          </div>
        </div>
      </div>
    </div>
  );
};
