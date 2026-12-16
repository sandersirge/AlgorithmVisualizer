import {
  ChangeDetectionStrategy,
  Component,
  OnDestroy,
  OnInit,
  computed,
  signal,
} from '@angular/core';
import { rangeOf } from '../core/call-stack';
import { Event, EventType, Operand } from '../core/event';
import { ALL_DISTRIBUTIONS, Distribution, Rng, distributionName, makeData } from '../core/random';
import { SortState, SortTracer, initialSortState, sortStateOps } from '../core/sort-state';
import { SORT_ALGORITHMS, SortAlgorithm, findSort } from '../core/sorts';
import { ExportPanel } from '../shared/export-panel';
import { PlaybackBar } from '../shared/playback-bar';
import { Caption, RunController, follow } from '../shared/run-controller';
import { CallStack, CaptionView, Pseudocode, Quiz, Section, Stats } from '../shared/run-panels';
import { DrawFn, StageCanvas } from '../shared/stage-canvas';
import { THEME } from '../shared/theme';
import { drawBars } from './bars-renderer';

const MAX_CUSTOM_VALUE = 999;

@Component({
  selector: 'app-sorting-page',
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [
    PlaybackBar,
    CaptionView,
    Section,
    Stats,
    Pseudocode,
    CallStack,
    Quiz,
    StageCanvas,
    ExportPanel,
  ],
  templateUrl: './sorting-page.html',
  host: { class: 'page-grid', '(window:keydown)': 'onKey($event)' },
})
export class SortingPage implements OnInit, OnDestroy {
  protected readonly ctrl = new RunController<SortState>(sortStateOps);
  protected readonly algorithms = SORT_ALGORITHMS;
  protected readonly families = [...new Set(SORT_ALGORITHMS.map((a) => a.family))];
  protected readonly distributions = ALL_DISTRIBUTIONS.map((d) => ({
    value: d,
    name: distributionName(d),
  }));

  protected readonly algorithm = signal<SortAlgorithm>(findSort('merge')!);
  protected readonly size = signal(30);
  protected readonly distribution = signal(Distribution.Random);
  protected readonly seed = signal(1);
  protected readonly custom = signal<number[] | null>(null);
  protected readonly customError = signal('');
  protected readonly showNumbers = signal(true);
  protected readonly hoveredFrame = signal(-1);

  private tracer = new SortTracer([]);
  private input: number[] = [];
  private maxValue = 1;
  private readonly started = performance.now();

  protected readonly maxSize = computed(() => this.algorithm().maxSize ?? 300);
  /** The chosen size, limited to what the algorithm handles (bogo sort: 7); the choice is kept */
  protected readonly shownSize = computed(() => Math.min(this.size(), this.maxSize()));
  protected readonly unit = computed(() => this.algorithm().stepUnit ?? '');

  protected readonly caption = follow(this.ctrl, () => this.captionFor(this.ctrl.player.current()));
  protected readonly counters = follow(this.ctrl, (): [string, string][] => {
    const s = this.ctrl.player.state;
    const items: [string, string][] = [
      ['comparisons', String(s.comparisons)],
      ['swaps', String(s.swaps)],
      ['writes', String(s.writes)],
    ];
    if (this.algorithm().usesAux || this.algorithm().usesCounts)
      items.push(['helper writes', String(s.auxWrites)]);
    if (s.calls) items.push(['calls', String(s.calls)]);
    return items;
  });
  protected readonly currentLine = follow(this.ctrl, () => this.ctrl.player.current()?.line ?? -1);
  protected readonly callRows = follow(this.ctrl, () =>
    this.ctrl.player.state.frames.map((f) => this.ctrl.callText(f)),
  );
  protected readonly complexity = computed((): [string, string][] => {
    const a = this.algorithm();
    return [
      ['best', a.complexity.best],
      ['average', a.complexity.average],
      ['worst', a.complexity.worst],
      ['memory', a.complexity.space],
      ['stable', a.stable ? 'yes' : 'no'],
      ['in place', a.inPlace === false ? 'no' : 'yes'],
    ];
  });
  protected readonly message = follow(this.ctrl, () => {
    if (this.ctrl.player.limitReached)
      return `Stopped after ${this.ctrl.player.recorded} steps (the step limit).`;
    return '';
  });

  protected readonly drawFn: DrawFn = (ctx, w, h) => {
    const player = this.ctrl.player;
    const forward = this.ctrl.lastStepForward;
    const event = forward
      ? player.current()
      : player.cursor < player.recorded
        ? player.eventAt(player.cursor)
        : null;
    const hovered = this.hoveredFrame();
    const frame = hovered >= 0 ? player.state.frames[hovered] : undefined;
    const signature = frame ? this.algorithm().calls?.[frame.kind] : undefined;
    drawBars(ctx, w, h, {
      state: player.state,
      event: player.atEnd() && forward ? null : event,
      forward,
      progress: this.ctrl.stepProgress(),
      usesAux: !!this.algorithm().usesAux,
      usesCounts: !!this.algorithm().usesCounts,
      showNumbers: this.showNumbers() && player.state.values.length <= 48,
      hoverRange: frame && signature ? rangeOf(signature, frame) : null,
      time: (performance.now() - this.started) / 1000,
      maxValue: this.maxValue,
    });
  };

  constructor() {
    this.ctrl.describe = (e) => this.describe(e);
    this.ctrl.pseudocode = () => this.algorithm().pseudocode;
    this.ctrl.callSignatures = () => this.algorithm().calls ?? [];
    this.ctrl.setSpeed(4);
  }

  ngOnInit(): void {
    this.regenerate();
    this.ctrl.start();
  }

  ngOnDestroy(): void {
    this.ctrl.stop();
  }

  protected selectAlgorithm(id: string): void {
    const algorithm = findSort(id);
    if (!algorithm) return;
    this.algorithm.set(algorithm);
    this.regenerate();
  }

  protected setSize(size: number): void {
    this.size.set(size);
    this.custom.set(null);
    this.regenerate();
  }

  protected setDistribution(d: number): void {
    this.distribution.set(d);
    this.custom.set(null);
    this.regenerate();
  }

  protected setSeed(seed: number): void {
    if (!Number.isFinite(seed)) return;
    this.seed.set(Math.max(0, Math.trunc(seed)));
    this.regenerate();
  }

  protected newRandom(): void {
    this.custom.set(null);
    this.seed.set(new Rng(BigInt(this.seed()) * 7919n + 1n).uniform(1, 999_999));
    this.regenerate();
  }

  protected useCustom(text: string): void {
    const parts = text.split(/[\s,;]+/).filter(Boolean);
    const values = parts.map(Number);
    if (values.some((v) => !Number.isInteger(v) || v < 0 || v > MAX_CUSTOM_VALUE)) {
      this.customError.set(`Whole numbers from 0 to ${MAX_CUSTOM_VALUE}, please.`);
      return;
    }
    if (values.length < 2) {
      this.customError.set('At least two numbers.');
      return;
    }
    const max = this.maxSize();
    this.customError.set(
      values.length > max ? `${this.algorithm().name} uses the first ${max} numbers.` : '',
    );
    this.custom.set(values.slice(0, max));
    this.regenerate();
  }

  protected clearCustom(): void {
    this.custom.set(null);
    this.customError.set('');
    this.regenerate();
  }

  protected toggleBreakpoint(line: number): void {
    this.ctrl.toggleBreakpoint(line);
  }

  protected stepLog = (): string =>
    this.ctrl.stepLog(this.algorithm().name, () => this.captionFor(this.ctrl.player.current()));

  protected onKey(e: KeyboardEvent): void {
    const target = e.target as HTMLElement;
    if (target.tagName === 'INPUT' || target.tagName === 'SELECT' || target.tagName === 'TEXTAREA')
      return;
    if (e.key === 'r' || e.key === 'R') {
      this.newRandom();
      e.preventDefault();
      return;
    }
    if (this.ctrl.key(e)) e.preventDefault();
  }

  private regenerate(): void {
    const custom = this.custom();
    this.input =
      custom ?? makeData(Math.min(this.size(), this.maxSize()), this.distribution(), this.seed());
    this.maxValue = Math.max(1, ...this.input);
    this.tracer = new SortTracer(this.input);
    this.ctrl.load(initialSortState(this.input), this.algorithm().run(this.tracer));
  }

  // Captions -------------------------------------------------------------------------------------

  private captionFor(e: Event | null): Caption {
    const s = this.ctrl.player.state;
    const value = (i: number, aux: boolean): number => (aux ? s.aux : s.values)[i];
    const named = (i: number, aux: boolean): string =>
      `${aux ? 'aux' : 'a'}[${i}] = ${value(i, aux)}`;
    if (!e) {
      return [
        { text: 'Press ' },
        { text: 'Play', colour: THEME.compare },
        { text: ' (Space) or step with ' },
        { text: '→', colour: THEME.compare },
      ];
    }
    if (this.ctrl.player.atEnd()) {
      return [
        { text: 'Sorted ✓', colour: THEME.sorted },
        {
          text: `  ${s.comparisons} comparisons, ${s.swaps} swaps, ${s.writes + s.auxWrites} writes`,
          colour: THEME.muted,
        },
      ];
    }
    switch (e.type) {
      case EventType.Compare: {
        const auxA = !!(e.flags & Operand.AUX_A);
        const auxB = !!(e.flags & Operand.AUX_B);
        const held = !!(e.flags & Operand.CONST_B);
        const left = value(e.a, auxA);
        const right = held ? e.old : value(e.b, auxB);
        const relation = e.value < 0 ? '<' : e.value > 0 ? '>' : '=';
        return [
          { text: 'Compare ' },
          { text: named(e.a, auxA), colour: THEME.compare },
          { text: ' with ' },
          { text: held ? `held value ${right}` : named(e.b, auxB), colour: THEME.compare },
          { text: '   →   ' },
          { text: `${left} ${relation} ${right}` },
        ];
      }
      case EventType.Swap:
        return [
          { text: 'Swap ' },
          { text: `a[${e.a}] = ${value(e.b, false)}`, colour: THEME.swap },
          { text: '  ↔  ' },
          { text: `a[${e.b}] = ${value(e.a, false)}`, colour: THEME.swap },
        ];
      case EventType.Set:
        if (e.b >= 0) {
          return [
            { text: 'Copy ' },
            { text: named(e.b, true), colour: THEME.compare },
            { text: '  →  ' },
            { text: `a[${e.a}]`, colour: THEME.write },
            { text: `  (was ${e.old})`, colour: THEME.muted },
          ];
        }
        return [
          { text: 'Write ' },
          { text: String(e.value), colour: THEME.write },
          { text: ` into a[${e.a}]` },
          { text: `  (was ${e.old})`, colour: THEME.muted },
        ];
      case EventType.AuxSet:
        if (e.b >= 0) {
          return [
            { text: 'Copy ' },
            { text: named(e.b, false), colour: THEME.compare },
            { text: '  →  ' },
            { text: `aux[${e.a}]`, colour: THEME.write },
          ];
        }
        return [
          { text: 'Copy ' },
          { text: String(e.value), colour: THEME.write },
          { text: ` into aux[${e.a}]` },
          { text: `  (was ${e.old})`, colour: THEME.muted },
        ];
      case EventType.CountSet:
        if (e.b >= 0) {
          return [
            { text: 'Count ' },
            { text: named(e.b, false), colour: THEME.compare },
            { text: '   →   ' },
            { text: `counts[${e.a}] = ${e.value}`, colour: THEME.write },
          ];
        }
        return [
          { text: `counts[${e.a}] = ` },
          { text: String(e.value), colour: THEME.write },
          { text: `  (was ${e.old})`, colour: THEME.muted },
        ];
      case EventType.MarkSorted:
        return [
          { text: named(e.a, false), colour: THEME.sorted },
          { text: ' is in its final place' },
        ];
      case EventType.Pivot:
        if (e.a < 0) return [{ text: 'No pivot / held value', colour: THEME.muted }];
        return [{ text: 'Pivot / held value: ' }, { text: named(e.a, false), colour: THEME.pivot }];
      case EventType.Range:
        if (e.a < 0) return [{ text: 'Back to the whole array' }];
        return [
          { text: 'Now working on ' },
          { text: `a[${e.a}..${e.b}]`, colour: THEME.bar },
          { text: `  (${e.b - e.a + 1} values)`, colour: THEME.muted },
        ];
      case EventType.Call:
      case EventType.Return:
        return this.ctrl.callCaption(e, s.frames.length);
      case EventType.Message:
        return [{ text: this.tracer.messages[e.a] ?? '' }];
      default:
        return [];
    }
  }

  /** Quiz questions: which values are compared or swapped next */
  private describe(e: Event): string {
    if (e.type === EventType.Compare) {
      const left = `${e.flags & Operand.AUX_A ? 'aux' : 'a'}[${e.a}]`;
      const right =
        e.flags & Operand.CONST_B
          ? 'the held value'
          : `${e.flags & Operand.AUX_B ? 'aux' : 'a'}[${e.b}]`;
      return `compare ${left} with ${right}`;
    }
    if (e.type === EventType.Swap)
      return `swap a[${Math.min(e.a, e.b)}] and a[${Math.max(e.a, e.b)}]`;
    return '';
  }
}
