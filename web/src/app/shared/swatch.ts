import { ChangeDetectionStrategy, Component, computed, input } from '@angular/core';
import {
  Colours,
  Pattern,
  THEME,
  contrast,
  patternOf,
  strokeOf,
  textOn,
  themeVersion,
  withAlpha,
} from './theme';

/** Colour roles a legend can name (the single colours of the theme) */
export type SwatchRole = Exclude<keyof Colours, 'groups' | 'series'>;

/**
 * A legend swatch in the active theme: a square of a theme colour (with its pattern inside when
 * patterns are on), a short line in the colour's stroke style for edges, or a frame. Lives inside
 * `.legend` lists (styles.scss sizes it).
 */
@Component({
  selector: 'app-swatch',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `<i
    aria-hidden="true"
    [class.edge]="shape() === 'edge'"
    [style.background]="background()"
    [style.border-top]="edgeLine()"
    [style.outline]="frame()"
  ></i>`,
})
export class Swatch {
  /** A colour role of the theme ... */
  readonly role = input<SwatchRole | null>(null);
  /** ... or a colour (group colours) */
  readonly colour = input<string | null>(null);
  /** fill: a square; edge: a line in the edge's stroke style; frame: an outlined square */
  readonly shape = input<'fill' | 'edge' | 'frame'>('fill');

  private readonly fill = computed(() => {
    themeVersion(); // recompute when the theme changes
    const role = this.role();
    return role ? THEME[role] : (this.colour() ?? THEME.muted);
  });

  protected readonly background = computed(() => {
    themeVersion(); // patterns and the panel change with the view
    const fill = this.fill();
    if (this.shape() === 'edge') return 'transparent';
    if (this.shape() === 'frame') return THEME.cellOpen;
    const pattern = cssPattern(patternOf(fill), withAlpha(textOn(fill), 0.5));
    return pattern ? `${pattern}, ${fill}` : fill;
  });

  protected readonly edgeLine = computed(() => {
    themeVersion(); // patterns and the panel change with the view
    if (this.shape() !== 'edge') return null;
    const stroke = strokeOf(this.fill());
    return `3px ${stroke === 'dashed' ? 'dashed' : stroke === 'dotted' ? 'dotted' : 'solid'} ${this.fill()}`;
  });

  protected readonly frame = computed(() => {
    themeVersion(); // patterns and the panel change with the view
    const fill = this.fill();
    if (this.shape() === 'frame') return `2px solid ${fill}`;
    // A fill close to the panel (black node, wall) gets a thin outline to be seen at all
    if (this.shape() === 'fill' && contrast(fill, THEME.panel) < 1.5)
      return `1px solid ${THEME.uiMuted}`;
    return null;
  });
}

/** The canvas patterns (theme.ts tile) as CSS backgrounds, 4 px apart */
function cssPattern(pattern: Pattern, ink: string): string | null {
  const line = (angle: number) =>
    `repeating-linear-gradient(${angle}deg, ${ink} 0 1px, transparent 1px 4px)`;
  switch (pattern) {
    case 'dots':
      return `radial-gradient(circle, ${ink} 0 1px, transparent 1.2px) 0 0 / 4px 4px`;
    // Stripes run across the gradient direction: 135deg rises to the right (hatch), 45deg falls
    case 'hatch':
      return line(135);
    case 'backHatch':
      return line(45);
    case 'cross':
      return `${line(45)}, ${line(-45)}`;
    case 'horizontal':
      return line(0);
    case 'vertical':
      return line(90);
    case 'grid':
      return `${line(0)}, ${line(90)}`;
    default:
      return null;
  }
}
