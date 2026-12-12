import React, { useState } from 'react';
import { Check, ExternalLink, Plus, X } from 'lucide-react';
import type { DatabaseColumn, NotionColor, PropertyOption, PropertyValue } from '../../types';
import { NOTION_COLOR_ORDER, NOTION_COLORS } from '../../core/palette';

interface PropertyCellProps {
  column: DatabaseColumn;
  value: PropertyValue;
  readOnly?: boolean;
  compact?: boolean;
  onChange: (nextVal: PropertyValue) => void;
  onAddOption?: (option: PropertyOption) => void;
}

export const PropertyCell: React.FC<PropertyCellProps> = ({
  column,
  value,
  readOnly = false,
  compact = false,
  onChange,
  onAddOption,
}) => {
  const [menuOpen, setMenuOpen] = useState(false);
  const [newOptionName, setNewOptionName] = useState('');

  if (column.type === 'checkbox') {
    const checked = value === true;
    return (
      <div className="flex items-center">
        <button
          type="button"
          role="checkbox"
          aria-checked={checked}
          aria-label={`Toggle ${column.name}`}
          disabled={readOnly}
          onClick={(e) => {
            e.stopPropagation();
            onChange(!checked);
          }}
          className={`flex h-4 w-4 items-center justify-center rounded-[3px] border transition-colors ${
            checked
              ? 'border-[var(--accent)] bg-[var(--accent)] text-white'
              : 'border-[var(--border-strong)] bg-transparent hover:border-[var(--foreground)]'
          }`}
        >
          {checked && <Check className="h-3 w-3 stroke-[3]" />}
        </button>
      </div>
    );
  }

  if (column.type === 'select' || column.type === 'status') {
    const strVal = typeof value === 'string' ? value : '';
    const options = column.options ?? [];
    const matched = options.find((o) => o.name === strVal);
    const colorStyle = NOTION_COLORS[matched?.color ?? 'default'];

    return (
      <div className="relative" onClick={(e) => e.stopPropagation()}>
        <button
          type="button"
          disabled={readOnly}
          onClick={() => setMenuOpen((v) => !v)}
          className={`inline-flex max-w-full items-center gap-1.5 rounded-[4px] px-2 py-0.5 text-left text-[12px] font-medium transition-opacity hover:opacity-90 ${
            strVal
              ? colorStyle.pillClass
              : 'text-[var(--muted-foreground)]/60 hover:bg-[var(--surface-hover)] px-1.5'
          }`}
        >
          {column.type === 'status' && strVal && (
            <span className={`h-1.5 w-1.5 shrink-0 rounded-full ${colorStyle.dotClass}`} />
          )}
          <span className="truncate">{strVal || (compact ? '—' : 'Empty')}</span>
        </button>

        {menuOpen && !readOnly && (
          <>
            <div className="fixed inset-0 z-30" onClick={() => setMenuOpen(false)} />
            <div className="absolute left-0 top-7 z-40 w-48 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-1.5 notion-popover">
            <div className="max-h-48 overflow-y-auto space-y-0.5">
              {options.map((opt) => {
                const st = NOTION_COLORS[opt.color] ?? NOTION_COLORS.default;
                return (
                  <button
                    key={opt.id}
                    type="button"
                    onClick={() => {
                      onChange(opt.name);
                      setMenuOpen(false);
                    }}
                    className="flex w-full items-center justify-between rounded px-2 py-1 text-left hover:bg-[var(--surface-hover)]"
                  >
                    <span
                      className={`inline-flex items-center gap-1.5 rounded-[4px] px-2 py-0.5 text-[12px] font-medium ${st.pillClass}`}
                    >
                      {column.type === 'status' && (
                        <span className={`h-1.5 w-1.5 rounded-full ${st.dotClass}`} />
                      )}
                      {opt.name}
                    </span>
                    {opt.name === strVal && <Check className="h-3.5 w-3.5 text-[var(--accent)]" />}
                  </button>
                );
              })}
              {strVal && (
                <button
                  type="button"
                  onClick={() => {
                    onChange(null);
                    setMenuOpen(false);
                  }}
                  className="flex w-full items-center gap-1.5 rounded px-2 py-1 text-[12px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]"
                >
                  <X className="h-3 w-3" />
                  <span>Clear</span>
                </button>
              )}
            </div>

            {onAddOption && (
              <div className="mt-1.5 flex items-center gap-1 border-t border-[var(--border)] pt-1.5">
                <input
                  type="text"
                  value={newOptionName}
                  onChange={(e) => setNewOptionName(e.target.value)}
                  onKeyDown={(e) => {
                    if (e.key === 'Enter' && newOptionName.trim()) {
                      e.preventDefault();
                      const color: NotionColor =
                        NOTION_COLOR_ORDER[(options.length + 2) % NOTION_COLOR_ORDER.length];
                      const created: PropertyOption = {
                        id: `opt-${Date.now().toString(36)}`,
                        name: newOptionName.trim(),
                        color,
                      };
                      onAddOption(created);
                      onChange(created.name);
                      setNewOptionName('');
                      setMenuOpen(false);
                    }
                  }}
                  placeholder="Add option..."
                  className="w-full rounded bg-transparent px-1.5 py-0.5 text-xs text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/60 focus:outline-none"
                />
                <button
                  type="button"
                  aria-label="Create option"
                  onClick={() => {
                    if (!newOptionName.trim()) return;
                    const color: NotionColor =
                      NOTION_COLOR_ORDER[(options.length + 2) % NOTION_COLOR_ORDER.length];
                    const created: PropertyOption = {
                      id: `opt-${Date.now().toString(36)}`,
                      name: newOptionName.trim(),
                      color,
                    };
                    onAddOption(created);
                    onChange(created.name);
                    setNewOptionName('');
                    setMenuOpen(false);
                  }}
                  className="rounded p-1 text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
                >
                  <Plus className="h-3.5 w-3.5" />
                </button>
              </div>
            )}
            </div>
          </>
        )}
      </div>
    );
  }

  if (column.type === 'multiSelect') {
    const selected = Array.isArray(value) ? value : [];
    const options = column.options ?? [];

    return (
      <div className="relative" onClick={(e) => e.stopPropagation()}>
        <button
          type="button"
          disabled={readOnly}
          onClick={() => setMenuOpen((v) => !v)}
          className="flex min-h-[24px] w-full flex-wrap items-center gap-1 rounded px-0.5 py-0.5 text-left hover:bg-[var(--surface-hover)]/60"
        >
          {selected.length === 0 ? (
            <span className="text-[12px] text-[var(--muted-foreground)]/55">
              {compact ? '—' : 'Empty'}
            </span>
          ) : (
            selected.map((name) => {
              const opt = options.find((o) => o.name === name);
              const st = NOTION_COLORS[opt?.color ?? 'default'];
              return (
                <span
                  key={name}
                  className={`inline-flex items-center rounded-[4px] px-1.5 py-0.5 text-[11.5px] font-medium ${st.pillClass}`}
                >
                  {name}
                </span>
              );
            })
          )}
        </button>

        {menuOpen && !readOnly && (
          <>
            <div className="fixed inset-0 z-30" onClick={() => setMenuOpen(false)} />
            <div className="absolute left-0 top-8 z-40 w-52 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-1.5 notion-popover">
            <div className="max-h-48 overflow-y-auto space-y-0.5">
              {options.map((opt) => {
                const isSelected = selected.includes(opt.name);
                const st = NOTION_COLORS[opt.color] ?? NOTION_COLORS.default;
                return (
                  <button
                    key={opt.id}
                    type="button"
                    onClick={() => {
                      const next = isSelected
                        ? selected.filter((s) => s !== opt.name)
                        : [...selected, opt.name];
                      onChange(next);
                    }}
                    className="flex w-full items-center justify-between rounded px-2 py-1 text-left hover:bg-[var(--surface-hover)]"
                  >
                    <span className={`rounded-[4px] px-2 py-0.5 text-[12px] font-medium ${st.pillClass}`}>
                      {opt.name}
                    </span>
                    {isSelected && <Check className="h-3.5 w-3.5 text-[var(--accent)]" />}
                  </button>
                );
              })}
            </div>
            {onAddOption && (
              <div className="mt-1.5 flex items-center gap-1 border-t border-[var(--border)] pt-1.5">
                <input
                  type="text"
                  value={newOptionName}
                  onChange={(e) => setNewOptionName(e.target.value)}
                  onKeyDown={(e) => {
                    if (e.key === 'Enter' && newOptionName.trim()) {
                      e.preventDefault();
                      const color: NotionColor =
                        NOTION_COLOR_ORDER[(options.length + 3) % NOTION_COLOR_ORDER.length];
                      const created: PropertyOption = {
                        id: `opt-${Date.now().toString(36)}`,
                        name: newOptionName.trim(),
                        color,
                      };
                      onAddOption(created);
                      onChange([...selected, created.name]);
                      setNewOptionName('');
                    }
                  }}
                  placeholder="New tag..."
                  className="w-full rounded bg-transparent px-1.5 py-0.5 text-xs text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/60 focus:outline-none"
                />
              </div>
            )}
            </div>
          </>
        )}
      </div>
    );
  }

  if (column.type === 'number') {
    return (
      <input
        type="number"
        disabled={readOnly}
        value={value === null || value === undefined ? '' : String(value)}
        onClick={(e) => e.stopPropagation()}
        onChange={(e) => {
          const raw = e.target.value;
          onChange(raw === '' ? null : Number(raw));
        }}
        placeholder="—"
        className="w-full bg-transparent text-right font-mono text-[13px] tabular-nums text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/50 focus:outline-none"
      />
    );
  }

  if (column.type === 'date') {
    return (
      <input
        type="date"
        disabled={readOnly}
        value={typeof value === 'string' ? value : ''}
        onClick={(e) => e.stopPropagation()}
        onChange={(e) => onChange(e.target.value || null)}
        className="w-full bg-transparent font-mono text-[12px] tabular-nums text-[var(--foreground)] focus:outline-none"
      />
    );
  }

  if (column.type === 'url') {
    const str = typeof value === 'string' ? value : '';
    return (
      <div className="flex items-center gap-1" onClick={(e) => e.stopPropagation()}>
        <input
          type="url"
          disabled={readOnly}
          value={str}
          onChange={(e) => onChange(e.target.value)}
          placeholder="https://..."
          className="min-w-0 flex-1 bg-transparent text-[13px] text-[var(--foreground)] underline decoration-[var(--border-strong)] underline-offset-2 placeholder:no-underline placeholder:text-[var(--muted-foreground)]/50 focus:outline-none"
        />
        {str && (
          <a
            href={str.startsWith('http') ? str : `https://${str}`}
            target="_blank"
            rel="noopener noreferrer"
            aria-label="Open URL"
            className="text-[var(--muted-foreground)] hover:text-[var(--foreground)]"
          >
            <ExternalLink className="h-3 w-3" />
          </a>
        )}
      </div>
    );
  }

  return (
    <input
      type="text"
      disabled={readOnly}
      value={typeof value === 'string' ? value : value === null || value === undefined ? '' : String(value)}
      onClick={(e) => e.stopPropagation()}
      onChange={(e) => onChange(e.target.value)}
      placeholder={compact ? '—' : 'Empty'}
      className="w-full bg-transparent text-[13px] text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/50 focus:outline-none"
    />
  );
};
