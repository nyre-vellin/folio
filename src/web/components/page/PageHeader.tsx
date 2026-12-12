import React, { useRef, useState } from 'react';
import {
  Calendar,
  Check,
  CheckSquare,
  ChevronRight,
  CornerDownRight,
  Image as ImageIcon,
  Link2,
  ListChecks,
  Plus,
  Smile,
  Tag,
  Trash2,
  Type,
  Upload,
  X,
} from 'lucide-react';
import type { BacklinkEntry, NotionColor, PagePropertyDef, PageRecord } from '../../types';
import { COVER_PRESETS, CURATED_EMOJIS, NOTION_COLOR_ORDER, NOTION_COLORS } from '../../core/palette';
import { saveAssetBlob } from '../../core/storage';
import { useWorkspace } from '../../store/WorkspaceContext';
import { AssetImage } from '../common/AssetImage';

interface PageHeaderProps {
  page: PageRecord;
  backlinks: BacklinkEntry[];
  onTitleEnter: () => void;
}

export const PageHeader: React.FC<PageHeaderProps> = ({ page, backlinks, onTitleEnter }) => {
  const { updatePage, selectPage } = useWorkspace();
  const coverUploadRef = useRef<HTMLInputElement | null>(null);

  const [headerHovered, setHeaderHovered] = useState(false);
  const [coverHovered, setCoverHovered] = useState(false);
  const [emojiMenuOpen, setEmojiMenuOpen] = useState(false);
  const [coverMenuOpen, setCoverMenuOpen] = useState(false);
  const [addPropOpen, setAddPropOpen] = useState(false);
  const [newPropName, setNewPropName] = useState('');
  const [newPropType, setNewPropType] = useState<PagePropertyDef['type']>('text');
  const [tagDraftByProp, setTagDraftByProp] = useState<Record<string, string>>({});
  const [backlinksOpen, setBacklinksOpen] = useState(false);

  const readOnly = page.locked;
  const hasCover = Boolean(page.cover);
  const hasIcon = Boolean(page.icon);

  const handleUploadCover = async (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    e.target.value = '';
    if (!file) return;
    const assetSrc = await saveAssetBlob(file);
    updatePage(page.id, {
      cover: { type: 'image', value: assetSrc, positionY: 50 },
    });
    setCoverMenuOpen(false);
  };

  const handleAddProperty = () => {
    const cleanName = newPropName.trim() || 'Property';
    const color: NotionColor =
      NOTION_COLOR_ORDER[(page.pageProperties.length + 4) % NOTION_COLOR_ORDER.length];
    const nextProp: PagePropertyDef = {
      id: `prop-${Date.now().toString(36)}`,
      name: cleanName,
      type: newPropType,
      color,
      value:
        newPropType === 'checkbox'
          ? false
          : newPropType === 'multiSelect'
          ? []
          : newPropType === 'date'
          ? new Date().toISOString().slice(0, 10)
          : '',
    };
    updatePage(page.id, { pageProperties: [...page.pageProperties, nextProp] });
    setNewPropName('');
    setAddPropOpen(false);
  };

  const updateSingleProperty = (propId: string, patch: Partial<PagePropertyDef>) => {
    updatePage(page.id, {
      pageProperties: page.pageProperties.map((p) => (p.id === propId ? { ...p, ...patch } : p)),
    });
  };

  const removeProperty = (propId: string) => {
    updatePage(page.id, {
      pageProperties: page.pageProperties.filter((p) => p.id !== propId),
    });
  };

  const fontClass =
    page.fontStyle === 'serif'
      ? 'font-serif-notion'
      : page.fontStyle === 'mono'
      ? 'font-mono-notion'
      : 'font-sans-notion';

  const isWide = page.fullWidth || page.kind === 'database';
  const columnWidthClass = isWide
    ? 'max-w-none px-6 sm:px-[96px]'
    : 'max-w-[708px] mx-auto px-6 sm:px-0';

  return (
    <div className={fontClass}>
      <input
        ref={coverUploadRef}
        type="file"
        accept="image/*"
        onChange={handleUploadCover}
        className="hidden"
      />

      {/* Full-Bleed Cover Banner */}
      {hasCover && page.cover && (
        <div
          onMouseEnter={() => setCoverHovered(true)}
          onMouseLeave={() => setCoverHovered(false)}
          className="relative h-[200px] w-full overflow-hidden border-b border-[var(--border)] bg-[var(--sidebar-bg)]"
        >
          {page.cover.type === 'image' ? (
            <AssetImage
              src={page.cover.value}
              alt={`${page.title || 'Page'} cover`}
              style={{ objectPosition: `center ${page.cover.positionY ?? 50}%` }}
              className="h-full w-full object-cover"
            />
          ) : (
            <div className="h-full w-full" style={{ background: page.cover.value }} />
          )}

          {/* Hover-only Cover Controls */}
          {!readOnly && (
            <div
              className={`absolute bottom-3 right-4 flex items-center gap-1.5 transition-opacity duration-150 ${
                coverHovered || coverMenuOpen ? 'opacity-100' : 'opacity-0 pointer-events-none'
              }`}
            >
              <button
                type="button"
                onClick={() => setCoverMenuOpen((v) => !v)}
                className="rounded-md border border-black/15 bg-white/90 px-2.5 py-1 text-xs font-medium text-[#37352F] shadow-sm hover:bg-white dark:border-white/15 dark:bg-[#202020]/90 dark:text-[#EBEBEB] dark:hover:bg-[#2B2B2B]"
              >
                Change cover
              </button>
              <button
                type="button"
                onClick={() => updatePage(page.id, { cover: null })}
                className="rounded-md border border-black/15 bg-white/90 px-2 py-1 text-xs font-medium text-[#37352F] shadow-sm hover:bg-white dark:border-white/15 dark:bg-[#202020]/90 dark:text-[#EBEBEB] dark:hover:bg-[#2B2B2B]"
              >
                Remove
              </button>
            </div>
          )}
        </div>
      )}

      {/* Header Content Column */}
      <div
        onMouseEnter={() => setHeaderHovered(true)}
        onMouseLeave={() => setHeaderHovered(false)}
        className={`relative ${columnWidthClass} ${hasCover ? 'pt-0' : 'pt-10'}`}
      >
        {/* Cover Picker Popover */}
        {coverMenuOpen && !readOnly && (
          <>
            <div className="fixed inset-0 z-30" onClick={() => setCoverMenuOpen(false)} />
            <div className="absolute right-6 top-2 z-40 w-80 rounded-lg bg-[var(--popover-bg)] p-3 notion-popover">
            <div className="mb-2 flex items-center justify-between">
              <span className="text-xs font-semibold text-[var(--foreground)]">Page Cover</span>
              <button
                type="button"
                aria-label="Close cover picker"
                onClick={() => setCoverMenuOpen(false)}
                className="rounded p-0.5 text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]"
              >
                <X className="h-3.5 w-3.5" />
              </button>
            </div>

            <div className="mb-1.5 text-[11px] font-medium text-[var(--muted-foreground)]">
              Editorial Art
            </div>
            <div className="mb-3 grid grid-cols-2 gap-2">
              {COVER_PRESETS.filter((p) => p.category === 'Art').map((preset) => (
                <button
                  key={preset.id}
                  type="button"
                  onClick={() => {
                    updatePage(page.id, {
                      cover: { type: 'image', value: preset.value, positionY: 50 },
                    });
                    setCoverMenuOpen(false);
                  }}
                  className="group relative h-14 overflow-hidden rounded-md border border-[var(--border)]"
                >
                  <img
                    src={preset.value}
                    alt={preset.label}
                    referrerPolicy="no-referrer"
                    className="h-full w-full object-cover transition-transform group-hover:scale-105"
                  />
                  <span className="absolute inset-x-0 bottom-0 bg-gradient-to-t from-black/70 to-transparent px-1.5 py-0.5 text-left text-[10px] font-medium text-white">
                    {preset.label}
                  </span>
                </button>
              ))}
            </div>

            <div className="mb-1.5 text-[11px] font-medium text-[var(--muted-foreground)]">
              Gradients
            </div>
            <div className="mb-3 grid grid-cols-3 gap-1.5">
              {COVER_PRESETS.filter((p) => p.category === 'Gradient').map((preset) => (
                <button
                  key={preset.id}
                  type="button"
                  title={preset.label}
                  aria-label={`Select ${preset.label} cover`}
                  onClick={() => {
                    updatePage(page.id, {
                      cover: { type: 'gradient', value: preset.value, positionY: 50 },
                    });
                    setCoverMenuOpen(false);
                  }}
                  className="h-10 rounded-md border border-black/10 hover:opacity-90"
                  style={{ background: preset.value }}
                />
              ))}
            </div>

            <button
              type="button"
              onClick={() => coverUploadRef.current?.click()}
              className="flex w-full items-center justify-center gap-1.5 rounded-md border border-[var(--border)] py-1.5 text-xs font-medium text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
            >
              <Upload className="h-3.5 w-3.5" />
              <span>Upload local image</span>
            </button>
            </div>
          </>
        )}

        {/* Floating Overlapping Page Icon (78x78px above H1) */}
        {hasIcon && (
          <div className={`relative z-10 inline-block ${hasCover ? '-mt-[40px] mb-1' : 'mb-2'}`}>
            <button
              type="button"
              disabled={readOnly}
              aria-label="Change page icon"
              onClick={() => setEmojiMenuOpen((v) => !v)}
              className="flex h-[78px] w-[78px] items-center justify-center rounded-xl text-[54px] leading-none hover:bg-black/5 dark:hover:bg-white/10 transition-colors disabled:cursor-default"
            >
              {page.icon}
            </button>

            {emojiMenuOpen && !readOnly && (
              <>
                <div className="fixed inset-0 z-30" onClick={() => setEmojiMenuOpen(false)} />
                <div className="absolute left-0 top-[82px] z-40 w-72 rounded-lg bg-[var(--popover-bg)] p-3 notion-popover">
                <div className="mb-2 flex items-center justify-between">
                  <span className="text-xs font-semibold text-[var(--foreground)]">Icon</span>
                  <button
                    type="button"
                    onClick={() => {
                      updatePage(page.id, { icon: '' });
                      setEmojiMenuOpen(false);
                    }}
                    className="text-xs text-[var(--muted-foreground)] hover:text-[var(--foreground)]"
                  >
                    Remove
                  </button>
                </div>
                <div className="grid grid-cols-8 gap-1">
                  {CURATED_EMOJIS.map((em) => (
                    <button
                      key={em}
                      type="button"
                      onClick={() => {
                        updatePage(page.id, { icon: em });
                        setEmojiMenuOpen(false);
                      }}
                      className="flex h-7 w-7 items-center justify-center rounded text-lg hover:bg-[var(--surface-hover)]"
                    >
                      {em}
                    </button>
                  ))}
                </div>
                </div>
              </>
            )}
          </div>
        )}

        {/* Hover-Revealed Notion Header Action Bar (fixed height so title never jumps) */}
        <div
          className={`flex h-7 items-center gap-1.5 transition-opacity duration-150 ${
            hasCover && !hasIcon ? 'mt-3' : 'mt-1'
          } ${
            !readOnly && (headerHovered || addPropOpen || coverMenuOpen)
              ? 'opacity-100'
              : 'opacity-0 pointer-events-none'
          }`}
        >
          {!hasIcon && (
            <button
              type="button"
              onClick={() => {
                updatePage(page.id, { icon: '📄' });
                setEmojiMenuOpen(true);
              }}
              className="inline-flex items-center gap-1 rounded px-1.5 py-0.5 text-xs text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
            >
              <Smile className="h-3.5 w-3.5" />
              <span>Add icon</span>
            </button>
          )}
          {!hasCover && (
            <button
              type="button"
              onClick={() => setCoverMenuOpen((v) => !v)}
              className="inline-flex items-center gap-1 rounded px-1.5 py-0.5 text-xs text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
            >
              <ImageIcon className="h-3.5 w-3.5" />
              <span>Add cover</span>
            </button>
          )}
          {page.kind === 'page' && (
            <button
              type="button"
              onClick={() => setAddPropOpen((v) => !v)}
              className="inline-flex items-center gap-1 rounded px-1.5 py-0.5 text-xs text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
            >
              <Plus className="h-3.5 w-3.5" />
              <span>Add property</span>
            </button>
          )}
        </div>

        {/* Inline H1 Page Title */}
        <input
          type="text"
          aria-label="Page title"
          value={page.title}
          disabled={readOnly}
          onChange={(e) => updatePage(page.id, { title: e.target.value })}
          onKeyDown={(e) => {
            if (e.key === 'Enter') {
              e.preventDefault();
              onTitleEnter();
            }
          }}
          placeholder="Untitled"
          className={`mt-1 w-full bg-transparent font-bold tracking-[-0.02em] text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/35 focus:outline-none ${
            page.smallText ? 'text-[32px] leading-[1.2]' : 'text-[40px] leading-[1.2]'
          }`}
        />

        {/* Unified Two-Column Notion Property Table */}
        {page.kind === 'page' && (page.pageProperties.length > 0 || addPropOpen) && (
          <div className="mt-4 space-y-1 border-b border-[var(--border)]/70 pb-4">
            {page.pageProperties.map((prop) => {
              const st = NOTION_COLORS[prop.color ?? 'default'];
              return (
                <div
                  key={prop.id}
                  className="group/prop flex items-center gap-3 rounded px-1 py-1 hover:bg-[var(--surface-hover)]/40"
                >
                  {/* 150px muted icon + label column */}
                  <div className="flex w-[150px] shrink-0 items-center gap-2 text-[13px] text-[var(--muted-foreground)]">
                    {prop.type === 'checkbox' ? (
                      <CheckSquare className="h-3.5 w-3.5 shrink-0" />
                    ) : prop.type === 'date' ? (
                      <Calendar className="h-3.5 w-3.5 shrink-0" />
                    ) : prop.type === 'multiSelect' ? (
                      <ListChecks className="h-3.5 w-3.5 shrink-0" />
                    ) : prop.type === 'select' ? (
                      <Tag className="h-3.5 w-3.5 shrink-0" />
                    ) : prop.type === 'url' ? (
                      <Link2 className="h-3.5 w-3.5 shrink-0" />
                    ) : (
                      <Type className="h-3.5 w-3.5 shrink-0" />
                    )}
                    <span className="truncate">{prop.name}</span>
                  </div>

                  {/* Right value column */}
                  <div className="min-w-0 flex-1">
                    {prop.type === 'checkbox' ? (
                      <button
                        type="button"
                        role="checkbox"
                        aria-checked={prop.value === true}
                        disabled={readOnly}
                        onClick={() => updateSingleProperty(prop.id, { value: prop.value !== true })}
                        className={`flex h-4 w-4 items-center justify-center rounded-[3px] border ${
                          prop.value === true
                            ? 'border-[var(--accent)] bg-[var(--accent)] text-white'
                            : 'border-[var(--border-strong)]'
                        }`}
                      >
                        {prop.value === true && <Check className="h-3 w-3 stroke-[3]" />}
                      </button>
                    ) : prop.type === 'multiSelect' ? (
                      <div className="flex flex-wrap items-center gap-1.5">
                        {(Array.isArray(prop.value) ? prop.value : []).map((tag) => (
                          <span
                            key={tag}
                            className={`inline-flex items-center gap-1 rounded-[4px] px-2 py-0.5 text-[12px] font-medium ${st.pillClass}`}
                          >
                            <span>{tag}</span>
                            {!readOnly && (
                              <button
                                type="button"
                                aria-label={`Remove tag ${tag}`}
                                onClick={() =>
                                  updateSingleProperty(prop.id, {
                                    value: (Array.isArray(prop.value) ? prop.value : []).filter(
                                      (t) => t !== tag
                                    ),
                                  })
                                }
                                className="opacity-70 hover:opacity-100"
                              >
                                <X className="h-3 w-3" />
                              </button>
                            )}
                          </span>
                        ))}
                        {!readOnly && (
                          <input
                            type="text"
                            value={tagDraftByProp[prop.id] ?? ''}
                            onChange={(e) =>
                              setTagDraftByProp((prev) => ({ ...prev, [prop.id]: e.target.value }))
                            }
                            onKeyDown={(e) => {
                              if (e.key === 'Enter' && (tagDraftByProp[prop.id] ?? '').trim()) {
                                e.preventDefault();
                                const nextTag = tagDraftByProp[prop.id].trim();
                                const cur = Array.isArray(prop.value) ? prop.value : [];
                                if (!cur.includes(nextTag)) {
                                  updateSingleProperty(prop.id, { value: [...cur, nextTag] });
                                }
                                setTagDraftByProp((prev) => ({ ...prev, [prop.id]: '' }));
                              }
                            }}
                            placeholder="+ Add tag"
                            className="w-24 bg-transparent text-xs text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/60 focus:outline-none"
                          />
                        )}
                      </div>
                    ) : prop.type === 'select' ? (
                      <input
                        type="text"
                        disabled={readOnly}
                        size={Math.max(6, (typeof prop.value === 'string' ? prop.value.length : 0) + 1)}
                        value={typeof prop.value === 'string' ? prop.value : ''}
                        onChange={(e) => updateSingleProperty(prop.id, { value: e.target.value })}
                        placeholder="Empty"
                        className={`inline-block w-auto max-w-full rounded-[4px] px-2 py-0.5 text-[12.5px] font-medium focus:outline-none ${
                          typeof prop.value === 'string' && prop.value
                            ? st.pillClass
                            : 'bg-transparent text-[var(--muted-foreground)]'
                        }`}
                      />
                    ) : prop.type === 'date' ? (
                      <input
                        type="date"
                        disabled={readOnly}
                        value={typeof prop.value === 'string' ? prop.value : ''}
                        onChange={(e) => updateSingleProperty(prop.id, { value: e.target.value })}
                        className="bg-transparent font-mono text-[12.5px] tabular-nums text-[var(--foreground)] focus:outline-none"
                      />
                    ) : (
                      <input
                        type={prop.type === 'url' ? 'url' : 'text'}
                        disabled={readOnly}
                        value={typeof prop.value === 'string' ? prop.value : ''}
                        onChange={(e) => updateSingleProperty(prop.id, { value: e.target.value })}
                        placeholder="Empty"
                        className="w-full bg-transparent text-[13.5px] text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/50 focus:outline-none"
                      />
                    )}
                  </div>

                  {!readOnly && (
                    <button
                      type="button"
                      aria-label={`Remove ${prop.name} property`}
                      onClick={() => removeProperty(prop.id)}
                      className="rounded p-1 text-[var(--muted-foreground)] opacity-0 group-hover/prop:opacity-100 hover:bg-[var(--surface-hover)] hover:text-[#D44C47]"
                    >
                      <Trash2 className="h-3.5 w-3.5" />
                    </button>
                  )}
                </div>
              );
            })}

            {/* Add Property inline creator */}
            {addPropOpen && !readOnly && (
              <div className="mt-2 flex flex-wrap items-center gap-2 rounded-md border border-[var(--border)] bg-[var(--sidebar-bg)] p-2 text-xs">
                <input
                  type="text"
                  autoFocus
                  value={newPropName}
                  onChange={(e) => setNewPropName(e.target.value)}
                  onKeyDown={(e) => {
                    if (e.key === 'Enter') handleAddProperty();
                    if (e.key === 'Escape') setAddPropOpen(false);
                  }}
                  placeholder="Property name..."
                  className="w-36 rounded border border-[var(--border)] bg-[var(--background)] px-2 py-1 text-[var(--foreground)] focus:border-[var(--accent)] focus:outline-none"
                />
                <select
                  aria-label="New property type"
                  value={newPropType}
                  onChange={(e) => setNewPropType(e.target.value as PagePropertyDef['type'])}
                  className="rounded border border-[var(--border)] bg-[var(--background)] px-2 py-1 text-[var(--foreground)] focus:outline-none"
                >
                  <option value="text">Text</option>
                  <option value="select">Select</option>
                  <option value="multiSelect">Multi-select</option>
                  <option value="date">Date</option>
                  <option value="checkbox">Checkbox</option>
                  <option value="url">URL</option>
                </select>
                <button
                  type="button"
                  onClick={handleAddProperty}
                  className="rounded bg-[var(--accent)] px-2.5 py-1 font-medium text-white hover:bg-[var(--accent-hover)]"
                >
                  Add
                </button>
                <button
                  type="button"
                  onClick={() => setAddPropOpen(false)}
                  className="rounded px-2 py-1 text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)]"
                >
                  Cancel
                </button>
              </div>
            )}
          </div>
        )}

        {/* Subtle Collapsible Inline Backlinks Strip */}
        {backlinks.length > 0 && (
          <div className="mt-3">
            <button
              type="button"
              aria-expanded={backlinksOpen}
              onClick={() => setBacklinksOpen((v) => !v)}
              className="inline-flex items-center gap-1.5 rounded px-1.5 py-1 text-[12.5px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
            >
              <ChevronRight
                className={`h-3.5 w-3.5 transition-transform duration-150 ${
                  backlinksOpen ? 'rotate-90' : ''
                }`}
              />
              <CornerDownRight className="h-3.5 w-3.5" />
              <span>
                {backlinks.length} {backlinks.length === 1 ? 'backlink' : 'backlinks'}
              </span>
            </button>

            {backlinksOpen && (
              <div className="mt-1.5 space-y-1 rounded-lg border border-[var(--border)] bg-[var(--sidebar-bg)]/60 p-2">
                {backlinks.map((bl) => (
                  <button
                    key={bl.sourcePageId}
                    type="button"
                    onClick={() => selectPage(bl.sourcePageId)}
                    className="flex w-full flex-col gap-0.5 rounded-md px-2.5 py-1.5 text-left hover:bg-[var(--surface-hover)] transition-colors"
                  >
                    <div className="flex items-center gap-1.5 text-[13px] font-medium text-[var(--foreground)]">
                      <span>{bl.sourceIcon}</span>
                      <span>{bl.sourceTitle}</span>
                    </div>
                    {bl.snippet && (
                      <div className="truncate text-[12px] text-[var(--muted-foreground)]">
                        {bl.snippet}
                      </div>
                    )}
                  </button>
                ))}
              </div>
            )}
          </div>
        )}
      </div>
    </div>
  );
};
