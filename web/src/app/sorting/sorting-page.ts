import {
  ChangeDetectionStrategy,
  Component,
  OnDestroy,
  OnInit,
  computed,
  effect,
  signal,
  viewChild,
} from '@angular/core';
import { rangeOf } from '../core/call-stack';
import { Event, EventType, Operand } from '../core/event';
import { ALL_DISTRIBUTIONS, Distribution, Rng, distributionName, makeData } from '../core/random';
import { SortState, SortTracer, initialSortState, sortStateOps } from '../core/sort-state';
import { SORT_ALGORITHMS, SortAlgorithm, findSort } from '../core/sorts';
import { Scenario, scenarioCode } from '../core/scenario';
import { provideCommands } from '../shared/commands';
import { ExportPanel } from '../shared/export-panel';
import { PlaybackBar } from '../shared/playback-bar';
import { Caption, RunController, follow } from '../shared/run-controller';
import { CallStack, CaptionView, Pseudocode, Quiz, Section, Stats } from '../shared/run-panels';
import { SECTION_TAB } from '../shared/sections';
import { DrawFn, StageCanvas } from '../shared/stage-canvas';
import { ScenarioLoader, ScenarioPanel, scenarioFromAddress } from '../shared/scenario-panel';
import { HelpButton } from '../shared/tool-bar';
import { HELP_ICON } from '../shared/toolbar';
import { THEME } from '../shared/theme';
import { RaceBar } from '../shared/race-bar';
import { Settings, shareLink, startSettings, urlOptions } from '../shared/settings';
import { drawBars } from './bars-renderer';
import { BenchmarkModel, LIMIT_TEXT, MAX_SIZES } from './benchmark-model';
import {
  provideStatus,
  raceStatus,
  runStatus,
  statusInfo,
  valuesInput,
} from '../shared/status-bar';
import { MAX_RACERS, SortRaceModel } from './sort-race-model';
import { SOUND, SortSound } from './sound';
import { ALL_METRICS, metricName } from '../core/benchmark';
import { Swatch } from '../shared/swatch';

export type SortView = 'animation' | 'race' | 'benchmark';

const MAX_CUSTOM_VALUE = 999;

@Component({
  selector: 'app-sorting-page',
  // The tab of its sections' settings keys (section.sort.<id>)
  providers: [{ provide: SECTION_TAB, useValue: 'sort' }],
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [
    Swatch,
    PlaybackBar,
    HelpButton,
    CaptionView,
    Section,
    Stats,
    Pseudocode,
    CallStack,
    Quiz,
    StageCanvas,
    ExportPanel,
    ScenarioPanel,
    RaceBar,
  ],
  templateUrl: './sorting-page.html',
  host: {
    class: 'page-grid',
    '(window:keydown)': 'onKey($event)',
    '(window:pointerdown)': 'sound.unlock()',
  },
})
export class SortingPage implements OnInit, OnDestroy {
  protected readonly ctrl = new RunController<SortState>(sortStateOps);
  protected readonly helpIcon = HELP_ICON;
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
  protected readonly view = signal<SortView>('animation');
  /** What loading ?scenario= said */
  protected readonly scenarioNotice = signal('');
  protected readonly stage = viewChild<StageCanvas>('stage');
  protected readonly raceStage = viewChild<StageCanvas>('raceStage');
  protected readonly benchStage = viewChild<StageCanvas>('benchStage');
  protected readonly soundOn = signal(false);
  protected readonly volume = signal<number>(SOUND.defaultVolume);
  protected readonly sound = new SortSound();
  private readonly stopSound: () => void;
  protected readonly raceModel = new SortRaceModel();
  protected readonly bench = new BenchmarkModel();
  protected readonly maxRacers = MAX_RACERS;
  protected readonly maxSizes = MAX_SIZES;
  protected readonly limitText = LIMIT_TEXT;
  protected readonly metrics = ALL_METRICS.map((m) => ({ value: m, name: metricName(m) }));

  private tracer = new SortTracer([]);
  private input: number[] = [];
  private maxValue = 1;
  private readonly started = performance.now();

  protected readonly maxSize = computed(() =>
    this.view() === 'race' ? this.raceModel.maxSize() : (this.algorithm().maxSize ?? 300),
  );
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
    this.loadSettings();
    effect(() => this.saveSettings());
    effect(() => {
      this.sound.enabled = this.soundOn();
      this.sound.volume = this.volume();
    });
    // A tone per compare and write as the animation plays (the frame loop runs in that view only)
    this.stopSound = this.ctrl.onFrame(() => this.sound.frame(this.ctrl.player, this.ctrl.runId()));
  }

  /** The status bar: the race or the benchmark when shown, else the run */
  private readonly stopStatus = provideStatus(() => {
    const view = this.view();
    const values = valuesInput(this.input.length);
    if (view === 'race') return raceStatus(this.raceModel.ctrl, 'Sorting', values);
    if (view === 'benchmark') {
      const bench = this.bench;
      return statusInfo({
        state: bench.running()
          ? 'benchmark'
          : bench.finished() && bench.benchmark.series.length > 0
            ? 'finished'
            : bench.progress() > 0
              ? 'paused'
              : 'ready',
        tab: 'Sorting',
        steps: false,
        progress: bench.progress(),
        algorithm: `Benchmark of ${bench.selected().length} sorts`,
        input: `n = 8 .. ${bench.maxSize()}`,
      });
    }
    return runStatus(this.ctrl, 'Sorting', this.algorithm().name, values);
  });

  ngOnInit(): void {
    const view = this.view();
    this.view.set('animation');
    this.regenerate();
    this.ctrl.start();
    if (view !== 'animation') this.setView(view);
    // ?step=N: open at that step (or operation, in a race)
    const step = Number(urlOptions().get('step'));
    if (step > 0) {
      if (view === 'race') this.raceModel.ctrl.seek(step);
      else if (view === 'animation') this.ctrl.seek(step);
    }
    // ?scenario=CODE: its numbers, algorithm and step (the animation view)
    this.scenarioNotice.set(scenarioFromAddress('sorting', this.loadScenario));
    this.stopCommands = provideCommands({
      tab: 'sort',
      view: () => this.view(),
      setView: (view) => this.setView(view),
      select: (id) => this.selectAlgorithm(id),
      link: this.link,
    });
  }

  // Settings (the same keys as the desktop app) and the address options ----------------------------

  private loadSettings(): void {
    const s = startSettings({
      algorithm: 'sort.algorithm',
      size: 'sort.size',
      order: 'sort.order',
      seed: 'sort.seed',
      view: 'sort.view',
      numbers: 'sort.typed_numbers',
      speed: 'sort.speed',
    });
    const algorithm = findSort(s.getString('sort.algorithm', 'merge'));
    if (algorithm) this.algorithm.set(algorithm);
    this.size.set(s.getInt('sort.size', 30, 2, 2000));
    this.distribution.set(
      ALL_DISTRIBUTIONS[s.getInt('sort.order', 0, 0, ALL_DISTRIBUTIONS.length - 1)],
    );
    this.seed.set(s.getInt('sort.seed', 1, 0, 999_999_999));
    this.showNumbers.set(s.getBool('sort.show_numbers', true));
    this.soundOn.set(s.getBool('sort.sound', false));
    this.volume.set(s.getInt('sort.volume', SOUND.defaultVolume, 0, 100));
    this.ctrl.setSpeed(s.getDouble('sort.speed', 4, 0.5, 20_000));
    const typed = s.getString('sort.typed_numbers', '');
    if (typed) this.useCustom(typed, false);
    const view = s.getString('sort.view', 'animation');
    this.view.set(view === 'race' || view === 'benchmark' ? view : 'animation');
    const racers = s
      .getString('race.algorithms', '')
      .split(',')
      .filter((id) => findSort(id));
    if (racers.length) this.raceModel.chosen.set(racers.slice(0, MAX_RACERS));
    this.raceModel.ctrl.setSpeed(s.getDouble('race.speed', 12, 0.5, 20_000));
    const measured = s
      .getString('benchmark.algorithms', '')
      .split(',')
      .filter((id) => findSort(id));
    if (s.get('benchmark.algorithms') !== undefined) this.bench.selected.set(measured);
    this.bench.metric.set(s.getInt('benchmark.metric', 0, 0, ALL_METRICS.length - 1));
    this.bench.order.set(
      ALL_DISTRIBUTIONS[s.getInt('benchmark.order', 0, 0, ALL_DISTRIBUTIONS.length - 1)],
    );
    const maxN = s.getInt('benchmark.max_n', 1024, 8, 4096);
    this.bench.maxSize.set(MAX_SIZES.includes(maxN) ? maxN : 1024);
  }

  private saveSettings(): void {
    const s = Settings.shared;
    s.set('app.tab', 0);
    s.set('sort.algorithm', this.algorithm().id);
    s.set('sort.size', this.size());
    s.set('sort.order', ALL_DISTRIBUTIONS.indexOf(this.distribution()));
    s.set('sort.seed', this.seed());
    s.set('sort.show_numbers', this.showNumbers());
    s.set('sort.sound', this.soundOn());
    s.set('sort.volume', this.volume());
    s.set('sort.speed', Math.round(this.ctrl.speed() * 100) / 100);
    s.set('sort.typed_numbers', this.custom()?.join(' ') ?? '');
    s.set('sort.view', this.view());
    s.set('race.algorithms', this.raceModel.chosen().join(','));
    s.set('race.speed', Math.round(this.raceModel.ctrl.speed() * 100) / 100);
    s.set('benchmark.algorithms', this.bench.selected().join(','));
    s.set('benchmark.metric', this.bench.metric());
    s.set('benchmark.order', ALL_DISTRIBUTIONS.indexOf(this.bench.order()));
    s.set('benchmark.max_n', this.bench.maxSize());
  }

  /** An address that opens this tab as it is now (the desktop app's command line, as a link) */
  protected link = (): string => {
    const options: Record<string, string | number> = {
      view: this.view(),
      algorithm: this.algorithm().id,
    };
    const custom = this.custom();
    if (custom) options['numbers'] = custom.join(' ');
    else {
      options['size'] = this.shownSize();
      options['order'] = ALL_DISTRIBUTIONS.indexOf(this.distribution());
      options['seed'] = this.seed();
    }
    if (this.view() === 'benchmark') {
      options['benchmark.algorithms'] = this.bench.selected().join(',');
      options['benchmark.metric'] = this.bench.metric();
      options['benchmark.order'] = ALL_DISTRIBUTIONS.indexOf(this.bench.order());
      options['benchmark.max_n'] = this.bench.maxSize();
    } else if (this.view() === 'race') {
      options['race.algorithms'] = this.raceModel.chosen().join(',');
      if (this.raceModel.race.tick > 0) options['step'] = this.raceModel.race.tick;
    } else if (this.view() === 'animation') {
      if (this.ctrl.player.cursor > 0) options['step'] = this.ctrl.player.cursor;
      options['scenario'] = scenarioCode(this.scenario()!);
    }
    return shareLink('sorting', options);
  };

  /** The animation's input (the step: in the animation view only), as the desktop app saves it */
  protected scenario = (): Scenario | null => ({
    algorithm: this.algorithm().id,
    step: this.view() === 'animation' ? this.ctrl.player.cursor : 0,
    input: { tab: 'sorting', values: [...this.input], showNumbers: this.showNumbers() },
  });

  /** The values become typed numbers; the animation view opens (as in the desktop app) */
  protected loadScenario: ScenarioLoader = (scenario, notes) => {
    const input = scenario.input;
    if (input.tab !== 'sorting') return 'Not a sorting scenario.';
    const algorithm = findSort(scenario.algorithm);
    if (algorithm) this.algorithm.set(algorithm);
    else if (scenario.algorithm)
      notes.push(`Unknown algorithm "${scenario.algorithm}": kept ${this.algorithm().name}.`);
    this.setView('animation');
    const max = this.algorithm().maxSize ?? 300;
    if (input.values.length > max)
      notes.push(`${this.algorithm().name} uses the first ${max} numbers.`);
    this.custom.set(input.values.slice(0, max));
    this.customError.set('');
    this.showNumbers.set(input.showNumbers);
    this.regenerate();
    this.ctrl.seek(scenario.step);
    return '';
  };

  /** What the search palette asks of this tab */
  private stopCommands?: () => void;

  ngOnDestroy(): void {
    this.stopStatus();
    this.stopCommands?.();
    this.stopSound();
    this.sound.close();
    this.ctrl.stop();
    this.raceModel.ctrl.stop();
    this.bench.loop.stop();
  }

  protected readonly raceDraw: DrawFn = (ctx, w, h) => this.raceModel.draw(ctx, w, h);
  protected readonly benchDraw: DrawFn = (ctx, w, h) =>
    this.bench.chart.draw(
      ctx,
      w,
      h,
      this.bench.benchmark,
      this.bench.metric(),
      this.algorithm().id,
      this.bench.hover,
    );

  /** Animation, race or benchmark: only the shown one runs its frame loop */
  protected setView(view: SortView): void {
    if (view === this.view()) return;
    this.ctrl.player.pause();
    this.raceModel.ctrl.stop();
    this.bench.loop.stop();
    this.ctrl.stop();
    this.view.set(view);
    this.regenerate();
    if (view === 'animation') this.ctrl.start();
    if (view === 'race') this.raceModel.ctrl.start();
    if (view === 'benchmark') this.bench.loop.start();
  }

  /** The checkbox is a user gesture: the browser lets audio start now */
  protected toggleSound(on: boolean): void {
    this.soundOn.set(on);
    this.sound.enabled = on;
    this.sound.unlock();
  }

  protected toggleRacer(id: string, on: boolean): void {
    this.raceModel.toggle(id, on);
    this.regenerate();
  }

  protected chartHover(e: PointerEvent | null): void {
    if (!e) {
      this.bench.hover = null;
      return;
    }
    const rect = (e.currentTarget as HTMLElement).getBoundingClientRect();
    const x = e.clientX - rect.left;
    const y = e.clientY - rect.top;
    this.bench.hover = { x, y, size: this.bench.chart.sizeAt(x, y) };
  }

  protected setBenchOption(apply: () => void): void {
    apply();
    this.bench.start();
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

  protected useCustom(text: string, regenerate = true): void {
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
    if (regenerate) this.regenerate();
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
    this.sound.unlock();
    if (this.view() === 'benchmark') {
      if (e.key === ' ') {
        this.bench.toggleRunning();
        e.preventDefault();
      } else if ((e.key === 'r' || e.key === 'R') && !e.ctrlKey && !e.metaKey) {
        this.bench.start();
      }
      return;
    }
    if ((e.key === 'r' || e.key === 'R') && !e.ctrlKey && !e.metaKey) {
      this.newRandom();
      e.preventDefault();
      return;
    }
    const used = this.view() === 'race' ? this.raceModel.ctrl.key(e) : this.ctrl.key(e);
    if (used) e.preventDefault();
  }

  private regenerate(): void {
    const custom = this.custom();
    this.input =
      custom ?? makeData(Math.min(this.size(), this.maxSize()), this.distribution(), this.seed());
    this.maxValue = Math.max(1, ...this.input);
    if (this.view() === 'race') {
      this.raceModel.start(this.input);
      return;
    }
    this.tracer = new SortTracer(this.input);
    this.ctrl.load(initialSortState(this.input), this.algorithm().run(this.tracer));
    this.sound.reset(this.input, this.ctrl.player.cursor, this.ctrl.runId());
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
