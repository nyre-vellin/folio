import type { BacklinkEntry, PageRecord, SearchHit } from '../types';
import { extractPlainTextFromDoc, extractWikilinkTargets } from './markdownCodec';

export interface SidebarTreeNode {
  page: PageRecord;
  children: SidebarTreeNode[];
}

export function buildSidebarTree(pages: Record<string, PageRecord>): SidebarTreeNode[] {
  const activePages = Object.values(pages).filter(
    (p) => p.trashedAt === null && p.databaseId === null
  );

  const byParent = new Map<string | null, PageRecord[]>();
  for (const page of activePages) {
    const parentKey = page.parentId && pages[page.parentId]?.trashedAt === null ? page.parentId : null;
    const list = byParent.get(parentKey) ?? [];
    list.push(page);
    byParent.set(parentKey, list);
  }

  for (const list of byParent.values()) {
    list.sort((a, b) => a.order - b.order || a.createdAt - b.createdAt);
  }

  const buildBranch = (parentId: string | null, seen: Set<string>): SidebarTreeNode[] => {
    const items = byParent.get(parentId) ?? [];
    return items
      .filter((p) => !seen.has(p.id))
      .map((page) => {
        const nextSeen = new Set(seen);
        nextSeen.add(page.id);
        return {
          page,
          children: buildBranch(page.id, nextSeen),
        };
      });
  };

  return buildBranch(null, new Set());
}

export function getBreadcrumbChain(
  pages: Record<string, PageRecord>,
  pageId: string
): PageRecord[] {
  const chain: PageRecord[] = [];
  const seen = new Set<string>();
  let cursor: PageRecord | undefined = pages[pageId];

  while (cursor && !seen.has(cursor.id)) {
    seen.add(cursor.id);
    chain.unshift(cursor);
    const parentRef: string | null = cursor.parentId ?? cursor.databaseId;
    cursor = parentRef ? pages[parentRef] : undefined;
  }

  return chain;
}

export function collectDescendantIds(
  pages: Record<string, PageRecord>,
  rootId: string
): string[] {
  const result: string[] = [];
  const queue: string[] = [rootId];
  const seen = new Set<string>([rootId]);

  while (queue.length > 0) {
    const current = queue.shift()!;
    for (const p of Object.values(pages)) {
      if ((p.parentId === current || p.databaseId === current) && !seen.has(p.id)) {
        seen.add(p.id);
        result.push(p.id);
        queue.push(p.id);
      }
    }
  }

  return result;
}

export function computeBacklinks(
  pages: Record<string, PageRecord>,
  targetPageId: string
): BacklinkEntry[] {
  const target = pages[targetPageId];
  if (!target) return [];
  const targetTitleLower = target.title.trim().toLowerCase();
  const entries: BacklinkEntry[] = [];
  const addedSources = new Set<string>();

  for (const page of Object.values(pages)) {
    if (page.trashedAt !== null || page.id === targetPageId) continue;
    const links = extractWikilinkTargets(page.content);
    for (const link of links) {
      const idMatches = link.pageId && link.pageId === targetPageId;
      const titleMatches =
        !link.pageId && targetTitleLower && link.title.trim().toLowerCase() === targetTitleLower;
      if ((idMatches || titleMatches) && !addedSources.has(page.id)) {
        addedSources.add(page.id);
        entries.push({
          sourcePageId: page.id,
          sourceTitle: page.title || 'Untitled',
          sourceIcon: page.icon || '📄',
          snippet: link.context || page.title,
        });
      }
    }
  }

  return entries.sort((a, b) => a.sourceTitle.localeCompare(b.sourceTitle));
}

export function searchWorkspace(
  pages: Record<string, PageRecord>,
  query: string
): SearchHit[] {
  const q = query.trim().toLowerCase();
  const active = Object.values(pages).filter((p) => p.trashedAt === null);

  if (!q) {
    return active
      .sort((a, b) => b.updatedAt - a.updatedAt)
      .slice(0, 14)
      .map((p) => {
        const crumbs = getBreadcrumbChain(pages, p.id);
        return {
          pageId: p.id,
          title: p.title || 'Untitled',
          icon: p.icon || (p.kind === 'database' ? '🗂️' : '📄'),
          kind: p.kind,
          breadcrumb: crumbs
            .slice(0, -1)
            .map((c) => c.title || 'Untitled')
            .join(' / '),
          snippet: extractPlainTextFromDoc(p.content).slice(0, 96),
          score: 1,
        };
      });
  }

  const hits: SearchHit[] = [];

  for (const page of active) {
    const titleLower = (page.title || 'Untitled').toLowerCase();
    const plainBody = extractPlainTextFromDoc(page.content);
    const bodyLower = plainBody.toLowerCase();
    const propText = [
      ...page.pageProperties.map((pr) => `${pr.name} ${String(pr.value ?? '')}`),
      ...Object.values(page.dbValues).map((v) => String(v ?? '')),
    ]
      .join(' ')
      .toLowerCase();

    let score = 0;
    if (titleLower === q) score += 100;
    else if (titleLower.startsWith(q)) score += 70;
    else if (titleLower.includes(q)) score += 45;

    let snippet = plainBody.slice(0, 110);
    const bodyIdx = bodyLower.indexOf(q);
    if (bodyIdx !== -1) {
      score += 25;
      const start = Math.max(0, bodyIdx - 32);
      const end = Math.min(plainBody.length, bodyIdx + q.length + 78);
      snippet = (start > 0 ? '…' : '') + plainBody.slice(start, end) + (end < plainBody.length ? '…' : '');
    }

    if (propText.includes(q)) {
      score += 15;
    }

    if (score > 0) {
      const crumbs = getBreadcrumbChain(pages, page.id);
      hits.push({
        pageId: page.id,
        title: page.title || 'Untitled',
        icon: page.icon || (page.kind === 'database' ? '🗂️' : '📄'),
        kind: page.kind,
        breadcrumb: crumbs
          .slice(0, -1)
          .map((c) => c.title || 'Untitled')
          .join(' / '),
        snippet,
        score,
      });
    }
  }

  return hits.sort((a, b) => b.score - a.score || a.title.localeCompare(b.title));
}

export type TreeDropPosition = 'before' | 'inside' | 'after';

/**
 * Reorder or nest a sidebar page relative to a target page with cycle protection.
 */
export function reparentOrReorderPage(
  pages: Record<string, PageRecord>,
  draggedId: string,
  targetId: string,
  position: TreeDropPosition
): Record<string, PageRecord> {
  if (draggedId === targetId) return pages;
  const dragged = pages[draggedId];
  const target = pages[targetId];
  if (!dragged || !target || dragged.databaseId !== null || target.databaseId !== null) {
    return pages;
  }

  // Prevent dropping a page into itself or any of its own descendants
  const descendants = new Set(collectDescendantIds(pages, draggedId));
  if (descendants.has(targetId)) {
    return pages;
  }

  const nextParentId = position === 'inside' ? target.id : target.parentId;
  const siblings = Object.values(pages)
    .filter(
      (p) =>
        p.trashedAt === null &&
        p.databaseId === null &&
        p.parentId === nextParentId &&
        p.id !== draggedId
    )
    .sort((a, b) => a.order - b.order || a.createdAt - b.createdAt);

  let insertIndex = siblings.length;
  if (position !== 'inside') {
    const targetIdx = siblings.findIndex((s) => s.id === targetId);
    if (targetIdx !== -1) {
      insertIndex = position === 'before' ? targetIdx : targetIdx + 1;
    }
  }

  const nextPages: Record<string, PageRecord> = { ...pages };
  const updatedDragged: PageRecord = {
    ...dragged,
    parentId: nextParentId,
    updatedAt: Date.now(),
  };

  const reordered = [...siblings];
  reordered.splice(insertIndex, 0, updatedDragged);

  reordered.forEach((item, idx) => {
    nextPages[item.id] = {
      ...(item.id === draggedId ? updatedDragged : item),
      order: idx,
    };
  });

  return nextPages;
}

