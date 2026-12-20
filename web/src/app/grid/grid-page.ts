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
  EdgeMark,
  GraphState,
  GraphTracer,
  INF_DISTANCE,
  NodeMark,
  cloneGraphState,
  graphStateOps,
  initialGraphState,
} from '../core/graph-state';
import { ALL_MAZES, Grid, MazeKind, generateMaze, mazeName } from '../core/grid';
import { provideCommands } from '../shared/commands';
import { gridInput, provideStatus, raceStatus, runStatus } from '../shared/status-bar';
import { MazeInfo, MazeTracer, mazeInfo, mazeIsPerfect, mazeRun, prepareMaze } from '../core/mazes';
import { GridGraph } from '../core/grid-graph';
import {
  ALL_HEURISTICS,
  GRID_ALGORITHMS,
  Optimality,
  PATH_ALGORITHMS,
  PathAlgorithm,
  anyAnglePathCost,
  estimate,
  findGridAlgorithm,
  findPath,
  heuristicFromId,
  heuristicId,
  heuristicName,
} from '../core/paths';
import { groupColour } from '../graph/graph-renderer';
import { Rng } from '../core/random';
import { CellChange, CostChange, Heuristic, SearchProblem } from '../core/search-space';
import { Scenario, scenarioCode } from '../core/scenario';
import { ContextMenuPopup, OpenMenu } from '../shared/context-menu-popup';
import {
  LONG_PRESS,
  MenuPress,
  MenuState,
  NO_STATE,
  SLOP,
  TOUCH_SLOP,
  menuEnabled,
  opensMenu,
} from '../shared/context-menu';
import { ExportPanel } from '../shared/export-panel';
import { PlaybackBar } from '../shared/playback-bar';
import { Caption, RunController, follow } from '../shared/run-controller';
import { CallStack, CaptionView, Pseudocode, Quiz, Section, Stats } from '../shared/run-panels';
import { SECTION_TAB } from '../shared/sections';
import { DrawFn, StageCanvas } from '../shared/stage-canvas';
import { ScenarioLoader, ScenarioPanel, scenarioFromAddress } from '../shared/scenario-panel';
import { THEME } from '../shared/theme';
import { HelpButton, ToolBar } from '../shared/tool-bar';
import { GRID_ITEMS, GridTool, HELP_ICON, byKey, gridHint, isGridTool } from '../shared/toolbar';
import { RaceBar } from '../shared/race-bar';
import { Settings, shareLink, startSettings, urlOptions } from '../shared/settings';
import { GridRaceModel, MAX_RACERS } from './grid-race-model';
import { GridRenderer, cellAt, gridLayout, setColour } from './grid-renderer';
import { Swatch } from '../shared/swatch';

type Drag = 'none' | 'paint' | 'erase' | 'weight' | 'start' | 'goal';

/** While painting, the run restarts at most this often (ms), and once more when the mouse is released */
const RESTART_INTERVAL = 100;
const MAX_UNDO = 100;

@Component({
  selector: 'app-grid-page',
  // The tab of its sections' settings keys (section.grid.<id>)
  providers: [{ provide: SECTION_TAB, useValue: 'grid' }],
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [
    Swatch,
    ToolBar,
    HelpButton,
    PlaybackBar,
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
    ContextMenuPopup,
  ],
  templateUrl: './grid-page.html',
  host: { class: 'page-grid', '(window:keydown)': 'onKey($event)' },
})
export class GridPage implements OnInit, OnDestroy {
  protected readonly groupColour = groupColour;
  protected readonly ctrl = new RunController<GraphState>(graphStateOps);
  /** The grid tab's algorithms; only the complete searches race */
  protected readonly algorithms = GRID_ALGORITHMS;
  protected readonly racers = PATH_ALGORITHMS;
  protected readonly families = [...new Set(GRID_ALGORITHMS.map((a) => a.family))];
  protected readonly heuristics = ALL_HEURISTICS.map((h) => ({
    id: heuristicId(h),
    name: heuristicName(h),
  }));
  protected readonly mazes = ALL_MAZES.map((k) => ({ kind: k, name: mazeName(k) }));
  /** The toolbar above the drawing (shared/toolbar.ts) */
  protected readonly toolItems = GRID_ITEMS;
  protected readonly helpIcon = HELP_ICON;

  protected readonly algorithm = signal<PathAlgorithm>(findPath('astar')!);
  /** The estimate of the informed searches, and weighted A*'s w in tenths (settings grid.heuristic, grid.weight) */
  protected readonly heuristic = signal(Heuristic.Default);
  protected readonly weightTenths = signal(20);
  protected readonly heuristicId = computed(() => heuristicId(this.heuristic()));
  protected readonly columns = signal(41);
  protected readonly rows = signal(27);
  protected readonly diagonal = signal(true);
  protected readonly tool = signal<GridTool>('wall');
  protected readonly brushWeight = signal(5);
  protected readonly maze = signal(MazeKind.RecursiveBacktracker);
  protected readonly seed = signal(1);
  protected readonly showNumbers = signal(true);
  protected readonly showTree = signal(true);
  protected readonly hoveredFrame = signal(-1);
  protected readonly canUndo = signal(false);
  protected readonly canRedo = signal(false);
  protected readonly disabledTools = computed(() => [
    ...(this.canUndo() ? [] : ['undo']),
    ...(this.canRedo() ? [] : ['redo']),
  ]);
  protected readonly hoverText = signal('');
  protected readonly view = signal<'animation' | 'race'>('animation');
  /** What loading ?scenario= said */
  protected readonly scenarioNotice = signal('');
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
  /** The run's cell graph (spanning trees, components), else null */
  private cellGraph: GridGraph | null = null;
  private readonly renderer = new GridRenderer();
  protected readonly stage = viewChild<StageCanvas>('stage');
  private drag: Drag = 'none';
  /** The pointer that paints or is down, -1 = none */
  private pointer = -1;
  /**
   * The right button or a finger went down on a cell: a stroke (first) once it reaches another cell,
   * else a click. So opening the menu edits nothing.
   */
  private readonly press = new MenuPress();
  private first: { cell: number; drag: Drag; touch: boolean } | null = null;
  private longPress: ReturnType<typeof setTimeout> | null = null;
  /** Fingers on the drawing; after a second one, or a long press, nothing is painted until all are up */
  private readonly touches = new Set<number>();
  private touchesSpent = false;
  /** The right-click menu and its cell */
  protected readonly menu = signal<OpenMenu | null>(null);
  private menuCell = -1;
  private lastCell = -1;
  private lastRestart = 0;
  private pendingRestart = false;
  private hoverCell = -1;
  private undoStack: Grid[] = [];
  private redoStack: Grid[] = [];
  /**
   * Watching a maze being built: with watchBuild on, Generate makes the grid the finished maze at
   * once, sets up the search on it as always, and then plays the maze generator's run in the player
   * instead: playback, speed, step back, captions and pseudocode as for a search. The drawing shows
   * the run's own cells. When the run ends, or a search is picked, the grid edited, resized or
   * cleared, restartRun() goes back to the search on the finished maze.
   */
  protected readonly watchBuild = signal(false);
  /** The maze being built, null = the player plays the search */
  protected readonly building = signal<MazeInfo | null>(null);
  /** The build run's grid, changed by the generator as it runs ahead */
  private buildGrid: Grid | null = null;

  protected readonly unit = computed(
    () => this.building()?.stepUnit ?? this.algorithm().stepUnit ?? '',
  );
  /** The info panel's heading, text, pseudocode and export name: the search, or the maze being built */
  protected readonly shown = computed(() => {
    const maze = this.building();
    const a = this.algorithm();
    return maze
      ? {
          id: maze.id,
          name: mazeName(maze.kind),
          family: 'Maze generation',
          description: maze.description,
          pseudocode: maze.pseudocode,
        }
      : {
          id: a.id,
          name: a.name,
          family: a.family,
          description: a.description,
          pseudocode: a.pseudocode,
        };
  });
  protected readonly caption = follow(this.ctrl, () => this.captionFor(this.ctrl.player.current()));
  protected readonly currentLine = follow(this.ctrl, () => this.ctrl.player.current()?.line ?? -1);
  protected readonly callRows = follow(this.ctrl, () =>
    this.ctrl.player.state.frames.map((f) => this.ctrl.callText(f)),
  );
  protected readonly counters = follow(this.ctrl, (): [string, string][] => {
    const s = this.ctrl.player.state;
    if (this.building()) {
      const walls = s.cells.filter((w) => w === Grid.WALL).length;
      return [
        ['open cells', String(s.cells.length - walls)],
        ['walls', String(walls)],
      ];
    }
    const graph = this.cellGraph;
    const items: [string, string][] = graph
      ? [
          ['tree edges', String(s.accepted)],
          ['cell graph', `${graph.openCells} cells, ${graph.edgeCount()} edges`],
        ]
      : [
          ['visited', String(s.visited)],
          ['reached', String(s.reached)],
        ];
    if (this.algorithm().dynamic) {
      const at = this.ctrl.player.cursor;
      items.push(['cost changes', String(this.changes.filter((c) => c.at <= at).length)]);
    }
    if (this.ctrl.player.atEnd() && this.tracer.path.length > 0) {
      items.push([
        this.algorithm().walks && this.algorithm().dynamic ? 'moves' : 'path steps',
        String(this.tracer.path.length - 1),
      ]);
      items.push(['path cost', (this.pathCost() / 10).toFixed(1)]);
    }
    return items;
  });
  protected readonly properties = computed((): [string, string][] => {
    const maze = this.building();
    if (maze) {
      return [
        ['time', maze.time],
        ['memory', maze.space],
        ['perfect', mazeIsPerfect(maze.kind) ? 'yes: one path between two cells' : 'no'],
        ['then', this.algorithm().name],
      ];
    }
    const a = this.algorithm();
    const finds = a.cellGraph
      ? a.id === 'grid_components'
        ? 'connected regions'
        : 'minimum spanning tree'
      : a.anyAngle
        ? "straight segments, never costlier than A*'s"
        : a.optimality === Optimality.Cost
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
    const building = !!this.building();
    this.renderer.draw(ctx, w, h, {
      grid: this.shownGrid(),
      state: player.state,
      current: player.current(),
      path: building ? [] : this.tracer.path,
      atEnd: player.atEnd(),
      runId: this.ctrl.runId(),
      showNumbers: this.showNumbers(),
      showTree: this.showTree(),
      format: (d) => this.formatDistance(d),
      hoverCell: this.hoverCell,
      callCells: player.state.frames.map((f) => f.args[0]),
      hoveredCall: this.hoveredFrame(),
      dynamic: !!a.dynamic && !building,
      agent: !!a.walks && !building,
      building,
      cellGraph: building ? null : this.cellGraph,
    });
    if (this.pendingRestart && performance.now() - this.lastRestart > RESTART_INTERVAL)
      this.gridChanged();
    // The maze is built: the search starts on it
    else if (building && player.atEnd()) this.restartRun();
  };

  constructor() {
    this.ctrl.describe = (e) => this.describe(e);
    this.ctrl.pseudocode = () => this.shown().pseudocode;
    this.ctrl.callSignatures = () => (this.building() ? [] : (this.algorithm().calls ?? []));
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
    // ?tool=weight: the toolbar's tool (as the desktop --option tool=weight)
    const tool = urlOptions().get('tool') ?? '';
    if (isGridTool(tool)) this.tool.set(tool);
    const step = Number(urlOptions().get('step'));
    if (step > 0) {
      if (view === 'race') this.raceModel.ctrl.seek(step);
      else this.ctrl.seek(step);
    }
    // ?scenario=CODE: its grid (with the edits), search and step
    this.scenarioNotice.set(scenarioFromAddress('grid', this.loadScenario));
    this.stopCommands = provideCommands({
      tab: 'grid',
      view: () => this.view(),
      setView: (view) => this.setView(view === 'race' ? 'race' : 'animation'),
      select: (id) => this.selectAlgorithm(id),
      preset: (index) => {
        this.maze.set(ALL_MAZES[index]);
        this.generate(false);
      },
      canUndo: () => this.canUndo(),
      canRedo: () => this.canRedo(),
      undo: (redo) => this.undo(redo),
      link: this.link,
      escapeFirst: () => this.drag !== 'none',
    });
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
      heuristic: 'grid.heuristic',
      weight: 'grid.weight',
    });
    const algorithm = findGridAlgorithm(s.getString('grid.algorithm', 'astar'));
    if (algorithm) this.algorithm.set(algorithm);
    this.heuristic.set(
      heuristicFromId(s.getString('grid.heuristic', 'default')) ?? Heuristic.Default,
    );
    // w from 1 to 5 in steps of 0.5
    this.weightTenths.set(5 * Math.round(2 * s.getDouble('grid.weight', 2, 1, 5)));
    this.columns.set(s.getInt('grid.columns', 41, 5, 200));
    this.rows.set(s.getInt('grid.rows', 27, 5, 150));
    this.grid = new Grid(this.columns(), this.rows());
    this.diagonal.set(s.getBool('grid.diagonal', true));
    this.grid.diagonal = this.diagonal();
    this.brushWeight.set(s.getInt('grid.brush_weight', 5, 1, 9));
    this.showNumbers.set(s.getBool('grid.show_numbers', true));
    this.showTree.set(s.getBool('grid.show_parents', true));
    this.watchBuild.set(s.getBool('grid.watch_build', false));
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
    s.set('grid.heuristic', heuristicId(this.heuristic()));
    s.set('grid.weight', this.weightTenths() / 10);
    s.set('grid.columns', this.columns());
    s.set('grid.rows', this.rows());
    s.set('grid.diagonal', this.diagonal());
    s.set('grid.maze', ALL_MAZES.indexOf(this.maze()));
    s.set('grid.seed', this.seed());
    s.set('grid.brush_weight', this.brushWeight());
    s.set('grid.show_numbers', this.showNumbers());
    s.set('grid.show_parents', this.showTree());
    s.set('grid.watch_build', this.watchBuild());
    s.set('grid.speed', Math.round(this.ctrl.speed() * 100) / 100);
    s.set('grid.view', this.view());
    s.set('grid_race.algorithms', this.raceModel.chosen().join(','));
    s.set('grid_race.speed', Math.round(this.raceModel.ctrl.speed() * 100) / 100);
  }

  /** An address that opens this tab with the same maze, search and step (with the edits: scenario=) */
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
    if (this.algorithm().usesHeuristic && this.heuristic() !== Heuristic.Default)
      options['heuristic'] = heuristicId(this.heuristic());
    if (this.algorithm().usesWeight) options['weight'] = this.weightTenths() / 10;
    if (this.view() === 'race') {
      options['grid_race.algorithms'] = this.raceModel.chosen().join(',');
      if (this.raceModel.race.tick > 0) options['step'] = this.raceModel.race.tick;
    } else {
      if (this.ctrl.player.cursor > 0) options['step'] = this.ctrl.player.cursor;
      options['scenario'] = scenarioCode(this.scenario()!); // the edited grid too
    }
    return shareLink('grid', options);
  };

  /** The edited grid, search, heuristic and w (the step: of the search shown, not of a build or race) */
  protected scenario = (): Scenario | null => ({
    algorithm: this.algorithm().id,
    step: this.building() || this.view() === 'race' ? 0 : this.ctrl.player.cursor,
    input: {
      tab: 'grid',
      grid: this.grid.clone(),
      heuristic: this.heuristic(),
      weightTenths: this.weightTenths(),
    },
  });

  /** The grid replaces the edited one (an undo step); the animation view opens */
  protected loadScenario: ScenarioLoader = (scenario, notes) => {
    const input = scenario.input;
    if (input.tab !== 'grid') return 'Not a grid scenario.';
    const algorithm = findGridAlgorithm(scenario.algorithm);
    if (algorithm) this.algorithm.set(algorithm);
    else if (scenario.algorithm)
      notes.push(`Unknown algorithm "${scenario.algorithm}": kept ${this.algorithm().name}.`);
    this.heuristic.set(input.heuristic);
    this.weightTenths.set(input.weightTenths);
    this.drag = 'none';
    this.remember();
    this.grid = input.grid.clone();
    this.columns.set(this.grid.width);
    this.rows.set(this.grid.height);
    this.diagonal.set(this.grid.diagonal);
    this.setView('animation');
    this.restartRun();
    this.ctrl.seek(scenario.step);
    return '';
  };

  /** A stroke paints (the status bar shows Editing then, and while the run waits for the edit) */
  private readonly editing = signal(false);
  /** The status bar: the race when shown, else the search (or the maze being built) */
  private readonly stopStatus = provideStatus(() => {
    const input = gridInput(this.columns(), this.rows());
    if (this.view() === 'race') return raceStatus(this.raceModel.ctrl, 'Grid', input);
    const status = runStatus(this.ctrl, 'Grid', this.shown().name, input);
    return this.editing() || this.pendingRestart ? { ...status, state: 'editing' } : status;
  });

  /** What the search palette asks of this tab */
  private stopCommands?: () => void;

  ngOnDestroy(): void {
    this.cancelPress();
    this.stopStatus();
    this.stopCommands?.();
    this.ctrl.stop();
    this.raceModel.ctrl.stop();
  }

  /** Animation or race: only the shown one runs its frame loop */
  protected setView(view: 'animation' | 'race'): void {
    if (view === this.view()) return;
    this.ctrl.player.pause();
    this.ctrl.stop();
    this.raceModel.ctrl.stop();
    this.menu.set(null);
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
    const a = findGridAlgorithm(id);
    if (!a) return;
    this.algorithm.set(a);
    this.restartRun();
  }

  protected setHeuristic(id: string): void {
    const h = heuristicFromId(id);
    if (h === undefined) return;
    this.heuristic.set(h);
    this.restartRun();
  }

  /** w from 1 to 5, rounded to 0.5 */
  protected setWeight(w: number): void {
    const tenths = 5 * Math.round(2 * Math.min(5, Math.max(1, w)));
    if (tenths === this.weightTenths()) return;
    this.weightTenths.set(tenths);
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
    const before = this.grid.clone();
    generateMaze(this.grid, this.maze(), this.seed());
    if (this.watchBuild() && this.view() === 'animation') this.startBuild(before);
    else this.restartRun();
  }

  /** before = the grid before generateMaze made it the finished maze */
  private startBuild(before: Grid): void {
    // The search on the finished maze is set up as always; then the player gets the build run
    this.restartRun();
    const kind = this.maze();
    prepareMaze(before, kind);
    const tracer = new MazeTracer(before);
    this.buildGrid = before;
    this.building.set(mazeInfo(kind));
    this.ctrl.load(cloneGraphState(tracer.state), mazeRun(tracer, before, kind, this.seed()));
  }

  /** The build run's grid at the step shown */
  private builtGrid(): Grid {
    const grid = this.buildGrid!.clone();
    const cells = this.ctrl.player.state.cells;
    for (let cell = 0; cell < grid.nodeCount() && cell < cells.length; cell++)
      grid.setWeight(cell, cells[cell]);
    return grid;
  }

  /** Finish the maze being built at once: the search starts on it */
  protected finishBuild(): void {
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

  /** Selects a tool, or does what the toolbar's button says */
  protected toolAction(id: string): void {
    if (isGridTool(id)) this.tool.set(id);
    else if (id === 'undo' || id === 'redo') this.undo(id === 'redo');
    else if (id === 'clear_walls') this.clearWalls();
    else if (id === 'clear_weights') this.clearWeights();
  }

  protected pointerDown(e: PointerEvent): void {
    const cell = this.cellUnder(e);
    const touch = e.pointerType === 'touch';
    if (touch) {
      this.touches.add(e.pointerId);
      if (this.touches.size > 1 && this.drag === 'none') {
        // A second finger: the first one neither paints nor opens the menu
        this.cancelPress();
        this.touchesSpent = true;
      }
      if (this.touchesSpent) return;
    }
    if (cell < 0 || this.pointer >= 0) return; // one thing at a time
    (e.target as HTMLElement).setPointerCapture?.(e.pointerId);
    e.preventDefault();
    let drag: Drag;
    const tool = this.tool();
    if (e.button === 2) drag = 'erase';
    else if (cell === this.grid.start) drag = 'start';
    else if (cell === this.grid.goal) drag = 'goal';
    else drag = tool === 'wall' ? 'paint' : tool;
    this.pointer = e.pointerId;
    if (!touch && e.button !== 2) return this.startStroke(cell, drag);
    this.press.down(e.clientX, e.clientY);
    this.first = { cell, drag, touch };
    if (touch) {
      const [x, y] = [e.clientX, e.clientY];
      this.longPress = setTimeout(() => {
        this.cancelPress();
        this.touchesSpent = true; // until the finger is up
        this.openMenu(x, y, cell);
      }, LONG_PRESS);
    }
  }

  private startStroke(cell: number, drag: Drag): void {
    this.drag = drag;
    this.editing.set(true);
    this.remember();
    this.lastCell = -1;
    this.editTo(cell);
  }

  /** Forgets the press that may become a stroke or a click */
  private cancelPress(): void {
    this.press.cancel();
    this.first = null;
    if (this.longPress) clearTimeout(this.longPress);
    this.longPress = null;
    if (this.drag === 'none') this.pointer = -1;
  }

  protected pointerMove(e: PointerEvent): void {
    const cell = this.cellUnder(e);
    this.hoverCell = cell;
    this.hoverText.set(cell >= 0 ? this.describeCell(cell) : '');
    if (e.pointerId !== this.pointer || cell < 0) return;
    const first = this.first;
    if (first) {
      if (!this.press.far(e.clientX, e.clientY, first.touch ? TOUCH_SLOP : SLOP)) return;
      if (cell === first.cell) return;
      this.cancelPress();
      this.pointer = e.pointerId;
      this.startStroke(first.cell, first.drag);
    }
    if (this.drag !== 'none') this.editTo(cell);
  }

  /** cancelled: the browser took the pointer */
  protected pointerUp(e: PointerEvent, cancelled = false): void {
    if (this.touches.delete(e.pointerId) && this.touchesSpent) {
      this.touchesSpent = this.touches.size > 0;
      return;
    }
    if (e.pointerId !== this.pointer) return;
    const first = this.first;
    if (first) {
      this.cancelPress();
      if (cancelled) return;
      if (!first.touch) return this.openMenu(e.clientX, e.clientY, first.cell);
      this.startStroke(first.cell, first.drag); // a tap
    }
    this.pointer = -1;
    if (this.drag === 'none') return;
    this.drag = 'none';
    this.editing.set(false);
    if (this.pendingRestart) this.gridChanged();
  }

  protected pointerLeave(): void {
    this.hoverCell = -1;
    this.hoverText.set('');
  }

  // The menu --------------------------------------------------------------------------------------

  /** Opens the menu of a cell at a point of the window */
  private openMenu(x: number, y: number, cell: number, byKey = false): void {
    this.menuCell = cell;
    const name = `(${this.grid.xOf(cell)}, ${this.grid.yOf(cell)})`;
    this.menu.set({ target: 'cell', name, state: this.menuState(), edgeWeight: 0, x, y, byKey });
  }

  /** Shift+F10: the cell under the mouse, else the start */
  private openMenuByKey(): void {
    const cell = this.hoverCell >= 0 ? this.hoverCell : this.grid.start;
    const rect = this.stage()!.element.getBoundingClientRect();
    const layout = gridLayout(rect.width, rect.height, this.grid);
    const x = rect.left + layout.originX + (this.grid.xOf(cell) + 1) * layout.cell;
    const y = rect.top + layout.originY + (this.grid.yOf(cell) + 1) * layout.cell;
    this.openMenu(x, y, cell, true);
  }

  private menuState(): MenuState {
    // The cell as drawn: an earlier step of a dynamic run, or of a maze being built, may differ from
    // the edited grid
    const shown = this.shownGrid();
    const cell = this.menuCell;
    const weights = Array.from({ length: this.grid.nodeCount() }, (_, i) => this.grid.weight(i));
    return {
      ...NO_STATE,
      isStart: cell === shown.start,
      isGoal: cell === shown.goal,
      canUndo: this.canUndo(),
      canRedo: this.canRedo(),
      wall: shown.isWall(cell),
      agent: this.agentOn(cell),
      weight: shown.weight(cell),
      anyWalls: weights.includes(Grid.WALL),
      anyWeights: weights.some((w) => w > 1),
    };
  }

  protected menuAction(id: string, value: number): void {
    const state = this.menuState();
    if (!menuEnabled(id, state)) return;
    const cell = this.menuCell;
    const grid = this.grid.clone();
    if (id === 'cell_start') grid.setStart(cell);
    else if (id === 'cell_goal') grid.setGoal(cell);
    else if (id === 'wall') grid.setWeight(cell, state.wall ? 1 : Grid.WALL);
    else if (id === 'cell_weight') {
      if (value === state.weight) return;
      grid.setWeight(cell, value);
    } else return this.toolAction(id);
    if (!grid.equals(this.grid)) this.remember();
    this.grid = grid;
    this.gridChanged();
  }

  /** D* Lite's agent or a wall follower's stands there at the step shown: no wall may go there */
  private agentOn(cell: number): boolean {
    return !!this.algorithm().walks && !this.building() && this.ctrl.player.state.group[cell] === 1;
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
        if (!this.agentOn(cell)) g.setWeight(cell, Grid.WALL);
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
    if (opensMenu(e) && target.tagName !== 'A') {
      if (this.pointer < 0) this.openMenuByKey();
      e.preventDefault();
      return;
    }
    const item = byKey(GRID_ITEMS, e.key);
    if (item && item.id !== 'help') {
      this.toolAction(item.id);
      return;
    }
    if (e.key === 'Escape') {
      this.tool.set('wall');
      return;
    }
    if (e.key >= '1' && e.key <= '9') {
      this.brushWeight.set(Number(e.key));
      this.tool.set('weight');
      return;
    }
    if (['r', 'R', 'm', 'M'].includes(e.key)) {
      this.generate(true); // M: the key before R was the same in every tab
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
    this.building.set(null); // a maze being built is finished at once (the grid is the finished maze)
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
    // Spanning trees and components mark the edges of the grid's cell graph
    this.cellGraph = a.cellGraph ? new GridGraph(this.runGrid) : null;
    const edges = this.cellGraph?.edgeCount() ?? 0;
    this.tracer = new GraphTracer(n, edges);
    this.dynamicGrid = a.dynamic ? this.runGrid.clone() : null;
    const space = this.dynamicGrid ?? this.runGrid;
    const problem: SearchProblem = {
      space,
      grid: space,
      start: this.runGrid.start,
      goal: this.runGrid.goal,
      heuristic: this.heuristic(),
      weightTenths: this.weightTenths(),
    };
    if (this.dynamicGrid) {
      problem.changes = this.changes;
      problem.editable = this.dynamicGrid;
    }
    this.runAlgorithm = a;
    this.ctrl.load(initialGraphState(n, edges), a.run(this.tracer, problem));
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
      !this.building() &&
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
    if (this.building()) return this.builtGrid();
    if (!this.algorithm().dynamic || this.pendingRestart || this.runAlgorithm !== this.algorithm())
      return this.grid;
    if (this.grid.width !== this.runGrid.width || this.grid.height !== this.runGrid.height)
      return this.grid;
    return this.gridAt(this.ctrl.player.cursor);
  }

  protected stepLog = (): string =>
    this.ctrl.stepLog(`${this.shown().name} on a ${this.grid.width}x${this.grid.height} grid`, () =>
      this.captionFor(this.ctrl.player.current()),
    );

  private pathCost(): number {
    const path = this.tracer.path;
    if (this.algorithm().anyAngle) return anyAnglePathCost(this.runGrid, path);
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
    if (!a.usesHeuristic)
      return `${a.cellGraph ? 'key' : 'dist'} = ${this.formatDistance(distance)}`;
    // The goal side of bidirectional A* estimates the way back to the start
    const problem: SearchProblem = {
      space: this.runGrid,
      grid: this.runGrid,
      start: this.runGrid.start,
      goal: this.runGrid.goal,
      heuristic: this.heuristic(),
    };
    const mark = this.ctrl.player.state.marks[cell] as NodeMark;
    const backward = mark === NodeMark.FrontierB || mark === NodeMark.VisitedB;
    const h = backward
      ? estimate(problem, this.runGrid.start, cell)
      : estimate(problem, cell, this.runGrid.goal);
    if (a.usesWeight) {
      const w = this.weightTenths();
      return `g = ${this.formatDistance(distance)}   h = ${this.formatDistance(h)}   f = g + ${(w / 10).toFixed(1)} h = ${((10 * distance + w * h) / 100).toFixed(1)}`;
    }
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
    const maze = this.building();
    if (maze) return this.buildCaption(maze, e);
    if (!e) {
      return [
        { text: 'Press ' },
        { text: 'Play', colour: THEME.path },
        { text: ' (Space) or step with ' },
        { text: '→', colour: THEME.path },
        { text: `   ·   ${gridHint(this.tool())}`, colour: muted },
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
      const messages = this.tracer.messages;
      if (this.algorithm().cellGraph && messages.length > 0)
        return [{ text: messages[messages.length - 1], colour: THEME.path }];
      if (path.length === 0) {
        // Why: no path at all, or the beam lost it, or the wall follower went in circles
        return [
          {
            text:
              messages.length === 0
                ? 'No path: the goal cannot be reached'
                : messages[messages.length - 1],
            colour: THEME.goal,
          },
        ];
      }
      const s = this.ctrl.player.state;
      if (this.algorithm().walks && this.algorithm().dynamic) {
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
    if (this.algorithm().cellGraph) return this.cellGraphCaption(e);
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
        const improved = e.old < INF_DISTANCE;
        if (this.algorithm().walks) {
          return [
            { text: 'The agent walks into ' },
            { text: this.cellName(e.a), colour },
            { text: ' for the first time' },
            { text: '     ' + this.numbersFor(e.a, e.value), colour: muted },
          ];
        }
        if (this.algorithm().anyAngle && e.line === 5) {
          return [
            { text: improved ? 'Cheaper straight line to ' : 'Straight line to ' },
            { text: this.cellName(e.a), colour },
            { text: ' from ' },
            { text: this.cellName(e.b) },
            { text: ' (it sees the parent)' },
            { text: '     ' + this.numbersFor(e.a, e.value), colour: muted },
          ];
        }
        return [
          { text: improved ? 'Cheaper way to ' : 'Reach ' },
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
            if (this.algorithm().id === 'dead_end_filling')
              return [
                { text: 'Fill the dead end ' },
                { text: this.cellName(cell), colour: THEME.visited },
              ];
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
            if (this.algorithm().id === 'beam')
              return [
                { text: 'Drop ' },
                { text: this.cellName(cell), colour: THEME.scanned },
                { text: ' from the beam for good' },
              ];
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
      case EventType.NodeGroup:
        // The wall followers' agent
        if (e.value === 1) {
          return [
            { text: e.line === 0 ? 'The agent starts at ' : 'The agent moves to ' },
            { text: this.cellName(e.a), colour: THEME.pivot },
            {
              text: '     ' + this.numbersFor(e.a, this.ctrl.player.state.distance[e.a]),
              colour: muted,
            },
          ];
        }
        return [{ text: 'The agent leaves ' }, { text: this.cellName(e.a) }];
      default:
        return [];
    }
  }

  private edgeName(edge: number): string {
    const e = this.cellGraph!.edge(edge);
    return `${this.cellName(e.a)} - ${this.cellName(e.b)}`;
  }

  /** Spanning trees and components on the cell graph */
  private cellGraphCaption(e: Event): Caption {
    const muted = THEME.muted;
    const components = this.algorithm().id === 'grid_components';
    switch (e.type) {
      case EventType.EdgeMark: {
        const weight = `     weight ${this.formatDistance(this.cellGraph!.edge(e.a).weight)}`;
        switch (e.value as EdgeMark) {
          case EdgeMark.Candidate:
            return [
              { text: 'Candidate edge ' },
              { text: this.edgeName(e.a), colour: THEME.frontier },
              { text: weight, colour: muted },
            ];
          case EdgeMark.Tree:
            return [
              { text: 'Edge ' },
              { text: this.edgeName(e.a), colour: THEME.path },
              { text: components ? ' leads the fill to a new cell' : ' joins the tree' },
              { text: weight, colour: muted },
            ];
          case EdgeMark.Rejected:
            return [
              { text: 'Drop edge ' },
              { text: this.edgeName(e.a), colour: THEME.rejected },
              { text: ': its ends are already connected (it would close a cycle)' },
              { text: weight, colour: muted },
            ];
          default:
            return [{ text: 'Edge ' }, { text: this.edgeName(e.a) }];
        }
      }
      case EventType.Reach:
        if (e.b < 0)
          return [{ text: 'Start a tree at ' }, { text: this.cellName(e.a), colour: THEME.start }];
        return [
          { text: 'Add ' },
          { text: this.cellName(e.a), colour: THEME.visited },
          { text: ' to the tree, from ' },
          { text: this.cellName(e.b) },
          { text: '     key = ' + this.formatDistance(e.value), colour: muted },
        ];
      case EventType.NodeGroup:
        if (components) {
          return [
            { text: this.cellName(e.a), colour: groupColour(e.value) },
            { text: ` belongs to component ${e.value + 1}` },
          ];
        }
        return [
          { text: this.cellName(e.a), colour: groupColour(e.value) },
          { text: ' joins the component of ' },
          { text: this.cellName(e.value) },
        ];
      case EventType.Mark:
        if (e.value === NodeMark.Frontier)
          return [{ text: 'Queue ' }, { text: this.cellName(e.a), colour: THEME.frontier }];
        return [{ text: 'Fill on from ' }, { text: this.cellName(e.a), colour: THEME.visited }];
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

  /** A maze being built: what the generator's step does, from its pseudocode line's caption */
  private buildCaption(maze: MazeInfo, e: Event | null): Caption {
    const muted = THEME.muted;
    if (!e) {
      return [
        { text: 'Watch ' },
        { text: mazeName(maze.kind), colour: THEME.path },
        { text: ' being built: press ' },
        { text: 'Play', colour: THEME.path },
        { text: ' (Space) or step with ' },
        { text: '→', colour: THEME.path },
      ];
    }
    if (this.ctrl.player.atEnd()) {
      return [
        { text: 'The maze is built', colour: THEME.path },
        { text: `   ·   ${this.algorithm().name} searches it next`, colour: muted },
      ];
    }
    const verb = (maze.captions[e.line] ?? '') + ' ';
    const cell = this.cellName(e.a);
    const markColours: Partial<Record<NodeMark, string>> = {
      [NodeMark.Frontier]: THEME.frontier,
      [NodeMark.Visited]: THEME.visited,
      [NodeMark.Scanned]: THEME.scanned,
    };
    switch (e.type) {
      case EventType.CellWeight:
        if (e.value === Grid.WALL) return [{ text: verb }, { text: cell, colour: muted }];
        if (e.value > 1) {
          return [
            { text: verb },
            { text: cell, colour: THEME.cellHeavy },
            { text: `   weight ${e.value}`, colour: muted },
          ];
        }
        return [{ text: verb }, { text: cell, colour: THEME.visited }];
      case EventType.Mark:
        return [{ text: verb }, { text: cell, colour: markColours[e.value as NodeMark] ?? muted }];
      case EventType.NodeGroup:
        if (e.value < 0) return [{ text: verb }, { text: cell }];
        return [
          { text: verb },
          { text: cell, colour: setColour(e.value) },
          { text: `   set ${e.value}`, colour: muted },
        ];
      default:
        return [];
    }
  }

  /** Quiz questions: which cell is expanded next (and where D* Lite's agent moves) */
  private describe(e: Event): string {
    if (this.building()) return ''; // no quiz on a maze being built
    if (this.algorithm().dynamic) {
      if (e.type === EventType.Mark && e.value === NodeMark.Visited && e.line === 2)
        return 'expand ' + this.cellName(e.a);
      if (e.type === EventType.NodeGroup && e.value === 1 && e.line > 0)
        return 'the agent moves to ' + this.cellName(e.a);
      return '';
    }
    if (this.algorithm().cellGraph) {
      if (e.type === EventType.EdgeMark && e.value === EdgeMark.Tree)
        return 'add the edge ' + this.edgeName(e.a);
      return '';
    }
    if (this.algorithm().walks) {
      if (e.type === EventType.NodeGroup && e.value === 1 && e.line > 0)
        return 'the agent moves to ' + this.cellName(e.a);
      return '';
    }
    if (
      e.type === EventType.Mark &&
      (e.value === NodeMark.Visited || e.value === NodeMark.VisitedB)
    ) {
      return (
        (this.algorithm().id === 'dead_end_filling' ? 'fill ' : 'expand ') + this.cellName(e.a)
      );
    }
    return '';
  }
}
