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
import { ALL_PRESETS, Graph, GraphPreset, makeGraph, presetName } from '../core/graph';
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
import { ExportPanel } from '../shared/export-panel';
import { PlaybackBar } from '../shared/playback-bar';
import { Caption, RunController, follow } from '../shared/run-controller';
import { CallStack, CaptionView, Pseudocode, Quiz, Section, Stats } from '../shared/run-panels';
import { Settings, shareLink, startSettings, urlOptions } from '../shared/settings';
import { DrawFn, StageCanvas } from '../shared/stage-canvas';
import { THEME } from '../shared/theme';
import { Wording, captionWords, worded } from './graph-captions';
import { GraphRenderer, MARGIN, edgeAt, groupColour, nodeAt } from './graph-renderer';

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

@Component({
  selector: 'app-graph-page',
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
  templateUrl: './graph-page.html',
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
  private hoverNode = -1;
  private hoverEdge = -1;
  private mouse: [number, number] = [0, 0];

  protected readonly unit = computed(() => this.entry().stepUnit ?? '');
  /** Max flow (Edmonds-Karp, Dinic): directed, source = start, sink = goal */
  protected readonly isFlow = computed(
    () => this.entry().family === FLOW_FAMILY && this.entry().graph?.kind === GraphKind.Directed,
  );
  protected readonly isMatching = computed(() => this.entry().id === 'hopcroft_karp');
  protected readonly caption = follow(this.ctrl, () => this.captionFor(this.ctrl.player.current()));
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
      const [cost, closed] = tourCost(this.runGraph, s);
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
    const size = s.matrixSize;
    const current = this.ctrl.player.current();
    const changed = current?.type === EventType.MatrixSet ? current.a * size + current.b : -1;
    const k =
      current?.type === EventType.Mark && current.value === NodeMark.Frontier ? current.a : -1;
    const rows: { cells: { text: string; changed: boolean; inf: boolean }[] }[] = [];
    for (let r = 0; r < size; r++) {
      const cells = [];
      for (let c = 0; c < size; c++) {
        const v = matrixAt(s, r, c);
        cells.push({ text: number(v), changed: r * size + c === changed, inf: v >= INF_DISTANCE });
      }
      rows.push({ cells });
    }
    return { size, rows, k, step: this.ctrl.player.cursor };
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
      graph: this.graph,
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
      edgeFrom: this.edgeFrom,
      mouse: this.mouse,
      callNodes: this.entry().path ? s.frames.map((f) => f.args[0]) : [],
    });
  };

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
    if (query.length === 2 && query.every((n) => n >= 0)) this.query.set([query[0], query[1]]);
    this.ctrl.start();
    const step = Number(urlOptions().get('step'));
    if (step > 0) this.ctrl.seek(step);
  }

  private nodeIndex(name: string): number {
    for (let n = 0; n < this.graph.nodeCount(); n++) {
      if (Graph.nodeName(n) === name.trim().toUpperCase()) return n;
    }
    return -1;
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

  /** An address that opens this tab with the same generated graph and step (edits are not included) */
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
    return shareLink('graph', options);
  };

  ngOnDestroy(): void {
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
  protected deleteSelected(): void {
    if (this.selectedEdge() >= 0) {
      this.remember();
      this.graph.removeEdge(this.selectedEdge());
    } else if (this.selectedNode() >= 0) {
      this.remember();
      this.graph.removeNode(this.selectedNode());
    } else {
      return;
    }
    this.forget();
    this.changed();
  }
  protected setEdgeWeight(weight: number): void {
    const e = this.selectedEdge();
    if (e < 0 || !Number.isFinite(weight)) return;
    this.remember();
    this.graph.setWeight(e, Math.max(-99, Math.min(999, Math.trunc(weight))));
    this.changed();
  }
  protected reverseEdge(): void {
    const e = this.selectedEdge();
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

  private local(e: PointerEvent): [number, number, number, number] {
    const rect = this.stage().element.getBoundingClientRect();
    return [e.clientX - rect.left, e.clientY - rect.top, rect.width, rect.height];
  }

  protected pointerDown(e: PointerEvent): void {
    const [x, y, w, h] = this.local(e);
    (e.target as HTMLElement).setPointerCapture?.(e.pointerId);
    const node = nodeAt(this.graph, w, h, x, y);
    if (e.button === 2) {
      if (node >= 0) this.edgeFrom = node;
      return;
    }
    if (e.button !== 0) return;
    if (node >= 0) {
      this.dragNode = node;
      this.dragged = false;
      return;
    }
    const edge = edgeAt(this.graph, w, h, x, y);
    if (edge >= 0) {
      this.selectedEdge.set(edge);
      this.selectedNode.set(-1);
      return;
    }
    if (x < MARGIN / 2 || y < MARGIN / 2 || x > w - MARGIN / 2 || y > h - MARGIN / 2) return;
    this.remember();
    const added = this.graph.addNode(
      (x - MARGIN) / (w - 2 * MARGIN),
      (y - MARGIN) / (h - 2 * MARGIN),
    );
    this.selectedNode.set(added);
    this.selectedEdge.set(-1);
    this.changed();
  }

  protected pointerMove(e: PointerEvent): void {
    const [x, y, w, h] = this.local(e);
    this.mouse = [x, y];
    this.hoverNode = nodeAt(this.graph, w, h, x, y);
    this.hoverEdge = this.hoverNode >= 0 ? -1 : edgeAt(this.graph, w, h, x, y);
    if (this.dragNode >= 0) {
      if (!this.dragged) this.remember();
      this.dragged = true;
      this.graph.moveNode(
        this.dragNode,
        (x - MARGIN) / (w - 2 * MARGIN),
        (y - MARGIN) / (h - 2 * MARGIN),
      );
    }
  }

  protected pointerUp(e: PointerEvent): void {
    const [x, y, w, h] = this.local(e);
    if (this.dragNode >= 0) {
      if (this.dragged)
        this.changed(); // positions change the A* heuristic
      else {
        this.selectedNode.set(this.dragNode);
        this.selectedEdge.set(-1);
      }
      this.dragNode = -1;
    } else if (this.edgeFrom >= 0) {
      const node = nodeAt(this.graph, w, h, x, y);
      if (node >= 0 && node !== this.edgeFrom) {
        this.remember();
        const weight = Math.max(1, Math.round(this.graph.length(this.edgeFrom, node) / 4));
        this.selectedEdge.set(this.graph.addEdge(this.edgeFrom, node, weight));
        this.selectedNode.set(-1);
        this.changed();
      } else if (node >= 0) {
        this.selectedNode.set(node);
        this.selectedEdge.set(-1);
      }
      this.edgeFrom = -1;
    }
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
    if (e.key === 'Delete' || e.key === 'Backspace') {
      this.deleteSelected();
      e.preventDefault();
      return;
    }
    if (e.key === 'Escape') {
      this.forget();
      return;
    }
    if (!e.ctrlKey && !e.metaKey && (e.key === 'n' || e.key === 'N')) {
      this.generate(true);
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
    this.hoverNode = this.hoverEdge = this.dragNode = this.edgeFrom = -1;
    this.query.set(null);
  }

  private changed(): void {
    this.graphVersion.update((v) => v + 1);
    this.restartRun();
  }

  // The run ---------------------------------------------------------------------------------------

  private restartRun(): void {
    this.runGraph = this.graph.clone();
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
        { text: '   ·   click: add node, right-drag: add edge', colour: muted },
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
              '#c8646a',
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

/**
 * The TSP runs' tour: the nodes in the order of their position (distance), each leg a shortest path
 * with the edges both ways. Closed once every node has a position. Returns the cost and whether closed.
 */
function tourCost(g: Graph, s: GraphState): [number, boolean] {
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
