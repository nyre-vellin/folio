import React, { useState } from 'react';
import { Extension, mergeAttributes, Node } from '@tiptap/core';
import { Image } from '@tiptap/extension-image';
import { NodeViewContent, NodeViewWrapper, ReactNodeViewRenderer, type NodeViewProps } from '@tiptap/react';
import { Check, ChevronRight, Copy, FileText } from 'lucide-react';
import type { NotionColor } from '../types';
import { CURATED_EMOJIS, NOTION_COLOR_ORDER, NOTION_COLORS } from '../core/palette';
import { useWorkspace } from '../store/WorkspaceContext';
import { AssetImage } from '../components/common/AssetImage';
import { useEditorBridge } from './EditorBridgeContext';

// ---------------------------------------------------------------------------
// 1. Notion Callout Block
// ---------------------------------------------------------------------------
const CalloutNodeView: React.FC<NodeViewProps> = ({ node, updateAttributes, editor }) => {
  const icon = (node.attrs.icon as string) || '💡';
  const color = ((node.attrs.color as NotionColor) || 'gray') as NotionColor;
  const [showPicker, setShowPicker] = useState(false);
  const style = NOTION_COLORS[color] ?? NOTION_COLORS.gray;
  const isEditable = editor.isEditable;

  return (
    <NodeViewWrapper className="my-2">
      <div
        className={`relative flex items-start gap-3 rounded-md border px-3.5 py-3 transition-colors ${style.calloutClass}`}
      >
        <div className="relative shrink-0" contentEditable={false}>
          <button
            type="button"
            disabled={!isEditable}
            onClick={() => setShowPicker((v) => !v)}
            aria-label="Change callout icon or tint"
            className="flex h-7 w-7 items-center justify-center rounded text-lg hover:bg-black/5 dark:hover:bg-white/10 disabled:cursor-default"
          >
            {icon}
          </button>

          {showPicker && isEditable && (
            <>
              <div
                className="fixed inset-0 z-20"
                onMouseDown={(e) => {
                  e.preventDefault();
                  setShowPicker(false);
                }}
              />
              <div className="absolute left-0 top-8 z-30 w-60 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-2.5 notion-popover">
                <div className="mb-1.5 text-[11px] font-medium text-[var(--muted-foreground)]">
                  Icon
                </div>
                <div className="mb-2.5 grid grid-cols-8 gap-0.5">
                  {CURATED_EMOJIS.slice(0, 16).map((em) => (
                    <button
                      key={em}
                      type="button"
                      onClick={() => {
                        updateAttributes({ icon: em });
                        setShowPicker(false);
                      }}
                      className="flex h-6 w-6 items-center justify-center rounded text-sm hover:bg-[var(--surface-hover)]"
                    >
                      {em}
                    </button>
                  ))}
                </div>
                <div className="mb-1.5 text-[11px] font-medium text-[var(--muted-foreground)]">
                  Background
                </div>
                <div className="flex flex-wrap gap-1.5">
                  {NOTION_COLOR_ORDER.map((c) => (
                    <button
                      key={c}
                      type="button"
                      title={NOTION_COLORS[c].label}
                      aria-label={`Set callout color ${NOTION_COLORS[c].label}`}
                      onClick={() => {
                        updateAttributes({ color: c });
                        setShowPicker(false);
                      }}
                      className={`h-5 w-5 rounded-full border border-black/15 dark:border-white/20 ${NOTION_COLORS[c].dotClass} ${
                        c === color ? 'ring-2 ring-[var(--accent)] ring-offset-1 ring-offset-[var(--popover-bg)]' : ''
                      }`}
                    />
                  ))}
                </div>
              </div>
            </>
          )}
        </div>

        <div className="min-w-0 flex-1">
          <NodeViewContent className="notion-callout-content" />
        </div>
      </div>
    </NodeViewWrapper>
  );
};

export const CalloutExtension = Node.create({
  name: 'callout',
  group: 'block',
  content: 'block+',
  defining: true,

  addAttributes() {
    return {
      icon: { default: '💡' },
      color: { default: 'gray' },
    };
  },

  parseHTML() {
    return [{ tag: 'div[data-type="callout"]' }];
  },

  renderHTML({ HTMLAttributes }) {
    return ['div', mergeAttributes(HTMLAttributes, { 'data-type': 'callout' }), 0];
  },

  addNodeView() {
    return ReactNodeViewRenderer(CalloutNodeView);
  },
});

// ---------------------------------------------------------------------------
// 2. Notion Collapsible Toggle Block
// ---------------------------------------------------------------------------
const ToggleNodeView: React.FC<NodeViewProps> = ({ node, updateAttributes, editor }) => {
  const open = Boolean(node.attrs.open);
  const summary = (node.attrs.summary as string) ?? '';
  const isEditable = editor.isEditable;

  return (
    <NodeViewWrapper className="my-1.5">
      <div className="flex items-start gap-1">
        <button
          type="button"
          contentEditable={false}
          aria-expanded={open}
          aria-label={open ? 'Collapse toggle' : 'Expand toggle'}
          onClick={() => updateAttributes({ open: !open })}
          className="mt-1 flex h-5 w-5 shrink-0 items-center justify-center rounded text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-transform"
        >
          <ChevronRight
            className={`h-3.5 w-3.5 transition-transform duration-150 ${open ? 'rotate-90' : ''}`}
          />
        </button>

        <div className="min-w-0 flex-1">
          <input
            type="text"
            value={summary}
            disabled={!isEditable}
            placeholder="Toggle heading..."
            onChange={(e) => updateAttributes({ summary: e.target.value })}
            onKeyDown={(e) => {
              if (e.key === 'Enter') {
                e.preventDefault();
                updateAttributes({ open: true });
              }
            }}
            className="w-full bg-transparent py-0.5 font-medium text-[var(--foreground)] placeholder:text-[var(--muted-foreground)]/60 focus:outline-none"
          />
          <div
            className={`mt-1 pl-2 border-l border-[var(--border)] ${
              open ? 'block' : 'hidden'
            }`}
          >
            <NodeViewContent className="notion-toggle-body" />
          </div>
        </div>
      </div>
    </NodeViewWrapper>
  );
};

export const ToggleExtension = Node.create({
  name: 'toggle',
  group: 'block',
  content: 'block+',
  defining: true,

  addAttributes() {
    return {
      summary: { default: 'Toggle list' },
      open: { default: true },
    };
  },

  parseHTML() {
    return [{ tag: 'details[data-type="toggle"]' }];
  },

  renderHTML({ HTMLAttributes }) {
    return ['details', mergeAttributes(HTMLAttributes, { 'data-type': 'toggle' }), 0];
  },

  addNodeView() {
    return ReactNodeViewRenderer(ToggleNodeView);
  },
});

// ---------------------------------------------------------------------------
// 3. Notion Code Block (language switcher + copy button)
// ---------------------------------------------------------------------------
const CODE_LANGUAGES = [
  { value: '', label: 'Plain text' },
  { value: 'typescript', label: 'TypeScript' },
  { value: 'javascript', label: 'JavaScript' },
  { value: 'cpp', label: 'C++' },
  { value: 'python', label: 'Python' },
  { value: 'bash', label: 'Bash' },
  { value: 'sql', label: 'SQL' },
  { value: 'json', label: 'JSON' },
  { value: 'html', label: 'HTML' },
  { value: 'css', label: 'CSS' },
];

const CodeBlockNodeView: React.FC<NodeViewProps> = ({ node, updateAttributes, editor }) => {
  const language = (node.attrs.language as string) || '';
  const [copied, setCopied] = useState(false);

  const handleCopy = () => {
    const text = node.textContent;
    if (navigator.clipboard) {
      void navigator.clipboard.writeText(text);
    }
    setCopied(true);
    window.setTimeout(() => setCopied(false), 1600);
  };

  return (
    <NodeViewWrapper className="my-2.5">
      <div className="group/code relative rounded-md border border-[var(--border)] bg-[#F7F6F3] dark:bg-[#222222] overflow-hidden">
        <div
          contentEditable={false}
          className="flex items-center justify-between border-b border-[var(--border)]/70 px-3 py-1.5 text-xs text-[var(--muted-foreground)]"
        >
          <select
            aria-label="Code language"
            value={language}
            disabled={!editor.isEditable}
            onChange={(e) => updateAttributes({ language: e.target.value })}
            className="bg-transparent text-xs text-[var(--muted-foreground)] hover:text-[var(--foreground)] focus:outline-none cursor-pointer"
          >
            {CODE_LANGUAGES.map((l) => (
              <option key={l.value} value={l.value} className="bg-[var(--popover-bg)] text-[var(--foreground)]">
                {l.label}
              </option>
            ))}
          </select>

          <button
            type="button"
            onClick={handleCopy}
            className="inline-flex items-center gap-1 rounded px-1.5 py-0.5 text-[11px] text-[var(--muted-foreground)] hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] transition-colors"
          >
            {copied ? <Check className="h-3 w-3 text-[#448361]" /> : <Copy className="h-3 w-3" />}
            <span>{copied ? 'Copied' : 'Copy'}</span>
          </button>
        </div>
        <pre className="overflow-x-auto px-4 py-3 font-mono text-[13px] leading-relaxed text-[var(--foreground)]">
          <NodeViewContent className="block whitespace-pre" />
        </pre>
      </div>
    </NodeViewWrapper>
  );
};

export const NotionCodeBlockExtension = Node.create({
  name: 'codeBlock',
  group: 'block',
  content: 'text*',
  marks: '',
  code: true,
  defining: true,

  addAttributes() {
    return {
      language: { default: '' },
    };
  },

  parseHTML() {
    return [{ tag: 'pre', preserveWhitespace: 'full' }];
  },

  renderHTML({ HTMLAttributes }) {
    return ['pre', mergeAttributes(HTMLAttributes), ['code', 0]];
  },

  addNodeView() {
    return ReactNodeViewRenderer(CodeBlockNodeView);
  },
});

// ---------------------------------------------------------------------------
// 4. Notion Wikilink / Page Mention Inline Node
// ---------------------------------------------------------------------------
const WikilinkNodeView: React.FC<NodeViewProps> = ({ node }) => {
  const { workspace, selectPage } = useWorkspace();
  const pageId = (node.attrs.pageId as string) || '';
  const fallbackTitle = (node.attrs.title as string) || 'Untitled';
  const fallbackIcon = (node.attrs.icon as string) || '';

  const linked =
    (pageId && workspace.pages[pageId]) ||
    Object.values(workspace.pages).find(
      (p) => p.trashedAt === null && p.title.toLowerCase() === fallbackTitle.toLowerCase()
    );

  const label = linked?.title || fallbackTitle;
  const icon = linked?.icon || fallbackIcon;

  return (
    <NodeViewWrapper as="span" className="inline">
      <button
        type="button"
        contentEditable={false}
        onClick={(e) => {
          e.preventDefault();
          e.stopPropagation();
          if (linked) selectPage(linked.id);
        }}
        className="inline-flex items-center gap-1 rounded px-1 py-0.5 align-baseline text-[var(--foreground)] hover:bg-[var(--surface-hover)] transition-colors cursor-pointer"
      >
        {icon ? (
          <span className="text-[0.92em] leading-none">{icon}</span>
        ) : (
          <FileText className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
        )}
        <span className="font-medium underline decoration-[var(--border-strong)] underline-offset-2">
          {label}
        </span>
      </button>
    </NodeViewWrapper>
  );
};

export const WikilinkExtension = Node.create({
  name: 'wikilink',
  group: 'inline',
  inline: true,
  atom: true,

  addAttributes() {
    return {
      pageId: { default: '' },
      title: { default: 'Untitled' },
      icon: { default: '' },
    };
  },

  parseHTML() {
    return [{ tag: 'span[data-type="wikilink"]' }];
  },

  renderHTML({ HTMLAttributes }) {
    return ['span', mergeAttributes(HTMLAttributes, { 'data-type': 'wikilink' })];
  },

  addNodeView() {
    return ReactNodeViewRenderer(WikilinkNodeView);
  },
});

// ---------------------------------------------------------------------------
// 5. Inline Embedded Database Block
// ---------------------------------------------------------------------------
const InlineDatabaseNodeView: React.FC<NodeViewProps> = ({ node }) => {
  const { renderInlineDatabase } = useEditorBridge();
  const databaseId = (node.attrs.databaseId as string) || '';

  return (
    <NodeViewWrapper className="my-5" contentEditable={false}>
      {renderInlineDatabase(databaseId)}
    </NodeViewWrapper>
  );
};

export const InlineDatabaseExtension = Node.create({
  name: 'inlineDatabase',
  group: 'block',
  atom: true,
  selectable: true,
  draggable: true,

  addAttributes() {
    return {
      databaseId: { default: '' },
      title: { default: 'Inline Database' },
    };
  },

  parseHTML() {
    return [{ tag: 'div[data-type="inline-database"]' }];
  },

  renderHTML({ HTMLAttributes }) {
    return ['div', mergeAttributes(HTMLAttributes, { 'data-type': 'inline-database' })];
  },

  addNodeView() {
    return ReactNodeViewRenderer(InlineDatabaseNodeView);
  },
});

// ---------------------------------------------------------------------------
// 6. Multi-Column Layout Blocks (2- and 3-column Notion rows)
// ---------------------------------------------------------------------------
export const ColumnExtension = Node.create({
  name: 'column',
  content: 'block+',
  isolating: true,
  defining: true,

  parseHTML() {
    return [{ tag: 'div[data-type="column"]' }];
  },

  renderHTML({ HTMLAttributes }) {
    return ['div', mergeAttributes(HTMLAttributes, { 'data-type': 'column' }), 0];
  },
});

export const ColumnListExtension = Node.create({
  name: 'columnList',
  group: 'block',
  content: 'column+',
  defining: true,

  parseHTML() {
    return [{ tag: 'div[data-type="columnList"]' }];
  },

  renderHTML({ HTMLAttributes }) {
    return ['div', mergeAttributes(HTMLAttributes, { 'data-type': 'columnList' }), 0];
  },
});

// ---------------------------------------------------------------------------
// 7. Offline Binary Asset Image Extension (supports folio-asset:// Blobs)
// ---------------------------------------------------------------------------
const NotionImageNodeView: React.FC<NodeViewProps> = ({ node, selected }) => {
  const src = (node.attrs.src as string) || '';
  const alt = (node.attrs.alt as string) || 'Image';

  return (
    <NodeViewWrapper className="my-2">
      <figure
        contentEditable={false}
        className={`inline-block max-w-full overflow-hidden rounded-[4px] ${
          selected ? 'ring-2 ring-[#2383E2] ring-offset-1 ring-offset-[var(--background)]' : ''
        }`}
      >
        <AssetImage
          src={src}
          alt={alt}
          className="block max-h-[540px] max-w-full rounded-[4px] border border-[var(--border)] object-contain"
        />
      </figure>
    </NodeViewWrapper>
  );
};

export const NotionImageExtension = Image.extend({
  addNodeView() {
    return ReactNodeViewRenderer(NotionImageNodeView);
  },
});

// ---------------------------------------------------------------------------
// 8. Notion Keyboard Block Ergonomics (Backspace unwrap, Double-Enter exit,
//    and Ctrl+Alt+1/2/3 Linux/KDE heading shortcuts)
// ---------------------------------------------------------------------------
export const KeyboardErgonomicsExtension = Extension.create({
  name: 'keyboardErgonomics',

  addKeyboardShortcuts() {
    return {
      'Mod-Alt-1': () => this.editor.chain().focus().toggleHeading({ level: 1 }).run(),
      'Mod-Alt-2': () => this.editor.chain().focus().toggleHeading({ level: 2 }).run(),
      'Mod-Alt-3': () => this.editor.chain().focus().toggleHeading({ level: 3 }).run(),

      Backspace: () => {
        const { state, view } = this.editor;
        const { selection } = state;
        if (!selection.empty) return false;
        const { $from } = selection;
        if ($from.parentOffset !== 0) return false;

        // 1. Empty Heading -> Paragraph
        if ($from.parent.type.name === 'heading' && $from.parent.textContent.length === 0) {
          return this.editor.commands.setParagraph();
        }

        // 2. Empty Paragraph inside Blockquote / Callout / Toggle -> unwrap to Paragraph
        if ($from.parent.type.name === 'paragraph' && $from.parent.textContent.length === 0 && $from.depth >= 2) {
          const parentNode = $from.node(-1);
          const parentName = parentNode.type.name;

          if (parentName === 'blockquote') {
            return this.editor.commands.lift('blockquote');
          }

          if (parentName === 'callout' && parentNode.childCount === 1) {
            const containerPos = $from.before(-1);
            const tr = state.tr.replaceWith(
              containerPos,
              containerPos + parentNode.nodeSize,
              state.schema.nodes.paragraph.create()
            );
            view.dispatch(tr);
            return this.editor.commands.setTextSelection(containerPos + 1);
          }

          if (
            parentName === 'toggle' &&
            parentNode.childCount === 1 &&
            !String(parentNode.attrs.summary ?? '').trim()
          ) {
            const containerPos = $from.before(-1);
            const tr = state.tr.replaceWith(
              containerPos,
              containerPos + parentNode.nodeSize,
              state.schema.nodes.paragraph.create()
            );
            view.dispatch(tr);
            return this.editor.commands.setTextSelection(containerPos + 1);
          }
        }

        return false;
      },

      Enter: () => {
        const { state } = this.editor;
        const { selection } = state;
        if (!selection.empty) return false;
        const { $from } = selection;

        // 1. Double Enter at end of Code Block exits into a new paragraph below
        if (
          $from.parent.type.name === 'codeBlock' &&
          $from.parentOffset === $from.parent.content.size &&
          $from.parent.textContent.endsWith('\n')
        ) {
          const afterPos = $from.after();
          const deleteFrom = $from.pos - 1;
          const deleteTo = $from.pos;
          return this.editor
            .chain()
            .command(({ tr }) => {
              tr.delete(deleteFrom, deleteTo);
              const mappedAfter = tr.mapping.map(afterPos);
              tr.insert(mappedAfter, state.schema.nodes.paragraph.create());
              return true;
            })
            .setTextSelection(afterPos)
            .run();
        }

        // 2. Double Enter on trailing empty paragraph inside Callout exits into paragraph below
        if (
          $from.parent.type.name === 'paragraph' &&
          $from.parent.textContent.length === 0 &&
          $from.depth >= 2 &&
          $from.node(-1).type.name === 'callout'
        ) {
          const calloutNode = $from.node(-1);
          const idxInCallout = $from.index(-1);
          if (calloutNode.childCount >= 2 && idxInCallout === calloutNode.childCount - 1) {
            const emptyParaStart = $from.before();
            const emptyParaEnd = $from.after();
            const afterCallout = $from.after(-1);
            return this.editor
              .chain()
              .command(({ tr }) => {
                tr.delete(emptyParaStart, emptyParaEnd);
                const mappedAfter = tr.mapping.map(afterCallout);
                tr.insert(mappedAfter, state.schema.nodes.paragraph.create());
                return true;
              })
              .setTextSelection(afterCallout - (emptyParaEnd - emptyParaStart) + 1)
              .run();
          }
        }

        return false;
      },
    };
  },
});

