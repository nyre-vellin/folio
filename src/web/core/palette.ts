import type { NotionColor } from '../types';

export interface NotionTagStyle {
  label: string;
  pillClass: string;
  calloutClass: string;
  dotClass: string;
  textHexLight: string;
  textHexDark: string;
  bgHexLight: string;
  bgHexDark: string;
}

export const NOTION_COLORS: Record<NotionColor, NotionTagStyle> = {
  default: {
    label: 'Default',
    pillClass: 'bg-[#E3E2E0]/70 text-[#32302C] dark:bg-[#373737] dark:text-[#E2E2E0]',
    calloutClass: 'bg-[#F1F1EF] border-[#E5E5E3] dark:bg-[#252525] dark:border-[#323232]',
    dotClass: 'bg-[#9B9A97]',
    textHexLight: '#37352F',
    textHexDark: '#EBEBEB',
    bgHexLight: 'transparent',
    bgHexDark: 'transparent',
  },
  gray: {
    label: 'Gray',
    pillClass: 'bg-[#E3E2E0] text-[#32302C] dark:bg-[#3C3C3C] dark:text-[#D9D9D7]',
    calloutClass: 'bg-[#F1F1EF] border-[#E3E2E0] dark:bg-[#262626] dark:border-[#343434]',
    dotClass: 'bg-[#787774]',
    textHexLight: '#787774',
    textHexDark: '#9B9A97',
    bgHexLight: '#F1F1EF',
    bgHexDark: '#2F2F2F',
  },
  brown: {
    label: 'Brown',
    pillClass: 'bg-[#EEE0DA] text-[#442A1E] dark:bg-[#4A3228] dark:text-[#E8C5B6]',
    calloutClass: 'bg-[#F4EEEE] border-[#E7DAD4] dark:bg-[#2E2420] dark:border-[#43322B]',
    dotClass: 'bg-[#9F6B53]',
    textHexLight: '#9F6B53',
    textHexDark: '#BA856F',
    bgHexLight: '#F4EEEE',
    bgHexDark: '#3A2A23',
  },
  orange: {
    label: 'Orange',
    pillClass: 'bg-[#FADEC9] text-[#49290E] dark:bg-[#5C3B23] dark:text-[#F4C49F]',
    calloutClass: 'bg-[#FBECDD] border-[#F2D9C2] dark:bg-[#33271D] dark:border-[#4E3826]',
    dotClass: 'bg-[#D9730D]',
    textHexLight: '#D9730D',
    textHexDark: '#C77D48',
    bgHexLight: '#FBECDD',
    bgHexDark: '#47301E',
  },
  yellow: {
    label: 'Yellow',
    pillClass: 'bg-[#FDECC8] text-[#402C1B] dark:bg-[#564328] dark:text-[#F2D9A0]',
    calloutClass: 'bg-[#FBF3DB] border-[#EFE3BD] dark:bg-[#332E21] dark:border-[#4D422A]',
    dotClass: 'bg-[#CB912F]',
    textHexLight: '#CB912F',
    textHexDark: '#CA9849',
    bgHexLight: '#FBF3DB',
    bgHexDark: '#4A3E24',
  },
  green: {
    label: 'Green',
    pillClass: 'bg-[#DBEDDB] text-[#1C3829] dark:bg-[#243D30] dark:text-[#A8DFBE]',
    calloutClass: 'bg-[#EDF3EC] border-[#D8E7D6] dark:bg-[#1F2C24] dark:border-[#2E4637]',
    dotClass: 'bg-[#448361]',
    textHexLight: '#448361',
    textHexDark: '#529E72',
    bgHexLight: '#EDF3EC',
    bgHexDark: '#24372B',
  },
  blue: {
    label: 'Blue',
    pillClass: 'bg-[#D3E5EF] text-[#183347] dark:bg-[#1F3A52] dark:text-[#A5D3F2]',
    calloutClass: 'bg-[#E7F3F8] border-[#CFE4EE] dark:bg-[#1D2A35] dark:border-[#2A4256]',
    dotClass: 'bg-[#337EA9]',
    textHexLight: '#337EA9',
    textHexDark: '#5E87C9',
    bgHexLight: '#E7F3F8',
    bgHexDark: '#1F3346',
  },
  purple: {
    label: 'Purple',
    pillClass: 'bg-[#E8DEEE] text-[#412454] dark:bg-[#3B2C4D] dark:text-[#D4BCE8]',
    calloutClass: 'bg-[#F4F0F7] border-[#E4D9EC] dark:bg-[#2A2233] dark:border-[#403252]',
    dotClass: 'bg-[#9065B0]',
    textHexLight: '#9065B0',
    textHexDark: '#9D68D3',
    bgHexLight: '#F4F0F7',
    bgHexDark: '#362745',
  },
  pink: {
    label: 'Pink',
    pillClass: 'bg-[#F5E0E9] text-[#4C2337] dark:bg-[#4E2C3C] dark:text-[#F0BDD4]',
    calloutClass: 'bg-[#FAF1F5] border-[#EED9E3] dark:bg-[#322129] dark:border-[#4C2E3C]',
    dotClass: 'bg-[#C14C8A]',
    textHexLight: '#C14C8A',
    textHexDark: '#D15796',
    bgHexLight: '#FAF1F5',
    bgHexDark: '#442636',
  },
  red: {
    label: 'Red',
    pillClass: 'bg-[#FFE2DD] text-[#5D1715] dark:bg-[#522A2A] dark:text-[#F7BDB7]',
    calloutClass: 'bg-[#FDEBEC] border-[#F4D5D7] dark:bg-[#332222] dark:border-[#523030]',
    dotClass: 'bg-[#D44C47]',
    textHexLight: '#D44C47',
    textHexDark: '#DF5452',
    bgHexLight: '#FDEBEC',
    bgHexDark: '#482828',
  },
};

export const NOTION_COLOR_ORDER: NotionColor[] = [
  'default',
  'gray',
  'brown',
  'orange',
  'yellow',
  'green',
  'blue',
  'purple',
  'pink',
  'red',
];

export interface CoverPreset {
  id: string;
  label: string;
  type: 'image' | 'gradient';
  value: string;
  category: 'Art' | 'Gradient';
}

export const COVER_PRESETS: CoverPreset[] = [
  {
    id: 'art-nordic',
    label: 'Limestone Studio',
    type: 'image',
    value: '/src/assets/images/cover_nordic_architecture_1797077975733.jpg',
    category: 'Art',
  },
  {
    id: 'art-alpine',
    label: 'Alpine Mist',
    type: 'image',
    value: '/src/assets/images/cover_alpine_mist_1797077973396.jpg',
    category: 'Art',
  },
  {
    id: 'art-desk',
    label: 'Morning Desk',
    type: 'image',
    value: '/src/assets/images/cover_minimal_desk_1797077977029.jpg',
    category: 'Art',
  },
  {
    id: 'art-obsidian',
    label: 'Basalt Waves',
    type: 'image',
    value: '/src/assets/images/cover_obsidian_waves_1797077974682.jpg',
    category: 'Art',
  },
  {
    id: 'grad-stone',
    label: 'Warm Stone',
    type: 'gradient',
    value: 'linear-gradient(125deg, #E8E4DC 0%, #CFC8BC 52%, #B5ADA0 100%)',
    category: 'Gradient',
  },
  {
    id: 'grad-slate',
    label: 'Nordic Slate',
    type: 'gradient',
    value: 'linear-gradient(125deg, #334155 0%, #1E293B 55%, #0F172A 100%)',
    category: 'Gradient',
  },
  {
    id: 'grad-sage',
    label: 'Muted Sage',
    type: 'gradient',
    value: 'linear-gradient(125deg, #DCE7DF 0%, #A9C2B1 55%, #739481 100%)',
    category: 'Gradient',
  },
  {
    id: 'grad-dusk',
    label: 'Editorial Dusk',
    type: 'gradient',
    value: 'linear-gradient(125deg, #EEDCD3 0%, #C8A598 55%, #7E6268 100%)',
    category: 'Gradient',
  },
  {
    id: 'grad-cobalt',
    label: 'Deep Cobalt',
    type: 'gradient',
    value: 'linear-gradient(125deg, #1E3A5F 0%, #2B5876 55%, #4E4376 100%)',
    category: 'Gradient',
  },
  {
    id: 'grad-amber',
    label: 'Soft Ochre',
    type: 'gradient',
    value: 'linear-gradient(125deg, #F4E7CE 0%, #DFBD8A 55%, #B88753 100%)',
    category: 'Gradient',
  },
];

export const CURATED_EMOJIS: string[] = [
  '📄', '📝', '📚', '🗂️', '🧭', '🎯', '📌', '⚡',
  '🛠️', '🏗️', '🧪', '🔬', '📐', '💡', '🌱', '🌲',
  '⛰️', '🌊', '☕', '📓', '🗓️', '✅', '🚀', '🏛️',
  '🧩', '🔖', '📦', '⚙️', '🖥️', '🔒', '🌟', '🎨',
];
