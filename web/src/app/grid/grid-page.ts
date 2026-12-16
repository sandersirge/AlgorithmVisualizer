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
import {
  GraphState,
  GraphTracer,
  INF_DISTANCE,
  NodeMark,
  graphStateOps,
  initialGraphState,
} from '../core/graph-state';
import { ALL_MAZES, Grid, MazeKind, generateMaze, mazeName } from '../core/grid';
import { Optimality, PATH_ALGORITHMS, PathAlgorithm, findPath } from '../core/paths';
import { Rng } from '../core/random';
import { CellChange, CostChange, SearchProblem } from '../core/search-space';
import { ExportPanel } from '../shared/export-panel';
import { PlaybackBar } from '../shared/playback-bar';
import { Caption, RunController, follow } from '../shared/run-controller';
import { CallStack, CaptionView, Pseudocode, Quiz, Section, Stats } from '../shared/run-panels';
import { DrawFn, StageCanvas } from '../shared/stage-canvas';
import { THEME } from '../shared/theme';
import { RaceBar } from '../shared/race-bar';
import { Settings, shareLink, startSettings, urlOptions } from '../shared/settings';
import { GridRaceModel, MAX_RACERS } from './grid-race-model';
import { GridRenderer, cellAt, gridLayout } from './grid-renderer';

type Tool = 'wall' | 'erase' | 'weight' | 'start' | 'goal';
type Drag = 'none' | 'paint' | 'erase' | 'weight' | 'start' | 'goal';

/** While painting, the run restarts at most this often (ms), and once more when the mouse is released */
const RESTART_INTERVAL = 100;
const MAX_UNDO = 100;

@Component({
  selector: 'app-grid-page',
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
    RaceBar,
  ],
  templateUrl: './grid-page.html',
  host: { class: 'page-grid', '(window:keydown)': 'onKey($event)' },
})
export class GridPage implements OnInit, OnDestroy {
  protected readonly ctrl = new RunController<GraphState>(graphStateOps);
  protected readonly algorithms = PATH_ALGORITHMS;
  protected readonly families = [...new Set(PATH_ALGORITHMS.map((a) => a.family))];
  protected readonly mazes = ALL_MAZES.map((k) => ({ kind: k, name: mazeName(k) }));
  protected readonly tools: { id: Tool; label: string; key: string }[] = [
    { id: 'wall', label: 'Wall', key: 'W' },
    { id: 'erase', label: 'Erase', key: 'E' },
    { id: 'weight', label: 'Weight', key: 'H' },
    { id: 'start', label: 'Start', key: 'S' },
    { id: 'goal', label: 'Goal', key: 'G' },
  ];

  protected readonly algorithm = signal<PathAlgorithm>(findPath('astar')!);
  protected readonly columns = signal(41);
  protected readonly rows = signal(27);
  protected readonly diagonal = signal(true);
  protected readonly tool = signal<Tool>('wall');
  protected readonly brushWeight = signal(5);
  protected readonly maze = signal(MazeKind.RecursiveBacktracker);
  protected readonly seed = signal(1);
  protected readonly showNumbers = signal(true);
  protected readonly showTree = signal(true);
  protected readonly hoveredFrame = signal(-1);
  protected readonly canUndo = signal(false);
  protected readonly canRedo = signal(false);
  protected readonly hoverText = signal('');
  protected readonly view = signal<'animation' | 'race'>('animation');
  protected readonly raceModel = new GridRaceModel();
  protected readonly maxRacers = MAX_RACERS;
  protected readonly raceDraw: DrawFn = (ctx, w, h) => this.raceModel.draw(ctx, w, h);
  protected readonly raceStage = viewChild<StageCanvas>('raceStage');

  private grid = new Grid(41, 27);
  private runGrid = this.grid.clone();
  /**
   * Dynamic runs (LPA*, D* Lite): the cost changes painted while the run played, by step, and the
   * run's own grid they are applied to (runGrid stays the grid the run started on). See repairRun().
   */
  private changes: CostChange[] = [];
  private dynamicGrid: Grid | null = null;
  private runAlgorithm: PathAlgorithm | null = null;
  private tracer = new GraphTracer(this.grid.nodeCount());
  private readonly renderer = new GridRenderer();
  protected readonly stage = viewChild<StageCanvas>('stage');
  private drag: Drag = 'none';
  private lastCell = -1;
  private lastRestart = 0;
  private pendingRestart = false;
  private hoverCell = -1;
  private undoStack: Grid[] = [];
  private redoStack: Grid[] = [];

  protected readonly unit = computed(() => this.algorithm().stepUnit ?? '');
  protected readonly caption = follow(this.ctrl, () => this.captionFor(this.ctrl.player.current()));
  protected readonly currentLine = follow(this.ctrl, () => this.ctrl.player.current()?.line ?? -1);
  protected readonly callRows = follow(this.ctrl, () =>
    this.ctrl.player.state.frames.map((f) => this.ctrl.callText(f)),
  );
  protected readonly counters = follow(this.ctrl, (): [string, string][] => {
    const s = this.ctrl.player.state;
    const items: [string, string][] = [
      ['visited', String(s.visited)],
      ['reached', String(s.reached)],
    ];
    if (this.algorithm().dynamic) {
      const at = this.ctrl.player.cursor;
      items.push(['cost changes', String(this.changes.filter((c) => c.at <= at).length)]);
    }
    if (this.ctrl.player.atEnd() && this.tracer.path.length > 0) {
      items.push([
        this.algorithm().walks ? 'moves' : 'path steps',
        String(this.tracer.path.length - 1),
      ]);
      items.push(['path cost', (this.pathCost() / 10).toFixed(1)]);
    }
    return items;
  });
  protected readonly properties = computed((): [string, string][] => {
    const a = this.algorithm();
    const finds =
      a.optimality === Optimality.Cost
        ? 'cheapest'
        : a.optimality === Optimality.Hops
          ? 'fewest steps'
          : 'any path';
    return [
      ['time', a.time],
      ['memory', a.space],
      ['finds', finds],
      ['heuristic', a.usesHeuristic ? 'yes' : 'no'],
      ['weights', a.ignoresWeights ? 'ignored' : 'counted'],
    ];
  });

  protected readonly drawFn: DrawFn = (ctx, w, h) => {
    const player = this.ctrl.player;
    const a = this.algorithm();
    this.renderer.draw(ctx, w, h, {
      grid: this.shownGrid(),
      state: player.state,
      current: player.current(),
      path: this.tracer.path,
      atEnd: player.atEnd(),
      runId: this.ctrl.runId(),
      showNumbers: this.showNumbers(),
      showTree: this.showTree(),
      format: (d) => this.formatDistance(d),
      hoverCell: this.hoverCell,
      callCells: player.state.frames.map((f) => f.args[0]),
      hoveredCall: this.hoveredFrame(),
      dynamic: !!a.dynamic,
      agent: !!a.walks,
    });
    if (this.pendingRestart && performance.now() - this.lastRestart > RESTART_INTERVAL)
      this.gridChanged();
  };

  constructor() {
    this.ctrl.describe = (e) => this.describe(e);
    this.ctrl.pseudocode = () => this.algorithm().pseudocode;
    this.ctrl.callSignatures = () => this.algorithm().calls ?? [];
    this.ctrl.nodeName = (c) => this.cellName(c);
    this.ctrl.setSpeed(20);
    effect(() => this.saveSettings());
  }

  ngOnInit(): void {
    const view = this.loadSettings();
    this.restartRun();
    this.ctrl.start();
    if (view === 'race') this.setView('race');
    // ?step=N: open at that step (or operation, in a race)
    const step = Number(urlOptions().get('step'));
    if (step > 0) {
      if (view === 'race') this.raceModel.ctrl.seek(step);
      else this.ctrl.seek(step);
    }
  }

  // Settings (the same keys as the desktop app) and the address options ----------------------------

  /** Returns the view to open */
  private loadSettings(): 'animation' | 'race' {
    const s = startSettings({
      algorithm: 'grid.algorithm',
      columns: 'grid.columns',
      rows: 'grid.rows',
      preset: 'grid.maze',
      maze: 'grid.maze',
      seed: 'grid.seed',
      diagonal: 'grid.diagonal',
      view: 'grid.view',
      speed: 'grid.speed',
    });
    const algorithm = findPath(s.getString('grid.algorithm', 'astar'));
    if (algorithm) this.algorithm.set(algorithm);
    this.columns.set(s.getInt('grid.columns', 41, 5, 200));
    this.rows.set(s.getInt('grid.rows', 27, 5, 150));
    this.grid = new Grid(this.columns(), this.rows());
    this.diagonal.set(s.getBool('grid.diagonal', true));
    this.grid.diagonal = this.diagonal();
    this.brushWeight.set(s.getInt('grid.brush_weight', 5, 1, 9));
    this.showNumbers.set(s.getBool('grid.show_numbers', true));
    this.showTree.set(s.getBool('grid.show_parents', true));
    this.ctrl.setSpeed(s.getDouble('grid.speed', 20, 0.5, 20_000));
    if (s.get('grid.maze') !== undefined) {
      this.maze.set(ALL_MAZES[s.getInt('grid.maze', 0, 0, ALL_MAZES.length - 1)]);
      this.seed.set(s.getInt('grid.seed', 1, 0, 999_999_999));
      generateMaze(this.grid, this.maze(), this.seed());
    } else {
      // The first visit: weights to show off the costs
      this.maze.set(MazeKind.RandomWeights);
      this.seed.set(3);
      generateMaze(this.grid, MazeKind.RandomWeights, 3);
    }
    const racers = s
      .getString('grid_race.algorithms', '')
      .split(',')
      .filter((id) => findPath(id));
    if (racers.length) this.raceModel.chosen.set(racers.slice(0, MAX_RACERS));
    this.raceModel.ctrl.setSpeed(s.getDouble('grid_race.speed', 12, 0.5, 20_000));
    return s.getString('grid.view', 'animation') === 'race' ? 'race' : 'animation';
  }

  private saveSettings(): void {
    const s = Settings.shared;
    s.set('app.tab', 1);
    s.set('grid.algorithm', this.algorithm().id);
    s.set('grid.columns', this.columns());
    s.set('grid.rows', this.rows());
    s.set('grid.diagonal', this.diagonal());
    s.set('grid.maze', ALL_MAZES.indexOf(this.maze()));
    s.set('grid.seed', this.seed());
    s.set('grid.brush_weight', this.brushWeight());
    s.set('grid.show_numbers', this.showNumbers());
    s.set('grid.show_parents', this.showTree());
    s.set('grid.speed', Math.round(this.ctrl.speed() * 100) / 100);
    s.set('grid.view', this.view());
    s.set('grid_race.algorithms', this.raceModel.chosen().join(','));
    s.set('grid_race.speed', Math.round(this.raceModel.ctrl.speed() * 100) / 100);
  }

  /** An address that opens this tab with the same maze, search and step (edits are not included) */
  protected link = (): string => {
    const options: Record<string, string | number | boolean> = {
      view: this.view(),
      algorithm: this.algorithm().id,
      columns: this.columns(),
      rows: this.rows(),
      diagonal: this.diagonal(),
      maze: ALL_MAZES.indexOf(this.maze()),
      seed: this.seed(),
    };
    if (this.view() === 'race') {
      options['grid_race.algorithms'] = this.raceModel.chosen().join(',');
      if (this.raceModel.race.tick > 0) options['step'] = this.raceModel.race.tick;
    } else if (this.ctrl.player.cursor > 0) {
      options['step'] = this.ctrl.player.cursor;
    }
    return shareLink('grid', options);
  };

  ngOnDestroy(): void {
    this.ctrl.stop();
    this.raceModel.ctrl.stop();
  }

  /** Animation or race: only the shown one runs its frame loop */
  protected setView(view: 'animation' | 'race'): void {
    if (view === this.view()) return;
    this.ctrl.player.pause();
    this.ctrl.stop();
    this.raceModel.ctrl.stop();
    this.view.set(view);
    this.restartRun();
    if (view === 'race') this.raceModel.ctrl.start();
    else this.ctrl.start();
  }

  protected toggleRacer(id: string, on: boolean): void {
    this.raceModel.toggle(id, on);
    this.restartRun();
  }

  // Settings --------------------------------------------------------------------------------------

  protected selectAlgorithm(id: string): void {
    const a = findPath(id);
    if (!a) return;
    this.algorithm.set(a);
    this.restartRun();
  }

  protected setDiagonal(on: boolean): void {
    this.remember();
    this.diagonal.set(on);
    this.grid.diagonal = on;
    this.restartRun();
  }

  protected resize(columns: number, rows: number): void {
    this.remember();
    this.columns.set(columns);
    this.rows.set(rows);
    this.grid = this.grid.resized(columns, rows);
    this.restartRun();
  }

  protected generate(newSeed: boolean): void {
    if (newSeed) this.seed.set(new Rng(BigInt(this.seed()) * 7919n + 1n).uniform(1, 999_999));
    this.remember();
    generateMaze(this.grid, this.maze(), this.seed());
    this.restartRun();
  }

  protected clearWalls(): void {
    this.remember();
    this.grid.clearWalls();
    this.gridChanged();
  }

  protected clearWeights(): void {
    this.remember();
    this.grid.clearWeights();
    this.gridChanged();
  }

  protected undo(redo = false): void {
    const from = redo ? this.redoStack : this.undoStack;
    const to = redo ? this.undoStack : this.redoStack;
    const grid = from.pop();
    if (!grid) return;
    to.push(this.grid.clone());
    this.grid = grid;
    this.columns.set(grid.width);
    this.rows.set(grid.height);
    this.diagonal.set(grid.diagonal);
    this.updateHistory();
    this.gridChanged();
  }

  // Editing ---------------------------------------------------------------------------------------

  protected pointerDown(e: PointerEvent): void {
    const cell = this.cellUnder(e);
    if (cell < 0) return;
    (e.target as HTMLElement).setPointerCapture?.(e.pointerId);
    e.preventDefault();
    if (cell === this.grid.start) this.drag = 'start';
    else if (cell === this.grid.goal) this.drag = 'goal';
    else if (e.button === 2) this.drag = 'erase';
    else {
      const tool = this.tool();
      this.drag = tool === 'wall' ? 'paint' : tool;
    }
    this.remember();
    this.lastCell = -1;
    this.editTo(cell);
  }

  protected pointerMove(e: PointerEvent): void {
    const cell = this.cellUnder(e);
    this.hoverCell = cell;
    this.hoverText.set(cell >= 0 ? this.describeCell(cell) : '');
    if (this.drag !== 'none' && cell >= 0) this.editTo(cell);
  }

  protected pointerUp(): void {
    if (this.drag === 'none') return;
    this.drag = 'none';
    if (this.pendingRestart) this.gridChanged();
  }

  protected pointerLeave(): void {
    this.hoverCell = -1;
    this.hoverText.set('');
  }

  private cellUnder(e: PointerEvent): number {
    const rect = this.stage()!.element.getBoundingClientRect();
    return cellAt(
      gridLayout(rect.width, rect.height, this.grid),
      this.grid,
      e.clientX - rect.left,
      e.clientY - rect.top,
    );
  }

  /** Edits every cell on the straight line from the last edited cell to `cell`, so a fast stroke has no gaps */
  private editTo(cell: number): void {
    if (cell === this.lastCell) return;
    const g = this.grid;
    if (this.lastCell >= 0 && this.drag !== 'start' && this.drag !== 'goal') {
      const x = g.xOf(this.lastCell);
      const y = g.yOf(this.lastCell);
      const tx = g.xOf(cell);
      const ty = g.yOf(cell);
      const steps = Math.max(Math.abs(tx - x), Math.abs(ty - y));
      for (let k = 1; k <= steps; k++) {
        this.editCell(
          g.index(Math.round(x + ((tx - x) * k) / steps), Math.round(y + ((ty - y) * k) / steps)),
        );
      }
    } else {
      this.editCell(cell);
    }
    this.lastCell = cell;
    this.pendingRestart = true;
  }

  private editCell(cell: number): void {
    const g = this.grid;
    switch (this.drag) {
      case 'paint':
        // Never wall in D* Lite's agent
        if (this.algorithm().walks && this.ctrl.player.state.group[cell] === 1) break;
        g.setWeight(cell, Grid.WALL);
        break;
      case 'erase':
        g.setWeight(cell, 1);
        break;
      case 'weight':
        g.setWeight(cell, this.brushWeight());
        break;
      case 'start':
        g.setStart(cell);
        break;
      case 'goal':
        g.setGoal(cell);
        break;
    }
  }

  private remember(): void {
    this.undoStack.push(this.grid.clone());
    if (this.undoStack.length > MAX_UNDO) this.undoStack.shift();
    this.redoStack = [];
    this.updateHistory();
  }

  private updateHistory(): void {
    this.canUndo.set(this.undoStack.length > 0);
    this.canRedo.set(this.redoStack.length > 0);
  }

  protected onKey(e: KeyboardEvent): void {
    const target = e.target as HTMLElement;
    if (target.tagName === 'INPUT' || target.tagName === 'SELECT' || target.tagName === 'TEXTAREA')
      return;
    if ((e.ctrlKey || e.metaKey) && (e.key === 'z' || e.key === 'Z' || e.key === 'y')) {
      this.undo(e.key === 'y' || e.shiftKey);
      e.preventDefault();
      return;
    }
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    if (this.view() === 'race') {
      if (e.key === 'm' || e.key === 'M' || e.key === 'r' || e.key === 'R') this.generate(true);
      else if (e.key === 'd' || e.key === 'D') this.setDiagonal(!this.diagonal());
      else if (this.raceModel.ctrl.key(e)) e.preventDefault();
      return;
    }
    if (this.ctrl.player.waitingAtGate() && e.key >= '1' && e.key <= '4') {
      this.ctrl.key(e);
      return;
    }
    const tool = this.tools.find((t) => t.key.toLowerCase() === e.key.toLowerCase());
    if (tool) {
      this.tool.set(tool.id);
      return;
    }
    if (e.key >= '1' && e.key <= '9') {
      this.brushWeight.set(Number(e.key));
      this.tool.set('weight');
      return;
    }
    if (e.key === 'm' || e.key === 'M') {
      this.generate(true);
      return;
    }
    if (e.key === 'd' || e.key === 'D') {
      this.setDiagonal(!this.diagonal());
      return;
    }
    if (this.ctrl.key(e)) e.preventDefault();
  }

  // The run ---------------------------------------------------------------------------------------

  private restartRun(): void {
    this.pendingRestart = false;
    this.lastRestart = performance.now();
    if (this.view() === 'race') {
      this.raceModel.start(this.grid);
      return;
    }
    this.changes = [];
    this.runGrid = this.grid.clone();
    // While painting, the run keeps its place so the effect of the edit shows at once
    const keepCursor = this.drag !== 'none' ? this.ctrl.player.cursor : 0;
    const wasPlaying = this.ctrl.player.playing && this.drag !== 'none';
    this.launchRun();
    if (keepCursor > 0) this.ctrl.seek(keepCursor);
    if (wasPlaying) this.ctrl.player.play();
  }

  /** Starts the run on runGrid (and for dynamic runs a copy of it, which takes the changes) */
  private launchRun(): void {
    const a = this.algorithm();
    const n = this.runGrid.nodeCount();
    this.tracer = new GraphTracer(n);
    this.dynamicGrid = a.dynamic ? this.runGrid.clone() : null;
    const space = this.dynamicGrid ?? this.runGrid;
    const problem: SearchProblem = {
      space,
      grid: space,
      start: this.runGrid.start,
      goal: this.runGrid.goal,
    };
    if (this.dynamicGrid) {
      problem.changes = this.changes;
      problem.editable = this.dynamicGrid;
    }
    this.runAlgorithm = a;
    this.ctrl.load(initialGraphState(n), a.run(this.tracer, problem));
  }

  /** An edit (painting, undo, clear): a repair when possible, else a restart */
  private gridChanged(): void {
    if (this.view() === 'animation' && this.canRepair()) this.repairRun();
    else this.restartRun();
  }

  private canRepair(): boolean {
    const g = this.grid;
    const run = this.runGrid;
    return (
      !!this.algorithm().dynamic &&
      this.runAlgorithm === this.algorithm() &&
      this.ctrl.player.cursor > 0 &&
      g.width === run.width &&
      g.height === run.height &&
      g.start === run.start &&
      g.goal === run.goal &&
      g.diagonal === run.diagonal
    );
  }

  /**
   * Dynamic runs (LPA*, D* Lite): an edit while the run plays does not restart it. The difference
   * between the edited grid and the run's grid at the step shown becomes a cost change at that step
   * (changes after it are dropped: an edit in the past makes a new future). The run is replayed with
   * its changes and seeks back to the step, then repairs its path from there. The player records and
   * undoes the run's events as always, and stepping back past a change shows the grid as it was
   * (gridAt), so undo and seeking work across edits.
   */
  private repairRun(): void {
    this.pendingRestart = false;
    this.lastRestart = performance.now();
    const player = this.ctrl.player;
    const at = player.cursor;
    const resume = player.playing || player.atEnd();
    this.changes = this.changes.filter((c) => c.at <= at);
    const before = this.gridAt(at);
    const cells: CellChange[] = [];
    for (let cell = 0; cell < this.grid.nodeCount(); cell++) {
      if (before.weight(cell) === this.grid.weight(cell)) continue;
      if (this.grid.isWall(cell) && player.state.group[cell] === 1) {
        this.grid.setWeight(cell, before.weight(cell)); // the agent's cell stays open
        continue;
      }
      cells.push({ cell, weight: this.grid.weight(cell) });
    }
    if (cells.length > 0) {
      const last = this.changes.at(-1);
      if (last && last.at === at) {
        // More painting at the same step: one change
        for (const c of cells) {
          const same = last.cells.find((x) => x.cell === c.cell);
          if (same) same.weight = c.weight;
          else last.cells.push(c);
        }
      } else {
        this.changes.push({ at, cells });
      }
    }
    // Replay the run with its changes up to the step shown; from there it repairs the path
    this.launchRun();
    this.ctrl.seek(at);
    if (resume) this.ctrl.player.play();
  }

  /** The run's grid after `step` events: runGrid plus the changes made up to then */
  private gridAt(step: number): Grid {
    const grid = this.runGrid.clone();
    for (const change of this.changes) {
      if (change.at > step) continue;
      for (const c of change.cells) grid.setWeight(c.cell, c.weight);
    }
    return grid;
  }

  /** What the drawing shows: the edited grid while an edit waits for the run, else the run's grid */
  private shownGrid(): Grid {
    if (!this.algorithm().dynamic || this.pendingRestart || this.runAlgorithm !== this.algorithm())
      return this.grid;
    if (this.grid.width !== this.runGrid.width || this.grid.height !== this.runGrid.height)
      return this.grid;
    return this.gridAt(this.ctrl.player.cursor);
  }

  protected stepLog = (): string =>
    this.ctrl.stepLog(
      `${this.algorithm().name} on a ${this.grid.width}x${this.grid.height} grid`,
      () => this.captionFor(this.ctrl.player.current()),
    );

  private pathCost(): number {
    const path = this.tracer.path;
    const grid = this.algorithm().dynamic ? this.gridAt(this.ctrl.player.cursor) : this.runGrid;
    let cost = 0;
    for (let i = 1; i < path.length; i++) {
      cost += grid.neighbors(path[i - 1]).find((a) => a.to === path[i])?.cost ?? 0;
    }
    return cost;
  }

  // Text ------------------------------------------------------------------------------------------

  /** Distances: steps for BFS/DFS/bidirectional BFS, cost / 10 otherwise */
  private formatDistance(d: number): string {
    if (d >= INF_DISTANCE) return 'inf';
    const a = this.algorithm();
    if (a.ignoresWeights && !a.gridOnly) return String(d);
    return (d / 10).toFixed(1);
  }

  private cellName(c: number): string {
    return `(${this.runGrid.xOf(c)}, ${this.runGrid.yOf(c)})`;
  }

  /** "g = 8.4   h = 6.0   f = 14.4" (or steps / distance) for a cell of the current run */
  private numbersFor(cell: number, distance: number): string {
    const a = this.algorithm();
    if (a.dynamic) {
      const rhs = this.ctrl.player.state.label[cell] ?? INF_DISTANCE;
      return `g = ${this.formatDistance(distance)}   rhs = ${this.formatDistance(rhs)}`;
    }
    if (a.ignoresWeights && !a.gridOnly) return `steps = ${distance}`;
    if (!a.usesHeuristic) return `dist = ${this.formatDistance(distance)}`;
    const h = this.runGrid.heuristic(cell, this.runGrid.goal);
    return `g = ${this.formatDistance(distance)}   h = ${this.formatDistance(h)}   f = ${this.formatDistance(distance + h)}`;
  }

  private describeCell(cell: number): string {
    const g = this.grid;
    const what =
      cell === g.start
        ? 'start'
        : cell === g.goal
          ? 'goal'
          : g.isWall(cell)
            ? 'wall'
            : `weight ${g.weight(cell)}`;
    const d = this.ctrl.player.state.distance[cell];
    const reached = d !== undefined && d < INF_DISTANCE ? `   ·   ${this.numbersFor(cell, d)}` : '';
    return `(${g.xOf(cell)}, ${g.yOf(cell)})  ${what}${reached}`;
  }

  private captionFor(e: Event | null): Caption {
    const muted = THEME.muted;
    if (!e) {
      return [
        { text: 'Press ' },
        { text: 'Play', colour: THEME.path },
        { text: ' (Space) or step with ' },
        { text: '→', colour: THEME.path },
        { text: '   ·   paint walls, drag the start and goal', colour: muted },
      ];
    }
    if (this.ctrl.player.atEnd()) {
      const path = this.tracer.path;
      if (this.ctrl.player.limitReached) {
        return [
          {
            text: `Stopped after ${this.ctrl.player.recorded.toLocaleString('en')} steps`,
            colour: THEME.write,
          },
          { text: '   ·   the step limit; try a smaller or unweighted grid', colour: muted },
        ];
      }
      if (path.length === 0)
        return [{ text: 'No path: the goal cannot be reached', colour: THEME.goal }];
      const s = this.ctrl.player.state;
      if (this.algorithm().walks) {
        return [
          { text: 'Arrived at the goal: ', colour: THEME.path },
          { text: `${path.length - 1} moves, cost ${(this.pathCost() / 10).toFixed(1)}` },
          { text: `   ·   ${s.visited} cells expanded`, colour: muted },
        ];
      }
      const work = s.visited > 0 ? `${s.visited} cells visited` : `${s.reached} distance updates`;
      return [
        { text: 'Path found: ', colour: THEME.path },
        { text: `${path.length - 1} steps, cost ${(this.pathCost() / 10).toFixed(1)}` },
        { text: `   ·   ${work}`, colour: muted },
      ];
    }
    if (this.algorithm().dynamic) return this.dynamicCaption(e);
    switch (e.type) {
      case EventType.Reach: {
        const mark = (e.flags >> 4) as NodeMark;
        const colour = mark === NodeMark.FrontierB ? THEME.frontierB : THEME.frontier;
        if (e.b < 0) {
          return [
            { text: 'Start the search at ' },
            {
              text: this.cellName(e.a),
              colour: mark === NodeMark.FrontierB ? THEME.goal : THEME.start,
            },
          ];
        }
        return [
          { text: e.old < INF_DISTANCE ? 'Cheaper way to ' : 'Reach ' },
          { text: this.cellName(e.a), colour },
          { text: ' from ' },
          { text: this.cellName(e.b) },
          { text: '     ' + this.numbersFor(e.a, e.value), colour: muted },
        ];
      }
      case EventType.Mark: {
        const cell = e.a;
        switch (e.value as NodeMark) {
          case NodeMark.Visited:
          case NodeMark.VisitedB:
            return [
              { text: 'Visit ' },
              {
                text: this.cellName(cell),
                colour: e.value === NodeMark.Visited ? THEME.visited : THEME.visitedB,
              },
              {
                text: '     ' + this.numbersFor(cell, this.ctrl.player.state.distance[cell]),
                colour: muted,
              },
            ];
          case NodeMark.Path:
            return [
              { text: 'Path goes through ' },
              { text: this.cellName(cell), colour: THEME.path },
            ];
          case NodeMark.Scanned:
            return [
              { text: 'Jump scan passes ' },
              { text: this.cellName(cell), colour: THEME.scanned },
            ];
          case NodeMark.Unseen:
            return [{ text: 'New iteration: forget ' }, { text: this.cellName(cell) }];
          default:
            return [{ text: 'Mark ' }, { text: this.cellName(cell) }];
        }
      }
      case EventType.Call:
      case EventType.Return:
        return this.ctrl.callCaption(e, this.ctrl.player.state.frames.length);
      case EventType.Message:
        return [{ text: this.tracer.messages[e.a] ?? '' }];
      default:
        return [];
    }
  }

  /**
   * LPA* and D* Lite: g, rhs and the queue in words. The pseudocode of both ends with update(), whose
   * last line queues or dequeues a cell; the queue is popped on line 3.
   */
  private dynamicCaption(e: Event): Caption {
    const muted = THEME.muted;
    const s = this.ctrl.player.state;
    const cell = e.a;
    const numbers = (): string => '     ' + this.numbersFor(cell, s.distance[cell]);
    const queueLine = this.algorithm().pseudocode.length - 1;
    switch (e.type) {
      case EventType.Reach: {
        const mark = (e.flags >> 4) as NodeMark;
        if (e.line === 0) {
          return [
            { text: 'Start the search at ' },
            {
              text: this.cellName(cell),
              colour: this.algorithm().walks ? THEME.goal : THEME.start,
            },
            { text: ': rhs = 0, so it is inconsistent and queued', colour: muted },
          ];
        }
        if (mark === NodeMark.Path)
          return [
            { text: 'Path goes through ' },
            { text: this.cellName(cell), colour: THEME.path },
          ];
        if (e.value >= INF_DISTANCE) {
          return [
            { text: 'Raise ' },
            { text: this.cellName(cell), colour: THEME.swap },
            { text: ': its way got more expensive, so g = inf and it looks again' },
            { text: numbers(), colour: muted },
          ];
        }
        return [
          { text: 'Settle ' },
          { text: this.cellName(cell), colour: THEME.visited },
          { text: ': g = rhs' },
          { text: numbers(), colour: muted },
        ];
      }
      case EventType.Mark:
        if (e.value === NodeMark.Visited && e.line === 2) {
          const g = s.distance[cell];
          const rhs = s.label[cell];
          return [
            { text: 'Expand ' },
            { text: this.cellName(cell), colour: THEME.visited },
            {
              text:
                g > rhs ? ': g > rhs, a cheaper way was found' : ': g < rhs, it got more expensive',
            },
            { text: numbers(), colour: muted },
          ];
        }
        if (e.value === NodeMark.Frontier) {
          return [
            { text: 'Queue ' },
            { text: this.cellName(cell), colour: THEME.frontier },
            { text: ': g != rhs, inconsistent' },
            { text: numbers(), colour: muted },
          ];
        }
        if (e.value === NodeMark.Path)
          return [
            { text: 'Path goes through ' },
            { text: this.cellName(cell), colour: THEME.path },
          ];
        if (e.line === queueLine) {
          return [
            { text: 'Out of the queue: ' },
            { text: this.cellName(cell) },
            { text: ' is consistent again (g = rhs)' },
            { text: numbers(), colour: muted },
          ];
        }
        return [{ text: 'No longer on the path: ' }, { text: this.cellName(cell) }];
      case EventType.NodeLabel:
        return [
          { text: 'rhs' },
          { text: this.cellName(cell), colour: THEME.frontier },
          { text: ` = ${this.formatDistance(e.value)}` },
          {
            text: `   (was ${this.formatDistance(e.old)}): the best neighbour's g plus the move`,
            colour: muted,
          },
        ];
      case EventType.NodeGroup:
        if (e.value === 1) {
          return [
            { text: e.line === 0 ? 'The agent starts at ' : 'The agent moves to ' },
            { text: this.cellName(cell), colour: THEME.pivot },
            { text: numbers(), colour: muted },
          ];
        }
        return [{ text: 'The agent leaves ' }, { text: this.cellName(cell) }];
      case EventType.Message:
        return [{ text: this.tracer.messages[e.a] ?? '' }];
      default:
        return [];
    }
  }

  /** Quiz questions: which cell is expanded next (and where D* Lite's agent moves) */
  private describe(e: Event): string {
    if (this.algorithm().dynamic) {
      if (e.type === EventType.Mark && e.value === NodeMark.Visited && e.line === 2)
        return 'expand ' + this.cellName(e.a);
      if (e.type === EventType.NodeGroup && e.value === 1 && e.line > 0)
        return 'the agent moves to ' + this.cellName(e.a);
      return '';
    }
    if (
      e.type === EventType.Mark &&
      (e.value === NodeMark.Visited || e.value === NodeMark.VisitedB)
    ) {
      return 'expand ' + this.cellName(e.a);
    }
    return '';
  }
}
