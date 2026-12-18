// The themes: text contrast (WCAG AA) in every table, colours told apart in the colour-blind
// palettes, the colour maths, and the view settings. Mirrors tests/theme_test.cpp.
import { afterEach, describe, expect, it } from 'vitest';
import { Settings } from './settings';
import {
  Colours,
  Look,
  Palette,
  THEME,
  Vision,
  contrast,
  currentView,
  deltaE2000,
  deltaE2000Lab,
  patternOf,
  readable,
  setView,
  simulate,
  strokeOf,
  table,
  textOn,
  viewFromSettings,
  viewToSettings,
} from './theme';

type Role = Exclude<keyof Colours, 'groups' | 'series'>;

const TABLES: [Look, Palette][] = [
  ['dark', 'standard'],
  ['light', 'standard'],
  ['dark', 'colour-blind'],
  ['light', 'colour-blind'],
];

/** Text on background pairs that must reach 4.5:1 */
const TEXT_PAIRS: [Role, Role][] = [
  ['text', 'canvas'],
  ['muted', 'canvas'],
  ['text', 'background'],
  ['edgeText', 'canvas'],
  ['text', 'captionBg'],
  ['uiText', 'panel'],
  ['uiMuted', 'panel'],
  ['paragraph', 'panel'],
  ['accent', 'panel'],
  ['warning', 'panel'],
  ['success', 'panel'],
  ['codeText', 'panel'],
  ['lineNumber', 'panel'],
  ['uiText', 'panel2'],
  ['uiMuted', 'panel2'],
  ['uiText', 'frame'],
  ['uiText', 'frameHover'],
  ['uiText', 'button'],
  ['uiMuted', 'button'],
  ['uiText', 'header'],
  ['uiText', 'popup'],
  ['uiMuted', 'popup'],
  ['uiText', 'accentDim'],
  ['uiText', 'tabSelected'],
  ['uiText', 'danger'],
  ['codeText', 'panel2'],
  ['lineNumber', 'panel2'],
  ['muted', 'lane'],
  ['text', 'lane'],
  ['uiText', 'shell'],
  ['uiMuted', 'shell'],
];

/** The mark colours: shown as text (captions, legends) and as fills under labels */
const MARKS: Role[] = [
  'bar',
  'barDimmed',
  'compare',
  'swap',
  'write',
  'pivot',
  'sorted',
  'aux',
  'cellOpen',
  'cellHeavy',
  'frontier',
  'visited',
  'frontierB',
  'visitedB',
  'scanned',
  'path',
  'start',
  'goal',
  'node',
  'redNode',
  'blackNode',
  'rejected',
  'gold',
];

/** Colours that show side by side and must be told apart (colour-blind palettes) */
const GROUPS: Record<string, Role[]> = {
  sorting: ['bar', 'barDimmed', 'compare', 'swap', 'write', 'pivot', 'sorted'],
  grid: ['cellOpen', 'frontier', 'visited', 'frontierB', 'visitedB', 'path', 'start', 'goal'],
  'grid scans': ['cellOpen', 'frontier', 'visited', 'scanned', 'path', 'start', 'goal'],
  'graph edges': ['edge', 'frontier', 'sorted', 'rejected', 'goal', 'path', 'visited', 'write'],
  structures: ['node', 'compare', 'sorted', 'frontier', 'pivot', 'write', 'redNode'],
};

const VISIONS: Vision[] = ['normal', 'protanopia', 'deuteranopia', 'tritanopia'];

/** The smallest CIEDE2000 distance between two colours of a group, over every vision */
function minDistance(t: Colours, roles: Role[]): number {
  let least = Infinity;
  for (const vision of VISIONS) {
    for (let i = 0; i < roles.length; i++) {
      for (let j = i + 1; j < roles.length; j++) {
        const d = deltaE2000(simulate(t[roles[i]], vision), simulate(t[roles[j]], vision));
        least = Math.min(least, d);
      }
    }
  }
  return least;
}

describe('theme contrast', () => {
  for (const [look, palette] of TABLES) {
    const t = table(look, palette);
    it(`${look} ${palette}: text pairs reach 4.5:1`, () => {
      for (const [text, background] of TEXT_PAIRS) {
        expect(contrast(t[text], t[background]), `${text} on ${background}`).toBeGreaterThanOrEqual(
          4.5,
        );
      }
    });
    it(`${look} ${palette}: mark colours as text and labels on marks reach 4.5:1`, () => {
      for (const mark of MARKS) {
        expect(
          contrast(readable(t[mark], t.panel), t.panel),
          `${mark} on panel`,
        ).toBeGreaterThanOrEqual(4.5);
        // Pure black or white: one of them always reaches sqrt(21) = 4.58:1
        expect(contrast(textOn(t[mark]), t[mark]), `label on ${mark}`).toBeGreaterThanOrEqual(4.5);
      }
    });
  }
});

describe('colour-blind palettes', () => {
  for (const look of ['dark', 'light'] as Look[]) {
    const safe = table(look, 'colour-blind');
    const standard = table(look, 'standard');
    for (const [name, roles] of Object.entries(GROUPS)) {
      it(`${look}: ${name} colours stay apart under every vision`, () => {
        expect(minDistance(safe, roles)).toBeGreaterThanOrEqual(10);
        // The standard palette is what the colour-blind one improves on
        expect(minDistance(standard, roles)).toBeLessThan(minDistance(safe, roles));
      });
    }
  }
});

describe('colour maths', () => {
  it('CIEDE2000 matches Sharma et al.', () => {
    expect(deltaE2000Lab([50, 2.6772, -79.7751], [50, 0, -82.7485])).toBeCloseTo(2.0425, 4);
    expect(deltaE2000('#336699', '#336699')).toBe(0);
  });

  it('dichromacy leaves greys alone', () => {
    for (const grey of ['#000000', '#404040', '#808080', '#c0c0c0', '#ffffff']) {
      for (const vision of VISIONS)
        expect(deltaE2000(simulate(grey, vision), grey)).toBeLessThan(2);
    }
  });

  it('readable keeps readable colours and fixes others', () => {
    expect(readable('#ffffff', '#000000')).toBe('#ffffff');
    expect(contrast(readable('#f0e442', '#ffffff'), '#ffffff')).toBeGreaterThanOrEqual(4.5);
  });
});

describe('view settings', () => {
  afterEach(() => setView({ look: 'dark', palette: 'standard', patterns: false, textSize: 100 }));

  it('reads what it wrote', () => {
    const s = Settings.parse(null, false);
    viewToSettings({ look: 'light', palette: 'colour-blind', patterns: true, textSize: 125 }, s);
    expect(s.get('app.theme')).toBe('light');
    expect(s.get('app.patterns')).toBe('true');
    expect(viewFromSettings(Settings.parse(s.serialize(), false))).toEqual({
      look: 'light',
      palette: 'colour-blind',
      patterns: true,
      textSize: 125,
    });
  });

  it('falls back on bad values, and follows the system without a saved theme', () => {
    const s = Settings.parse(
      JSON.stringify({
        'app.theme': 'sepia',
        'app.palette': 'neon',
        'app.patterns': 'maybe',
        'app.text_size': '130',
      }),
      false,
    );
    expect(viewFromSettings(s)).toEqual({
      look: 'dark',
      palette: 'standard',
      patterns: false,
      textSize: 100,
    });
    expect(viewFromSettings(Settings.parse(null, false), true).look).toBe('light');
  });

  it('switches the live colours, patterns and strokes', () => {
    setView({ look: 'light', palette: 'colour-blind' });
    expect(THEME.compare).toBe(table('light', 'colour-blind').compare);
    expect(currentView().look).toBe('light');
    expect(patternOf(THEME.compare)).toBe('none');
    setView({ patterns: true });
    expect(patternOf(THEME.compare)).toBe('dots');
    expect(patternOf(THEME.sorted)).toBe('horizontal');
    expect(strokeOf(THEME.frontier)).toBe('dashed');
    expect(strokeOf(THEME.rejected)).toBe('dotted');
    expect(strokeOf(THEME.edge)).toBe('solid');
  });
});
