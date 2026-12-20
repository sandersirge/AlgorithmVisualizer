import { ChangeDetectionStrategy, Component, computed, input } from '@angular/core';

export type MediaIconName =
  'start' | 'unitBack' | 'back' | 'play' | 'pause' | 'forward' | 'unitForward' | 'end';

// The desktop app's shapes (ui::mediaButton) in a box of 16 around 0: triangles 5 deep and 10 tall, bars
const SHAPES: Record<MediaIconName, string> = {
  start: 'M-5 -5 V5 M4 -5 V5 L-2.5 0 Z',
  unitBack: 'M-0.5 -4.5 V4.5 L-6 0 Z M6 -4.5 V4.5 L0.5 0 Z',
  back: 'M3 -5 V5 L-3.5 0 Z',
  play: 'M-3 -5 V5 L3.5 0 Z',
  pause: 'M-2.5 -4.5 V4.5 M2.5 -4.5 V4.5',
  forward: 'M-3 -5 V5 L3.5 0 Z',
  unitForward: 'M0.5 -4.5 V4.5 L6 0 Z M-6 -4.5 V4.5 L-0.5 0 Z',
  end: 'M5 -5 V5 M-4 -5 V5 L2.5 0 Z',
};

/**
 * A playback symbol in the text colour, drawn as a path: the characters (⏮ ⏪ ...) are colour emoji in
 * most browsers. The button around it has the name for screen readers.
 */
@Component({
  selector: 'app-media-icon',
  changeDetection: ChangeDetectionStrategy.OnPush,
  host: { 'aria-hidden': 'true' },
  template: `<svg viewBox="-8 -8 16 16" focusable="false"><path [attr.d]="shape()" /></svg>`,
  styles: `
    :host {
      display: inline-flex;
      width: calc(16px * var(--text-scale, 1));
      height: calc(16px * var(--text-scale, 1));
    }
    svg {
      width: 100%;
      height: 100%;
    }
    path {
      fill: currentColor;
      stroke: currentColor;
      stroke-width: 1.75px;
      stroke-linecap: round;
      stroke-linejoin: round;
    }
  `,
})
export class MediaIcon {
  readonly icon = input.required<MediaIconName>();
  protected readonly shape = computed(() => SHAPES[this.icon()]);
}
