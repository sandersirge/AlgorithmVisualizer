import { ChangeDetectionStrategy, Component, input } from '@angular/core';

/**
 * A chevron, or two side by side (« »), drawn as lines (not a font glyph), as the desktop app's
 * ui::drawIcon: it points right turned by `turn` degrees (90: down) and eases to a new turn over the
 * motion-base token, so a chevron follows a panel or section that opens and closes.
 */
@Component({
  selector: 'app-chevron',
  changeDetection: ChangeDetectionStrategy.OnPush,
  host: { 'aria-hidden': 'true', '[style.--turn]': 'turn() + "deg"' },
  template: `<svg viewBox="-8 -8 16 16" focusable="false">
    <path [attr.d]="double() ? DOUBLE : SINGLE" />
  </svg>`,
  styles: `
    :host {
      display: inline-flex;
      width: var(--icon-size, 14px);
      height: var(--icon-size, 14px);
    }
    svg {
      width: 100%;
      height: 100%;
      transform: rotate(var(--turn, 0deg));
      transition: transform var(--motion-base) var(--ease-out);
    }
    path {
      fill: none;
      stroke: currentColor;
      stroke-width: 1.75px;
      stroke-linecap: round;
      stroke-linejoin: round;
      vector-effect: non-scaling-stroke;
    }
  `,
})
export class Chevron {
  readonly double = input(false);
  readonly turn = input(0);
  // The desktop app's shapes: arms half the size up and down, a quarter of it deep, pairs 0.4 apart
  protected readonly SINGLE = 'M-1.5 -6 L1.5 0 L-1.5 6';
  protected readonly DOUBLE = 'M-3.9 -6 L-0.9 0 L-3.9 6 M0.9 -6 L3.9 0 L0.9 6';
}
