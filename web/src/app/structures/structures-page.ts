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
import { Event, EventType } from '../core/event';
import { Rng } from '../core/random';
import {
  StructOpKind,
  StructureState,
  StructureTracer,
  TOMBSTONE,
  initialStructureState,
  liveNodes,
  structureStateOps,
} from '../core/structure-state';
import {
  DATA_STRUCTURES,
  DataStructure,
  MAX_SIZE,
  MIN_SIZE,
  Operation,
  StructureKind,
  findDataStructure,
  operationText,
  operationsText,
  parseOperations,
  randomOperations,
} from '../core/structures';
import { Scenario, checkOperations, scenarioCode } from '../core/scenario';
import { provideCommands } from '../shared/commands';
import { ExportPanel } from '../shared/export-panel';
import { PlaybackBar } from '../shared/playback-bar';
import { Caption, RunController, follow } from '../shared/run-controller';
import { CaptionView, Pseudocode, Quiz, Section, Stats } from '../shared/run-panels';
import { SECTION_TAB } from '../shared/sections';
import { Settings, shareLink, startSettings, urlOptions } from '../shared/settings';
import { operationsInput, provideStatus, runStatus } from '../shared/status-bar';
import { DrawFn, StageCanvas } from '../shared/stage-canvas';
import { ScenarioLoader, ScenarioPanel, scenarioFromAddress } from '../shared/scenario-panel';
import { HelpButton } from '../shared/tool-bar';
import { HELP_ICON } from '../shared/toolbar';
import { THEME, easeInOut } from '../shared/theme';
import { currentOperation, structureCaption, structureDescribe } from './structure-captions';
import { StructuresRenderer } from './structures-renderer';
import { Swatch } from '../shared/swatch';

const MAX_SEED = 999_999;

/** The next seed of "New random operations", as the desktop app's */
function nextSeed(seed: number): number {
  return new Rng(BigInt(seed) * 7919n + 1n).uniform(1, MAX_SEED);
}

function hint(kind: StructureKind): string {
  switch (kind) {
    case StructureKind.Heap:
      return 'e.g. build 9 4 7 1, insert 3, extract';
    case StructureKind.UnionFind:
      return 'e.g. union 1 2, union 3 4, find 2';
    default:
      return 'e.g. insert 50 30 70, delete 30, find 70';
  }
}

/**
 * The data structures tab: a binary heap, search trees (plain, AVL, red-black), hash tables
 * (chaining, linear probing) and union-find run a list of operations step by step. The list comes
 * from a seed or is typed by the user. The same as the desktop app's (src/gui/structures_mode.cpp).
 */
@Component({
  selector: 'app-structures-page',
  // The tab of its sections' settings keys (section.structures.<id>)
  providers: [{ provide: SECTION_TAB, useValue: 'structures' }],
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [
    Swatch,
    PlaybackBar,
    HelpButton,
    CaptionView,
    Section,
    Stats,
    Pseudocode,
    Quiz,
    StageCanvas,
    ExportPanel,
    ScenarioPanel,
  ],
  templateUrl: './structures-page.html',
  styles: `
    /* A card with rows, as the desktop app's operation list */
    .op-list {
      max-height: 230px;
      overflow-y: auto;
      background: var(--panel-2);
      border: var(--border-width) solid var(--border);
      border-radius: var(--radius-card);
      padding: var(--space-1);
      font-variant-numeric: tabular-nums;
    }
    .op-list button {
      display: block;
      width: 100%;
      min-height: 0;
      text-align: left;
      border: 0;
      border-radius: var(--radius-chip);
      background: none;
      padding: calc(var(--space-1) / 2) var(--space-2);
      color: var(--text);
      cursor: pointer;
    }
    .op-list button:hover:not(:disabled) {
      background: color-mix(in srgb, var(--text) 6%, transparent);
    }
    .op-list button.done {
      color: var(--muted);
    }
    .op-list button.current,
    .op-list button.current:hover:not(:disabled) {
      background: color-mix(in srgb, var(--accent) 22%, transparent);
      color: var(--text);
    }
    .op-list .number {
      display: inline-block;
      width: 28px;
      color: var(--muted);
    }
  `,
  host: { class: 'page-grid', '(window:keydown)': 'onKey($event)' },
})
export class StructuresPage implements OnInit, OnDestroy {
  protected readonly ctrl = new RunController<StructureState>(structureStateOps);
  protected readonly helpIcon = HELP_ICON;
  protected readonly structures = DATA_STRUCTURES;
  protected readonly families = [...new Set(DATA_STRUCTURES.map((s) => s.family))];
  protected readonly minSize = MIN_SIZE;
  protected readonly maxSize = MAX_SIZE;
  protected readonly Kind = StructureKind;

  protected readonly structure = signal<DataStructure>(findDataStructure('avl')!);
  protected readonly size = signal(12);
  protected readonly seed = signal(7);
  /** Typed operations are running (not the random list) */
  protected readonly typed = signal(false);
  /** The text in the box, and the typed operations running now (the box may hold newer text) */
  protected readonly typedText = signal('');
  private appliedText = '';
  protected readonly typedMessage = signal('');
  protected readonly typedError = signal(false);
  protected readonly operations = signal<readonly Operation[]>([]);
  /** What loading ?scenario= said */
  protected readonly scenarioNotice = signal('');

  protected readonly stage = viewChild<StageCanvas>('canvas');
  private readonly renderer = new StructuresRenderer();
  private tracer = new StructureTracer();

  protected readonly kind = computed(() => this.structure().kind);
  protected readonly hint = computed(() => hint(this.kind()));
  protected readonly caption = follow(this.ctrl, () => this.captionFor(this.ctrl.player.current()));
  protected readonly currentLine = follow(this.ctrl, () => this.ctrl.player.current()?.line ?? -1);
  protected readonly current = follow(this.ctrl, () =>
    currentOperation(this.ctrl.player.state, this.kind()),
  );
  protected readonly operationRows = computed(() =>
    this.operations().map((op, i) => ({ index: i, text: operationText(op, this.kind()) })),
  );
  protected readonly typedCount = computed(
    () => this.operations().filter((op) => op.kind !== StructOpKind.Create).length,
  );
  protected readonly properties = computed((): [string, string][] => [
    ['time', this.structure().time],
    ['memory', this.structure().space],
  ]);
  protected readonly counters = follow(this.ctrl, (): [string, string][] => {
    const s = this.ctrl.player.state;
    const kind = this.kind();
    const items: [string, string][] = [
      ['operation', `${Math.max(0, this.current() + 1)} / ${this.operations().length}`],
      ['comparisons', String(s.comparisons)],
      ['writes', String(s.writes)],
    ];
    const m = s.arrays[0].length;
    switch (kind) {
      case StructureKind.Heap:
        items.push(['keys', String(m)]);
        break;
      case StructureKind.Avl:
      case StructureKind.RedBlack:
        items.push(['rotations', String(s.rotations)]);
        items.push(['keys', String(liveNodes(s))]);
        break;
      case StructureKind.SearchTree:
        items.push(['keys', String(liveNodes(s))]);
        break;
      case StructureKind.HashChaining: {
        const n = liveNodes(s);
        items.push(['load factor', `${n}/${m} = ${(n / Math.max(1, m)).toFixed(2)}`]);
        break;
      }
      case StructureKind.HashProbing: {
        const keys = s.arrays[0].filter((v) => v >= 0).length;
        const tombstones = s.arrays[0].filter((v) => v === TOMBSTONE).length;
        items.push(['load factor', `${keys}/${m} = ${(keys / Math.max(1, m)).toFixed(2)}`]);
        items.push(['tombstones', String(tombstones)]);
        break;
      }
      case StructureKind.UnionFind:
        items.push(['sets', String(s.arrays[0].filter((p, i) => p === i).length)]);
        break;
    }
    items.push(['step', `${this.ctrl.player.cursor} / ${this.ctrl.player.recorded}`]);
    return items;
  });

  protected readonly drawFn: DrawFn = (ctx, w, h) => {
    const player = this.ctrl.player;
    const current = player.current();
    const progress = this.ctrl.lastStepForward ? this.ctrl.stepProgress() : 1;
    let before: StructureState | null = null;
    if (current && progress < 1) {
      before = structureStateOps.clone(player.state);
      structureStateOps.undo(before, current);
    }
    this.renderer.draw(ctx, w, h, {
      state: player.state,
      before,
      t: before ? easeInOut(progress) : 1,
      current,
      kind: this.kind(),
    });
  };

  constructor() {
    this.ctrl.describe = (e) => structureDescribe(e, this.ctrl.player.state, this.kind());
    this.ctrl.pseudocode = () => this.structure().pseudocode;
    this.ctrl.setSpeed(3);
    effect(() => this.saveSettings());
  }

  ngOnInit(): void {
    this.loadSettings();
    this.ctrl.start();
    // ?step=N: open at that step
    const step = Number(urlOptions().get('step'));
    if (step > 0) this.ctrl.seek(step);
    // ?scenario=CODE: its structure, operations and step
    this.scenarioNotice.set(scenarioFromAddress('structures', this.loadScenario));
    this.stopCommands = provideCommands({
      tab: 'structures',
      view: () => 'animation',
      select: (id) => this.selectStructure(id),
      link: this.link,
    });
  }

  /** The status bar: the run of the operations */
  private readonly stopStatus = provideStatus(() =>
    runStatus(
      this.ctrl,
      'Data structures',
      this.structure().name,
      operationsInput(this.operations().length),
    ),
  );

  /** What the search palette asks of this tab */
  private stopCommands?: () => void;

  ngOnDestroy(): void {
    this.stopStatus();
    this.stopCommands?.();
    this.ctrl.stop();
  }

  // Settings (the same keys as the desktop app) and the address options ----------------------------

  private loadSettings(): void {
    const s = startSettings({
      algorithm: 'structures.algorithm',
      size: 'structures.size',
      seed: 'structures.seed',
      ops: 'structures.typed',
      speed: 'structures.speed',
    });
    this.size.set(s.getInt('structures.size', 12, MIN_SIZE, MAX_SIZE));
    this.seed.set(s.getInt('structures.seed', 7, 1, MAX_SEED));
    this.typedText.set(s.getString('structures.typed', ''));
    this.ctrl.setSpeed(s.getDouble('structures.speed', 3, 0.5, 20_000));
    const structure = findDataStructure(s.getString('structures.algorithm', 'avl'));
    if (structure) this.structure.set(structure);
    // ops=... in the address runs those operations
    const useTyped = urlOptions().has('ops') || s.getBool('structures.use_typed', false);
    if (!useTyped || !this.applyTyped(this.typedText())) {
      this.typedMessage.set('');
      this.regenerate();
    }
  }

  private saveSettings(): void {
    const s = Settings.shared;
    s.set('app.tab', 3);
    s.set('structures.algorithm', this.structure().id);
    s.set('structures.size', this.size());
    s.set('structures.seed', this.seed());
    this.operations(); // saved again whenever typed operations are applied
    s.set('structures.typed', this.typed() ? this.appliedText : this.typedText());
    s.set('structures.use_typed', this.typed());
    s.set('structures.speed', Math.round(this.ctrl.speed() * 100) / 100);
  }

  /** An address that opens this tab with the same operations and step */
  protected link = (): string => {
    const options: Record<string, string | number | boolean> = {
      algorithm: this.structure().id,
    };
    if (this.typed()) options['ops'] = this.appliedText;
    else {
      options['size'] = this.size();
      options['seed'] = this.seed();
    }
    if (this.ctrl.player.cursor > 0) options['step'] = this.ctrl.player.cursor;
    options['scenario'] = scenarioCode(this.scenario()!);
    return shareLink('structures', options);
  };

  protected scenario = (): Scenario | null => ({
    algorithm: this.structure().id,
    step: this.ctrl.player.cursor,
    input: { tab: 'structures', operations: [...this.operations()] },
  });

  /** The operations run as typed operations (the text box shows them) */
  protected loadScenario: ScenarioLoader = (scenario, notes) => {
    const input = scenario.input;
    if (input.tab !== 'structures') return 'Not a data structures scenario.';
    const found = findDataStructure(scenario.algorithm);
    const structure = found ?? this.structure();
    const operations = input.operations.map((op) => ({ ...op, keys: [...op.keys] }));
    const error = checkOperations(operations, structure.kind);
    if (error) return error;
    if (!found && scenario.algorithm)
      notes.push(`Unknown structure "${scenario.algorithm}": kept ${structure.name}.`);
    this.structure.set(structure);
    this.appliedText = operationsText(operations, structure.kind);
    this.typedText.set(this.appliedText);
    this.typed.set(true);
    this.typedError.set(false);
    this.typedMessage.set('');
    this.operations.set(operations);
    this.restartRun();
    this.ctrl.seek(scenario.step);
    return '';
  };

  protected stepLog = (): string =>
    this.ctrl.stepLog(this.structure().name, () => this.captionFor(this.ctrl.player.current()));

  // Runs -------------------------------------------------------------------------------------------

  protected selectStructure(id: string): void {
    const found = findDataStructure(id);
    if (!found) return;
    this.structure.set(found);
    // Typed operations stay when they suit the new structure
    if (this.typed() && this.applyTyped(this.appliedText)) return;
    this.typed.set(false);
    this.typedMessage.set('');
    this.regenerate();
  }

  protected setSize(size: number): void {
    this.size.set(Math.min(MAX_SIZE, Math.max(MIN_SIZE, Math.round(size) || MIN_SIZE)));
    this.regenerate();
  }

  protected setSeed(seed: number): void {
    this.seed.set(Math.min(MAX_SEED, Math.max(1, Math.round(seed) || 1)));
    this.regenerate();
  }

  protected newRandom(): void {
    this.typed.set(false);
    this.typedMessage.set('');
    this.seed.set(nextSeed(this.seed()));
    this.regenerate();
  }

  protected backToRandom(): void {
    this.typed.set(false);
    this.typedMessage.set('');
    this.regenerate();
  }

  /** Runs typed operations; false (with a message, the old list kept) when nothing usable was typed */
  protected applyTyped(text: string): boolean {
    this.typedText.set(text);
    const parsed = parseOperations(text, this.kind());
    this.typedError.set(parsed.error !== '');
    this.typedMessage.set(parsed.error || parsed.note);
    if (parsed.error) return false;
    this.typed.set(true);
    this.appliedText = text;
    this.operations.set(parsed.operations);
    this.restartRun();
    return true;
  }

  private regenerate(): void {
    if (!this.typed()) {
      this.operations.set(randomOperations(this.kind(), this.size(), this.seed()));
    }
    this.restartRun();
  }

  private restartRun(): void {
    this.tracer = new StructureTracer();
    this.ctrl.load(
      initialStructureState(),
      this.structure().run(this.tracer, [...this.operations()]),
    );
  }

  /** Goes to the start of operation k of the list (the step after its StructOp event) */
  protected seekOperation(k: number): void {
    const hash =
      this.kind() === StructureKind.HashChaining || this.kind() === StructureKind.HashProbing;
    const wanted = k + (hash ? 1 : 0); // the hash tables' own Create comes first
    const player = this.ctrl.player;
    let seen = 0;
    let from = 0;
    for (;;) {
      for (let i = from; i < player.recorded; i++) {
        if (player.eventAt(i).type === EventType.StructOp && seen++ === wanted) {
          player.pause();
          this.ctrl.seek(i + 1);
          return;
        }
      }
      from = player.recorded;
      if (player.finished || player.prefetch(4096) === 0) return;
    }
  }

  private captionFor(e: Event | null): Caption {
    return structureCaption(e, {
      state: this.ctrl.player.state,
      kind: this.kind(),
      operations: this.operations(),
      messages: this.tracer.messages,
      atEnd: this.ctrl.player.atEnd(),
    });
  }

  protected onKey(e: KeyboardEvent): void {
    const target = e.target as HTMLElement;
    if (target.tagName === 'INPUT' || target.tagName === 'SELECT' || target.tagName === 'TEXTAREA')
      return;
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    if ((e.key === 'r' || e.key === 'R') && !this.ctrl.player.waitingAtGate()) {
      this.newRandom();
      return;
    }
    if (this.ctrl.key(e)) e.preventDefault();
  }

  protected readonly theme = THEME;
}
