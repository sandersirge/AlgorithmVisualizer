import {
  ChangeDetectionStrategy,
  Component,
  OnDestroy,
  OnInit,
  computed,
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
import { ExportPanel } from '../shared/export-panel';
import { PlaybackBar } from '../shared/playback-bar';
import { Caption, RunController, follow } from '../shared/run-controller';
import { CallStack, CaptionView, Pseudocode, Quiz, Section, Stats } from '../shared/run-panels';
import { DrawFn, StageCanvas } from '../shared/stage-canvas';
import { THEME } from '../shared/theme';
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

  private grid = new Grid(41, 27);
  private runGrid = this.grid.clone();
  private tracer = new GraphTracer(this.grid.nodeCount());
  private readonly renderer = new GridRenderer();
  private readonly stage = viewChild.required<StageCanvas>('stage');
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
    if (this.ctrl.player.atEnd() && this.tracer.path.length > 0) {
      items.push(['path steps', String(this.tracer.path.length - 1)]);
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
    this.renderer.draw(ctx, w, h, {
      grid: this.grid,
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
    });
    if (this.pendingRestart && performance.now() - this.lastRestart > RESTART_INTERVAL)
      this.restartRun();
  };

  constructor() {
    this.ctrl.describe = (e) => this.describe(e);
    this.ctrl.pseudocode = () => this.algorithm().pseudocode;
    this.ctrl.callSignatures = () => this.algorithm().calls ?? [];
    this.ctrl.nodeName = (c) => this.cellName(c);
    this.ctrl.setSpeed(20);
  }

  ngOnInit(): void {
    generateMaze(this.grid, MazeKind.RandomWeights, 3);
    this.restartRun();
    this.ctrl.start();
  }

  ngOnDestroy(): void {
    this.ctrl.stop();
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
    this.restartRun();
  }

  protected clearWeights(): void {
    this.remember();
    this.grid.clearWeights();
    this.restartRun();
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
    this.restartRun();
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
    if (this.pendingRestart) this.restartRun();
  }

  protected pointerLeave(): void {
    this.hoverCell = -1;
    this.hoverText.set('');
  }

  private cellUnder(e: PointerEvent): number {
    const rect = this.stage().element.getBoundingClientRect();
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
    this.runGrid = this.grid.clone();
    const n = this.runGrid.nodeCount();
    this.tracer = new GraphTracer(n);
    const problem = {
      space: this.runGrid,
      grid: this.runGrid,
      start: this.runGrid.start,
      goal: this.runGrid.goal,
    };
    // While painting, the run keeps its place so the effect of the edit shows at once
    const keepCursor = this.drag !== 'none' ? this.ctrl.player.cursor : 0;
    const wasPlaying = this.ctrl.player.playing && this.drag !== 'none';
    this.ctrl.load(initialGraphState(n), this.algorithm().run(this.tracer, problem));
    if (keepCursor > 0) this.ctrl.seek(keepCursor);
    if (wasPlaying) this.ctrl.player.play();
  }

  protected stepLog = (): string =>
    this.ctrl.stepLog(
      `${this.algorithm().name} on a ${this.grid.width}x${this.grid.height} grid`,
      () => this.captionFor(this.ctrl.player.current()),
    );

  private pathCost(): number {
    const path = this.tracer.path;
    let cost = 0;
    for (let i = 1; i < path.length; i++) {
      cost += this.runGrid.neighbors(path[i - 1]).find((a) => a.to === path[i])?.cost ?? 0;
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
      const work = s.visited > 0 ? `${s.visited} cells visited` : `${s.reached} distance updates`;
      return [
        { text: 'Path found: ', colour: THEME.path },
        { text: `${path.length - 1} steps, cost ${(this.pathCost() / 10).toFixed(1)}` },
        { text: `   ·   ${work}`, colour: muted },
      ];
    }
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

  /** Quiz questions: which cell is expanded next */
  private describe(e: Event): string {
    if (
      e.type === EventType.Mark &&
      (e.value === NodeMark.Visited || e.value === NodeMark.VisitedB)
    ) {
      return 'expand ' + this.cellName(e.a);
    }
    return '';
  }
}
