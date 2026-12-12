import test from 'node:test';
import assert from 'node:assert/strict';

import {
  applyFilters,
  applySorts,
  computeColumnAggregation,
  groupRowsByColumn,
} from './databaseEngine';
import {
  countWordsInDoc,
  exportPageToMarkdown,
  extractWikilinkTargets,
  importMarkdownToPageDraft,
} from './markdownCodec';
import { createSeedWorkspace } from './seedWorkspace';
import {
  buildSidebarTree,
  collectDescendantIds,
  computeBacklinks,
  getBreadcrumbChain,
  reparentOrReorderPage,
  searchWorkspace,
} from './workspaceGraph';

test('seed workspace integrity and sidebar tree hierarchy', () => {
  const ws = createSeedWorkspace();
  assert.ok(ws.pages[ws.activePageId], 'activePageId exists in workspace');

  const tree = buildSidebarTree(ws.pages);
  assert.equal(tree.length, 4, '4 root entries (Welcome, Product Roadmap, Engineering Notes, Weekly Journal)');

  const engNode = tree.find((n) => n.page.id === 'page-engineering');
  assert.ok(engNode, 'Engineering Notes present at root');
  assert.equal(engNode.children.length, 1, 'Local Storage Architecture nested under Engineering Notes');
  assert.equal(engNode.children[0].page.id, 'page-storage-arch');

  const crumbs = getBreadcrumbChain(ws.pages, 'page-storage-arch');
  assert.deepEqual(
    crumbs.map((c) => c.title),
    ['Engineering Notes', 'Local Storage Architecture']
  );

  const descendants = collectDescendantIds(ws.pages, 'page-engineering');
  assert.deepEqual(descendants, ['page-storage-arch']);
});

test('database engine filters, sorts, groups, and aggregates accurately', () => {
  const ws = createSeedWorkspace();
  const db = ws.databases['db-product-roadmap'];
  const rows = db.rowIds.map((id) => ws.pages[id]);

  // Filter: Priority is High
  const highOnly = applyFilters(rows, db.columns, [
    { id: 'f1', columnId: 'priority', operator: 'is', value: 'High' },
  ]);
  assert.equal(highOnly.length, 3);

  // Filter: Checked rows
  const verifiedOnly = applyFilters(rows, db.columns, [
    { id: 'f2', columnId: 'shipped', operator: 'isChecked', value: '' },
  ]);
  assert.equal(verifiedOnly.length, 2);

  // Sort: Effort descending
  const sortedDesc = applySorts(rows, db.columns, [
    { id: 's1', columnId: 'points', direction: 'desc' },
  ]);
  assert.equal(sortedDesc[0].dbValues.points, 8);
  assert.equal(sortedDesc[sortedDesc.length - 1].dbValues.points, 2);

  // Group by Status
  const statusCol = db.columns.find((c) => c.id === 'status');
  const groups = groupRowsByColumn(rows, statusCol);
  assert.deepEqual(
    groups.map((g) => g.label),
    ['Backlog', 'In Progress', 'In Review', 'Done']
  );
  assert.equal(groups.find((g) => g.label === 'In Progress')?.rows.length, 2);

  // Aggregations
  const pointsCol = db.columns.find((c) => c.id === 'points')!;
  const shippedCol = db.columns.find((c) => c.id === 'shipped')!;
  assert.equal(computeColumnAggregation(rows, pointsCol, 'sum'), '28');
  assert.equal(computeColumnAggregation(rows, pointsCol, 'min'), '2');
  assert.equal(computeColumnAggregation(rows, pointsCol, 'max'), '8');
  assert.equal(computeColumnAggregation(rows, shippedCol, 'percentChecked'), '33%');
});

test('markdown codec round-trips frontmatter, headings, checklists, code, and wikilinks', () => {
  const ws = createSeedWorkspace();
  const welcome = ws.pages['page-welcome'];
  const md = exportPageToMarkdown(welcome);

  assert.ok(md.startsWith('---\ntitle: Welcome to Folio\n'));
  assert.ok(md.includes('favorite: true'));
  assert.ok(md.includes('[[Product Roadmap]]'));
  assert.ok(md.includes('- [x] '));

  const imported = importMarkdownToPageDraft(
    `---\ntitle: Offline Spec\nicon: 🛠️\nfavorite: true\nlocked: true\n---\n\n# Overview\n\nLinked to [[Welcome to Folio]] with **bold** text.\n\n- [x] IndexedDB\n- [ ] Folder Sync\n`
  );
  assert.equal(imported.title, 'Offline Spec');
  assert.equal(imported.icon, '🛠️');
  assert.equal(imported.favorite, true);
  assert.equal(imported.locked, true);

  const links = extractWikilinkTargets(imported.content);
  assert.equal(links.length, 1);
  assert.equal(links[0].title, 'Welcome to Folio');
  assert.ok(countWordsInDoc(imported.content) >= 8);
});

test('backlink indexer and full-text search find cross-referenced pages', () => {
  const ws = createSeedWorkspace();
  const roadmapBacklinks = computeBacklinks(ws.pages, 'page-roadmap');
  const sourceIds = roadmapBacklinks.map((b) => b.sourcePageId);
  assert.ok(sourceIds.includes('page-welcome'));
  assert.ok(sourceIds.includes('page-engineering'));
  assert.ok(sourceIds.includes('page-journal'));

  const hits = searchWorkspace(ws.pages, 'IndexedDB');
  assert.ok(hits.length >= 2);
  assert.ok(hits.some((h) => h.pageId === 'page-welcome'));
});

test('sidebar reparentOrReorderPage handles reordering, nesting, and cycle protection', () => {
  const ws = createSeedWorkspace();

  // 1. Reorder 'page-journal' before 'page-welcome' at root
  const reordered = reparentOrReorderPage(ws.pages, 'page-journal', 'page-welcome', 'before');
  const rootIds = buildSidebarTree(reordered).map((n) => n.page.id);
  assert.equal(rootIds[0], 'page-journal');
  assert.equal(rootIds[1], 'page-welcome');

  // 2. Nest 'page-journal' inside 'page-engineering'
  const nested = reparentOrReorderPage(ws.pages, 'page-journal', 'page-engineering', 'inside');
  assert.equal(nested['page-journal'].parentId, 'page-engineering');
  const engChildren = buildSidebarTree(nested)
    .find((n) => n.page.id === 'page-engineering')!
    .children.map((c) => c.page.id);
  assert.ok(engChildren.includes('page-journal'));

  // 3. Cycle protection: dragging 'page-engineering' into its own child 'page-storage-arch' is a no-op
  const cycleAttempt = reparentOrReorderPage(
    ws.pages,
    'page-engineering',
    'page-storage-arch',
    'inside'
  );
  assert.equal(cycleAttempt['page-engineering'].parentId, null);
  assert.equal(cycleAttempt['page-storage-arch'].parentId, 'page-engineering');
});

