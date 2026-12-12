import type { PageRecord, RichDocNode, RichTextMark } from '../types';

function renderInlineMarks(text: string, marks?: RichTextMark[]): string {
  if (!marks || marks.length === 0) return text;
  let out = text;
  for (const mark of marks) {
    switch (mark.type) {
      case 'code':
        out = `\`${out}\``;
        break;
      case 'bold':
        out = `**${out}**`;
        break;
      case 'italic':
        out = `*${out}*`;
        break;
      case 'strike':
        out = `~~${out}~~`;
        break;
      case 'underline':
        out = `<u>${out}</u>`;
        break;
      case 'link': {
        const href = typeof mark.attrs?.href === 'string' ? mark.attrs.href : '';
        if (href) out = `[${out}](${href})`;
        break;
      }
      default:
        break;
    }
  }
  return out;
}

function renderInlineContent(nodes?: RichDocNode[]): string {
  if (!nodes) return '';
  return nodes
    .map((node) => {
      if (node.type === 'text') {
        return renderInlineMarks(node.text ?? '', node.marks);
      }
      if (node.type === 'hardBreak') {
        return '  \n';
      }
      if (node.type === 'wikilink') {
        const title = typeof node.attrs?.title === 'string' ? node.attrs.title : 'Untitled';
        return `[[${title}]]`;
      }
      if (node.content) {
        return renderInlineContent(node.content);
      }
      return '';
    })
    .join('');
}

function renderBlockNodes(nodes?: RichDocNode[], indent = ''): string {
  if (!nodes || nodes.length === 0) return '';
  const blocks: string[] = [];

  for (const node of nodes) {
    switch (node.type) {
      case 'paragraph': {
        const line = renderInlineContent(node.content);
        blocks.push(`${indent}${line}`);
        break;
      }
      case 'heading': {
        const level = Math.min(6, Math.max(1, Number(node.attrs?.level ?? 1)));
        const hashes = '#'.repeat(level);
        blocks.push(`${indent}${hashes} ${renderInlineContent(node.content)}`);
        break;
      }
      case 'bulletList': {
        const items = (node.content ?? []).map((item) => {
          const inner = renderBlockNodes(item.content, `${indent}  `).trimStart();
          return `${indent}- ${inner}`;
        });
        blocks.push(items.join('\n'));
        break;
      }
      case 'orderedList': {
        const start = Number(node.attrs?.start ?? 1);
        const items = (node.content ?? []).map((item, idx) => {
          const inner = renderBlockNodes(item.content, `${indent}   `).trimStart();
          return `${indent}${start + idx}. ${inner}`;
        });
        blocks.push(items.join('\n'));
        break;
      }
      case 'taskList': {
        const items = (node.content ?? []).map((item) => {
          const checked = item.attrs?.checked ? 'x' : ' ';
          const inner = renderBlockNodes(item.content, `${indent}  `).trimStart();
          return `${indent}- [${checked}] ${inner}`;
        });
        blocks.push(items.join('\n'));
        break;
      }
      case 'blockquote': {
        const inner = renderBlockNodes(node.content)
          .split('\n')
          .map((l) => `${indent}> ${l}`)
          .join('\n');
        blocks.push(inner);
        break;
      }
      case 'callout': {
        const icon = typeof node.attrs?.icon === 'string' ? node.attrs.icon : '💡';
        const inner = renderBlockNodes(node.content)
          .split('\n')
          .map((l, idx) => (idx === 0 ? `${indent}> ${icon} ${l}` : `${indent}> ${l}`))
          .join('\n');
        blocks.push(inner);
        break;
      }
      case 'toggle': {
        const summary = typeof node.attrs?.summary === 'string' ? node.attrs.summary : 'Toggle';
        const inner = renderBlockNodes(node.content);
        blocks.push(
          `${indent}<details>\n${indent}<summary>${summary}</summary>\n\n${inner}\n\n${indent}</details>`
        );
        break;
      }
      case 'codeBlock': {
        const lang = typeof node.attrs?.language === 'string' ? node.attrs.language : '';
        const codeText = (node.content ?? []).map((c) => c.text ?? '').join('');
        blocks.push(`${indent}\`\`\`${lang}\n${codeText}\n${indent}\`\`\``);
        break;
      }
      case 'horizontalRule': {
        blocks.push(`${indent}---`);
        break;
      }
      case 'image': {
        const alt = typeof node.attrs?.alt === 'string' ? node.attrs.alt : 'Image';
        const src = typeof node.attrs?.src === 'string' ? node.attrs.src : '';
        blocks.push(`${indent}![${alt}](${src})`);
        break;
      }
      case 'inlineDatabase': {
        const dbTitle = typeof node.attrs?.title === 'string' ? node.attrs.title : 'Inline Database';
        blocks.push(`${indent}<!-- inline-database: ${dbTitle} -->`);
        break;
      }
      default: {
        if (node.content) {
          blocks.push(renderBlockNodes(node.content, indent));
        }
        break;
      }
    }
  }

  return blocks.join('\n\n');
}

function escapeYaml(val: string): string {
  if (/[:#\n"'[\]{},&*?|>!%@`]/.test(val) || val.startsWith(' ') || val.endsWith(' ')) {
    return JSON.stringify(val);
  }
  return val;
}

export function exportPageToMarkdown(page: PageRecord): string {
  const fm: string[] = ['---'];
  fm.push(`title: ${escapeYaml(page.title || 'Untitled')}`);
  if (page.icon) fm.push(`icon: ${escapeYaml(page.icon)}`);
  if (page.favorite) fm.push('favorite: true');
  if (page.locked) fm.push('locked: true');
  if (page.fontStyle !== 'default') fm.push(`font: ${page.fontStyle}`);
  if (page.smallText) fm.push('smallText: true');
  if (page.fullWidth) fm.push('fullWidth: true');
  for (const prop of page.pageProperties) {
    if (prop.value === null || prop.value === '') continue;
    if (Array.isArray(prop.value)) {
      if (prop.value.length > 0) {
        fm.push(`${escapeYaml(prop.name)}: [${prop.value.map(escapeYaml).join(', ')}]`);
      }
    } else if (typeof prop.value === 'boolean') {
      fm.push(`${escapeYaml(prop.name)}: ${prop.value ? 'true' : 'false'}`);
    } else {
      fm.push(`${escapeYaml(prop.name)}: ${escapeYaml(String(prop.value))}`);
    }
  }
  fm.push('---');

  const body = renderBlockNodes(page.content?.content);
  return `${fm.join('\n')}\n\n${body}\n`;
}

export interface ImportedMarkdownPage {
  title: string;
  icon: string;
  favorite: boolean;
  locked: boolean;
  content: RichDocNode;
}

function parseInlineMarkdown(line: string): RichDocNode[] {
  const nodes: RichDocNode[] = [];
  const tokenRe = /(\*\*[^*]+\*\*|\*[^*]+\*|`[^`]+`|\[\[[^\]]+\]\])/g;
  let lastIndex = 0;
  let match: RegExpExecArray | null;

  while ((match = tokenRe.exec(line)) !== null) {
    if (match.index > lastIndex) {
      nodes.push({ type: 'text', text: line.slice(lastIndex, match.index) });
    }
    const token = match[0];
    if (token.startsWith('**') && token.endsWith('**')) {
      nodes.push({ type: 'text', text: token.slice(2, -2), marks: [{ type: 'bold' }] });
    } else if (token.startsWith('*') && token.endsWith('*')) {
      nodes.push({ type: 'text', text: token.slice(1, -1), marks: [{ type: 'italic' }] });
    } else if (token.startsWith('`') && token.endsWith('`')) {
      nodes.push({ type: 'text', text: token.slice(1, -1), marks: [{ type: 'code' }] });
    } else if (token.startsWith('[[') && token.endsWith(']]')) {
      const targetTitle = token.slice(2, -2).trim();
      nodes.push({
        type: 'wikilink',
        attrs: { pageId: '', title: targetTitle, icon: '📄' },
      });
    }
    lastIndex = match.index + token.length;
  }

  if (lastIndex < line.length) {
    nodes.push({ type: 'text', text: line.slice(lastIndex) });
  }
  return nodes;
}

export function importMarkdownToPageDraft(
  rawMarkdown: string,
  fallbackTitle = 'Imported Page'
): ImportedMarkdownPage {
  let title = fallbackTitle;
  let icon = '📄';
  let favorite = false;
  let locked = false;
  let body = rawMarkdown.replace(/\r\n/g, '\n');

  if (body.startsWith('---\n')) {
    const endIdx = body.indexOf('\n---\n', 4);
    if (endIdx !== -1) {
      const fmBlock = body.slice(4, endIdx);
      body = body.slice(endIdx + 5).replace(/^\n+/, '');
      for (const rawLine of fmBlock.split('\n')) {
        const colon = rawLine.indexOf(':');
        if (colon === -1) continue;
        const key = rawLine.slice(0, colon).trim().toLowerCase();
        let val = rawLine.slice(colon + 1).trim();
        if (
          (val.startsWith('"') && val.endsWith('"')) ||
          (val.startsWith("'") && val.endsWith("'"))
        ) {
          val = val.slice(1, -1);
        }
        if (key === 'title' && val) title = val;
        if (key === 'icon' && val) icon = val;
        if (key === 'favorite') favorite = val === 'true';
        if (key === 'locked') locked = val === 'true';
      }
    }
  }

  const lines = body.split('\n');
  const content: RichDocNode[] = [];
  let i = 0;

  while (i < lines.length) {
    const line = lines[i];

    if (line.trim() === '') {
      i++;
      continue;
    }

    if (line.trim().startsWith('```')) {
      const language = line.trim().slice(3).trim();
      const codeLines: string[] = [];
      i++;
      while (i < lines.length && !lines[i].trim().startsWith('```')) {
        codeLines.push(lines[i]);
        i++;
      }
      if (i < lines.length) i++;
      content.push({
        type: 'codeBlock',
        attrs: { language },
        content: codeLines.length > 0 ? [{ type: 'text', text: codeLines.join('\n') }] : [],
      });
      continue;
    }

    if (/^---+$/.test(line.trim())) {
      content.push({ type: 'horizontalRule' });
      i++;
      continue;
    }

    const headingMatch = /^(#{1,3})\s+(.+)$/.exec(line);
    if (headingMatch) {
      content.push({
        type: 'heading',
        attrs: { level: headingMatch[1].length },
        content: parseInlineMarkdown(headingMatch[2]),
      });
      i++;
      continue;
    }

    if (/^\s*-\s+\[([ xX])\]\s+/.test(line)) {
      const items: RichDocNode[] = [];
      while (i < lines.length) {
        const taskMatch = /^\s*-\s+\[([ xX])\]\s+(.*)$/.exec(lines[i]);
        if (!taskMatch) break;
        items.push({
          type: 'taskItem',
          attrs: { checked: taskMatch[1].toLowerCase() === 'x' },
          content: [{ type: 'paragraph', content: parseInlineMarkdown(taskMatch[2]) }],
        });
        i++;
      }
      content.push({ type: 'taskList', content: items });
      continue;
    }

    if (/^\s*[-*]\s+/.test(line)) {
      const items: RichDocNode[] = [];
      while (i < lines.length) {
        const bulletMatch = /^\s*[-*]\s+(.*)$/.exec(lines[i]);
        if (!bulletMatch) break;
        items.push({
          type: 'listItem',
          content: [{ type: 'paragraph', content: parseInlineMarkdown(bulletMatch[1]) }],
        });
        i++;
      }
      content.push({ type: 'bulletList', content: items });
      continue;
    }

    if (line.startsWith('> ')) {
      const quoteLines: string[] = [];
      while (i < lines.length && lines[i].startsWith('> ')) {
        quoteLines.push(lines[i].slice(2));
        i++;
      }
      content.push({
        type: 'blockquote',
        content: [{ type: 'paragraph', content: parseInlineMarkdown(quoteLines.join(' ')) }],
      });
      continue;
    }

    content.push({
      type: 'paragraph',
      content: parseInlineMarkdown(line),
    });
    i++;
  }

  if (content.length === 0) {
    content.push({ type: 'paragraph' });
  }

  return {
    title,
    icon,
    favorite,
    locked,
    content: { type: 'doc', content },
  };
}

export function extractPlainTextFromDoc(doc: RichDocNode | undefined): string {
  if (!doc) return '';
  const parts: string[] = [];

  const walk = (node: RichDocNode): void => {
    if (node.type === 'text' && node.text) {
      parts.push(node.text);
    } else if (node.type === 'wikilink' && typeof node.attrs?.title === 'string') {
      parts.push(node.attrs.title);
    } else if (node.type === 'toggle' && typeof node.attrs?.summary === 'string') {
      parts.push(node.attrs.summary);
    }
    if (node.content) {
      for (const child of node.content) {
        walk(child);
      }
      if (
        node.type === 'paragraph' ||
        node.type === 'heading' ||
        node.type === 'listItem' ||
        node.type === 'taskItem' ||
        node.type === 'codeBlock'
      ) {
        parts.push('\n');
      }
    }
  };

  walk(doc);
  return parts.join(' ').replace(/\s+\n/g, '\n').replace(/\n+/g, '\n').trim();
}

export function extractWikilinkTargets(
  doc: RichDocNode | undefined
): Array<{ pageId: string; title: string; context: string }> {
  if (!doc) return [];
  const results: Array<{ pageId: string; title: string; context: string }> = [];

  const walk = (node: RichDocNode, parentText?: string): void => {
    const localText =
      node.type === 'paragraph' || node.type === 'heading'
        ? extractPlainTextFromDoc(node).slice(0, 140)
        : parentText;

    if (node.type === 'wikilink') {
      const pageId = typeof node.attrs?.pageId === 'string' ? node.attrs.pageId : '';
      const title = typeof node.attrs?.title === 'string' ? node.attrs.title : '';
      if (pageId || title) {
        results.push({ pageId, title, context: localText ?? '' });
      }
    }
    if (node.content) {
      for (const child of node.content) {
        walk(child, localText);
      }
    }
  };

  walk(doc);
  return results;
}

export function countWordsInDoc(doc: RichDocNode | undefined): number {
  const plain = extractPlainTextFromDoc(doc);
  if (!plain) return 0;
  return plain.split(/\s+/).filter(Boolean).length;
}
