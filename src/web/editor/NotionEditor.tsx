import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { EditorContent, useEditor, type Editor } from '@tiptap/react';
import { StarterKit } from '@tiptap/starter-kit';
import { Placeholder } from '@tiptap/extension-placeholder';
import { TaskList } from '@tiptap/extension-task-list';
import { TaskItem } from '@tiptap/extension-task-item';
import { TextStyle } from '@tiptap/extension-text-style';
import { Color } from '@tiptap/extension-color';
import { Highlight } from '@tiptap/extension-highlight';
import { Typography } from '@tiptap/extension-typography';
import {
  ArrowDown,
  ArrowUp,
  Bold,
  CheckSquare,
  ChevronDown,
  ChevronRight,
  Code,
  Columns2,
  Columns3,
  Copy,
  FileText,
  GripVertical,
  Heading1,
  Heading2,
  Heading3,
  ImageIcon,
  Italic,
  Lightbulb,
  Link2,
  List,
  ListOrdered,
  Minus,
  Plus,
  Quote,
  Strikethrough,
  Table2,
  Trash2,
  Type,
  Underline as UnderlineIcon,
} from 'lucide-react';
import type { NotionColor, PageFontStyle, RichDocNode } from '../types';
import { importMarkdownToPageDraft } from '../core/markdownCodec';
import { NOTION_COLOR_ORDER, NOTION_COLORS } from '../core/palette';
import { saveAssetBlob } from '../core/storage';
import { useWorkspace } from '../store/WorkspaceContext';
import {
  CalloutExtension,
  ColumnExtension,
  ColumnListExtension,
  InlineDatabaseExtension,
  KeyboardErgonomicsExtension,
  NotionCodeBlockExtension,
  NotionImageExtension,
  ToggleExtension,
  WikilinkExtension,
} from './extensions';

interface NotionEditorProps {
  pageId: string;
  content: RichDocNode;
  readOnly: boolean;
  fontStyle: PageFontStyle;
  smallText: boolean;
  onChange: (nextDoc: RichDocNode) => void;
  focusTrigger?: number;
}

interface SlashCommandItem {
  id: string;
  label: string;
  description: string;
  keywords: string[];
  icon: React.ReactNode;
  run: (editor: Editor, triggerImageUpload: () => void, createDb: () => void) => void;
}

interface HoveredBlockInfo {
  index: number;
  pos: number;
  nodeSize: number;
  top: number;
}

interface FloatingPos {
  top: number;
  left: number;
}

export const NotionEditor: React.FC<NotionEditorProps> = ({
  pageId,
  content,
  readOnly,
  fontStyle,
  smallText,
  onChange,
  focusTrigger,
}) => {
  const { workspace, createInlineDatabase, createPage, resolvedDark } = useWorkspace();

  const wrapperRef = useRef<HTMLDivElement | null>(null);
  const imageInputRef = useRef<HTMLInputElement | null>(null);
  const latestPageIdRef = useRef(pageId);
  const onChangeRef = useRef(onChange);
  latestPageIdRef.current = pageId;
  onChangeRef.current = onChange;

  const [hoveredBlock, setHoveredBlock] = useState<HoveredBlockInfo | null>(null);
  const [blockMenuOpen, setBlockMenuOpen] = useState(false);
  const [draggingIndex, setDraggingIndex] = useState<number | null>(null);
  const [dropTargetIndex, setDropTargetIndex] = useState<number | null>(null);
  const [dropIndicatorTop, setDropIndicatorTop] = useState<number | null>(null);
  const [dropColumnTarget, setDropColumnTarget] = useState<{
    index: number;
    top: number;
    height: number;
  } | null>(null);
  const editorRef = useRef<Editor | null>(null);

  // Slash Command menu state
  const [slashState, setSlashState] = useState<{
    open: boolean;
    query: string;
    from: number;
    to: number;
    pos: FloatingPos;
    activeIdx: number;
  }>({ open: false, query: '', from: 0, to: 0, pos: { top: 0, left: 0 }, activeIdx: 0 });

  // Wikilink [[ mention state
  const [wikiState, setWikiState] = useState<{
    open: boolean;
    query: string;
    from: number;
    to: number;
    pos: FloatingPos;
    activeIdx: number;
  }>({ open: false, query: '', from: 0, to: 0, pos: { top: 0, left: 0 }, activeIdx: 0 });

  // Selection Bubble Toolbar state
  const [bubbleState, setBubbleState] = useState<{
    open: boolean;
    pos: FloatingPos;
    subMenu: 'none' | 'turnInto' | 'color' | 'link';
  }>({ open: false, pos: { top: 0, left: 0 }, subMenu: 'none' });
  const [linkDraft, setLinkDraft] = useState('');

  const slashCommands = useMemo<SlashCommandItem[]>(
    () => [
      {
        id: 'text',
        label: 'Text',
        description: 'Plain writing paragraph',
        keywords: ['paragraph', 'p', 'plain', 'text'],
        icon: <Type className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().setParagraph().run(),
      },
      {
        id: 'h1',
        label: 'Heading 1',
        description: 'Large section heading',
        keywords: ['h1', 'heading', 'title', 'big'],
        icon: <Heading1 className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().toggleHeading({ level: 1 }).run(),
      },
      {
        id: 'h2',
        label: 'Heading 2',
        description: 'Medium section heading',
        keywords: ['h2', 'heading', 'section'],
        icon: <Heading2 className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().toggleHeading({ level: 2 }).run(),
      },
      {
        id: 'h3',
        label: 'Heading 3',
        description: 'Small subsection heading',
        keywords: ['h3', 'heading', 'sub'],
        icon: <Heading3 className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().toggleHeading({ level: 3 }).run(),
      },
      {
        id: 'todo',
        label: 'To-do list',
        description: 'Track tasks with checkboxes',
        keywords: ['todo', 'task', 'checkbox', 'check'],
        icon: <CheckSquare className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().toggleTaskList().run(),
      },
      {
        id: 'bullet',
        label: 'Bulleted list',
        description: 'Simple unordered list',
        keywords: ['bullet', 'list', 'ul', 'points'],
        icon: <List className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().toggleBulletList().run(),
      },
      {
        id: 'numbered',
        label: 'Numbered list',
        description: 'Ordered sequential list',
        keywords: ['number', 'ordered', 'ol', 'list'],
        icon: <ListOrdered className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().toggleOrderedList().run(),
      },
      {
        id: 'toggle',
        label: 'Toggle list',
        description: 'Collapsible section for nested blocks',
        keywords: ['toggle', 'collapse', 'accordion', 'details'],
        icon: <ChevronRight className="h-4 w-4" />,
        run: (ed) =>
          ed
            .chain()
            .focus()
            .insertContent({
              type: 'toggle',
              attrs: { summary: 'Toggle heading', open: true },
              content: [{ type: 'paragraph' }],
            })
            .run(),
      },
      {
        id: 'callout',
        label: 'Callout',
        description: 'Highlight key notes with an icon & tint',
        keywords: ['callout', 'note', 'info', 'tip', 'box'],
        icon: <Lightbulb className="h-4 w-4" />,
        run: (ed) =>
          ed
            .chain()
            .focus()
            .insertContent({
              type: 'callout',
              attrs: { icon: '💡', color: 'gray' },
              content: [{ type: 'paragraph' }],
            })
            .run(),
      },
      {
        id: 'quote',
        label: 'Quote',
        description: 'Capture a quotation or excerpt',
        keywords: ['quote', 'blockquote', 'cite'],
        icon: <Quote className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().toggleBlockquote().run(),
      },
      {
        id: 'code',
        label: 'Code block',
        description: 'Monospace snippet with copy button',
        keywords: ['code', 'snippet', 'pre', 'terminal'],
        icon: <Code className="h-4 w-4" />,
        run: (ed) =>
          ed
            .chain()
            .focus()
            .insertContent({
              type: 'codeBlock',
              attrs: { language: 'typescript' },
            })
            .run(),
      },
      {
        id: 'divider',
        label: 'Divider',
        description: 'Subtle hairline section separator',
        keywords: ['divider', 'hr', 'line', 'separator'],
        icon: <Minus className="h-4 w-4" />,
        run: (ed) => ed.chain().focus().setHorizontalRule().run(),
      },
      {
        id: 'image',
        label: 'Image (Local)',
        description: 'Embed an image file offline',
        keywords: ['image', 'photo', 'picture', 'upload'],
        icon: <ImageIcon className="h-4 w-4" />,
        run: (_ed, triggerUpload) => triggerUpload(),
      },
      {
        id: 'inline-db',
        label: 'Database — Inline',
        description: 'Embed an interactive Table & Board database',
        keywords: ['database', 'table', 'board', 'kanban', 'inline', 'db'],
        icon: <Table2 className="h-4 w-4" />,
        run: (_ed, _upload, createDb) => createDb(),
      },
      {
        id: 'columns-2',
        label: '2 columns',
        description: 'Place blocks side-by-side in 2 columns',
        keywords: ['2', '2col', 'two', 'columns', 'col', 'layout', 'split'],
        icon: <Columns2 className="h-4 w-4" />,
        run: (ed) =>
          ed
            .chain()
            .focus()
            .insertContent({
              type: 'columnList',
              content: [
                { type: 'column', content: [{ type: 'paragraph' }] },
                { type: 'column', content: [{ type: 'paragraph' }] },
              ],
            })
            .run(),
      },
      {
        id: 'columns-3',
        label: '3 columns',
        description: 'Place blocks side-by-side in 3 columns',
        keywords: ['3', '3col', 'three', 'columns', 'col', 'layout', 'grid'],
        icon: <Columns3 className="h-4 w-4" />,
        run: (ed) =>
          ed
            .chain()
            .focus()
            .insertContent({
              type: 'columnList',
              content: [
                { type: 'column', content: [{ type: 'paragraph' }] },
                { type: 'column', content: [{ type: 'paragraph' }] },
                { type: 'column', content: [{ type: 'paragraph' }] },
              ],
            })
            .run(),
      },
    ],
    []
  );

  const filteredSlashCommands = useMemo(() => {
    const q = slashState.query.trim().toLowerCase();
    if (!q) return slashCommands;
    return slashCommands.filter(
      (item) =>
        item.label.toLowerCase().includes(q) ||
        item.description.toLowerCase().includes(q) ||
        item.keywords.some((k) => k.includes(q))
    );
  }, [slashCommands, slashState.query]);

  const filteredWikiPages = useMemo(() => {
    const q = wikiState.query.trim().toLowerCase();
    const list = Object.values(workspace.pages).filter((p) => p.trashedAt === null);
    if (!q) return list.slice(0, 8);
    return list
      .filter((p) => (p.title || 'Untitled').toLowerCase().includes(q))
      .slice(0, 8);
  }, [workspace.pages, wikiState.query]);

  const editor = useEditor({
    extensions: [
      StarterKit.configure({
        codeBlock: false,
        heading: { levels: [1, 2, 3] },
        link: {
          openOnClick: true,
          HTMLAttributes: {
            rel: 'noopener noreferrer',
            class: 'notion-link',
          },
        },
        underline: {},
      }),
      Placeholder.configure({
        placeholder: ({ node }) => {
          if (node.type.name === 'heading') {
            return `Heading ${node.attrs.level ?? 1}`;
          }
          return "Press '/' for commands, or '[[' to link a page...";
        },
      }),
      TaskList,
      TaskItem.configure({ nested: true }),
      TextStyle,
      Color,
      Highlight.configure({ multicolor: true }),
      NotionImageExtension.configure({ inline: false, allowBase64: true }),
      Typography,
      CalloutExtension,
      ToggleExtension,
      NotionCodeBlockExtension,
      WikilinkExtension,
      InlineDatabaseExtension,
      ColumnExtension,
      ColumnListExtension,
      KeyboardErgonomicsExtension,
    ],
    content,
    editable: !readOnly,
    editorProps: {
      attributes: {
        class: 'notion-prosemirror focus:outline-none',
        spellcheck: 'true',
      },
      handlePaste: (_view, event) => {
        const clipboard = event.clipboardData;
        if (!clipboard) return false;

        // 1. Wayland / Desktop clipboard image paste -> store binary Blob in IndexedDB assets store
        const imageFile =
          Array.from(clipboard.files).find((f) => f.type.startsWith('image/')) ??
          Array.from(clipboard.items)
            .find((it) => it.kind === 'file' && it.type.startsWith('image/'))
            ?.getAsFile() ??
          null;

        if (imageFile) {
          event.preventDefault();
          void saveAssetBlob(imageFile).then((assetUri) => {
            editorRef.current
              ?.chain()
              .focus()
              .setImage({ src: assetUri, alt: imageFile.name || 'Pasted image' })
              .run();
          });
          return true;
        }

        // 2. Smart Markdown paste -> parse clean Markdown text into native Notion blocks
        const htmlText = clipboard.getData('text/html');
        const plainText = clipboard.getData('text/plain');
        if (
          plainText &&
          !htmlText &&
          /(^|\n)(#{1,3}\s|-\s\[[ xX]\]\s|[-*]\s|\d+\.\s|>\s|```)/m.test(plainText)
        ) {
          const draft = importMarkdownToPageDraft(plainText, '');
          const blocks = draft.content.content;
          if (blocks && blocks.length > 0 && editorRef.current) {
            event.preventDefault();
            editorRef.current.chain().focus().insertContent(blocks).run();
            return true;
          }
        }

        return false;
      },
    },
    onUpdate: ({ editor: ed }) => {
      onChangeRef.current(ed.getJSON() as RichDocNode);
    },
  });

  editorRef.current = editor;

  // Sync content when switching pages
  const mountedPageIdRef = useRef<string>(pageId);
  useEffect(() => {
    if (!editor) return;
    if (mountedPageIdRef.current !== pageId) {
      mountedPageIdRef.current = pageId;
      editor.commands.setContent(content, { emitUpdate: false });
      setHoveredBlock(null);
      setBlockMenuOpen(false);
      setSlashState((s) => ({ ...s, open: false }));
      setWikiState((s) => ({ ...s, open: false }));
      setBubbleState((s) => ({ ...s, open: false, subMenu: 'none' }));
    }
  }, [editor, pageId, content]);

  // Sync read-only / locked mode
  useEffect(() => {
    if (!editor) return;
    editor.setEditable(!readOnly);
    if (readOnly) {
      setSlashState((s) => ({ ...s, open: false }));
      setWikiState((s) => ({ ...s, open: false }));
      setBubbleState((s) => ({ ...s, open: false }));
      setBlockMenuOpen(false);
    }
  }, [editor, readOnly]);

  // Focus editor when user hits Enter in Title or clicks bottom canvas spacer
  useEffect(() => {
    if (editor && focusTrigger && focusTrigger > 0 && !readOnly) {
      editor.commands.focus('end');
    }
  }, [editor, focusTrigger, readOnly]);

  const computePopupCoords = useCallback(
    (pos: number, alignCenter = false): FloatingPos => {
      if (!editor || !wrapperRef.current) return { top: 0, left: 0 };
      const coords = editor.view.coordsAtPos(pos);
      const rect = wrapperRef.current.getBoundingClientRect();
      const rawLeft = coords.left - rect.left;
      const spaceBelow = window.innerHeight - coords.bottom;
      const estimatedMenuHeight = 320;
      const top =
        spaceBelow < estimatedMenuHeight && coords.top > estimatedMenuHeight
          ? coords.top - rect.top - estimatedMenuHeight - 6
          : coords.bottom - rect.top + 6;
      const clampedLeft = Math.max(0, Math.min(rawLeft, Math.max(0, rect.width - (alignCenter ? 140 : 280))));
      return { top, left: clampedLeft };
    },
    [editor]
  );

  // Detect `/` slash commands, `[[` wikilinks, and floating selection toolbar
  useEffect(() => {
    if (!editor) return;

    const handleSelectionOrTransaction = () => {
      if (!editor.isEditable) {
        setBubbleState((s) => (s.open ? { ...s, open: false, subMenu: 'none' } : s));
        return;
      }

      const { state } = editor;
      const { from, to, empty } = state.selection;

      // 1. Floating Selection Bubble Toolbar
      if (!empty && from < to && wrapperRef.current) {
        const startCoords = editor.view.coordsAtPos(from);
        const endCoords = editor.view.coordsAtPos(to);
        const rect = wrapperRef.current.getBoundingClientRect();
        const midX = (startCoords.left + endCoords.right) / 2 - rect.left;
        const topY = Math.min(startCoords.top, endCoords.top) - rect.top - 48;
        setBubbleState((prev) => ({
          open: true,
          pos: {
            top: Math.max(-44, topY),
            left: Math.max(16, Math.min(midX, Math.max(16, rect.width - 16))),
          },
          subMenu: prev.open ? prev.subMenu : 'none',
        }));
      } else {
        setBubbleState((prev) => (prev.open ? { ...prev, open: false, subMenu: 'none' } : prev));
      }

      // 2. Slash & Wikilink triggers only on collapsed selection inside textblock
      if (!empty) {
        setSlashState((s) => (s.open ? { ...s, open: false } : s));
        setWikiState((s) => (s.open ? { ...s, open: false } : s));
        return;
      }

      const $from = state.selection.$from;
      if ($from.parent.type.name === 'codeBlock') {
        setSlashState((s) => (s.open ? { ...s, open: false } : s));
        setWikiState((s) => (s.open ? { ...s, open: false } : s));
        return;
      }

      const textBefore = $from.parent.textBetween(0, $from.parentOffset, '\uFFFC', '\uFFFC');

      // Check `[[` trigger first
      const wikiMatch = /\[\[([^\[\]\n]{0,40})$/.exec(textBefore);
      if (wikiMatch) {
        const matchStart = from - wikiMatch[0].length;
        setSlashState((s) => (s.open ? { ...s, open: false } : s));
        setWikiState({
          open: true,
          query: wikiMatch[1],
          from: matchStart,
          to: from,
          pos: computePopupCoords(from),
          activeIdx: 0,
        });
        return;
      } else {
        setWikiState((s) => (s.open ? { ...s, open: false } : s));
      }

      // Check `/` trigger at start of line or after space (allows 1 space for queries like "/2 col")
      const slashMatch = /(?:^|\s)\/([a-zA-Z0-9-]{0,16}(?: [a-zA-Z0-9-]{0,12})?)$/.exec(textBefore);
      if (slashMatch) {
        const slashTokenLen = slashMatch[1].length + 1;
        const matchStart = from - slashTokenLen;
        setSlashState({
          open: true,
          query: slashMatch[1],
          from: matchStart,
          to: from,
          pos: computePopupCoords(from),
          activeIdx: 0,
        });
      } else {
        setSlashState((s) => (s.open ? { ...s, open: false } : s));
      }
    };

    editor.on('selectionUpdate', handleSelectionOrTransaction);
    editor.on('update', handleSelectionOrTransaction);
    return () => {
      editor.off('selectionUpdate', handleSelectionOrTransaction);
      editor.off('update', handleSelectionOrTransaction);
    };
  }, [editor, computePopupCoords]);

  const executeSlashCommand = useCallback(
    (item: SlashCommandItem) => {
      if (!editor) return;
      editor
        .chain()
        .focus()
        .deleteRange({ from: slashState.from, to: slashState.to })
        .run();
      setSlashState((s) => ({ ...s, open: false }));

      const triggerUpload = () => {
        imageInputRef.current?.click();
      };
      const createDb = () => {
        const dbId = createInlineDatabase(latestPageIdRef.current, 'Inline Database');
        editor
          .chain()
          .focus()
          .insertContent({
            type: 'inlineDatabase',
            attrs: { databaseId: dbId, title: 'Inline Database' },
          })
          .run();
      };

      item.run(editor, triggerUpload, createDb);
    },
    [editor, slashState.from, slashState.to, createInlineDatabase]
  );

  const insertWikilink = useCallback(
    (targetId: string, title: string, icon: string) => {
      if (!editor) return;
      editor
        .chain()
        .focus()
        .deleteRange({ from: wikiState.from, to: wikiState.to })
        .insertContent([
          { type: 'wikilink', attrs: { pageId: targetId, title, icon } },
          { type: 'text', text: ' ' },
        ])
        .run();
      setWikiState((s) => ({ ...s, open: false }));
    },
    [editor, wikiState.from, wikiState.to]
  );

  // Keyboard navigation for Slash Menu & Wikilink Menu
  const handleKeyDownCapture = (e: React.KeyboardEvent<HTMLDivElement>) => {
    if (slashState.open) {
      if (e.key === 'ArrowDown') {
        e.preventDefault();
        e.stopPropagation();
        setSlashState((s) => ({
          ...s,
          activeIdx: filteredSlashCommands.length
            ? (s.activeIdx + 1) % filteredSlashCommands.length
            : 0,
        }));
      } else if (e.key === 'ArrowUp') {
        e.preventDefault();
        e.stopPropagation();
        setSlashState((s) => ({
          ...s,
          activeIdx: filteredSlashCommands.length
            ? (s.activeIdx - 1 + filteredSlashCommands.length) % filteredSlashCommands.length
            : 0,
        }));
      } else if (e.key === 'Enter') {
        if (filteredSlashCommands[slashState.activeIdx]) {
          e.preventDefault();
          e.stopPropagation();
          executeSlashCommand(filteredSlashCommands[slashState.activeIdx]);
        }
      } else if (e.key === 'Escape') {
        e.preventDefault();
        e.stopPropagation();
        setSlashState((s) => ({ ...s, open: false }));
      }
      return;
    }

    if (wikiState.open) {
      if (e.key === 'ArrowDown') {
        e.preventDefault();
        e.stopPropagation();
        setWikiState((s) => ({
          ...s,
          activeIdx: filteredWikiPages.length ? (s.activeIdx + 1) % filteredWikiPages.length : 0,
        }));
      } else if (e.key === 'ArrowUp') {
        e.preventDefault();
        e.stopPropagation();
        setWikiState((s) => ({
          ...s,
          activeIdx: filteredWikiPages.length
            ? (s.activeIdx - 1 + filteredWikiPages.length) % filteredWikiPages.length
            : 0,
        }));
      } else if (e.key === 'Enter') {
        e.preventDefault();
        e.stopPropagation();
        const chosen = filteredWikiPages[wikiState.activeIdx];
        if (chosen) {
          insertWikilink(chosen.id, chosen.title || 'Untitled', chosen.icon || '📄');
        } else if (wikiState.query.trim()) {
          const newId = createPage({
            title: wikiState.query.trim(),
            icon: '📄',
            selectAfter: false,
          });
          insertWikilink(newId, wikiState.query.trim(), '📄');
        }
      } else if (e.key === 'Escape') {
        e.preventDefault();
        e.stopPropagation();
        setWikiState((s) => ({ ...s, open: false }));
      }
    }
  };

  // Left-gutter block tracking for + and ⋮⋮ drag handle
  const getTopLevelBlocks = useCallback((): Array<{
    index: number;
    pos: number;
    nodeSize: number;
    el: HTMLElement;
  }> => {
    if (!editor) return [];
    const results: Array<{ index: number; pos: number; nodeSize: number; el: HTMLElement }> = [];
    let pos = 0;
    editor.state.doc.forEach((node, offset, index) => {
      const dom = editor.view.nodeDOM(offset);
      if (dom instanceof HTMLElement) {
        results.push({ index, pos: offset, nodeSize: node.nodeSize, el: dom });
      }
      pos = offset + node.nodeSize;
    });
    void pos;
    return results;
  }, [editor]);

  const handleWrapperMouseMove = (e: React.MouseEvent<HTMLDivElement>) => {
    if (readOnly || !editor || !wrapperRef.current || blockMenuOpen) return;
    const blocks = getTopLevelBlocks();
    const wrapperRect = wrapperRef.current.getBoundingClientRect();
    const pointerY = e.clientY;

    for (const blk of blocks) {
      const r = blk.el.getBoundingClientRect();
      if (pointerY >= r.top - 4 && pointerY <= r.bottom + 6) {
        const topOffset = r.top - wrapperRect.top;
        if (!hoveredBlock || hoveredBlock.index !== blk.index || Math.abs(hoveredBlock.top - topOffset) > 2) {
          setHoveredBlock({
            index: blk.index,
            pos: blk.pos,
            nodeSize: blk.nodeSize,
            top: topOffset,
          });
        }
        return;
      }
    }
  };

  const handleInsertBlockBelow = () => {
    if (!editor || !hoveredBlock) return;
    const insertPos = hoveredBlock.pos + hoveredBlock.nodeSize;
    editor
      .chain()
      .focus()
      .insertContentAt(insertPos, { type: 'paragraph', content: [{ type: 'text', text: '/' }] })
      .setTextSelection(insertPos + 2)
      .run();
  };

  const reorderTopLevelBlock = (fromIdx: number, toIdx: number) => {
    if (!editor || fromIdx === toIdx) return;
    const doc = editor.state.doc;
    const children: typeof doc.firstChild[] = [];
    doc.forEach((child) => {
      children.push(child);
    });
    if (fromIdx < 0 || fromIdx >= children.length) return;
    const [moved] = children.splice(fromIdx, 1);
    if (!moved) return;
    const clampedTo = Math.max(0, Math.min(toIdx > fromIdx ? toIdx - 1 : toIdx, children.length));
    children.splice(clampedTo, 0, moved);

    const jsonNodes = children.filter(Boolean).map((n) => n!.toJSON());
    editor.commands.setContent({ type: 'doc', content: jsonNodes }, { emitUpdate: true });
  };

  const mergeBlocksIntoColumns = (fromIdx: number, targetIdx: number) => {
    if (!editor || fromIdx === targetIdx) return;
    const doc = editor.state.doc;
    const children: Array<Record<string, unknown>> = [];
    doc.forEach((child) => {
      children.push(child.toJSON() as Record<string, unknown>);
    });
    if (
      fromIdx < 0 ||
      fromIdx >= children.length ||
      targetIdx < 0 ||
      targetIdx >= children.length
    ) {
      return;
    }

    const dragged = children[fromIdx];
    const target = children[targetIdx];
    if (!dragged || !target || dragged.type === 'columnList') return;

    let mergedNode: Record<string, unknown>;
    if (target.type === 'columnList' && Array.isArray(target.content)) {
      if (target.content.length >= 3) {
        reorderTopLevelBlock(fromIdx, targetIdx + 1);
        return;
      }
      mergedNode = {
        type: 'columnList',
        content: [...target.content, { type: 'column', content: [dragged] }],
      };
    } else {
      mergedNode = {
        type: 'columnList',
        content: [
          { type: 'column', content: [target] },
          { type: 'column', content: [dragged] },
        ],
      };
    }

    const nextNodes = children
      .map((node, idx) => (idx === targetIdx ? mergedNode : node))
      .filter((_, idx) => idx !== fromIdx);

    editor.commands.setContent({ type: 'doc', content: nextNodes }, { emitUpdate: true });
  };

  const handleDuplicateHoveredBlock = () => {
    if (!editor || !hoveredBlock) return;
    const node = editor.state.doc.nodeAt(hoveredBlock.pos);
    if (!node) return;
    editor
      .chain()
      .focus()
      .insertContentAt(hoveredBlock.pos + hoveredBlock.nodeSize, node.toJSON())
      .run();
    setBlockMenuOpen(false);
  };

  const handleDeleteHoveredBlock = () => {
    if (!editor || !hoveredBlock) return;
    editor
      .chain()
      .focus()
      .deleteRange({ from: hoveredBlock.pos, to: hoveredBlock.pos + hoveredBlock.nodeSize })
      .run();
    setBlockMenuOpen(false);
    setHoveredBlock(null);
  };

  const handleTurnHoveredBlockInto = (
    target: 'paragraph' | 'h1' | 'h2' | 'h3' | 'bullet' | 'ordered' | 'todo' | 'quote'
  ) => {
    if (!editor || !hoveredBlock) return;
    const focusPos = Math.min(hoveredBlock.pos + 1, editor.state.doc.content.size);
    const chain = editor.chain().focus().setTextSelection(focusPos);
    switch (target) {
      case 'paragraph':
        chain.setParagraph().run();
        break;
      case 'h1':
        chain.setHeading({ level: 1 }).run();
        break;
      case 'h2':
        chain.setHeading({ level: 2 }).run();
        break;
      case 'h3':
        chain.setHeading({ level: 3 }).run();
        break;
      case 'bullet':
        chain.toggleBulletList().run();
        break;
      case 'ordered':
        chain.toggleOrderedList().run();
        break;
      case 'todo':
        chain.toggleTaskList().run();
        break;
      case 'quote':
        chain.toggleBlockquote().run();
        break;
    }
    setBlockMenuOpen(false);
  };

  const handleLocalImageFile = async (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    e.target.value = '';
    if (!file || !editor) return;
    const assetUri = await saveAssetBlob(file);
    editor.chain().focus().setImage({ src: assetUri, alt: file.name }).run();
  };

  const fontClass =
    fontStyle === 'serif'
      ? 'font-serif-notion'
      : fontStyle === 'mono'
      ? 'font-mono-notion'
      : 'font-sans-notion';

  return (
    <div
      ref={wrapperRef}
      onMouseMove={handleWrapperMouseMove}
      onMouseLeave={() => {
        if (!blockMenuOpen && draggingIndex === null) setHoveredBlock(null);
      }}
      onDragOver={(e) => {
        if (draggingIndex === null || !wrapperRef.current) return;
        e.preventDefault();
        const blocks = getTopLevelBlocks();
        const wrapperRect = wrapperRef.current.getBoundingClientRect();

        // Check right-edge horizontal drop to create a 2- or 3-column layout
        for (const blk of blocks) {
          const r = blk.el.getBoundingClientRect();
          if (
            blk.index !== draggingIndex &&
            e.clientY >= r.top &&
            e.clientY <= r.bottom &&
            e.clientX >= r.right - 72
          ) {
            setDropColumnTarget({
              index: blk.index,
              top: r.top - wrapperRect.top,
              height: Math.max(24, r.height),
            });
            setDropTargetIndex(null);
            setDropIndicatorTop(null);
            return;
          }
        }

        setDropColumnTarget(null);
        let targetIdx = blocks.length;
        let lineTop = wrapperRect.height;

        for (const blk of blocks) {
          const r = blk.el.getBoundingClientRect();
          const mid = (r.top + r.bottom) / 2;
          if (e.clientY < mid) {
            targetIdx = blk.index;
            lineTop = r.top - wrapperRect.top - 2;
            break;
          } else {
            lineTop = r.bottom - wrapperRect.top + 2;
          }
        }
        setDropTargetIndex(targetIdx);
        setDropIndicatorTop(lineTop);
      }}
      onDrop={(e) => {
        if (draggingIndex === null) return;
        e.preventDefault();
        if (dropColumnTarget !== null) {
          mergeBlocksIntoColumns(draggingIndex, dropColumnTarget.index);
        } else if (dropTargetIndex !== null) {
          reorderTopLevelBlock(draggingIndex, dropTargetIndex);
        }
        setDraggingIndex(null);
        setDropTargetIndex(null);
        setDropIndicatorTop(null);
        setDropColumnTarget(null);
      }}
      onKeyDownCapture={handleKeyDownCapture}
      className={`relative min-h-[220px] ${fontClass} ${
        smallText ? 'text-[14px] leading-[1.5]' : 'text-[16px] leading-[1.5]'
      }`}
    >
      {/* Hidden local image uploader */}
      <input
        ref={imageInputRef}
        type="file"
        accept="image/*"
        onChange={handleLocalImageFile}
        className="hidden"
      />

      {/* Horizontal 3px Notion Drop Indicator Line */}
      {draggingIndex !== null && dropIndicatorTop !== null && !dropColumnTarget && (
        <div
          style={{ top: dropIndicatorTop }}
          className="pointer-events-none absolute left-0 right-0 z-20 h-[3px] rounded-full bg-[#2383E2]"
        />
      )}

      {/* Vertical 3px Right-Edge Column Split Indicator */}
      {draggingIndex !== null && dropColumnTarget && (
        <div
          style={{ top: dropColumnTarget.top, height: dropColumnTarget.height }}
          className="pointer-events-none absolute right-0 z-20 w-[3px] rounded-full bg-[#2383E2]"
        />
      )}

      {/* Left-gutter + & ⋮⋮ Block Drag Handle (negative margin so prose aligns flush with title) */}
      {!readOnly && hoveredBlock && (
        <div
          style={{ top: Math.max(0, hoveredBlock.top + 2) }}
          className="absolute -left-11 z-20 hidden sm:flex items-center gap-0.5 transition-opacity duration-150"
        >
          <button
            type="button"
            title="Click to add block below"
            aria-label="Add block below"
            onClick={handleInsertBlockBelow}
            className="flex h-6 w-5 items-center justify-center rounded text-[var(--muted-foreground)]/70 hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)]"
          >
            <Plus className="h-3.5 w-3.5" />
          </button>
          <button
            type="button"
            draggable
            title="Drag to move · Click for block options"
            aria-label="Drag or configure block"
            onDragStart={(e) => {
              setDraggingIndex(hoveredBlock.index);
              setBlockMenuOpen(false);
              e.dataTransfer.effectAllowed = 'move';
              e.dataTransfer.setData('text/plain', String(hoveredBlock.index));
            }}
            onDragEnd={() => {
              setDraggingIndex(null);
              setDropTargetIndex(null);
              setDropIndicatorTop(null);
              setDropColumnTarget(null);
            }}
            onClick={() => setBlockMenuOpen((v) => !v)}
            className="flex h-6 w-5 cursor-grab items-center justify-center rounded text-[var(--muted-foreground)]/70 hover:bg-[var(--surface-hover)] hover:text-[var(--foreground)] active:cursor-grabbing"
          >
            <GripVertical className="h-3.5 w-3.5" />
          </button>

          {/* Block Actions Menu */}
          {blockMenuOpen && (
            <>
              <div className="fixed inset-0 z-30" onClick={() => setBlockMenuOpen(false)} />
              <div className="absolute left-0 top-7 z-40 w-52 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-1.5 notion-popover text-xs">
              <div className="px-2 py-1 text-[11px] font-medium text-[var(--muted-foreground)]">
                Block Actions
              </div>
              <button
                type="button"
                onClick={handleDuplicateHoveredBlock}
                className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
              >
                <Copy className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                <span>Duplicate</span>
              </button>
              <button
                type="button"
                disabled={hoveredBlock.index === 0}
                onClick={() => {
                  reorderTopLevelBlock(hoveredBlock.index, hoveredBlock.index - 1);
                  setBlockMenuOpen(false);
                }}
                className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)] disabled:opacity-40"
              >
                <ArrowUp className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                <span>Move up</span>
              </button>
              <button
                type="button"
                onClick={() => {
                  reorderTopLevelBlock(hoveredBlock.index, hoveredBlock.index + 2);
                  setBlockMenuOpen(false);
                }}
                className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
              >
                <ArrowDown className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />
                <span>Move down</span>
              </button>
              <button
                type="button"
                onClick={handleDeleteHoveredBlock}
                className="flex w-full items-center gap-2 rounded px-2 py-1.5 text-left text-[#D44C47] hover:bg-[#FDEBEC] dark:hover:bg-[#3A2222]"
              >
                <Trash2 className="h-3.5 w-3.5" />
                <span>Delete block</span>
              </button>

              <div className="my-1 border-t border-[var(--border)]" />
              <div className="px-2 py-1 text-[11px] font-medium text-[var(--muted-foreground)]">
                Turn into
              </div>
              {(
                [
                  ['paragraph', 'Text', <Type key="t" className="h-3.5 w-3.5" />],
                  ['h1', 'Heading 1', <Heading1 key="h1" className="h-3.5 w-3.5" />],
                  ['h2', 'Heading 2', <Heading2 key="h2" className="h-3.5 w-3.5" />],
                  ['h3', 'Heading 3', <Heading3 key="h3" className="h-3.5 w-3.5" />],
                  ['todo', 'To-do list', <CheckSquare key="td" className="h-3.5 w-3.5" />],
                  ['bullet', 'Bulleted list', <List key="bl" className="h-3.5 w-3.5" />],
                  ['quote', 'Quote', <Quote key="qt" className="h-3.5 w-3.5" />],
                ] as const
              ).map(([key, label, icon]) => (
                <button
                  key={key}
                  type="button"
                  onClick={() => handleTurnHoveredBlockInto(key)}
                  className="flex w-full items-center gap-2 rounded px-2 py-1 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
                >
                  <span className="text-[var(--muted-foreground)]">{icon}</span>
                  <span>{label}</span>
                </button>
              ))}
              </div>
            </>
          )}
        </div>
      )}

      {/* Floating Selection Formatting Bubble Toolbar */}
      {editor && !readOnly && bubbleState.open && (
        <div
          style={{ top: bubbleState.pos.top, left: bubbleState.pos.left }}
          onMouseDown={(e) => {
            if ((e.target as HTMLElement).tagName !== 'INPUT') {
              e.preventDefault();
            }
          }}
          className="absolute z-30 -translate-x-1/2 flex items-center gap-0.5 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] px-1.5 py-1 notion-popover"
        >
          {/* Turn Into dropdown */}
          <div className="relative">
            <button
              type="button"
              onClick={() =>
                setBubbleState((s) => ({
                  ...s,
                  subMenu: s.subMenu === 'turnInto' ? 'none' : 'turnInto',
                }))
              }
              className="flex items-center gap-1 rounded px-2 py-1 text-xs font-medium text-[var(--foreground)] hover:bg-[var(--surface-hover)] whitespace-nowrap"
            >
              <span>Text</span>
              <ChevronDown className="h-3 w-3 text-[var(--muted-foreground)]" />
            </button>
            {bubbleState.subMenu === 'turnInto' && (
              <div className="absolute left-0 top-8 z-40 w-40 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-1 notion-popover text-xs">
                {[
                  { label: 'Text', run: () => editor.chain().focus().setParagraph().run() },
                  { label: 'Heading 1', run: () => editor.chain().focus().toggleHeading({ level: 1 }).run() },
                  { label: 'Heading 2', run: () => editor.chain().focus().toggleHeading({ level: 2 }).run() },
                  { label: 'Heading 3', run: () => editor.chain().focus().toggleHeading({ level: 3 }).run() },
                  { label: 'To-do list', run: () => editor.chain().focus().toggleTaskList().run() },
                  { label: 'Bulleted list', run: () => editor.chain().focus().toggleBulletList().run() },
                  { label: 'Quote', run: () => editor.chain().focus().toggleBlockquote().run() },
                ].map((opt) => (
                  <button
                    key={opt.label}
                    type="button"
                    onClick={() => {
                      opt.run();
                      setBubbleState((s) => ({ ...s, subMenu: 'none' }));
                    }}
                    className="block w-full rounded px-2 py-1.5 text-left text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
                  >
                    {opt.label}
                  </button>
                ))}
              </div>
            )}
          </div>

          <div className="mx-0.5 h-4 w-px bg-[var(--border)]" />

          <button
            type="button"
            aria-label="Bold"
            onClick={() => editor.chain().focus().toggleBold().run()}
            className={`rounded p-1.5 hover:bg-[var(--surface-hover)] ${
              editor.isActive('bold') ? 'text-[var(--accent)] bg-[var(--surface-hover)]' : 'text-[var(--foreground)]'
            }`}
          >
            <Bold className="h-3.5 w-3.5" />
          </button>
          <button
            type="button"
            aria-label="Italic"
            onClick={() => editor.chain().focus().toggleItalic().run()}
            className={`rounded p-1.5 hover:bg-[var(--surface-hover)] ${
              editor.isActive('italic') ? 'text-[var(--accent)] bg-[var(--surface-hover)]' : 'text-[var(--foreground)]'
            }`}
          >
            <Italic className="h-3.5 w-3.5" />
          </button>
          <button
            type="button"
            aria-label="Underline"
            onClick={() => editor.chain().focus().toggleUnderline().run()}
            className={`rounded p-1.5 hover:bg-[var(--surface-hover)] ${
              editor.isActive('underline') ? 'text-[var(--accent)] bg-[var(--surface-hover)]' : 'text-[var(--foreground)]'
            }`}
          >
            <UnderlineIcon className="h-3.5 w-3.5" />
          </button>
          <button
            type="button"
            aria-label="Strikethrough"
            onClick={() => editor.chain().focus().toggleStrike().run()}
            className={`rounded p-1.5 hover:bg-[var(--surface-hover)] ${
              editor.isActive('strike') ? 'text-[var(--accent)] bg-[var(--surface-hover)]' : 'text-[var(--foreground)]'
            }`}
          >
            <Strikethrough className="h-3.5 w-3.5" />
          </button>
          <button
            type="button"
            aria-label="Inline code"
            onClick={() => editor.chain().focus().toggleCode().run()}
            className={`rounded p-1.5 hover:bg-[var(--surface-hover)] ${
              editor.isActive('code') ? 'text-[var(--accent)] bg-[var(--surface-hover)]' : 'text-[var(--foreground)]'
            }`}
          >
            <Code className="h-3.5 w-3.5" />
          </button>

          <div className="mx-0.5 h-4 w-px bg-[var(--border)]" />

          {/* Link popover */}
          <div className="relative">
            <button
              type="button"
              aria-label="Add or edit link"
              onClick={() => {
                setLinkDraft((editor.getAttributes('link').href as string) || '');
                setBubbleState((s) => ({
                  ...s,
                  subMenu: s.subMenu === 'link' ? 'none' : 'link',
                }));
              }}
              className={`rounded p-1.5 hover:bg-[var(--surface-hover)] ${
                editor.isActive('link') ? 'text-[var(--accent)] bg-[var(--surface-hover)]' : 'text-[var(--foreground)]'
              }`}
            >
              <Link2 className="h-3.5 w-3.5" />
            </button>
            {bubbleState.subMenu === 'link' && (
              <div className="absolute right-0 top-8 z-40 flex items-center gap-1.5 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-2 notion-popover">
                <input
                  type="url"
                  value={linkDraft}
                  onChange={(e) => setLinkDraft(e.target.value)}
                  onKeyDown={(e) => {
                    if (e.key === 'Enter') {
                      e.preventDefault();
                      if (linkDraft.trim()) {
                        editor.chain().focus().setLink({ href: linkDraft.trim() }).run();
                      } else {
                        editor.chain().focus().unsetLink().run();
                      }
                      setBubbleState((s) => ({ ...s, subMenu: 'none' }));
                    }
                  }}
                  placeholder="https://..."
                  className="w-44 rounded border border-[var(--border)] bg-[var(--background)] px-2 py-1 text-xs text-[var(--foreground)] focus:border-[var(--accent)] focus:outline-none"
                />
                <button
                  type="button"
                  onClick={() => {
                    if (linkDraft.trim()) {
                      editor.chain().focus().setLink({ href: linkDraft.trim() }).run();
                    } else {
                      editor.chain().focus().unsetLink().run();
                    }
                    setBubbleState((s) => ({ ...s, subMenu: 'none' }));
                  }}
                  className="rounded bg-[var(--accent)] px-2 py-1 text-xs font-medium text-white"
                >
                  Apply
                </button>
              </div>
            )}
          </div>

          {/* Text & Highlight Color Palette */}
          <div className="relative">
            <button
              type="button"
              aria-label="Text and highlight color"
              onClick={() =>
                setBubbleState((s) => ({
                  ...s,
                  subMenu: s.subMenu === 'color' ? 'none' : 'color',
                }))
              }
              className="flex items-center gap-0.5 rounded px-1.5 py-1 text-xs font-semibold text-[var(--foreground)] hover:bg-[var(--surface-hover)]"
            >
              <span>A</span>
              <ChevronDown className="h-3 w-3 text-[var(--muted-foreground)]" />
            </button>
            {bubbleState.subMenu === 'color' && (
              <div className="absolute right-0 top-8 z-40 w-52 rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-2 notion-popover text-xs">
                <div className="mb-1.5 text-[11px] font-medium text-[var(--muted-foreground)]">
                  Text color
                </div>
                <div className="mb-2.5 grid grid-cols-5 gap-1">
                  {NOTION_COLOR_ORDER.map((c: NotionColor) => {
                    const hex = resolvedDark
                      ? NOTION_COLORS[c].textHexDark
                      : NOTION_COLORS[c].textHexLight;
                    return (
                      <button
                        key={`tx-${c}`}
                        type="button"
                        title={NOTION_COLORS[c].label}
                        onClick={() => {
                          if (c === 'default') {
                            editor.chain().focus().unsetColor().run();
                          } else {
                            editor.chain().focus().setColor(hex).run();
                          }
                          setBubbleState((s) => ({ ...s, subMenu: 'none' }));
                        }}
                        className="flex h-7 items-center justify-center rounded border border-[var(--border)] font-semibold hover:bg-[var(--surface-hover)]"
                        style={{ color: hex }}
                      >
                        A
                      </button>
                    );
                  })}
                </div>
                <div className="mb-1.5 text-[11px] font-medium text-[var(--muted-foreground)]">
                  Highlight
                </div>
                <div className="grid grid-cols-5 gap-1">
                  {NOTION_COLOR_ORDER.map((c: NotionColor) => {
                    const bg = resolvedDark
                      ? NOTION_COLORS[c].bgHexDark
                      : NOTION_COLORS[c].bgHexLight;
                    return (
                      <button
                        key={`bg-${c}`}
                        type="button"
                        title={`${NOTION_COLORS[c].label} background`}
                        onClick={() => {
                          if (c === 'default') {
                            editor.chain().focus().unsetHighlight().run();
                          } else {
                            editor.chain().focus().setHighlight({ color: bg }).run();
                          }
                          setBubbleState((s) => ({ ...s, subMenu: 'none' }));
                        }}
                        className="flex h-7 items-center justify-center rounded border border-[var(--border)] text-[var(--foreground)] hover:opacity-85"
                        style={{ backgroundColor: bg }}
                      >
                        A
                      </button>
                    );
                  })}
                </div>
              </div>
            )}
          </div>
        </div>
      )}

      {/* `/` Slash Command Popover */}
      {slashState.open && !readOnly && (
        <div
          role="listbox"
          aria-label="Insert block"
          style={{ top: slashState.pos.top, left: slashState.pos.left }}
          className="absolute z-40 w-72 max-h-80 overflow-y-auto rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-1.5 notion-popover"
        >
          <div className="px-2 py-1 text-[11px] font-medium text-[var(--muted-foreground)]">
            Basic blocks
          </div>
          {filteredSlashCommands.length === 0 ? (
            <div className="px-2.5 py-3 text-xs text-[var(--muted-foreground)]">
              No matching block types
            </div>
          ) : (
            filteredSlashCommands.map((cmd, idx) => (
              <button
                key={cmd.id}
                type="button"
                role="option"
                aria-selected={idx === slashState.activeIdx}
                onMouseDown={(e) => {
                  e.preventDefault();
                  executeSlashCommand(cmd);
                }}
                onMouseEnter={() => setSlashState((s) => ({ ...s, activeIdx: idx }))}
                className={`flex w-full items-center gap-2.5 rounded-md px-2 py-1.5 text-left transition-colors ${
                  idx === slashState.activeIdx
                    ? 'bg-[var(--surface-hover)]'
                    : 'hover:bg-[var(--surface-hover)]'
                }`}
              >
                <div className="flex h-8 w-8 shrink-0 items-center justify-center rounded border border-[var(--border)] bg-[var(--background)] text-[var(--foreground)]">
                  {cmd.icon}
                </div>
                <div className="min-w-0">
                  <div className="text-[13px] font-medium text-[var(--foreground)] leading-tight">
                    {cmd.label}
                  </div>
                  <div className="truncate text-[11.5px] text-[var(--muted-foreground)]">
                    {cmd.description}
                  </div>
                </div>
              </button>
            ))
          )}
        </div>
      )}

      {/* `[[` Wikilink Page Mention Popover */}
      {wikiState.open && !readOnly && (
        <div
          role="listbox"
          aria-label="Link to page"
          style={{ top: wikiState.pos.top, left: wikiState.pos.left }}
          className="absolute z-40 w-72 max-h-72 overflow-y-auto rounded-lg border border-[var(--border)] bg-[var(--popover-bg)] p-1.5 notion-popover"
        >
          <div className="px-2 py-1 text-[11px] font-medium text-[var(--muted-foreground)]">
            Link to page
          </div>
          {filteredWikiPages.map((p, idx) => (
            <button
              key={p.id}
              type="button"
              role="option"
              aria-selected={idx === wikiState.activeIdx}
              onMouseDown={(e) => {
                e.preventDefault();
                insertWikilink(p.id, p.title || 'Untitled', p.icon || '📄');
              }}
              onMouseEnter={() => setWikiState((s) => ({ ...s, activeIdx: idx }))}
              className={`flex w-full items-center gap-2 rounded-md px-2 py-1.5 text-left text-[13px] ${
                idx === wikiState.activeIdx ? 'bg-[var(--surface-hover)]' : 'hover:bg-[var(--surface-hover)]'
              }`}
            >
              <span className="shrink-0">
                {p.icon || <FileText className="h-3.5 w-3.5 text-[var(--muted-foreground)]" />}
              </span>
              <span className="truncate text-[var(--foreground)]">{p.title || 'Untitled'}</span>
            </button>
          ))}
          {wikiState.query.trim() && (
            <button
              type="button"
              onMouseDown={(e) => {
                e.preventDefault();
                const title = wikiState.query.trim();
                const newId = createPage({ title, icon: '📄', selectAfter: false });
                insertWikilink(newId, title, '📄');
              }}
              className="mt-1 flex w-full items-center gap-2 rounded-md border-t border-[var(--border)] px-2 py-1.5 text-left text-[12.5px] font-medium text-[var(--accent)] hover:bg-[var(--surface-hover)]"
            >
              <Plus className="h-3.5 w-3.5" />
              <span className="truncate">Create "{wikiState.query.trim()}"</span>
            </button>
          )}
        </div>
      )}

      {/* Tiptap ProseMirror Surface */}
      <EditorContent editor={editor} />
    </div>
  );
};
