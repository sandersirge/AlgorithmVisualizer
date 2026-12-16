import { Event, EventType } from './event';
import { GraphState, GraphTracer, NodeMark, graphStateOps, initialGraphState } from './graph-state';
import { Grid } from './grid';
import { PathAlgorithm, anyAnglePathCost } from './paths';
import { Player, StateOps } from './player';
import { SortState, SortTracer, initialSortState, sortStateOps } from './sort-state';
import { SortAlgorithm } from './sorts';

export interface Lane<S> {
  /** The algorithm's name */
  name: string;
  player: Player<S>;
  /** Operations after the first i recorded events */
  workAfter: number[];
}

/**
 * Several algorithms on the same input, run side by side on one clock that counts operations, as
 * the desktop app's Race (inc/core/race.hpp): one tick moves every racer one operation further, so
 * the racer that does the least work finishes first. What counts as an operation is up to the kind
 * of race (isWork); everything else (markers, messages) costs no time and is shown together with
 * the operation before it. Each racer keeps its own recorded run, so the race can be seeked to any
 * tick, also backwards.
 */
export class Race<S> {
  protected lanes: Lane<S>[] = [];
  private tickValue = 0;

  constructor(
    private readonly ops: StateOps<S>,
    private readonly isWork: (e: Event) => boolean,
  ) {}

  clear(): void {
    this.lanes = [];
    this.tickValue = 0;
  }

  get laneCount(): number {
    return this.lanes.length;
  }
  lane(i: number): Lane<S> {
    return this.lanes[i];
  }
  get tick(): number {
    return this.tickValue;
  }
  /** Operations the racer has done at its current position */
  work(i: number): number {
    const lane = this.lanes[i];
    return lane.workAfter[lane.player.cursor];
  }

  /** Every racer to `tick` operations, or to its end when it needs fewer */
  seek(tick: number): void {
    this.tickValue = Math.max(0, tick);
    for (const lane of this.lanes) this.seekLane(lane, this.tickValue);
  }

  /** Records up to `budget` more events per racer, so the totals become known */
  prefetch(budget: number): void {
    for (const lane of this.lanes) {
      lane.player.prefetch(budget);
      this.count(lane);
    }
  }

  /** The operations a racer needs in total, or -1 while its run is not fully recorded */
  total(i: number): number {
    const lane = this.lanes[i];
    return lane.player.finished ? lane.workAfter[lane.workAfter.length - 1] : -1;
  }
  /** The tick where the last racer finishes once all totals are known, else the most recorded */
  length(): number {
    let longest = 0;
    for (const lane of this.lanes) {
      longest = Math.max(longest, lane.workAfter[lane.workAfter.length - 1]);
    }
    return longest;
  }
  lengthKnown(): boolean {
    return this.lanes.every((lane) => lane.player.finished);
  }
  /** True when the racer has finished at the current tick */
  finished(i: number): boolean {
    const t = this.total(i);
    return t >= 0 && this.tickValue >= t;
  }
  /** 1 for the racer that finished first, 2 for the next, ... (ties share); 0 while running */
  place(i: number): number {
    if (!this.finished(i)) return 0;
    const mine = this.total(i);
    let faster = 0;
    for (let other = 0; other < this.lanes.length; other++) {
      const t = this.total(other);
      if (other !== i && t >= 0 && t < mine) faster++;
    }
    return faster + 1;
  }
  /** True when the racer was stopped by the step limit (its total is not a real finish) */
  limitReached(i: number): boolean {
    return this.lanes[i].player.limitReached;
  }

  protected addLane(
    name: string,
    initial: S,
    run: Iterator<Event>,
    limit: number = Player.DEFAULT_LIMIT,
  ): void {
    const player = new Player<S>(this.ops);
    player.load(initial, run, limit);
    this.lanes.push({ name, player, workAfter: [0] });
  }

  /** Extends workAfter over newly recorded events */
  private count(lane: Lane<S>): void {
    const recorded = lane.player.recorded;
    while (lane.workAfter.length <= recorded) {
      const i = lane.workAfter.length - 1;
      const last = lane.workAfter[i];
      lane.workAfter.push(last + (this.isWork(lane.player.eventAt(i)) ? 1 : 0));
    }
  }

  // The position for a tick is canonical, so seeking there from either side shows the same state:
  // after the operation that brings the count to `tick` and the markers that follow it, before
  // the next operation.
  private seekLane(lane: Lane<S>, tick: number): void {
    const p = lane.player;
    this.count(lane);
    const done = (): number => lane.workAfter[p.cursor];
    // Back over operations past the tick, and over trailing markers (they are applied again below)
    while (p.cursor > 0 && (done() > tick || !this.isWork(p.current()!))) p.stepBack();
    // Forward: operations up to the tick, then the markers after it
    for (;;) {
      const next = p.peek();
      if (!next) break;
      this.count(lane); // peek may have recorded a new event
      if (this.isWork(next) && done() >= tick) break;
      p.stepForward();
    }
    this.count(lane);
  }
}

/**
 * Sorting algorithms on the same array. An operation is a comparison, a swap or a write (also to
 * the helper arrays); pivot, range, "in final place" and messages are free.
 */
export class SortRace extends Race<SortState> {
  private algorithmList: SortAlgorithm[] = [];

  constructor() {
    super(sortStateOps, SortRace.isWork);
  }

  static isWork(e: Event): boolean {
    switch (e.type) {
      case EventType.Compare:
      case EventType.Swap:
      case EventType.Set:
      case EventType.AuxSet:
      case EventType.CountSet:
        return true;
      default:
        return false;
    }
  }

  /** Operations in a state (the same count as work() for a lane in that state) */
  static work(s: SortState): number {
    return s.comparisons + s.swaps + s.writes + s.auxWrites;
  }

  /** A new race on this input (each algorithm gets a copy); the clock goes back to 0 */
  start(algorithms: readonly SortAlgorithm[], input: readonly number[], limit?: number): void {
    this.clear();
    this.algorithmList = [...algorithms];
    for (const algorithm of algorithms) {
      const tracer = new SortTracer(input);
      this.addLane(algorithm.name, initialSortState(input), algorithm.run(tracer), limit);
    }
    this.seek(0); // markers before the first operation (e.g. the first range) show at tick 0
  }

  algorithm(lane: number): SortAlgorithm {
    return this.algorithmList[lane];
  }
}

/**
 * Path searches on the same grid. An operation touches a cell: reaching it (discovering it or
 * finding a cheaper way to it), visiting it, scanning it (jump point search) or forgetting it (a
 * new IDA* round). Marking the found path is free.
 */
export class PathRace extends Race<GraphState> {
  private algorithmList: PathAlgorithm[] = [];
  private tracers: GraphTracer[] = [];
  private gridValue = new Grid(2, 2);

  constructor() {
    super(graphStateOps, PathRace.isWork);
  }

  static isWork(e: Event): boolean {
    if (e.type === EventType.Reach) return true;
    return e.type === EventType.Mark && e.value !== NodeMark.Path;
  }

  /** A new race on a copy of this grid; the clock goes back to 0 */
  start(algorithms: readonly PathAlgorithm[], grid: Grid, limit?: number): void {
    this.clear();
    this.algorithmList = [...algorithms];
    this.tracers = [];
    this.gridValue = grid.clone();
    const g = this.gridValue;
    for (const algorithm of algorithms) {
      const tracer = new GraphTracer(g.nodeCount());
      this.tracers.push(tracer);
      const problem = { space: g, grid: g, start: g.start, goal: g.goal };
      this.addLane(
        algorithm.name,
        initialGraphState(g.nodeCount()),
        algorithm.run(tracer, problem),
        limit,
      );
    }
    this.seek(0);
  }

  algorithm(lane: number): PathAlgorithm {
    return this.algorithmList[lane];
  }
  get grid(): Grid {
    return this.gridValue;
  }
  /** The path the racer found (empty while searching, or when there is none) */
  path(lane: number): number[] {
    return this.tracers[lane].path;
  }
  /** The cost of the racer's path on the grid (sum of its moves), 0 without a path */
  pathCost(lane: number): number {
    const cells = this.path(lane);
    // Theta*'s segments cost their straight lines
    if (this.algorithm(lane).anyAngle) return anyAnglePathCost(this.gridValue, cells);
    let cost = 0;
    for (let i = 1; i < cells.length; i++) {
      const arc = this.gridValue.neighbors(cells[i - 1]).find((a) => a.to === cells[i]);
      cost += arc ? arc.cost : 0;
    }
    return cost;
  }
}
