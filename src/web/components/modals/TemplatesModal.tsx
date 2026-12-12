import React, { useState } from 'react';
import { FileText, Table2, X } from 'lucide-react';
import { WORKSPACE_TEMPLATES } from '../../core/templates';
import { useWorkspace } from '../../store/WorkspaceContext';

interface TemplatesModalProps {
  open: boolean;
  onClose: () => void;
}

export const TemplatesModal: React.FC<TemplatesModalProps> = ({ open, onClose }) => {
  const { createPage, showToast } = useWorkspace();
  const [category, setCategory] = useState<'All' | 'Pages' | 'Databases'>('All');

  if (!open) return null;

  const filtered = WORKSPACE_TEMPLATES.filter((t) =>
    category === 'All' ? true : t.category === category
  );

  return (
    <div
      className="fixed inset-0 z-50 flex items-center justify-center bg-black/35 p-4 dark:bg-black/60"
      onClick={onClose}
    >
      <div
        role="dialog"
        aria-modal="true"
        aria-label="Templates gallery"
        onClick={(e) => e.stopPropagation()}
        className="flex max-h-[82vh] w-full max-w-[740px] flex-col overflow-hidden rounded-xl bg-[var(--popover-bg)] notion-popover"
      >
        {/* Header */}
        <div className="flex items-center justify-between border-b border-[var(--border)] px-5 py-3.5">
          <div>
            <h2 className="text-[15px] font-semibold text-[var(--foreground)]">Templates</h2>
            <p className="text-xs text-[var(--muted-foreground)]">
              Start a structured page or multi-view database offline.
            </p>
          </div>
          <button
            type="button"
            aria-label="Close templates"
            onClick={onClose}
            className="flex h-7 w-7 items-center justify-center rounded-md text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <X className="h-4 w-4" />
          </button>
        </div>

        {/* Category Filter Tabs */}
        <div className="flex items-center gap-1 border-b border-[var(--border)] px-5 py-2">
          {(['All', 'Pages', 'Databases'] as const).map((tab) => (
            <button
              key={tab}
              type="button"
              onClick={() => setCategory(tab)}
              className={`rounded-md px-2.5 py-1 text-xs font-medium transition-colors ${
                category === tab
                  ? 'bg-[var(--surface-hover)] text-[var(--foreground)]'
                  : 'text-[var(--muted-foreground)] hover:text-[var(--foreground)]'
              }`}
            >
              {tab}
            </button>
          ))}
        </div>

        {/* Template Grid */}
        <div className="grid flex-1 grid-cols-1 gap-3 overflow-y-auto p-5 sm:grid-cols-2">
          {filtered.map((tpl) => (
            <div
              key={tpl.id}
              className="flex flex-col overflow-hidden rounded-xl border border-[var(--border)] bg-[var(--background)] transition-colors hover:border-[var(--border-strong)]"
            >
              {/* Cover Preview */}
              <div className="h-24 w-full overflow-hidden border-b border-[var(--border)]/60 bg-[var(--sidebar-bg)]">
                {tpl.cover?.type === 'image' ? (
                  <img
                    src={tpl.cover.value}
                    alt={tpl.name}
                    referrerPolicy="no-referrer"
                    className="h-full w-full object-cover"
                  />
                ) : tpl.cover?.type === 'gradient' ? (
                  <div className="h-full w-full" style={{ background: tpl.cover.value }} />
                ) : (
                  <div className="flex h-full w-full items-center justify-center text-3xl">
                    {tpl.icon}
                  </div>
                )}
              </div>

              <div className="flex flex-1 flex-col justify-between p-3.5">
                <div>
                  <div className="mb-1 flex items-center justify-between gap-2">
                    <div className="flex items-center gap-1.5 text-[14px] font-semibold text-[var(--foreground)]">
                      <span>{tpl.icon}</span>
                      <span>{tpl.name}</span>
                    </div>
                    <span className="inline-flex items-center gap-1 rounded border border-[var(--border)] px-1.5 py-0.5 text-[10.5px] text-[var(--muted-foreground)]">
                      {tpl.kind === 'database' ? (
                        <Table2 className="h-3 w-3" />
                      ) : (
                        <FileText className="h-3 w-3" />
                      )}
                      {tpl.kind === 'database' ? 'Database' : 'Page'}
                    </span>
                  </div>
                  <p className="text-[12.5px] leading-relaxed text-[var(--muted-foreground)]">
                    {tpl.description}
                  </p>
                </div>

                <button
                  type="button"
                  onClick={() => {
                    createPage({ templateId: tpl.id });
                    showToast(`Created from "${tpl.name}"`);
                    onClose();
                  }}
                  className="mt-3 w-full rounded-md bg-[var(--accent)] py-1.5 text-xs font-medium text-white hover:bg-[var(--accent-hover)] transition-colors"
                >
                  Use template
                </button>
              </div>
            </div>
          ))}
        </div>
      </div>
    </div>
  );
};
