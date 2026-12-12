import type { CoverConfig, DatabaseColumn, PageFontStyle, PagePropertyDef, RichDocNode } from '../types';
import { COVER_PRESETS } from './palette';

export interface WorkspaceTemplate {
  id: string;
  name: string;
  category: 'Pages' | 'Databases';
  description: string;
  icon: string;
  kind: 'page' | 'database';
  fontStyle?: PageFontStyle;
  cover?: CoverConfig | null;
  pageProperties?: PagePropertyDef[];
  content?: RichDocNode;
  databaseColumns?: DatabaseColumn[];
  sampleRows?: Array<{ title: string; icon: string; dbValues: Record<string, string | number | boolean | string[] | null> }>;
}

export const WORKSPACE_TEMPLATES: WorkspaceTemplate[] = [
  {
    id: 'tpl-meeting',
    name: 'Meeting Notes',
    category: 'Pages',
    description: 'Structured agenda, discussion highlights, and checkable action items.',
    icon: '🗓️',
    kind: 'page',
    cover: { type: 'gradient', value: COVER_PRESETS[4].value, positionY: 50 },
    pageProperties: [
      { id: 'mp-date', name: 'Date', type: 'date', value: new Date().toISOString().slice(0, 10) },
      { id: 'mp-type', name: 'Type', type: 'select', value: 'Weekly Sync', color: 'blue' },
      { id: 'mp-att', name: 'Attendees', type: 'text', value: '' },
    ],
    content: {
      type: 'doc',
      content: [
        {
          type: 'callout',
          attrs: { icon: '🎯', color: 'blue' },
          content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Goal: Align on priorities and unblock active workstreams.' }] }],
        },
        { type: 'heading', attrs: { level: 2 }, content: [{ type: 'text', text: 'Agenda' }] },
        {
          type: 'bulletList',
          content: [
            { type: 'listItem', content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Review last week’s milestones' }] }] },
            { type: 'listItem', content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Open risks and decisions needed' }] }] },
          ],
        },
        { type: 'heading', attrs: { level: 2 }, content: [{ type: 'text', text: 'Action Items' }] },
        {
          type: 'taskList',
          content: [
            { type: 'taskItem', attrs: { checked: false }, content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Document final decision and share recap' }] }] },
            { type: 'taskItem', attrs: { checked: false }, content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Update milestone dates on roadmap' }] }] },
          ],
        },
      ],
    },
  },
  {
    id: 'tpl-tech-spec',
    name: 'Technical Design Doc',
    category: 'Pages',
    description: 'Context, goals, architecture trade-offs, and rollout checklist.',
    icon: '📐',
    kind: 'page',
    cover: { type: 'image', value: COVER_PRESETS[3].value, positionY: 50 },
    pageProperties: [
      { id: 'ts-status', name: 'Status', type: 'select', value: 'Draft', color: 'yellow' },
      { id: 'ts-tags', name: 'Tags', type: 'multiSelect', value: ['RFC', 'Engineering'], color: 'purple' },
    ],
    content: {
      type: 'doc',
      content: [
        { type: 'heading', attrs: { level: 2 }, content: [{ type: 'text', text: '1. Problem Statement' }] },
        { type: 'paragraph', content: [{ type: 'text', text: 'Describe the bottleneck or user need in concrete terms.' }] },
        { type: 'heading', attrs: { level: 2 }, content: [{ type: 'text', text: '2. Proposed Architecture' }] },
        {
          type: 'codeBlock',
          attrs: { language: 'text' },
          content: [{ type: 'text', text: '[Input] -> [Core Engine] -> [Local Store]' }],
        },
        {
          type: 'toggle',
          attrs: { summary: 'Alternatives Considered', open: true },
          content: [
            { type: 'paragraph', content: [{ type: 'text', text: 'Document why other designs were rejected.' }] },
          ],
        },
      ],
    },
  },
  {
    id: 'tpl-weekly-journal',
    name: 'Weekly Reflection',
    category: 'Pages',
    description: 'Calm editorial serif page for wins, lessons, and next week focus.',
    icon: '📓',
    kind: 'page',
    fontStyle: 'serif',
    cover: { type: 'image', value: COVER_PRESETS[2].value, positionY: 50 },
    pageProperties: [
      { id: 'wj-date', name: 'Week Of', type: 'date', value: new Date().toISOString().slice(0, 10) },
      { id: 'wj-mood', name: 'Energy', type: 'select', value: 'Focused', color: 'green' },
    ],
    content: {
      type: 'doc',
      content: [
        { type: 'heading', attrs: { level: 2 }, content: [{ type: 'text', text: 'Highlights' }] },
        { type: 'bulletList', content: [{ type: 'listItem', content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Most meaningful progress made this week…' }] }] }] },
        { type: 'heading', attrs: { level: 2 }, content: [{ type: 'text', text: 'Top 3 Priorities Next Week' }] },
        {
          type: 'taskList',
          content: [
            { type: 'taskItem', attrs: { checked: false }, content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Priority 1' }] }] },
            { type: 'taskItem', attrs: { checked: false }, content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Priority 2' }] }] },
            { type: 'taskItem', attrs: { checked: false }, content: [{ type: 'paragraph', content: [{ type: 'text', text: 'Priority 3' }] }] },
          ],
        },
      ],
    },
  },
  {
    id: 'tpl-db-tasks',
    name: 'Project Task Tracker',
    category: 'Databases',
    description: 'Full-page Table, Kanban Board, and Gallery database for tasks & sprints.',
    icon: '✅',
    kind: 'database',
    cover: { type: 'image', value: COVER_PRESETS[1].value, positionY: 50 },
    databaseColumns: [
      { id: 'title', name: 'Task', type: 'title', width: 240 },
      {
        id: 'status',
        name: 'Status',
        type: 'status',
        width: 140,
        options: [
          { id: 's1', name: 'To Do', color: 'gray' },
          { id: 's2', name: 'Doing', color: 'blue' },
          { id: 's3', name: 'Done', color: 'green' },
        ],
      },
      {
        id: 'priority',
        name: 'Priority',
        type: 'select',
        width: 115,
        options: [
          { id: 'p1', name: 'High', color: 'red' },
          { id: 'p2', name: 'Medium', color: 'yellow' },
          { id: 'p3', name: 'Low', color: 'gray' },
        ],
      },
      { id: 'hours', name: 'Hours', type: 'number', width: 95, format: 'number' },
      { id: 'due', name: 'Due Date', type: 'date', width: 130 },
      { id: 'done', name: 'Complete', type: 'checkbox', width: 90 },
    ],
    sampleRows: [
      { title: 'Draft project scope', icon: '📝', dbValues: { status: 'Done', priority: 'High', hours: 2, due: '2026-12-12', done: true } },
      { title: 'Build core prototype', icon: '🛠️', dbValues: { status: 'Doing', priority: 'High', hours: 6, due: '2026-12-16', done: false } },
      { title: 'Run QA walkthrough', icon: '🧪', dbValues: { status: 'To Do', priority: 'Medium', hours: 3, due: '2026-12-20', done: false } },
    ],
  },
  {
    id: 'tpl-db-bookmarks',
    name: 'Knowledge Library',
    category: 'Databases',
    description: 'Curated offline reading & reference catalog with Table, Board, and Gallery views.',
    icon: '📚',
    kind: 'database',
    cover: { type: 'image', value: COVER_PRESETS[0].value, positionY: 50 },
    databaseColumns: [
      { id: 'title', name: 'Title', type: 'title', width: 250 },
      {
        id: 'status',
        name: 'Status',
        type: 'status',
        width: 130,
        options: [
          { id: 'b1', name: 'Inbox', color: 'gray' },
          { id: 'b2', name: 'Reading', color: 'blue' },
          { id: 'b3', name: 'Archived', color: 'green' },
        ],
      },
      {
        id: 'topic',
        name: 'Topics',
        type: 'multiSelect',
        width: 170,
        options: [
          { id: 't1', name: 'Systems', color: 'purple' },
          { id: 't2', name: 'Design', color: 'pink' },
          { id: 't3', name: 'Essays', color: 'brown' },
        ],
      },
      { id: 'url', name: 'Reference URL', type: 'url', width: 180 },
      { id: 'rating', name: 'Rating', type: 'number', width: 90, format: 'number' },
    ],
    sampleRows: [
      { title: 'A Philosophy of Software Design', icon: '📘', dbValues: { status: 'Archived', topic: ['Systems'], url: '', rating: 5 } },
      { title: 'The Elements of Typographic Style', icon: '✒️', dbValues: { status: 'Reading', topic: ['Design'], url: '', rating: 5 } },
    ],
  },
];
