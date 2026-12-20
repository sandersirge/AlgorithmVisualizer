import {
  ChangeDetectionStrategy,
  Component,
  OnDestroy,
  effect,
  input,
  signal,
} from '@angular/core';
import { GifWriter } from '../core/gif-writer';
import { StageCanvas } from './stage-canvas';
import { notify, recordingFrames } from './status-bar';
import { THEME } from './theme';

/**
 * Export: the step log as text, a PNG of the drawing, and a video recording of the drawing while
 * you play (MediaRecorder; WebM in most browsers, MP4 in Safari).
 */
@Component({
  selector: 'app-export-panel',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <div class="buttons">
      @if (showStepLog()) {
        <button (click)="saveLog()" title="Every step of the run in words, as a text file">
          Step log
        </button>
      }
      <button (click)="savePicture()" title="A PNG of the drawing">Picture</button>
      @if (link()) {
        <button
          (click)="copyLink()"
          title="An address that opens this tab with the same algorithm, input and step"
        >
          🔗 Copy link
        </button>
      }
      @if (recording()) {
        <button class="danger stop" (click)="stopRecording()" title="Saves the video">
          ■ Stop ({{ seconds() }} s)
        </button>
      } @else {
        <button
          (click)="startRecording()"
          [disabled]="!canRecord"
          title="Records the drawing while you play, step or edit"
        >
          ● Record video
        </button>
      }
      @if (gifRecording()) {
        <button class="danger stop" (click)="stopGif()" title="Saves the GIF">
          ■ Stop GIF ({{ gifFrames() }})
        </button>
      } @else {
        <button
          (click)="startGif()"
          [disabled]="recording()"
          title="An animated GIF of the drawing while you play, step or edit (10 frames a second, up to a minute)"
        >
          ● Record GIF
        </button>
      }
    </div>
    @if (message()) {
      <p class="message">{{ message() }}</p>
    }
  `,
  styles: `
    .buttons {
      display: flex;
      flex-wrap: wrap;
      gap: var(--space-2);
    }
    .stop {
      animation: pulse 1.2s infinite;
    }
    .message {
      color: var(--muted);
      font-size: var(--font-caption);
      margin: var(--space-2) 0 0;
    }
    @keyframes pulse {
      50% {
        opacity: 0.7;
      }
    }
  `,
})
export class ExportPanel implements OnDestroy {
  readonly stage = input.required<StageCanvas>();
  readonly stepLog = input.required<() => string>();
  readonly name = input.required<string>();
  /** Makes the address of the current view (empty: no link button) */
  readonly link = input<(() => string) | null>(null);
  /** False for views without a single run (a race, the benchmark): no step log button */
  readonly showStepLog = input(true);

  protected readonly recording = signal(false);
  protected readonly seconds = signal(0);
  protected readonly message = signal('');
  protected readonly canRecord = typeof MediaRecorder !== 'undefined';
  protected readonly gifRecording = signal(false);
  protected readonly gifFrames = signal(0);
  private gif: GifWriter | null = null;
  // The status bar shows the messages and the GIF recording's frames
  private readonly toStatusBar = [
    effect(() => notify(this.message())),
    effect(() => recordingFrames.set(this.gifRecording() ? this.gifFrames() : null)),
  ];
  private gifTimer = 0;
  private recorder: MediaRecorder | null = null;
  private timer = 0;

  protected saveLog(): void {
    const log = this.stepLog()();
    download(new Blob([log], { type: 'text/plain' }), `${this.fileName()}.txt`);
    this.message.set(`Saved the step log (${log.split('\n').length - 2} steps).`);
  }

  protected copyLink(): void {
    const url = this.link()?.() ?? '';
    navigator.clipboard?.writeText(url).then(
      () => this.message.set('Copied a link to this view.'),
      () => this.message.set(url),
    );
  }

  protected savePicture(): void {
    this.stage().element.toBlob((blob) => {
      if (blob) download(blob, `${this.fileName()}.png`);
    });
  }

  protected startRecording(): void {
    const stream = this.stage().element.captureStream(30);
    const type = ['video/webm;codecs=vp9', 'video/webm', 'video/mp4'].find((t) =>
      MediaRecorder.isTypeSupported(t),
    );
    const recorder = new MediaRecorder(
      stream,
      type ? { mimeType: type, videoBitsPerSecond: 6_000_000 } : undefined,
    );
    const chunks: Blob[] = [];
    recorder.ondataavailable = (e) => chunks.push(e.data);
    recorder.onstop = () => {
      const blob = new Blob(chunks, { type: recorder.mimeType });
      const extension = recorder.mimeType.includes('mp4') ? 'mp4' : 'webm';
      download(blob, `${this.fileName()}.${extension}`);
      this.message.set(`Saved a ${this.seconds()} s video (${Math.round(blob.size / 1024)} KB).`);
    };
    recorder.start(250);
    this.recorder = recorder;
    this.recording.set(true);
    this.seconds.set(0);
    this.message.set('');
    const started = performance.now();
    this.timer = window.setInterval(
      () => this.seconds.set(Math.round((performance.now() - started) / 1000)),
      500,
    );
  }

  protected stopRecording(): void {
    this.recorder?.stop();
    this.recorder = null;
    this.recording.set(false);
    clearInterval(this.timer);
  }

  /** Like the desktop app's GIF recording: the drawing every 100 ms, scaled to at most 720 px wide */
  protected startGif(): void {
    const source = this.stage().element;
    const scale = Math.min(1, MAX_GIF_WIDTH / source.width);
    const width = Math.max(1, Math.round(source.width * scale));
    const height = Math.max(1, Math.round(source.height * scale));
    const frame = document.createElement('canvas');
    frame.width = width;
    frame.height = height;
    const ctx = frame.getContext('2d', { willReadFrequently: true })!;
    const writer = new GifWriter(width, height);
    this.gif = writer;
    this.gifRecording.set(true);
    this.gifFrames.set(0);
    this.message.set('');
    const capture = (): void => {
      // The page background behind the (transparent) drawing
      ctx.fillStyle = THEME.canvas; // the active theme's canvas
      ctx.fillRect(0, 0, width, height);
      ctx.drawImage(source, 0, 0, width, height);
      writer.addFrame(ctx.getImageData(0, 0, width, height).data, 10);
      this.gifFrames.set(writer.frames);
      if (writer.frames >= MAX_GIF_FRAMES) this.stopGif();
    };
    capture();
    this.gifTimer = window.setInterval(capture, 100);
  }

  protected stopGif(): void {
    clearInterval(this.gifTimer);
    const writer = this.gif;
    this.gif = null;
    this.gifRecording.set(false);
    if (!writer) return;
    const bytes = writer.finish();
    download(new Blob([bytes as BlobPart], { type: 'image/gif' }), `${this.fileName()}.gif`);
    this.message.set(
      `Saved a GIF of ${writer.frames} frames (${Math.round(bytes.length / 1024)} KB).`,
    );
  }

  ngOnDestroy(): void {
    if (this.recording()) this.stopRecording();
    if (this.gifRecording()) this.stopGif();
    recordingFrames.set(null);
  }

  private fileName(): string {
    return `algoviz-${this.name()}-${exportStamp()}`;
  }
}

const MAX_GIF_WIDTH = 720;
const MAX_GIF_FRAMES = 600;

/** The date and time in export file names: 20261218-231530 */
export function exportStamp(): string {
  return new Date().toISOString().slice(0, 19).replace(/[-:]/g, '').replace('T', '-');
}

export function download(blob: Blob, name: string): void {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
