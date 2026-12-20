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
  mixColour,
  patternOf,
  readable,
  setView,
  simulate,
  strokeOf,
  table,
  textOn,
  TOKENS,
  tokenEaseOut,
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
  // The cards, the second accent, the status bar and the drawing area's vignette edge
  ['uiText', 'card'],
  ['uiMuted', 'card'],
  ['paragraph', 'card'],
  ['accent', 'card'],
  ['codeText', 'card'],
  ['lineNumber', 'card'],
  ['warning', 'card'],
  ['success', 'card'],
  ['accent2', 'panel'],
  ['accent2', 'card'],
  ['accent2', 'statusBar'],
  ['uiText', 'statusBar'],
  ['uiMuted', 'statusBar'],
  ['accent', 'statusBar'],
  ['warning', 'statusBar'],
  ['success', 'statusBar'],
  ['text', 'canvasEdge'],
  ['muted', 'canvasEdge'],
];

/** Edges and focus rings that must be seen (WCAG non-text contrast, 3:1) */
const EDGE_PAIRS: [Role, Role][] = [
  ['borderStrong', 'panel'],
  ['borderStrong', 'card'],
  ['borderStrong', 'statusBar'],
  ['accent', 'panel'],
  ['accent', 'frame'],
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
    it(`${look} ${palette}: edges reach 3:1, cards and the vignette are a slight step`, () => {
      for (const [edge, background] of EDGE_PAIRS) {
        expect(contrast(t[edge], t[background]), `${edge} on ${background}`).toBeGreaterThanOrEqual(
          3,
        );
      }
      expect(t.card).not.toBe(t.panel);
      expect(contrast(t.card, t.panel)).toBeLessThan(1.25);
      expect(t.canvasEdge).not.toBe(t.canvas);
      expect(contrast(t.canvasEdge, t.canvas)).toBeLessThan(1.25);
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

describe('the desktop app', () => {
  it('has the same standard tables (src/gui/theme.cpp)', async () => {
    // Read as text, as styles.scss below
    const fs = 'node:fs';
    const { readFileSync } = (await import(/* @vite-ignore */ fs)) as {
      readFileSync(path: string, encoding: string): string;
    };
    const cpp = readFileSync('../src/gui/theme.cpp', 'utf8');
    for (const [name, look] of [
      ['DARK', 'dark'],
      ['LIGHT', 'light'],
    ] as [string, Look][]) {
      const block =
        cpp.match(new RegExp(`constexpr Colors ${name}\\{([\\s\\S]*?)\\n\\};`))?.[1] ?? '';
      const desktop: Record<string, string> = {};
      for (const [, role, hex] of block.matchAll(/\.(\w+) = hex\(0x([0-9a-f]{6})\)/g)) {
        desktop[role] = `#${hex}`;
      }
      const t = table(look, 'standard');
      const roles = Object.keys(t).filter((k) => k !== 'groups' && k !== 'series');
      expect(Object.keys(desktop).sort(), `${look}: the same roles`).toEqual(roles.sort());
      for (const role of roles) {
        expect(t[role as Role], `${look} ${role}`).toBe(desktop[role]);
      }
    }
  });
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

// The design tokens: the same list as the desktop app's (tests/gui_logic_test.cpp testTokens)
describe('design tokens', () => {
  const EXPECTED: [string, number][] = [
    ['space-1', 4],
    ['space-2', 8],
    ['space-3', 12],
    ['space-4', 16],
    ['space-5', 24],
    ['radius-chip', 4],
    ['radius-control', 6],
    ['radius-card', 8],
    ['border-width', 1],
    ['focus-ring', 2],
    ['font-caption', 12],
    ['font-body', 14],
    ['font-section', 11],
    ['font-title', 18],
    ['font-stage', 18],
    ['font-mono', 13],
    ['control-height', 30],
    ['check-size', 18],
    ['motion-fast', 120],
    ['motion-base', 180],
    ['motion-slow', 240],
    ['ease-out-x1', 0.33],
    ['ease-out-y1', 1],
    ['ease-out-x2', 0.68],
    ['ease-out-y2', 1],
  ];

  it('have the values of the desktop app', () => {
    expect(TOKENS.map(([name, value]) => [name, value])).toEqual(EXPECTED);
  });

  it('are the custom properties at the top of styles.scss', async () => {
    // Read as text: the test runner does not load the global styles
    const fs = 'node:fs';
    const { readFileSync } = (await import(/* @vite-ignore */ fs)) as {
      readFileSync(path: string, encoding: string): string;
    };
    const scss = readFileSync('src/styles.scss', 'utf8');
    const css: Record<string, string> = {};
    for (const [, name, value] of scss.matchAll(/^\s*--([a-z0-9-]+):\s*([^;]+);/gm)) {
      css[name] ??= value.trim();
    }
    for (const [name, value] of EXPECTED.filter(([n]) => !n.startsWith('ease-out'))) {
      const unit = name.startsWith('motion') ? 'ms' : 'px';
      const plain = `${value}${unit}`;
      const scaled = `calc(${value}px * var(--text-scale, 1))`;
      expect(css[name], name).toBe(name.startsWith('font') ? scaled : plain);
    }
    const ease = EXPECTED.filter(([n]) => n.startsWith('ease-out')).map(([, v]) => v);
    expect(css['ease-out']).toBe(`cubic-bezier(${ease.join(', ')})`);
  });

  it('ease out along the CSS curve', () => {
    expect(tokenEaseOut(0)).toBe(0);
    expect(tokenEaseOut(1)).toBe(1);
    expect(tokenEaseOut(-1)).toBe(0);
    expect(tokenEaseOut(0.5)).toBeCloseTo(0.8722, 3);
    expect(tokenEaseOut(0.25)).toBeCloseTo(0.5773, 3);
    for (let i = 1; i <= 100; i++) {
      expect(tokenEaseOut(i / 100)).toBeGreaterThanOrEqual(tokenEaseOut((i - 1) / 100));
    }
  });

  it('keep button text readable at rest and hovered (styles.scss button.primary, .danger)', () => {
    for (const [look, palette] of TABLES) {
      const t = table(look, palette);
      const primaryHover = mixColour(t.accent, textOn(t.panel), 0.15);
      const dangerHover = mixColour(t.danger, t.panel, 0.25);
      for (const [text, fill] of [
        [textOn(t.accent), t.accent],
        [textOn(t.accent), primaryHover],
        [t.uiText, t.danger],
        [t.uiText, dangerHover],
        [t.uiText, t.accentDim],
      ]) {
        expect(
          contrast(text, fill),
          `${look} ${palette}: ${text} on ${fill}`,
        ).toBeGreaterThanOrEqual(4.5);
      }
    }
  });
});
