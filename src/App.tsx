import React, { useEffect, useState } from 'react';
import { Sidebar } from './web/components/chrome/Sidebar';
import { TopBar } from './web/components/chrome/TopBar';
import { SidePeekDrawer } from './web/components/database/SidePeekDrawer';
import { LocalSyncModal } from './web/components/modals/LocalSyncModal';
import { QuickSwitcherModal } from './web/components/modals/QuickSwitcherModal';
import { TemplatesModal } from './web/components/modals/TemplatesModal';
import { TrashModal } from './web/components/modals/TrashModal';
import { PageView } from './web/components/page/PageView';
import { WorkspaceProvider, useWorkspace } from './web/store/WorkspaceContext';

const FolioWorkspaceShell: React.FC = () => {
  const { toastMessage, setSidePeekPageId, goBack, goForward, toggleThemeQuick } = useWorkspace();

  const [sidebarOpen, setSidebarOpen] = useState<boolean>(() =>
    typeof window !== 'undefined' ? window.innerWidth >= 768 : true
  );
  const [searchOpen, setSearchOpen] = useState(false);
  const [templatesOpen, setTemplatesOpen] = useState(false);
  const [trashOpen, setTrashOpen] = useState(false);
  const [localSyncOpen, setLocalSyncOpen] = useState(false);

  // Global Notion & Linux/KDE desktop keyboard shortcuts
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      const mod = e.metaKey || e.ctrlKey;
      if (mod && e.key.toLowerCase() === 'k') {
        e.preventDefault();
        setSearchOpen((v) => !v);
        return;
      }
      if (mod && e.key === '\\') {
        e.preventDefault();
        setSidebarOpen((v) => !v);
        return;
      }
      if (mod && e.shiftKey && e.key.toLowerCase() === 'l') {
        e.preventDefault();
        toggleThemeQuick();
        return;
      }
      if (mod && !e.shiftKey && !e.altKey && e.key === '[') {
        e.preventDefault();
        goBack();
        return;
      }
      if (mod && !e.shiftKey && !e.altKey && e.key === ']') {
        e.preventDefault();
        goForward();
        return;
      }
      if (e.key === 'Escape') {
        if (searchOpen) setSearchOpen(false);
        else if (templatesOpen) setTemplatesOpen(false);
        else if (trashOpen) setTrashOpen(false);
        else if (localSyncOpen) setLocalSyncOpen(false);
        else setSidePeekPageId(null);
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [
    searchOpen,
    templatesOpen,
    trashOpen,
    localSyncOpen,
    setSidePeekPageId,
    goBack,
    goForward,
    toggleThemeQuick,
  ]);

  return (
    <div className="flex h-screen w-screen overflow-hidden bg-[var(--background)] text-[var(--foreground)] antialiased">
      {/* Left Collapsible Sidebar */}
      <Sidebar
        open={sidebarOpen}
        onClose={() => setSidebarOpen(false)}
        onOpenSearch={() => setSearchOpen(true)}
        onOpenTemplates={() => setTemplatesOpen(true)}
        onOpenTrash={() => setTrashOpen(true)}
        onOpenLocalSync={() => setLocalSyncOpen(true)}
      />

      {/* Right Workspace Column: Minimal Top Bar + Unified Single-Sheet Scroll Canvas */}
      <div className="flex min-w-0 flex-1 flex-col overflow-hidden">
        <TopBar
          sidebarOpen={sidebarOpen}
          onToggleSidebar={() => setSidebarOpen((v) => !v)}
        />
        <PageView />
      </div>

      {/* Side-Peek Database Card Editor Drawer */}
      <SidePeekDrawer />

      {/* Modals */}
      <QuickSwitcherModal open={searchOpen} onClose={() => setSearchOpen(false)} />
      <TemplatesModal open={templatesOpen} onClose={() => setTemplatesOpen(false)} />
      <TrashModal open={trashOpen} onClose={() => setTrashOpen(false)} />
      <LocalSyncModal open={localSyncOpen} onClose={() => setLocalSyncOpen(false)} />

      {/* Transient Floating Toast */}
      {toastMessage && (
        <div
          role="status"
          aria-live="polite"
          className="pointer-events-none fixed bottom-5 left-1/2 z-50 -translate-x-1/2 rounded-lg border border-black/10 bg-[#2F2E2B] px-3.5 py-2 text-xs font-medium text-white shadow-lg dark:border-white/10 dark:bg-[#EBEBEB] dark:text-[#191919]"
        >
          {toastMessage}
        </div>
      )}
    </div>
  );
};

interface ErrorBoundaryState {
  hasError: boolean;
  message: string;
}

class WorkspaceErrorBoundary extends React.Component<
  { children: React.ReactNode },
  ErrorBoundaryState
> {
  state: ErrorBoundaryState = { hasError: false, message: '' };

  static getDerivedStateFromError(error: Error): ErrorBoundaryState {
    return { hasError: true, message: error?.message || 'Unexpected rendering error' };
  }

  handleResetWorkspace = () => {
    try {
      indexedDB.deleteDatabase('folio_offline_notion_db');
      localStorage.removeItem('folio_offline_workspace_v1');
    } catch {
      // ignore storage cleanup errors
    }
    window.location.reload();
  };

  render() {
    if (this.state.hasError) {
      return (
        <div className="flex h-screen w-screen items-center justify-center bg-[var(--background)] px-6 text-[var(--foreground)]">
          <div className="max-w-md rounded-xl border border-[var(--border)] bg-[var(--popover-bg)] p-6 shadow-xl">
            <h1 className="text-lg font-semibold">Workspace recovery</h1>
            <p className="mt-2 text-sm text-[var(--muted-foreground)]">
              Folio ran into an unexpected display issue: {this.state.message}
            </p>
            <div className="mt-4 flex items-center gap-2">
              <button
                type="button"
                onClick={() => window.location.reload()}
                className="rounded-md bg-[var(--accent)] px-3.5 py-1.5 text-xs font-medium text-white hover:bg-[var(--accent-hover)]"
              >
                Reload page
              </button>
              <button
                type="button"
                onClick={this.handleResetWorkspace}
                className="rounded-md border border-[var(--border)] px-3.5 py-1.5 text-xs font-medium text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
              >
                Reset starter workspace
              </button>
            </div>
          </div>
        </div>
      );
    }
    return this.props.children;
  }
}

export function App() {
  return (
    <WorkspaceErrorBoundary>
      <WorkspaceProvider>
        <FolioWorkspaceShell />
      </WorkspaceProvider>
    </WorkspaceErrorBoundary>
  );
}

export default App;
