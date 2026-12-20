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
import { CallSignature } from '../core/call-stack';
import { Event, EventType } from '../core/event';
import { formatEdgeList, parseEdgeList } from '../core/edge-list';
import {
  ALL_PRESETS,
  Graph,
  GraphNode,
  GraphPreset,
  LARGE_RANDOM_NODES,
  makeGraph,
  presetName,
} from '../core/graph';
import { forceLayout, moveNodes } from '../core/graph-layout';
import { GRAPH_ALGORITHMS, GraphAlgorithm, GraphKind } from '../core/graph-algorithms';
import {
  EdgeMark,
  GraphState,
  GraphTracer,
  INF_DISTANCE,
  NO_LABEL,
  NodeMark,
  graphStateOps,
  initialGraphState,
  matrixAt,
  matrixPath,
} from '../core/graph-state';
import { Optimality, PATH_ALGORITHMS, PathAlgorithm } from '../core/paths';
import { Rng } from '../core/random';
import { Scenario, scenarioCode } from '../core/scenario';
import { provideCommands } from '../shared/commands';
import { ContextMenuPopup, OpenMenu } from '../shared/context-menu-popup';
import {
  LONG_PRESS,
  MenuPress,
  MenuState,
  NO_STATE,
  TOUCH_SLOP,
  labelOf,
  menuEnabled,
  opensMenu,
} from '../shared/context-menu';
import { ExportPanel } from '../shared/export-panel';
import { PlaybackBar } from '../shared/playback-bar';
import { Caption, RunController, follow } from '../shared/run-controller';
import { CallStack, CaptionView, Pseudocode, Quiz, Section, Stats } from '../shared/run-panels';
import { SECTION_TAB } from '../shared/sections';
import { Settings, shareLink, startSettings, urlOptions } from '../shared/settings';
import { DrawFn, StageCanvas } from '../shared/stage-canvas';
import { ScenarioLoader, ScenarioPanel, scenarioFromAddress } from '../shared/scenario-panel';
import { THEME } from '../shared/theme';
import { ToolBar, ToolIcon } from '../shared/tool-bar';
import {
  EdgeDraft,
  GRAPH_ITEMS,
  GraphTool,
  Press,
  byKey,
  graphHint,
  isGraphTool,
  pressAction,
} from '../shared/toolbar';
import { Wording, captionWords, worded } from './graph-captions';
import {
  GraphRenderer,
  GraphView,
  IDENTITY_VIEW,
  MAX_ZOOM,
  MIN_ZOOM,
  edgeAt,
  fitView,
  groupColour,
  nodeAt,
  nodePosition,
  toGraph,
  zoomAt,
} from './graph-renderer';
import { Swatch } from '../shared/swatch';
import { graphInput, provideStatus, runStatus } from '../shared/status-bar';

/** One entry of the algorithm list: a path search or a graph algorithm */
interface Entry {
  id: string;
  name: string;
  family: string;
  description: string;
  pseudocode: string[];
  stepUnit?: string;
  calls?: CallSignature[];
  path?: PathAlgorithm;
  graph?: GraphAlgorithm;
}

const PATH_FAMILY = 'Shortest path (start to goal)';
const FLOW_FAMILY = 'Flow and matching';
const MAX_UNDO = 100;
const UNDIRECTED_NOTE = 'This algorithm ignores directions: the edges count as undirected.';
const EULER_HINT =
  'Try the Euler preset: a random closed walk, so every degree is even (in = out when directed).';
const number = (v: number): string => (v >= INF_DISTANCE ? '∞' : String(v));
/** The distance matrix shows at most this many rows and columns (bigger graphs: the first ones) */
const MATRIX_SHOWN = 30;
/** How long a layout takes to move the nodes (ms) */
const LAYOUT_TIME = 600;
/** Import errors listed at most */
const ERRORS_SHOWN = 6;
/** One click on the zoom buttons */
const ZOOM_STEP = 1.25;
/** The size the popover of a node or edge is placed for (px) */
const POPOVER = { width: 230, height: 130, gap: 26 };

@Component({
  selector: 'app-graph-page',
  // The tab of its sections' settings keys (section.graph.<id>)
  providers: [{ provide: SECTION_TAB, useValue: 'graph' }],
  changeDetection: ChangeDetectionStrategy.OnPush,
  imports: [
    Swatch,
    ToolBar,
    ToolIcon,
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
    ContextMenuPopup,
  ],
  templateUrl: './graph-page.html',
  styles: `
    .edge-list {
      width: 100%;
      height: 110px;
      resize: vertical;
      font: var(--font-caption) / 1.4 var(--mono);
      color: var(--text);
      background: var(--panel-2);
      border: var(--border-width) solid var(--border);
      border-radius: var(--radius-control);
      padding: var(--space-1) var(--space-2);
    }
    .file {
      display: flex;
      align-items: center;
      gap: var(--space-2);
    }
    .file button {
      flex: none;
    }
    .file .hint {
      min-width: 0;
      margin: 0;
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
    }
    .popover {
      position: absolute;
      z-index: 2;
      width: 230px;
      max-width: calc(100% - 2 * var(--space-2));
      padding: var(--space-2) var(--space-3) var(--space-3);
      cursor: default;
      background: var(--popup);
      border: var(--border-width) solid var(--border-strong);
      border-radius: var(--radius-card);
      box-shadow: 0 6px 24px rgb(0 0 0 / 0.3);
      animation: fade-in var(--motion-fast) var(--ease-out);
    }
    .sel-title {
      display: flex;
      align-items: center;
      justify-content: space-between;
      margin-bottom: var(--space-2);
      font-weight: 600;
    }
    .sel-title button {
      display: inline-flex;
      align-items: center;
      justify-content: center;
      width: 28px;
      min-height: 28px;
      padding: 0;
    }
  `,
  host: { class: 'page-grid', '(window:keydown)': 'onKey($event)' },
})
export class GraphPage implements OnInit, OnDestroy {
  protected readonly ctrl = new RunController<GraphState>(graphStateOps);
  protected readonly entries: Entry[] = [
    ...PATH_ALGORITHMS.filter((a) => !a.gridOnly).map((a) => ({
      ...a,
      family: PATH_FAMILY,
      path: a,
    })),
    ...GRAPH_ALGORITHMS.map((a) => ({ ...a, graph: a })),
  ];
  protected readonly families = [...new Set(this.entries.map((e) => e.family))];
  protected readonly presets = ALL_PRESETS.map((p) => ({ preset: p, name: presetName(p) }));
  protected readonly nodeName = Graph.nodeName;
  protected readonly maxNodes = Graph.MAX_NODES;
  protected readonly largeRandomNodes = LARGE_RANDOM_NODES;
  protected readonly LargeRandom = GraphPreset.LargeRandom;
  protected readonly errorsShown = ERRORS_SHOWN;
  protected readonly groupColour = groupColour;

  protected readonly entry = signal<Entry>(this.entries.find((e) => e.id === 'dijkstra')!);
  protected readonly preset = signal(GraphPreset.Random);
  protected readonly nodeCount = signal(10);
  protected readonly seed = signal(4);
  protected readonly directed = signal(false);
  protected readonly showWeights = signal(true);
  protected readonly showValues = signal(true);
  protected readonly selectedNode = signal(-1);
  protected readonly selectedEdge = signal(-1);
  protected readonly query = signal<[number, number] | null>(null);
  protected readonly hoveredFrame = signal(-1);
  protected readonly canUndo = signal(false);
  protected readonly canRedo = signal(false);
  /** Bumped when the edited graph changes, for the panels that show it */
  protected readonly graphVersion = signal(0);
  protected readonly counts = computed(() => {
    this.graphVersion();
    return `${this.graph.nodeCount()} nodes, ${this.graph.edgeCount()} edges`;
  });
  /** Zoom and pan of the drawing */
  private readonly viewSignal = signal<GraphView>(IDENTITY_VIEW);
  private get view(): GraphView {
    return this.viewSignal();
  }
  private set view(view: GraphView) {
    this.viewSignal.set(view);
  }
  private panFrom: [number, number] | null = null;
  /** A layout moves the nodes from these positions (null: no animation) */
  private layoutFrom: GraphNode[] | null = null;
  private layoutStart = 0;
  // Import and export of edge lists
  protected readonly importText = signal('');
  /** The name of the file last read into the box */
  protected readonly importFile = signal('');
  protected readonly importDirected = signal(false);
  protected readonly importErrors = signal<string[]>([]);
  protected readonly exportNote = signal('');
  /** What loading ?scenario= said */
  protected readonly scenarioNotice = signal('');
  /** The TSP tour cost needs all-pairs distances of the run's graph: computed once per run */
  private tourDistances: number[] | null = null;

  private graph = new Graph();
  private runGraph = new Graph();
  private tracer = new GraphTracer(0);
  private readonly renderer = new GraphRenderer();
  protected readonly stage = viewChild.required<StageCanvas>('stage');
  private undoStack: Graph[] = [];
  private redoStack: Graph[] = [];
  private dragNode = -1;
  private dragged = false;
  private edgeFrom = -1;
  // The toolbar above the drawing (shared/toolbar.ts)
  protected readonly toolItems = GRAPH_ITEMS;
  protected readonly tool = signal<GraphTool>('select');
  protected readonly zoomText = computed(() => `${Math.round(this.viewSignal().zoom * 100)}%`);
  protected readonly disabledTools = computed(() => {
    this.graphVersion();
    const off: string[] = [];
    if (!this.canUndo()) off.push('undo');
    if (!this.canRedo()) off.push('redo');
    if (this.graph.nodeCount() === 0) off.push('layout', 'fit');
    if (this.viewSignal().zoom <= MIN_ZOOM) off.push('zoom_out');
    if (this.viewSignal().zoom >= MAX_ZOOM) off.push('zoom_in');
    return off;
  });
  /** The edge being made with the Add edge tool, and whether it waits for the second node */
  private readonly draft = new EdgeDraft();
  protected readonly draftWaiting = signal(false);
  /** The card beside the selected node or edge is open */
  private readonly popover = signal(false);
  protected readonly popoverPlace = computed(() => {
    if (!this.popover() || !this.selection()) return null;
    const canvas = this.stage().element;
    const [w, h] = [canvas.clientWidth, canvas.clientHeight];
    const view = this.viewSignal();
    const edge = this.graph.edges()[this.selectedEdge()];
    const ends = edge ? [edge.from, edge.to] : [this.selectedNode()];
    const at = ends.map((n) => nodePosition(this.graph, n, w, h, view));
    const x = at.reduce((sum, p) => sum + p[0], 0) / at.length;
    const y = at.reduce((sum, p) => sum + p[1], 0) / at.length;
    // Under it, or over it near the bottom; always inside the drawing
    const below = y + POPOVER.gap;
    const top = below + POPOVER.height > h ? y - POPOVER.gap - POPOVER.height : below;
    return {
      x: Math.max(8, Math.min(w - POPOVER.width - 8, x - POPOVER.width / 2)),
      y: Math.max(8, Math.min(h - POPOVER.height - 8, top)),
    };
  });
  /** Fingers on the drawing; two of them zoom and move the view */
  private readonly touches = new Map<number, [number, number]>();
  private pinch: { view: GraphView; middle: [number, number]; distance: number } | null = null;
  /** After a second finger nothing is edited until all are up */
  private touchesSpent = false;
  /** Where a finger went down, and what its tap does when it comes up in the same place */
  private touchFrom: [number, number] | null = null;
  private tap: (() => void) | null = null;
  /** The right-click menu, its node or edge, and its place in the unit square (Add node here) */
  protected readonly menu = signal<OpenMenu | null>(null);
  protected readonly labelOf = labelOf;
  private menuNode = -1;
  private menuEdge = -1;
  private menuAt: [number, number] = [0, 0];
  /** The right button is down and may still become a click; a finger held still opens the menu too */
  private readonly rightPress = new MenuPress();
  private longPress: ReturnType<typeof setTimeout> | null = null;
  private hoverNode = -1;
  private hoverEdge = -1;
  private mouse: [number, number] = [0, 0];
  private mouseInside = false;

  protected readonly unit = computed(() => this.entry().stepUnit ?? '');
  /** Max flow (Edmonds-Karp, Dinic): directed, source = start, sink = goal */
  protected readonly isFlow = computed(
    () => this.entry().family === FLOW_FAMILY && this.entry().graph?.kind === GraphKind.Directed,
  );
  protected readonly isMatching = computed(() => this.entry().id === 'hopcroft_karp');
  protected readonly caption = follow(this.ctrl, () => this.captionFor(this.ctrl.player.current()));
  /** The caption over the drawing: while an edge waits for its second node it says so */
  protected readonly stageCaption = computed((): Caption =>
    this.draftWaiting() ? [{ text: graphHint(this.tool(), true) }] : this.caption(),
  );
  protected readonly currentLine = follow(this.ctrl, () => this.ctrl.player.current()?.line ?? -1);
  protected readonly callRows = follow(this.ctrl, () =>
    this.ctrl.player.state.frames.map((f) => this.ctrl.callText(f)),
  );
  protected readonly properties = computed((): [string, string][] => {
    const e = this.entry();
    if (e.path) {
      const finds =
        e.path.optimality === Optimality.Cost
          ? 'cheapest'
          : e.path.optimality === Optimality.Hops
            ? 'fewest edges'
            : 'any path';
      return [
        ['time', e.path.time],
        ['memory', e.path.space],
        ['finds', finds],
        ['negative weights', e.path.negativeWeights ? 'yes' : 'no'],
      ];
    }
    const g = e.graph!;
    const kind =
      g.kind === GraphKind.Directed
        ? 'directed'
        : g.kind === GraphKind.Undirected
          ? 'undirected'
          : 'any';
    return [
      ['time', g.complexity.time],
      ['memory', g.complexity.space],
      ['graphs', kind],
      ['negative weights', g.negativeWeights === false ? 'no' : 'yes'],
    ];
  });
  protected readonly counters = follow(this.ctrl, (): [string, string][] => {
    const s = this.ctrl.player.state;
    const items: [string, string][] = [];
    if (this.entry().path) {
      items.push(['visited', String(s.visited)], ['reached', String(s.reached)]);
    } else if (this.entry().graph?.usesMatrix) {
      items.push(['matrix writes', String(s.matrixWrites)]);
    } else if (this.entry().family === 'Colouring') {
      items.push(['colours used', String(colourCount(s))], ['nodes done', String(s.visited)]);
    } else if (this.entry().id === 'articulation') {
      items.push(
        ['cut vertices', String([...s.marks].filter((m) => m === NodeMark.Path).length)],
        ['bridges', String([...s.edgeMarks].filter((m) => m === EdgeMark.Tree).length)],
      );
    } else if (this.entry().id.startsWith('tsp_')) {
      this.tourDistances ??= undirectedDistances(this.runGraph);
      const [cost, closed] = tourCost(this.runGraph, this.tourDistances, s);
      items.push([closed ? 'tour cost' : 'cost so far', number(cost)]);
    } else if (this.isMatching()) {
      const matched = [...s.edgeMarks].filter((m) => m === EdgeMark.Tree).length;
      items.push(['matching size', String(matched)], ['nodes done', String(s.visited)]);
    } else if (this.isFlow()) {
      // The flow out of the source (the edge labels)
      let flow = 0;
      let full = 0;
      const source = this.runGraph.start();
      this.runGraph.edges().forEach((edge, i) => {
        const f = s.edgeLabel[i];
        if (f === undefined || f === NO_LABEL) return;
        flow += (edge.from === source ? f : 0) - (edge.to === source ? f : 0);
        if (f > 0 && f >= edge.weight) full++;
      });
      items.push(
        [this.ctrl.player.atEnd() ? 'maximum flow' : 'flow', String(flow)],
        ['full edges', String(full)],
        ['nodes done', String(s.visited)],
      );
    } else {
      items.push(['accepted', String(s.accepted)], ['visited', String(s.visited)]);
    }
    if (s.calls) items.push(['calls', String(s.calls)]);
    return items;
  });
  /** Why the algorithm may not suit this graph */
  protected readonly warning = computed(() => {
    this.graphVersion();
    const e = this.entry();
    const negative = this.graph.hasNegativeWeight();
    if (e.path && negative && !e.path.negativeWeights) {
      return `${e.name} assumes weights ≥ 0: with negative weights its answer can be wrong. Try Bellman-Ford.`;
    }
    if (e.graph?.kind === GraphKind.Directed && !this.directed())
      return 'Needs a directed graph: tick "Directed".';
    if (e.graph?.kind === GraphKind.Undirected && this.directed()) return UNDIRECTED_NOTE;
    if (e.family === FLOW_FAMILY && this.preset() !== GraphPreset.FlowNetwork && this.isFlow())
      return 'Weights are capacities; the source is the start node, the sink the goal node. Try the flow network preset.';
    if (this.isMatching() && this.preset() !== GraphPreset.Bipartite)
      return 'Needs a bipartite graph: try the bipartite preset.';
    if (e.id === 'hierholzer' && this.preset() !== GraphPreset.Euler) return EULER_HINT;
    if (e.graph && e.graph.negativeWeights === false && negative) return 'Assumes weights ≥ 0.';
    return '';
  });
  protected readonly matrix = follow(this.ctrl, () => {
    const s = this.ctrl.player.state;
    // Hundreds of rows and columns would make the panel slow and unreadable; the caption and the
    // step log still name every entry
    const size = s.matrixSize;
    const shown = Math.min(size, MATRIX_SHOWN);
    const current = this.ctrl.player.current();
    const changed = current?.type === EventType.MatrixSet ? current.a * size + current.b : -1;
    const k =
      current?.type === EventType.Mark && current.value === NodeMark.Frontier ? current.a : -1;
    const rows: { cells: { text: string; changed: boolean; inf: boolean }[] }[] = [];
    for (let r = 0; r < shown; r++) {
      const cells = [];
      for (let c = 0; c < shown; c++) {
        const v = matrixAt(s, r, c);
        cells.push({ text: number(v), changed: r * size + c === changed, inf: v >= INF_DISTANCE });
      }
      rows.push({ cells });
    }
    const note =
      size > shown
        ? `${size} nodes: showing the first ${shown} rows and columns (A to ${Graph.nodeName(shown - 1)}).`
        : '';
    return { size, rows, k, note, step: this.ctrl.player.cursor };
  });
  protected readonly queryText = follow(this.ctrl, () => {
    const q = this.query();
    const s = this.ctrl.player.state;
    if (!q || q[0] >= s.matrixSize || q[1] >= s.matrixSize)
      return 'Click an entry to see its path on the graph.';
    const pair = `${Graph.nodeName(q[0])} → ${Graph.nodeName(q[1])}`;
    const d = matrixAt(s, q[0], q[1]);
    const path = matrixPath(s, q[0], q[1]);
    if (d >= INF_DISTANCE) return `${pair}: no path known (yet)`;
    if (path.length === 0) return `${pair}: distance ${d}; the route is not complete yet`;
    return `${path.map((n) => Graph.nodeName(n)).join(' → ')}   cost ${d}`;
  });
  protected readonly selection = computed(() => {
    this.graphVersion();
    const e = this.selectedEdge();
    if (e >= 0 && e < this.graph.edgeCount()) {
      const edge = this.graph.edges()[e];
      return {
        kind: 'edge' as const,
        name: `${Graph.nodeName(edge.from)} ${this.graph.directed() ? '→' : '–'} ${Graph.nodeName(edge.to)}`,
        weight: edge.weight,
      };
    }
    const n = this.selectedNode();
    if (n >= 0 && n < this.graph.nodeCount())
      return { kind: 'node' as const, name: Graph.nodeName(n), weight: 0 };
    return null;
  });

  protected readonly drawFn: DrawFn = (ctx, w, h) => {
    const player = this.ctrl.player;
    const forward = this.ctrl.lastStepForward;
    const q = this.query();
    const s = player.state;
    let highlight: number[] = [];
    if (q && q[0] < s.matrixSize && q[1] < s.matrixSize) highlight = matrixPath(s, q[0], q[1]);
    else if (this.entry().path)
      highlight = this.tracer.path.filter((v) => s.marks[v] === NodeMark.Path);
    this.renderer.draw(ctx, w, h, {
      graph: this.shownGraph(),
      state: s,
      current: player.current(),
      pathSearch: !!this.entry().path,
      flow: this.isFlow(),
      matching: this.isMatching(),
      progress: forward ? this.ctrl.stepProgress() : 1,
      runId: this.ctrl.runId(),
      showWeights: this.showWeights(),
      values: (v) => (this.showValues() ? this.nodeValues(v) : ''),
      highlight,
      atEnd: player.atEnd(),
      hoverNode: this.hoverNode,
      hoverEdge: this.hoverEdge,
      selectedEdge: this.selectedEdge(),
      edgeFrom: this.edgeFrom >= 0 ? this.edgeFrom : this.draft.from,
      mouse: this.mouse,
      callNodes: this.entry().path ? s.frames.map((f) => f.args[0]) : [],
      view: this.view,
    });
  };

  /** The graph as drawn: while a layout animates, the nodes on the way from their old places */
  private shownGraph(): Graph {
    const from = this.layoutFrom;
    if (!from || from.length !== this.graph.nodeCount()) return this.graph;
    const t = Math.min(1, (performance.now() - this.layoutStart) / LAYOUT_TIME);
    if (t >= 1) {
      this.layoutFrom = null;
      return this.graph;
    }
    const e = t * t * (3 - 2 * t); // ease in and out
    const shown = this.graph.clone();
    from.forEach((p, i) => {
      const to = this.graph.nodes()[i];
      shown.moveNode(i, p.x + (to.x - p.x) * e, p.y + (to.y - p.y) * e);
    });
    return shown;
  }

  constructor() {
    this.ctrl.describe = (e) => this.describe(e);
    this.ctrl.pseudocode = () => this.entry().pseudocode;
    this.ctrl.callSignatures = () => this.entry().calls ?? [];
    this.ctrl.nodeName = (n) => Graph.nodeName(n);
    this.ctrl.setSpeed(3);
    effect(() => this.saveSettings());
  }

  ngOnInit(): void {
    const s = startSettings({
      algorithm: 'graph.algorithm',
      preset: 'graph.preset',
      nodes: 'graph.nodes',
      seed: 'graph.seed',
      directed: 'graph.directed',
      speed: 'graph.speed',
    });
    const entry = this.entries.find((e) => e.id === s.getString('graph.algorithm', 'dijkstra'));
    if (entry) this.entry.set(entry);
    this.preset.set(ALL_PRESETS[s.getInt('graph.preset', 0, 0, ALL_PRESETS.length - 1)]);
    this.nodeCount.set(s.getInt('graph.nodes', 10, 2, Graph.MAX_NODES));
    this.seed.set(s.getInt('graph.seed', 4, 0, 999_999_999));
    this.directed.set(s.getBool('graph.directed', false));
    this.showWeights.set(s.getBool('graph.show_weights', true));
    this.showValues.set(s.getBool('graph.show_values', true));
    this.ctrl.setSpeed(s.getDouble('graph.speed', 3, 0.5, 20_000));
    this.generate(false);
    // ?query=A,J: the distance matrix entry from A to J (as the desktop --option query=A,J)
    const query = (urlOptions().get('query') ?? '').split(',').map((n) => this.nodeIndex(n));
    // ?zoom=2: zoomed around the middle (as the desktop --option zoom=2)
    const zoom = Number(urlOptions().get('zoom'));
    if (zoom >= 0.25 && zoom <= 12) this.view = { zoom, panX: 0, panY: 0 };
    // ?tool=edge: the toolbar's tool (as the desktop --option tool=edge)
    const tool = urlOptions().get('tool') ?? '';
    if (isGraphTool(tool)) this.tool.set(tool);
    // ?layout=on: the force-directed layout (as the desktop --option layout=on)
    if (urlOptions().get('layout') === 'on') {
      this.layoutGraph();
      this.layoutFrom = null;
    }
    if (query.length === 2 && query.every((n) => n >= 0)) this.query.set([query[0], query[1]]);
    this.ctrl.start();
    const step = Number(urlOptions().get('step'));
    if (step > 0) this.ctrl.seek(step);
    // ?scenario=CODE: its graph (with the edits), algorithm and step
    this.scenarioNotice.set(scenarioFromAddress('graph', this.loadScenario));
    this.stopCommands = provideCommands({
      tab: 'graph',
      view: () => 'animation',
      select: (id) => this.selectEntry(id),
      preset: (index) => {
        this.preset.set(ALL_PRESETS[index]);
        this.generate(false);
      },
      canUndo: () => this.canUndo(),
      canRedo: () => this.canRedo(),
      undo: (redo) => this.undo(redo),
      link: this.link,
      escapeFirst: () => this.popover() || this.draft.active || this.busy(),
    });
  }

  private nodeIndex(name: string): number {
    const n = Graph.nodeIndex(name.trim());
    return n < this.graph.nodeCount() ? n : -1;
  }

  // Settings (the same keys as the desktop app) and the address options ----------------------------

  private saveSettings(): void {
    const s = Settings.shared;
    s.set('app.tab', 2);
    s.set('graph.algorithm', this.entry().id);
    s.set('graph.preset', ALL_PRESETS.indexOf(this.preset()));
    s.set('graph.nodes', this.nodeCount());
    s.set('graph.seed', this.seed());
    s.set('graph.directed', this.directed());
    s.set('graph.show_weights', this.showWeights());
    s.set('graph.show_values', this.showValues());
    s.set('graph.speed', Math.round(this.ctrl.speed() * 100) / 100);
  }

  /** An address that opens this tab with the same graph and step (with the edits: scenario=) */
  protected link = (): string => {
    const options: Record<string, string | number | boolean> = {
      algorithm: this.entry().id,
      preset: ALL_PRESETS.indexOf(this.preset()),
      nodes: this.nodeCount(),
      seed: this.seed(),
      directed: this.directed(),
    };
    const q = this.query();
    if (q) options['query'] = `${Graph.nodeName(q[0])},${Graph.nodeName(q[1])}`;
    if (this.ctrl.player.cursor > 0) options['step'] = this.ctrl.player.cursor;
    options['scenario'] = scenarioCode(this.scenario()!);
    return shareLink('graph', options);
  };

  protected scenario = (): Scenario | null => ({
    algorithm: this.entry().id,
    step: this.ctrl.player.cursor,
    input: { tab: 'graph', graph: this.graph.clone() },
  });

  /**
   * The graph replaces the edited one (an undo step); an algorithm that needs a directed or an
   * undirected graph switches Directed (with a note), as choosing it does
   */
  protected loadScenario: ScenarioLoader = (scenario, notes) => {
    const input = scenario.input;
    if (input.tab !== 'graph') return 'Not a graph scenario.';
    const entry = this.entries.find((e) => e.id === scenario.algorithm);
    if (entry) this.entry.set(entry);
    else if (scenario.algorithm)
      notes.push(`Unknown algorithm "${scenario.algorithm}": kept ${this.entry().name}.`);
    this.remember();
    this.graph = input.graph.clone();
    this.nodeCount.set(Math.min(Math.max(this.graph.nodeCount(), 2), Graph.MAX_NODES));
    const algorithm = this.entry().graph;
    if (algorithm && algorithm.kind !== GraphKind.Any) {
      const directed = algorithm.kind === GraphKind.Directed;
      if (this.graph.directed() !== directed) {
        this.graph.setDirected(directed);
        notes.push(
          `${algorithm.name} needs ${directed ? 'a directed' : 'an undirected'} graph: ` +
            `Directed was switched ${directed ? 'on' : 'off'}.`,
        );
      }
    }
    this.directed.set(this.graph.directed());
    this.view = IDENTITY_VIEW;
    this.forget();
    this.changed();
    this.ctrl.seek(scenario.step);
    return '';
  };

  /** A node is dragged or an edge drawn (the status bar shows Editing) */
  private readonly editing = signal(false);
  /** The status bar: the run, Editing while the graph is edited */
  private readonly stopStatus = provideStatus(() => {
    this.graphVersion();
    const input = graphInput(this.graph.nodeCount(), this.graph.edgeCount());
    const status = runStatus(this.ctrl, 'Graph', this.entry().name, input);
    return this.editing() ? { ...status, state: 'editing' } : status;
  });

  /** What the search palette asks of this tab */
  private stopCommands?: () => void;

  ngOnDestroy(): void {
    this.cancelLongPress();
    this.stopStatus();
    this.stopCommands?.();
    this.ctrl.stop();
  }

  // Settings --------------------------------------------------------------------------------------

  protected selectEntry(id: string): void {
    const e = this.entries.find((x) => x.id === id);
    if (!e) return;
    this.entry.set(e);
    this.query.set(null);
    // Directed algorithms get a directed graph, spanning trees an undirected one
    if (e.graph?.kind === GraphKind.Directed && !this.graph.directed()) this.setDirected(true);
    else if (e.graph?.kind === GraphKind.Undirected && this.graph.directed())
      this.setDirected(false);
    else this.restartRun();
  }

  protected setDirected(on: boolean): void {
    this.remember();
    this.directed.set(on);
    this.graph.setDirected(on);
    this.changed();
  }

  protected generate(newSeed: boolean): void {
    if (newSeed) this.seed.set(new Rng(BigInt(this.seed()) * 7919n + 3n).uniform(1, 999_999));
    if (this.graph.nodeCount() > 0) this.remember();
    this.graph = makeGraph(this.preset(), this.nodeCount(), this.directed(), this.seed());
    this.directed.set(this.graph.directed());
    this.forget();
    this.changed();
  }

  /** Arranges the graph with the force-directed layout (an undo step), animated */
  protected layoutGraph(): void {
    if (this.graph.nodeCount() === 0 || this.dragNode >= 0 || this.edgeFrom >= 0) return;
    this.remember();
    this.layoutFrom = this.graph.nodes().map((p) => ({ ...p }));
    this.layoutStart = performance.now();
    moveNodes(this.graph, forceLayout(this.graph));
    this.changed(); // positions change the A* heuristic
  }

  /** Zoom and pan so the nodes fill the view */
  protected fit(): void {
    const rect = this.stage().element.getBoundingClientRect();
    this.view = fitView(this.graph, rect.width, rect.height);
  }

  /** Replaces the graph with the edge list in the text box (an undo step) */
  protected importEdgeList(): void {
    const list = parseEdgeList(this.importText(), this.importDirected());
    this.importErrors.set(
      list.errors.map((e) => (e.line > 0 ? `line ${e.line}: ${e.message}` : e.message)),
    );
    if (list.graph.nodeCount() === 0) return;
    this.remember();
    this.graph = list.graph;
    this.directed.set(this.graph.directed());
    this.view = IDENTITY_VIEW;
    this.forget();
    this.changed();
  }

  /** A text file into the text box */
  protected loadFile(input: HTMLInputElement): void {
    const file = input.files?.[0];
    if (!file) return;
    file.text().then(
      (text) => {
        this.importText.set(text);
        this.importFile.set(file.name);
        this.importErrors.set([]);
      },
      () => this.importErrors.set([`Could not read ${file.name}`]),
    );
    input.value = '';
  }

  protected copyEdgeList(): void {
    const list = formatEdgeList(this.graph);
    this.importText.set(list);
    navigator.clipboard?.writeText(list).then(
      () => this.exportNote.set('Copied (and put in the box above).'),
      () => this.exportNote.set('Put in the box above (the clipboard is not available).'),
    );
  }

  protected saveEdgeList(): void {
    const url = URL.createObjectURL(new Blob([formatEdgeList(this.graph)], { type: 'text/plain' }));
    const a = document.createElement('a');
    a.href = url;
    a.download = `algoviz-graph-${new Date().toISOString().slice(0, 19).replace(/[-:T]/g, '')}.txt`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
    this.exportNote.set(`Saved ${a.download}`);
  }

  protected clearGraph(): void {
    this.remember();
    const directed = this.graph.directed();
    this.graph = new Graph();
    this.graph.setDirected(directed);
    this.forget();
    this.changed();
  }

  protected undo(redo = false): void {
    const from = redo ? this.redoStack : this.undoStack;
    const to = redo ? this.undoStack : this.redoStack;
    const graph = from.pop();
    if (!graph) return;
    to.push(this.graph.clone());
    this.graph = graph;
    this.directed.set(graph.directed());
    this.forget();
    this.updateHistory();
    this.changed();
  }

  // Selection panel actions
  protected setStart(): void {
    this.remember();
    this.graph.setStart(this.selectedNode());
    this.changed();
  }
  protected setGoal(): void {
    this.remember();
    this.graph.setGoal(this.selectedNode());
    this.changed();
  }
  /** The card's node or edge; without a card the one under the mouse, else the last selected */
  protected deleteSelected(): void {
    const hovered = !this.popover() && (this.hoverNode >= 0 || this.hoverEdge >= 0);
    if (hovered) this.remove(this.hoverNode, this.hoverEdge);
    else this.remove(this.selectedNode(), this.selectedEdge());
  }
  /** Removes a node, else an edge (-1: none) */
  private remove(node: number, edge: number): void {
    if (node < 0 && edge < 0) return;
    this.remember();
    if (node >= 0) this.graph.removeNode(node);
    else this.graph.removeEdge(edge);
    this.forget();
    this.changed();
  }
  protected setEdgeWeight(weight: number, e = this.selectedEdge()): void {
    if (e < 0 || !Number.isFinite(weight)) return;
    this.remember();
    this.graph.setWeight(e, Math.max(-99, Math.min(999, Math.trunc(weight))));
    this.changed();
  }
  protected reverseEdge(e = this.selectedEdge()): void {
    if (e < 0) return;
    this.remember();
    const edge = { ...this.graph.edges()[e] };
    this.graph.removeEdge(e);
    this.selectedEdge.set(this.graph.addEdge(edge.to, edge.from, edge.weight));
    this.changed();
  }

  protected setQuery(row: number, column: number): void {
    const q = this.query();
    this.query.set(q && q[0] === row && q[1] === column ? null : [row, column]);
  }

  // Editing with the mouse ------------------------------------------------------------------------

  /** Selects a tool, or does what the toolbar's button says */
  protected toolAction(id: string): void {
    if (isGraphTool(id)) {
      this.tool.set(id);
      this.cancelDraft();
      this.closePopover();
      return;
    }
    const canvas = this.stage().element;
    const [w, h] = [canvas.clientWidth, canvas.clientHeight];
    switch (id) {
      case 'undo':
      case 'redo':
        return this.undo(id === 'redo');
      case 'layout':
        return this.layoutGraph();
      case 'fit':
        return this.fit();
      // Zooming with the buttons keeps the middle of the drawing where it is
      case 'zoom_in':
      case 'zoom_out': {
        const factor = id === 'zoom_in' ? ZOOM_STEP : 1 / ZOOM_STEP;
        this.view = zoomAt(this.view, w, h, w / 2, h / 2, factor);
        return;
      }
      case 'zoom':
        this.view = IDENTITY_VIEW;
    }
  }

  private cancelDraft(): void {
    this.draft.cancel();
    this.draftWaiting.set(false);
    this.editing.set(false);
  }

  protected closePopover(): void {
    this.popover.set(false);
  }

  // The menu --------------------------------------------------------------------------------------

  /** Opens the menu of what is at a point of the drawing: a node, else an edge, else empty space */
  private openMenu(x: number, y: number, node: number, edge: number, byKey = false): void {
    const rect = this.stage().element.getBoundingClientRect();
    this.closePopover(); // one surface at a time
    this.menuNode = node;
    this.menuEdge = node >= 0 ? -1 : edge;
    this.menuAt = toGraph(this.view, rect.width, rect.height, x, y);
    const e = this.graph.edges()[this.menuEdge];
    const arrow = this.graph.directed() ? '→' : '–';
    this.menu.set({
      target: node >= 0 ? 'node' : e ? 'edge' : 'empty',
      name: e ? `${Graph.nodeName(e.from)} ${arrow} ${Graph.nodeName(e.to)}` : Graph.nodeName(node),
      state: this.menuState(),
      edgeWeight: e?.weight ?? 0,
      x: rect.left + x,
      y: rect.top + y,
      byKey,
    });
  }

  /** Shift+F10: what is under the mouse, else the node or edge selected, else the middle */
  private openMenuByKey(): void {
    const canvas = this.stage().element;
    const [w, h] = [canvas.clientWidth, canvas.clientHeight];
    let [node, edge] = [this.hoverNode, this.hoverEdge];
    let at = this.mouse;
    if (node < 0 && edge < 0 && !this.mouseInside) {
      const e = this.graph.edges()[this.selectedEdge()];
      const selected = this.selectedNode() < this.graph.nodeCount() ? this.selectedNode() : -1;
      at = [w / 2, h / 2];
      if (e || selected >= 0) {
        [node, edge] = [e ? -1 : selected, this.selectedEdge()];
        const ends = e ? [e.from, e.to] : [selected];
        const places = ends.map((n) => nodePosition(this.graph, n, w, h, this.view));
        const middle = (k: 0 | 1): number =>
          places.reduce((sum, p) => sum + p[k], 0) / places.length;
        at = [middle(0), middle(1)];
      }
    }
    this.openMenu(at[0], at[1], node, edge, true);
  }

  private menuState(): MenuState {
    const g = this.graph;
    const [x, y] = this.menuAt;
    return {
      ...NO_STATE,
      isStart: this.menuNode >= 0 && this.menuNode === g.start(),
      isGoal: this.menuNode >= 0 && this.menuNode === g.goal(),
      canUndo: this.canUndo(),
      canRedo: this.canRedo(),
      directed: g.directed(),
      inside: x >= 0 && y >= 0 && x <= 1 && y <= 1,
      full: g.nodeCount() >= Graph.MAX_NODES,
      nodes: g.nodeCount(),
    };
  }

  protected menuAction(id: string, value: number): void {
    if (!menuEnabled(id, this.menuState())) return;
    const [node, edge] = [this.menuNode, this.menuEdge];
    switch (id) {
      case 'start':
      case 'goal':
        return this.press(id === 'start' ? 'setStart' : 'setGoal', node, -1, 0, 0);
      case 'edge':
        // As the Add edge tool with this node clicked: the next click ends the edge
        this.toolAction('edge');
        this.draft.press(node);
        this.draft.release(node);
        this.draftWaiting.set(this.draft.waiting);
        return this.editing.set(true);
      case 'delete_node':
      case 'delete_edge':
        return this.remove(node, edge);
      case 'weight':
        return this.setEdgeWeight(value, edge);
      case 'reverse':
        return this.reverseEdge(edge);
      case 'add_node':
        return this.press('addNode', -1, -1, ...this.menuAt);
      default:
        return this.toolAction(id);
    }
  }

  /** A finger went down: held still it opens the menu instead of its tap or drag */
  private startLongPress(x: number, y: number): void {
    this.cancelLongPress();
    this.longPress = setTimeout(() => {
      this.longPress = null;
      const { width, height } = this.stage().element.getBoundingClientRect();
      const node = nodeAt(this.graph, width, height, x, y, this.view);
      this.dropGesture();
      this.touchesSpent = true; // until the finger is up
      this.openMenu(x, y, node, edgeAt(this.graph, width, height, x, y, this.view));
    }, LONG_PRESS);
  }

  private cancelLongPress(): void {
    if (this.longPress) clearTimeout(this.longPress);
    this.longPress = null;
  }

  private select(node: number, edge: number, popover = false): void {
    this.selectedNode.set(node);
    this.selectedEdge.set(edge);
    this.popover.set(popover);
  }

  private local(e: PointerEvent): [number, number, number, number] {
    const rect = this.stage().element.getBoundingClientRect();
    return [e.clientX - rect.left, e.clientY - rect.top, rect.width, rect.height];
  }

  protected pointerDown(e: PointerEvent): void {
    const [x, y, w, h] = this.local(e);
    (e.target as HTMLElement).setPointerCapture?.(e.pointerId);
    this.mouse = [x, y];
    const touch = e.pointerType === 'touch';
    if (touch) {
      this.touches.set(e.pointerId, [x, y]);
      if (this.touches.size > 1) {
        this.startPinch();
        return;
      }
    }
    if (this.busy()) return; // one thing at a time
    if (e.button === 1) {
      // The middle button moves the view
      this.panFrom = [x - this.view.panX, y - this.view.panY];
      e.preventDefault();
      return;
    }
    const node = nodeAt(this.graph, w, h, x, y, this.view);
    if (e.button === 2) {
      // A drag from a node adds an edge; a click opens the menu
      this.cancelDraft();
      this.closePopover();
      this.rightPress.down(x, y);
      if (node >= 0) this.edgeFrom = node;
      return this.editing.set(node >= 0);
    }
    if (e.button !== 0) return;
    const edge = node >= 0 ? -1 : edgeAt(this.graph, w, h, x, y, this.view);
    if (this.popover() && node < 0 && edge < 0) {
      this.closePopover(); // a click beside the card only closes it
      return;
    }
    // Nodes live in the unit square (the faint frame when zoomed out)
    const [gx, gy] = toGraph(this.view, w, h, x, y);
    const inside = gx >= 0 && gy >= 0 && gx <= 1 && gy <= 1;
    const action = pressAction(this.tool(), node >= 0, edge >= 0, inside);
    this.touchFrom = touch ? [x, y] : null;
    if (touch) this.startLongPress(x, y);
    if (action === 'dragNode') {
      this.dragNode = node;
      this.dragged = false;
    } else if (action === 'draftEdge') {
      this.draft.press(node);
      this.draftWaiting.set(false);
      this.editing.set(this.draft.active);
    } else if (touch) {
      // A second finger may still make it a pinch: a tap counts when the finger comes up
      this.tap = () => this.press(action, node, edge, gx, gy);
    } else {
      this.press(action, node, edge, gx, gy);
    }
  }

  /** What a click does at once (dragging a node or an edge goes on in pointerMove and pointerUp) */
  private press(action: Press, node: number, edge: number, gx: number, gy: number): void {
    switch (action) {
      case 'editEdge':
        return this.select(-1, edge, true);
      case 'addNode':
        this.remember();
        this.select(this.graph.addNode(gx, gy), -1);
        return this.changed();
      case 'deleteNode':
      case 'deleteEdge':
        return this.remove(node, edge);
      case 'setStart':
      case 'setGoal':
        this.remember();
        if (action === 'setStart') this.graph.setStart(node);
        else this.graph.setGoal(node);
        return this.changed();
    }
  }

  private busy(): boolean {
    const drafting = this.draft.active && !this.draft.waiting;
    return (
      this.dragNode >= 0 ||
      this.edgeFrom >= 0 ||
      this.rightPress.active ||
      !!this.panFrom ||
      drafting
    );
  }

  /** The middle of the first two fingers and their distance */
  private fingers(): { middle: [number, number]; distance: number } {
    const [a, b] = [...this.touches.values()];
    return {
      middle: [(a[0] + b[0]) / 2, (a[1] + b[1]) / 2],
      distance: Math.max(1, Math.hypot(a[0] - b[0], a[1] - b[1])),
    };
  }

  /** A second finger: what the first one began is dropped, and the two zoom and move the view */
  private startPinch(): void {
    this.dropGesture();
    this.touchesSpent = true;
    this.pinch = { view: this.view, ...this.fingers() };
  }

  /** Ends a drag without its click; a node keeps the place it was dragged to */
  private dropGesture(): void {
    const moved = this.dragNode >= 0 && this.dragged;
    this.dragNode = this.edgeFrom = -1;
    this.panFrom = this.touchFrom = this.tap = null;
    this.rightPress.cancel();
    this.cancelLongPress();
    this.cancelDraft();
    if (moved) this.changed();
  }

  protected pointerMove(e: PointerEvent): void {
    const [x, y, w, h] = this.local(e);
    this.mouse = [x, y];
    if (this.touches.has(e.pointerId)) {
      this.touches.set(e.pointerId, [x, y]);
      if (this.pinch && this.touches.size > 1) {
        const { view, middle, distance } = this.pinch;
        const now = this.fingers();
        const zoomed = zoomAt(view, w, h, ...middle, now.distance / distance);
        const [dx, dy] = [now.middle[0] - middle[0], now.middle[1] - middle[1]];
        this.view = { ...zoomed, panX: zoomed.panX + dx, panY: zoomed.panY + dy };
      }
      if (this.touchesSpent) return;
      if (this.touchFrom) {
        // A finger is never quite still: nothing moves until it is clearly dragged
        if (Math.hypot(x - this.touchFrom[0], y - this.touchFrom[1]) < TOUCH_SLOP) return;
        this.touchFrom = this.tap = null;
        this.cancelLongPress();
      }
    }
    this.mouseInside = x >= 0 && y >= 0 && x < w && y < h;
    if (this.rightPress.far(x, y)) this.rightPress.cancel(); // a drag: an edge, or nothing
    if (this.panFrom) {
      this.view = { ...this.view, panX: x - this.panFrom[0], panY: y - this.panFrom[1] };
      return;
    }
    this.hoverNode = nodeAt(this.graph, w, h, x, y, this.view);
    this.hoverEdge = this.hoverNode >= 0 ? -1 : edgeAt(this.graph, w, h, x, y, this.view);
    if (this.dragNode >= 0) {
      if (!this.dragged) this.remember();
      this.dragged = true;
      this.closePopover();
      this.editing.set(true);
      const [gx, gy] = toGraph(this.view, w, h, x, y);
      this.graph.moveNode(this.dragNode, gx, gy);
    }
  }

  protected pointerUp(e: PointerEvent): void {
    const [x, y, w, h] = this.local(e);
    this.cancelLongPress();
    if (this.touches.delete(e.pointerId)) {
      if (this.touches.size < 2) this.pinch = null;
      if (this.touchesSpent) {
        this.touchesSpent = this.touches.size > 0;
        return;
      }
    }
    if (this.panFrom) {
      this.panFrom = null;
      return;
    }
    if (this.tap) {
      this.tap();
      this.tap = this.touchFrom = null;
      return;
    }
    const node = nodeAt(this.graph, w, h, x, y, this.view);
    if (this.rightPress.up()) {
      const from = this.edgeFrom;
      this.edgeFrom = -1;
      this.editing.set(false);
      this.openMenu(x, y, from, edgeAt(this.graph, w, h, x, y, this.view));
      return;
    }
    if (this.dragNode >= 0) {
      if (this.dragged)
        this.changed(); // positions change the A* heuristic
      else this.select(this.dragNode, -1, true);
      this.dragNode = -1;
    } else if (this.edgeFrom >= 0) {
      if (node >= 0 && node !== this.edgeFrom) this.connect(this.edgeFrom, node);
      this.edgeFrom = -1;
    } else if (this.draft.active) {
      const from = this.draft.from;
      const to = this.draft.release(node);
      if (to >= 0) {
        this.draft.cancel();
        this.connect(from, to);
      }
      this.draftWaiting.set(this.draft.waiting);
    }
    this.editing.set(this.draft.active);
  }

  /** The browser took the pointer (a system gesture): nothing is added */
  protected pointerCancel(e: PointerEvent): void {
    this.touches.delete(e.pointerId);
    if (this.touches.size < 2) this.pinch = null;
    this.touchesSpent = this.touches.size > 0;
    this.dropGesture();
  }

  protected pointerLeave(): void {
    this.hoverNode = this.hoverEdge = -1;
    this.mouseInside = false;
  }

  /** A new edge with a weight that fits its length */
  private connect(from: number, to: number): void {
    this.remember();
    const weight = Math.max(1, Math.round(this.graph.length(from, to) / 4));
    this.select(-1, this.graph.addEdge(from, to, weight));
    this.changed();
  }

  /** The wheel zooms around the mouse */
  protected wheel(e: WheelEvent): void {
    e.preventDefault();
    const rect = this.stage().element.getBoundingClientRect();
    const steps = -e.deltaY / (e.deltaMode === 0 ? 100 : 3);
    this.view = zoomAt(
      this.view,
      rect.width,
      rect.height,
      e.clientX - rect.left,
      e.clientY - rect.top,
      Math.pow(1.15, steps),
    );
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
    if (opensMenu(e) && target.tagName !== 'A') {
      if (!this.busy()) this.openMenuByKey();
      e.preventDefault();
      return;
    }
    if (e.key === 'Delete' || e.key === 'Backspace') {
      if (!this.busy()) this.deleteSelected();
      e.preventDefault();
      return;
    }
    if (e.key === 'Escape') {
      // The card first, then an edge that waits, and back to the default tool
      const card = this.popover();
      this.forget();
      if (!card) this.tool.set('select');
      return;
    }
    if (['r', 'R', 'n', 'N'].includes(e.key)) {
      this.generate(true); // N: the key before R was the same in every tab
      return;
    }
    const item = byKey(GRAPH_ITEMS, e.key);
    if (item && item.id !== 'help') {
      if (item.kind !== 'tool' || !this.busy()) this.toolAction(item.id);
      return;
    }
    if (this.ctrl.key(e)) e.preventDefault();
  }

  private remember(): void {
    this.undoStack.push(this.graph.clone());
    if (this.undoStack.length > MAX_UNDO) this.undoStack.shift();
    this.redoStack = [];
    this.updateHistory();
  }

  private updateHistory(): void {
    this.canUndo.set(this.undoStack.length > 0);
    this.canRedo.set(this.redoStack.length > 0);
  }

  /** Forgets the selection: after nodes or edges were removed their indexes may point elsewhere */
  private forget(): void {
    this.selectedNode.set(-1);
    this.selectedEdge.set(-1);
    this.layoutFrom = null;
    this.hoverNode = this.hoverEdge = this.dragNode = this.edgeFrom = -1;
    this.tap = null;
    this.cancelDraft();
    this.closePopover();
    this.query.set(null);
  }

  private changed(): void {
    this.graphVersion.update((v) => v + 1);
    this.restartRun();
  }

  // The run ---------------------------------------------------------------------------------------

  private restartRun(): void {
    this.runGraph = this.graph.clone();
    this.tourDistances = null;
    const n = this.runGraph.nodeCount();
    const m = this.runGraph.edgeCount();
    const entry = this.entry();
    const matrix = !!entry.graph?.usesMatrix;
    this.tracer = new GraphTracer(n, m, matrix);
    const initial = initialGraphState(n, m, matrix);
    if (n === 0) this.ctrl.load(initial, null);
    else if (entry.path) {
      const problem = {
        space: this.runGraph,
        start: this.runGraph.start(),
        goal: this.runGraph.goal(),
      };
      this.ctrl.load(initial, entry.path.run(this.tracer, problem));
    } else {
      this.ctrl.load(initial, entry.graph!.run(this.tracer, this.runGraph));
    }
  }

  protected stepLog = (): string =>
    this.ctrl.stepLog(`${this.entry().name} on a graph with ${this.graph.nodeCount()} nodes`, () =>
      this.captionFor(this.ctrl.player.current()),
    );

  // Text ------------------------------------------------------------------------------------------

  /** The sum of the edge weights along a path (the goal's distance label is hops for BFS, 0 for bidirectional searches) */
  private pathCost(path: number[]): number {
    let cost = 0;
    for (let i = 1; i < path.length; i++) {
      const e = this.runGraph.findEdge(path[i - 1], path[i]);
      cost += e >= 0 ? this.runGraph.edges()[e].weight : 0;
    }
    return cost;
  }

  private edgeName(edge: number): string {
    const e = this.runGraph.edges()[edge];
    if (!e) return '?';
    return `${Graph.nodeName(e.from)}${this.runGraph.directed() ? '→' : '–'}${Graph.nodeName(e.to)} (${e.weight})`;
  }

  private nodeValues(node: number): string {
    const s = this.ctrl.player.state;
    if (node >= s.distance.length) return '';
    const entry = this.entry();
    const distanceName = entry.graph ? (entry.graph.distanceName ?? '') : 'd';
    const labelName = entry.graph?.labelName ?? '';
    let text = '';
    const distance = s.distance[node];
    if (distanceName && (distance < INF_DISTANCE || entry.path)) {
      if (s.marks[node] !== NodeMark.Unseen || distance < INF_DISTANCE)
        text = `${distanceName} ${number(distance)}`;
    }
    const label = s.label[node];
    if (labelName && label !== NO_LABEL) text += (text ? '  ' : '') + `${labelName} ${label}`;
    return text;
  }

  private captionFor(e: Event | null): Caption {
    const node = Graph.nodeName;
    const muted = THEME.muted;
    const entry = this.entry();
    if (this.runGraph.nodeCount() === 0) {
      return [
        { text: 'Empty graph: click to add nodes, or choose a preset and Generate', colour: muted },
      ];
    }
    if (!e) {
      return [
        { text: 'Press ' },
        { text: 'Play', colour: THEME.path },
        { text: ' (Space) or step with ' },
        { text: '→', colour: THEME.path },
        { text: `   ·   ${graphHint(this.tool())}`, colour: muted },
      ];
    }
    const s = this.ctrl.player.state;
    const words = captionWords(entry.id, entry.family);
    if (this.ctrl.player.atEnd()) {
      if (entry.path && this.tracer.path.length > 0) {
        return [
          { text: 'Path: ', colour: THEME.path },
          { text: this.tracer.path.map(node).join(' → ') },
          { text: `   cost ${this.pathCost(this.tracer.path)}`, colour: muted },
        ];
      }
      if (entry.graph?.family === 'Minimum spanning tree') {
        let weight = 0;
        this.runGraph.edges().forEach((edge, i) => {
          if (s.edgeMarks[i] === EdgeMark.Tree) weight += edge.weight;
        });
        return [
          { text: 'Spanning tree: ', colour: THEME.sorted },
          { text: `${s.accepted} edges, total weight ${weight}` },
        ];
      }
      if (this.tracer.messages.length > 0) {
        return [
          {
            text: this.tracer.messages[this.tracer.messages.length - 1],
            colour: this.tracer.negativeCycle ? THEME.goal : THEME.path,
          },
        ];
      }
    }
    const distanceName = entry.graph ? (entry.graph.distanceName ?? '') : 'd';
    const labelName = entry.graph?.labelName ?? '';
    switch (e.type) {
      case EventType.Reach: {
        if (e.flags >> 4 === NodeMark.Unseen) {
          return [
            { text: 'Next round: ' },
            { text: node(e.a) },
            { text: ' forgets its mark', colour: muted },
          ];
        }
        const c: Caption = [{ text: node(e.a), colour: THEME.frontier }];
        c.push(e.b >= 0 ? { text: ' reached from ' } : { text: ' starts' });
        if (e.b >= 0) c.push({ text: node(e.b) });
        if (distanceName) {
          c.push({ text: `     ${distanceName} = ${number(e.value)}`, colour: muted });
          if (e.old < INF_DISTANCE && entry.path)
            c.push({ text: ` (was ${number(e.old)})`, colour: muted });
        }
        return c;
      }
      case EventType.Mark:
        switch (e.value as NodeMark) {
          case NodeMark.Visited:
            return [{ text: 'Done with ' }, { text: node(e.a), colour: THEME.visited }];
          case NodeMark.Frontier:
            return [
              { text: node(e.a), colour: THEME.frontier },
              {
                text: entry.graph?.usesMatrix ? ' is now k: allow paths through it' : ' is waiting',
              },
            ];
          case NodeMark.Path:
            if (this.runGraph.directed() && words.pathDirected)
              return worded(words.pathDirected, node(e.a), THEME.path);
            return worded(
              words.path ?? { before: 'Path goes through ', after: '' },
              node(e.a),
              THEME.path,
            );
          case NodeMark.Scanned:
            return [
              { text: node(e.a), colour: THEME.scanned },
              { text: ' is a dead end: step back and skip it this phase' },
            ];
          default:
            return [{ text: 'Mark ' }, { text: node(e.a) }];
        }
      case EventType.EdgeMark:
        switch (e.value as EdgeMark) {
          case EdgeMark.Candidate:
            return worded(
              words.candidate ?? { before: 'Consider edge ', after: '' },
              this.edgeName(e.a),
              THEME.frontier,
            );
          case EdgeMark.Tree:
            return worded(
              words.tree ?? { before: 'Edge ', after: ' joins the tree' },
              this.edgeName(e.a),
              THEME.sorted,
            );
          case EdgeMark.Rejected:
            return worded(
              words.rejected ?? { before: 'Drop edge ', after: ': its ends are already connected' },
              this.edgeName(e.a),
              THEME.rejected,
            );
          case EdgeMark.Cut:
            return [
              { text: 'Edge ' },
              { text: this.edgeName(e.a), colour: THEME.goal },
              { text: ' crosses the minimum cut (it is full)' },
            ];
          default: {
            const released: Wording | undefined =
              e.old === EdgeMark.Tree ? (words.releasedTree ?? words.released) : words.released;
            if (released) return worded(released, this.edgeName(e.a), undefined);
            return [
              { text: 'Edge ' },
              { text: this.edgeName(e.a) },
              { text: ' is released', colour: muted },
            ];
          }
        }
      case EventType.EdgeLabel: {
        const edge = this.runGraph.edges()[e.a];
        if (!edge) return [];
        const c: Caption = [
          { text: `flow ${node(edge.from)}→${node(edge.to)} = ` },
          { text: `${e.value}/${edge.weight}`, colour: THEME.write },
        ];
        if (e.old !== NO_LABEL) {
          const change = e.value - e.old;
          c.push({
            text: `  (${change >= 0 ? '+' : ''}${change}${change < 0 ? ': pushed back' : ''})`,
            colour: muted,
          });
        }
        return c;
      }
      case EventType.MatrixSet:
        return [
          { text: `dist[${node(e.a)}][${node(e.b)}] = ` },
          { text: number(e.value), colour: THEME.write },
          { text: `  (was ${number(e.old)})`, colour: muted },
        ];
      case EventType.NodeLabel:
        return [
          { text: `${labelName || 'label'}[${node(e.a)}] = ` },
          { text: number(e.value), colour: THEME.write },
          { text: `  (was ${number(e.old)})`, colour: muted },
        ];
      case EventType.NodeGroup: {
        const colour = groupColour(e.value);
        if (e.value > 0 && words.groupOther)
          return worded(words.groupOther, node(e.a), colour, e.value);
        if (words.group) return worded(words.group, node(e.a), colour, e.value);
        return [{ text: node(e.a), colour }, { text: ` joins the component of ${node(e.value)}` }];
      }
      case EventType.Call:
      case EventType.Return:
        return this.ctrl.callCaption(e, s.frames.length);
      case EventType.Message:
        return [{ text: this.tracer.messages[e.a] ?? '' }];
      default:
        return [];
    }
  }

  /** Quiz questions: which node is visited next, which edge is kept or dropped */
  private describe(e: Event): string {
    if (
      e.type === EventType.Mark &&
      (e.value === NodeMark.Visited || e.value === NodeMark.VisitedB)
    ) {
      return 'visit ' + Graph.nodeName(e.a);
    }
    if (e.type === EventType.EdgeMark && e.value === EdgeMark.Tree)
      return 'keep edge ' + this.edgeName(e.a);
    if (e.type === EventType.EdgeMark && e.value === EdgeMark.Rejected)
      return 'drop edge ' + this.edgeName(e.a);
    return '';
  }
}

/** The number of different groups (colours, sides) */
function colourCount(s: GraphState): number {
  return new Set([...s.group].filter((g) => g >= 0)).size;
}

/** Shortest distances between all nodes with the edges both ways (for the TSP tour cost) */
function undirectedDistances(g: Graph): number[] {
  const n = g.nodeCount();
  const d = new Array<number>(n * n).fill(INF_DISTANCE);
  for (let i = 0; i < n; i++) d[i * n + i] = 0;
  for (const edge of g.edges()) {
    d[edge.from * n + edge.to] = Math.min(d[edge.from * n + edge.to], edge.weight);
    d[edge.to * n + edge.from] = Math.min(d[edge.to * n + edge.from], edge.weight);
  }
  for (let k = 0; k < n; k++) {
    for (let i = 0; i < n; i++) {
      for (let j = 0; j < n; j++) {
        if (d[i * n + k] < INF_DISTANCE && d[k * n + j] < INF_DISTANCE)
          d[i * n + j] = Math.min(d[i * n + j], d[i * n + k] + d[k * n + j]);
      }
    }
  }
  return d;
}

/**
 * The TSP runs' tour: the nodes in the order of their position (distance), each leg a shortest path
 * (d from undirectedDistances). Closed once every node has a position. Returns the cost and whether
 * closed.
 */
function tourCost(g: Graph, d: readonly number[], s: GraphState): [number, boolean] {
  const n = g.nodeCount();
  const order: number[] = [];
  for (let v = 0; v < n; v++) if (s.distance[v] < INF_DISTANCE) order.push(v);
  order.sort((a, b) => s.distance[a] - s.distance[b]);
  const closed = n > 1 && order.length === n;
  let cost = 0;
  for (let i = 0; i + 1 < order.length + (closed ? 1 : 0); i++) {
    const leg = d[order[i] * n + order[(i + 1) % order.length]];
    cost = leg >= INF_DISTANCE || cost >= INF_DISTANCE ? INF_DISTANCE : cost + leg;
  }
  return [cost, closed];
}
