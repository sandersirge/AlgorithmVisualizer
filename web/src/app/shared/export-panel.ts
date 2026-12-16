import { ChangeDetectionStrategy, Component, OnDestroy, input, signal } from '@angular/core';
import { StageCanvas } from './stage-canvas';

/**
 * Export: the step log as text, a PNG of the drawing, and a video recording of the drawing while
 * you play (MediaRecorder; WebM in most browsers, MP4 in Safari).
 */
@Component({
  selector: 'app-export-panel',
  changeDetection: ChangeDetectionStrategy.OnPush,
  template: `
    <div class="buttons">
      <button (click)="saveLog()" title="Every step of the run in words, as a text file">
        Step log
      </button>
      <button (click)="savePicture()" title="A PNG of the drawing">Picture</button>
      @if (recording()) {
        <button class="stop" (click)="stopRecording()">■ Stop ({{ seconds() }} s)</button>
      } @else {
        <button
          (click)="startRecording()"
          [disabled]="!canRecord"
          title="Records the drawing while you play, step or edit"
        >
          ● Record video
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
      gap: 6px;
    }
    .stop {
      background: #9e3338;
      animation: pulse 1.2s infinite;
    }
    .message {
      color: var(--muted);
      font-size: 12px;
      margin: 6px 0 0;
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

  protected readonly recording = signal(false);
  protected readonly seconds = signal(0);
  protected readonly message = signal('');
  protected readonly canRecord = typeof MediaRecorder !== 'undefined';
  private recorder: MediaRecorder | null = null;
  private timer = 0;

  protected saveLog(): void {
    const log = this.stepLog()();
    download(new Blob([log], { type: 'text/plain' }), `${this.fileName()}.txt`);
    this.message.set(`Saved the step log (${log.split('\n').length - 2} steps).`);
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

  ngOnDestroy(): void {
    if (this.recording()) this.stopRecording();
  }

  private fileName(): string {
    const stamp = new Date().toISOString().slice(0, 19).replace(/[-:]/g, '').replace('T', '-');
    return `algoviz-${this.name()}-${stamp}`;
  }
}

function download(blob: Blob, name: string): void {
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
