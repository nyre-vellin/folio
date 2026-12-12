import type {
  ColumnAggregation,
  DatabaseColumn,
  DatabaseFilter,
  DatabaseSort,
  PageRecord,
  PropertyOption,
  PropertyValue,
} from '../types';

export function getRowCellValue(row: PageRecord, column: DatabaseColumn): PropertyValue {
  if (column.type === 'title') {
    return row.title;
  }
  const val = row.dbValues[column.id];
  return val === undefined ? null : val;
}

function normalizeString(val: PropertyValue): string {
  if (val === null || val === undefined) return '';
  if (Array.isArray(val)) return val.join(', ');
  if (typeof val === 'boolean') return val ? 'true' : 'false';
  return String(val);
}

function isEmptyValue(val: PropertyValue): boolean {
  if (val === null || val === undefined) return true;
  if (typeof val === 'string') return val.trim().length === 0;
  if (Array.isArray(val)) return val.length === 0;
  return false;
}

export function matchesFilter(
  row: PageRecord,
  column: DatabaseColumn | undefined,
  filter: DatabaseFilter
): boolean {
  if (!column) return true;
  const val = getRowCellValue(row, column);
  const needle = filter.value.trim().toLowerCase();

  switch (filter.operator) {
    case 'isEmpty':
      return isEmptyValue(val);
    case 'isNotEmpty':
      return !isEmptyValue(val);
    case 'isChecked':
      return val === true;
    case 'isUnchecked':
      return val !== true;
    case 'is': {
      if (!needle) return true;
      if (Array.isArray(val)) {
        return val.some((item) => item.toLowerCase() === needle);
      }
      return normalizeString(val).toLowerCase() === needle;
    }
    case 'isNot': {
      if (!needle) return true;
      if (Array.isArray(val)) {
        return !val.some((item) => item.toLowerCase() === needle);
      }
      return normalizeString(val).toLowerCase() !== needle;
    }
    case 'contains': {
      if (!needle) return true;
      return normalizeString(val).toLowerCase().includes(needle);
    }
    case 'notContains': {
      if (!needle) return true;
      return !normalizeString(val).toLowerCase().includes(needle);
    }
    case 'gt': {
      const target = Number(filter.value);
      const num = typeof val === 'number' ? val : Number(val);
      if (Number.isNaN(target) || Number.isNaN(num)) return false;
      return num > target;
    }
    case 'lt': {
      const target = Number(filter.value);
      const num = typeof val === 'number' ? val : Number(val);
      if (Number.isNaN(target) || Number.isNaN(num)) return false;
      return num < target;
    }
    default:
      return true;
  }
}

export function applyFilters(
  rows: PageRecord[],
  columns: DatabaseColumn[],
  filters: DatabaseFilter[],
  quickSearch?: string
): PageRecord[] {
  const colMap = new Map(columns.map((c) => [c.id, c]));
  const query = (quickSearch ?? '').trim().toLowerCase();

  return rows.filter((row) => {
    for (const f of filters) {
      if (!matchesFilter(row, colMap.get(f.columnId), f)) {
        return false;
      }
    }
    if (query) {
      if (row.title.toLowerCase().includes(query)) return true;
      for (const col of columns) {
        if (normalizeString(getRowCellValue(row, col)).toLowerCase().includes(query)) {
          return true;
        }
      }
      return false;
    }
    return true;
  });
}

function compareValues(a: PropertyValue, b: PropertyValue, col: DatabaseColumn): number {
  const aEmpty = isEmptyValue(a);
  const bEmpty = isEmptyValue(b);
  if (aEmpty && bEmpty) return 0;
  if (aEmpty) return 1;
  if (bEmpty) return -1;

  if (col.type === 'number') {
    const na = typeof a === 'number' ? a : Number(a);
    const nb = typeof b === 'number' ? b : Number(b);
    if (Number.isNaN(na) && Number.isNaN(nb)) return 0;
    if (Number.isNaN(na)) return 1;
    if (Number.isNaN(nb)) return -1;
    return na - nb;
  }

  if (col.type === 'checkbox') {
    return (a === true ? 1 : 0) - (b === true ? 1 : 0);
  }

  if ((col.type === 'select' || col.type === 'status') && col.options && col.options.length > 0) {
    const idxA = col.options.findIndex((o) => o.name === a || o.id === a);
    const idxB = col.options.findIndex((o) => o.name === b || o.id === b);
    if (idxA !== -1 && idxB !== -1 && idxA !== idxB) {
      return idxA - idxB;
    }
  }

  return normalizeString(a).localeCompare(normalizeString(b), undefined, {
    numeric: true,
    sensitivity: 'base',
  });
}

export function applySorts(
  rows: PageRecord[],
  columns: DatabaseColumn[],
  sorts: DatabaseSort[]
): PageRecord[] {
  if (sorts.length === 0) return [...rows];
  const colMap = new Map(columns.map((c) => [c.id, c]));

  return [...rows].sort((rowA, rowB) => {
    for (const s of sorts) {
      const col = colMap.get(s.columnId);
      if (!col) continue;
      const cmp = compareValues(
        getRowCellValue(rowA, col),
        getRowCellValue(rowB, col),
        col
      );
      if (cmp !== 0) {
        return s.direction === 'asc' ? cmp : -cmp;
      }
    }
    return rowA.order - rowB.order;
  });
}

export interface BoardGroup {
  key: string;
  label: string;
  option: PropertyOption | null;
  rows: PageRecord[];
}

export function groupRowsByColumn(
  rows: PageRecord[],
  column: DatabaseColumn | undefined
): BoardGroup[] {
  if (!column) {
    return [{ key: '__all__', label: 'All Items', option: null, rows }];
  }

  const groups: BoardGroup[] = [];
  const byKey = new Map<string, BoardGroup>();

  for (const opt of column.options ?? []) {
    const grp: BoardGroup = {
      key: opt.name,
      label: opt.name,
      option: opt,
      rows: [],
    };
    groups.push(grp);
    byKey.set(opt.name, grp);
  }

  const unassigned: BoardGroup = {
    key: '__empty__',
    label: `No ${column.name}`,
    option: null,
    rows: [],
  };

  for (const row of rows) {
    const raw = getRowCellValue(row, column);
    const key = typeof raw === 'string' && raw.trim() ? raw.trim() : '__empty__';
    if (key === '__empty__') {
      unassigned.rows.push(row);
    } else if (byKey.has(key)) {
      byKey.get(key)!.rows.push(row);
    } else {
      const dynamicGroup: BoardGroup = {
        key,
        label: key,
        option: { id: key, name: key, color: 'gray' },
        rows: [row],
      };
      groups.push(dynamicGroup);
      byKey.set(key, dynamicGroup);
    }
  }

  if (unassigned.rows.length > 0 || groups.length === 0) {
    groups.push(unassigned);
  }

  return groups;
}

export function computeColumnAggregation(
  rows: PageRecord[],
  column: DatabaseColumn,
  aggregation: ColumnAggregation
): string {
  if (aggregation === 'none') return '';
  if (aggregation === 'count') return `${rows.length}`;

  const values = rows.map((r) => getRowCellValue(r, column));

  if (aggregation === 'empty') {
    return `${values.filter((v) => isEmptyValue(v)).length}`;
  }
  if (aggregation === 'notEmpty') {
    return `${values.filter((v) => !isEmptyValue(v)).length}`;
  }
  if (aggregation === 'percentChecked') {
    if (rows.length === 0) return '0%';
    const checked = values.filter((v) => v === true).length;
    return `${Math.round((checked / rows.length) * 100)}%`;
  }

  const nums = values
    .map((v) => (typeof v === 'number' ? v : typeof v === 'string' && v.trim() !== '' ? Number(v) : NaN))
    .filter((n) => !Number.isNaN(n));

  if (nums.length === 0) return '0';

  const formatNum = (n: number): string => {
    const rounded = Math.round(n * 100) / 100;
    if (column.format === 'currency') {
      return `$${rounded.toLocaleString(undefined, { minimumFractionDigits: 0, maximumFractionDigits: 2 })}`;
    }
    if (column.format === 'percent') {
      return `${rounded}%`;
    }
    return rounded.toLocaleString();
  };

  if (aggregation === 'sum') {
    return formatNum(nums.reduce((acc, n) => acc + n, 0));
  }
  if (aggregation === 'avg') {
    return formatNum(nums.reduce((acc, n) => acc + n, 0) / nums.length);
  }
  if (aggregation === 'min') {
    return formatNum(Math.min(...nums));
  }
  if (aggregation === 'max') {
    return formatNum(Math.max(...nums));
  }

  return '';
}
