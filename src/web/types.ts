export type NotionColor =
  | 'default'
  | 'gray'
  | 'brown'
  | 'orange'
  | 'yellow'
  | 'green'
  | 'blue'
  | 'purple'
  | 'pink'
  | 'red';

export type PageFontStyle = 'default' | 'serif' | 'mono';
export type ThemeMode = 'auto' | 'light' | 'dark';

export type PropertyType =
  | 'title'
  | 'text'
  | 'number'
  | 'select'
  | 'multiSelect'
  | 'status'
  | 'checkbox'
  | 'date'
  | 'url';

export type PropertyValue = string | number | boolean | string[] | null;

export interface PropertyOption {
  id: string;
  name: string;
  color: NotionColor;
}

export interface DatabaseColumn {
  id: string;
  name: string;
  type: PropertyType;
  width?: number;
  options?: PropertyOption[];
  format?: 'number' | 'percent' | 'currency';
}

export type FilterOperator =
  | 'is'
  | 'isNot'
  | 'contains'
  | 'notContains'
  | 'isEmpty'
  | 'isNotEmpty'
  | 'isChecked'
  | 'isUnchecked'
  | 'gt'
  | 'lt';

export interface DatabaseFilter {
  id: string;
  columnId: string;
  operator: FilterOperator;
  value: string;
}

export interface DatabaseSort {
  id: string;
  columnId: string;
  direction: 'asc' | 'desc';
}

export type ColumnAggregation =
  | 'none'
  | 'count'
  | 'empty'
  | 'notEmpty'
  | 'sum'
  | 'avg'
  | 'min'
  | 'max'
  | 'percentChecked';

export type DatabaseViewType = 'table' | 'board' | 'gallery';

export interface DatabaseView {
  id: string;
  name: string;
  type: DatabaseViewType;
  filters: DatabaseFilter[];
  sorts: DatabaseSort[];
  groupByColumnId?: string;
  visiblePropertyIds: string[];
  aggregations?: Record<string, ColumnAggregation>;
  cardCover?: 'cover' | 'none';
}

export interface DatabaseSchema {
  id: string;
  title: string;
  columns: DatabaseColumn[];
  views: DatabaseView[];
  activeViewId: string;
  rowIds: string[];
}

export interface PagePropertyDef {
  id: string;
  name: string;
  type: 'text' | 'select' | 'multiSelect' | 'checkbox' | 'date' | 'url';
  value: PropertyValue;
  color?: NotionColor;
}

export interface CoverConfig {
  type: 'gradient' | 'image';
  value: string;
  positionY?: number;
}

export interface RichTextMark {
  type: string;
  attrs?: Record<string, unknown>;
}

export interface RichDocNode {
  type: string;
  attrs?: Record<string, unknown>;
  content?: RichDocNode[];
  marks?: RichTextMark[];
  text?: string;
}

export interface PageRecord {
  id: string;
  parentId: string | null;
  databaseId: string | null;
  kind: 'page' | 'database';
  title: string;
  icon: string;
  cover: CoverConfig | null;
  favorite: boolean;
  locked: boolean;
  fontStyle: PageFontStyle;
  smallText: boolean;
  fullWidth: boolean;
  pageProperties: PagePropertyDef[];
  dbValues: Record<string, PropertyValue>;
  content: RichDocNode;
  trashedAt: number | null;
  createdAt: number;
  updatedAt: number;
  order: number;
}

export interface WorkspaceData {
  version: number;
  workspaceName: string;
  pages: Record<string, PageRecord>;
  databases: Record<string, DatabaseSchema>;
  activePageId: string;
  themeMode: ThemeMode;
}

export interface BacklinkEntry {
  sourcePageId: string;
  sourceTitle: string;
  sourceIcon: string;
  snippet: string;
}

export interface SearchHit {
  pageId: string;
  title: string;
  icon: string;
  kind: 'page' | 'database';
  breadcrumb: string;
  snippet: string;
  score: number;
}
