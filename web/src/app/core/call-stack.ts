import { Event, EventType, event } from './event';

/** One active call of a recursive algorithm: which function (kind) and up to three arguments */
export interface Frame {
  kind: number;
  args: [number, number, number];
}

export enum CallRange {
  None,
  LoHi, // a[args[0]..args[1]]
  LoLength, // a[args[0]..args[0] + args[1] - 1]
}

/**
 * How a function of an algorithm is shown: name and up to three parameters. Parameters whose bit
 * is set in nodeParams are nodes or cells, shown by name instead of as numbers.
 */
export interface CallSignature {
  name: string;
  params: string[];
  nodeParams?: number;
  range?: CallRange; // default LoHi
}

export function rangeOf(signature: CallSignature, frame: Frame): [number, number] {
  switch (signature.range ?? CallRange.LoHi) {
    case CallRange.LoHi:
      return [frame.args[0], frame.args[1]];
    case CallRange.LoLength:
      return [frame.args[0], frame.args[0] + frame.args[1] - 1];
    default:
      return [-1, -1];
  }
}

export function callEvent(frame: Frame, line: number): Event {
  return event({
    type: EventType.Call,
    line,
    a: frame.args[0],
    b: frame.args[1],
    c: frame.args[2],
    value: frame.kind,
  });
}

export function returnEvent(frame: Frame, line: number): Event {
  return { ...callEvent(frame, line), type: EventType.Return };
}

export function frameOf(e: Event): Frame {
  return { kind: e.value, args: [e.a, e.b, e.c] };
}

/** Changes the stack for Call/Return events; returns the change in the call count */
export function applyFrame(frames: Frame[], e: Event): number {
  if (e.type === EventType.Call) {
    frames.push(frameOf(e));
    return 1;
  }
  if (e.type === EventType.Return) {
    frames.pop();
  }
  return 0;
}

export function undoFrame(frames: Frame[], e: Event): number {
  if (e.type === EventType.Call) {
    frames.pop();
    return -1;
  }
  if (e.type === EventType.Return) {
    frames.push(frameOf(e));
  }
  return 0;
}

/** "mergeSort(0, 14)"; nodeName names node parameters */
export function formatCall(
  signature: CallSignature,
  frame: Frame,
  nodeName?: (node: number) => string,
): string {
  const args = signature.params.map((_, i) => {
    const arg = frame.args[i];
    const node = ((signature.nodeParams ?? 0) >> i) & 1;
    return node && nodeName ? nodeName(arg) : String(arg);
  });
  return `${signature.name}(${args.join(', ')})`;
}
