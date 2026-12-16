import {
  ChangeDetectionStrategy,
  Component,
  ElementRef,
  OnDestroy,
  afterNextRender,
  input,
  viewChild,
} from '@angular/core';
import { RunController } from './run-controller';

export type DrawFn = (ctx: CanvasRenderingContext2D, width: number, height: number) => void;

/**
 * A canvas that fills its box, is sharp on high-DPI screens and redraws on every animation frame of
 * the run controller (and when resized).
 */
@Component({
  selector: 'app-stage-canvas',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `<canvas #canvas></canvas>`,
  styles: `
    :host {
      display: block;
      position: relative;
      min-height: 0;
      min-width: 0;
    }
    canvas {
      position: absolute;
      inset: 0;
      width: 100%;
      height: 100%;
      touch-action: none;
    }
  `,
})
export class StageCanvas implements OnDestroy {
  readonly draw = input.required<DrawFn>();
  readonly ctrl = input.required<RunController<unknown>>();
  private readonly canvasRef = viewChild.required<ElementRef<HTMLCanvasElement>>('canvas');
  private unsubscribe: (() => void) | null = null;
  private observer: ResizeObserver | null = null;
  private width = 0;
  private height = 0;

  constructor() {
    afterNextRender(() => {
      const canvas = this.canvasRef().nativeElement;
      this.observer = new ResizeObserver(() => this.resize());
      this.observer.observe(canvas);
      this.resize();
      this.unsubscribe = this.ctrl().onFrame(() => this.render());
    });
  }

  get element(): HTMLCanvasElement {
    return this.canvasRef().nativeElement;
  }

  ngOnDestroy(): void {
    this.unsubscribe?.();
    this.observer?.disconnect();
  }

  private resize(): void {
    const canvas = this.canvasRef().nativeElement;
    const rect = canvas.getBoundingClientRect();
    const dpr = window.devicePixelRatio || 1;
    this.width = rect.width;
    this.height = rect.height;
    canvas.width = Math.max(1, Math.round(rect.width * dpr));
    canvas.height = Math.max(1, Math.round(rect.height * dpr));
    this.render();
  }

  render(): void {
    const canvas = this.canvasRef().nativeElement;
    const ctx = canvas.getContext('2d');
    if (!ctx || this.width === 0) return;
    const dpr = canvas.width / this.width;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    this.draw()(ctx, this.width, this.height);
  }
}
