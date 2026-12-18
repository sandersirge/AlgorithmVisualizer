// The data structures tab's words: captions and quiz answers (the same as the desktop app's,
// src/gui/structures_mode.cpp)
import { Event, EventType } from '../core/event';
import {
  COLOUR_LABEL,
  EMPTY_CELL,
  HEIGHT_LABEL,
  RED,
  StructMarkKind,
  StructOpKind,
  StructureState,
  TOMBSTONE,
} from '../core/structure-state';
import { Operation, StructureKind, operationText } from '../core/structures';
import { Caption } from '../shared/run-controller';
import { THEME } from '../shared/theme';

/** What a caption needs besides the event: the state after it and the run */
export interface CaptionContext {
  state: StructureState;
  kind: StructureKind;
  operations: readonly Operation[];
  messages: readonly string[];
  atEnd: boolean;
}

/** The index into the operation list of the operation shown (-1 before the first) */
export function currentOperation(state: StructureState, kind: StructureKind): number {
  const hash = kind === StructureKind.HashChaining || kind === StructureKind.HashProbing;
  return state.ops.length - 1 - (hash ? 1 : 0);
}

export function nodeKey(s: StructureState, node: number): string {
  return node < 0 || node >= s.nodes.length ? 'nil' : String(s.nodes[node].key);
}

export function cellName(kind: StructureKind, array: number, index: number): string {
  switch (kind) {
    case StructureKind.Heap:
      return `a[${index}]`;
    case StructureKind.HashChaining:
      return `bucket[${index}]`;
    case StructureKind.HashProbing:
      return `slot[${index}]`;
    default:
      return `${array === 0 ? 'parent' : 'rank'}[${index}]`;
  }
}

function cellValue(s: StructureState, kind: StructureKind, value: number): string {
  if (kind === StructureKind.HashChaining) return value < 0 ? 'nil' : nodeKey(s, value);
  if (value === TOMBSTONE) return 'tombstone';
  if (value === EMPTY_CELL) return 'empty';
  return String(value);
}

const cell = (s: StructureState, array: number, index: number): number =>
  s.arrays[array][index] ?? EMPTY_CELL;

const relation = (sign: number): string => (sign < 0 ? '<' : sign > 0 ? '>' : '=');

export function structureCaption(e: Event | null, c: CaptionContext): Caption {
  const s = c.state;
  const kind = c.kind;
  if (!e) {
    return [
      { text: 'Press ' },
      { text: 'Play', colour: THEME.compare },
      { text: ' (Space) or step with ' },
      { text: '→', colour: THEME.compare },
      { text: '   ·   R: new operations', colour: THEME.muted },
    ];
  }
  if (c.atEnd) {
    return [
      { text: 'Done ✓', colour: THEME.sorted },
      {
        text: `  ${c.operations.length} operations, ${s.comparisons} comparisons, ${s.writes} writes`,
        colour: THEME.muted,
      },
    ];
  }
  const links = [kind === StructureKind.HashChaining ? 'next' : 'left', 'right', 'parent'];
  switch (e.type) {
    case EventType.StructOp: {
      const opKind = e.a as StructOpKind;
      if (opKind === StructOpKind.Create) {
        const what =
          kind === StructureKind.UnionFind
            ? `${e.value} sets: every element is its own root`
            : kind === StructureKind.HashChaining
              ? `an empty table of ${e.value} buckets`
              : `an empty table of ${e.value} slots`;
        return [{ text: 'Start with ' }, { text: what, colour: THEME.frontier }];
      }
      let text = operationText({ kind: opKind, a: e.value, b: e.b, keys: [] }, kind);
      if (opKind === StructOpKind.Build) text = `build-heap from ${e.value} keys`;
      return [
        { text: `Operation ${currentOperation(s, kind) + 1} of ${c.operations.length}: ` },
        { text, colour: THEME.compare },
      ];
    }
    case EventType.StructNew:
      return [{ text: 'New node ' }, { text: String(e.value), colour: THEME.write }];
    case EventType.StructFree:
      return [{ text: 'Free the node ' }, { text: String(e.value), colour: THEME.swap }];
    case EventType.StructKey:
      return [{ text: `key of node ${e.old} = ` }, { text: String(e.value), colour: THEME.write }];
    case EventType.StructLink:
      if (e.a < 0) {
        return [
          { text: 'root = ' },
          { text: nodeKey(s, e.c), colour: THEME.write },
          { text: `  (was ${nodeKey(s, e.old)})`, colour: THEME.muted },
        ];
      }
      return [
        { text: `${nodeKey(s, e.a)}.${links[e.b]} = ` },
        { text: nodeKey(s, e.c), colour: THEME.write },
        { text: `  (was ${nodeKey(s, e.old)})`, colour: THEME.muted },
      ];
    case EventType.StructInfo:
      if (e.b === HEIGHT_LABEL) {
        return [
          { text: `height(${nodeKey(s, e.a)}) = ` },
          { text: String(e.value), colour: THEME.write },
          { text: `  (was ${e.old})`, colour: THEME.muted },
        ];
      }
      return [
        { text: nodeKey(s, e.a) },
        e.value === RED
          ? { text: ' turns red', colour: THEME.redNode }
          : { text: ' turns black', colour: THEME.muted },
      ];
    case EventType.StructCell: {
      const name = cellName(kind, e.b, e.a);
      if (e.flags === 1) {
        return [
          { text: 'Swap ' },
          { text: `${name} = ${e.old}`, colour: THEME.swap },
          { text: ' and ' },
          { text: `${cellName(kind, e.b, e.c)} = ${e.value}`, colour: THEME.swap },
        ];
      }
      if (e.flags === 2) {
        return [
          { text: '… and ' },
          { text: `${name} = ${e.value}`, colour: THEME.swap },
          { text: ': swapped', colour: THEME.muted },
        ];
      }
      const caption: Caption = [
        { text: `${name} = ` },
        { text: cellValue(s, kind, e.value), colour: THEME.write },
      ];
      if (e.c >= 0) {
        caption.push({ text: `  (from ${cellName(kind, e.b, e.c)})`, colour: THEME.muted });
      } else if (kind === StructureKind.UnionFind && e.line === 6) {
        caption.push({ text: '  (path compression)', colour: THEME.muted });
      } else if (e.old !== EMPTY_CELL || kind !== StructureKind.Heap) {
        caption.push({ text: `  (was ${cellValue(s, kind, e.old)})`, colour: THEME.muted });
      }
      return caption;
    }
    case EventType.StructResize: {
      const what =
        kind === StructureKind.HashChaining
          ? 'buckets'
          : kind === StructureKind.HashProbing
            ? 'slots'
            : 'cells';
      const array =
        kind === StructureKind.UnionFind
          ? e.a === 0
            ? 'parent'
            : 'rank'
          : kind === StructureKind.Heap
            ? 'a'
            : 'the table';
      return [
        { text: `${array} has ` },
        { text: `${e.value} ${what}`, colour: THEME.write },
        { text: `  (was ${e.old})`, colour: THEME.muted },
      ];
    }
    case EventType.StructCompare: {
      const value = e.b < 0 ? nodeKey(s, e.a) : cellValue(s, kind, cell(s, e.b, e.a));
      const there = e.b < 0 ? value : `${cellName(kind, e.b, e.a)} = ${value}`;
      const what = kind === StructureKind.UnionFind ? `rank ${e.value}` : String(e.value);
      return [
        { text: 'Compare ' },
        { text: what, colour: THEME.compare },
        { text: ' with ' },
        { text: there, colour: THEME.compare },
        { text: `   →   ${e.value} ${relation(e.old)} ${value}` },
      ];
    }
    case EventType.StructMark: {
      const item = e.b < 0 ? nodeKey(s, e.a) : cellName(kind, e.b, e.a);
      switch (e.value as StructMarkKind) {
        case StructMarkKind.Pivot: {
          const left = e.line === 19 || e.line === 32;
          return [
            { text: `Rotate ${left ? 'left' : 'right'} at ` },
            { text: item, colour: THEME.pivot },
          ];
        }
        case StructMarkKind.Found:
          if (kind === StructureKind.UnionFind) {
            return [
              { text: `${e.a} is a root: ` },
              { text: "the set's name", colour: THEME.sorted },
            ];
          }
          return [
            { text: 'Found ' },
            {
              text: e.b < 0 ? item : `${cell(s, e.b, e.a)} in ${item}`,
              colour: THEME.sorted,
            },
          ];
        case StructMarkKind.Path:
          if (kind === StructureKind.UnionFind) {
            return [
              { text: 'Walk up: ' },
              { text: item, colour: THEME.compare },
              { text: ` = ${cell(s, 0, e.a)}`, colour: THEME.muted },
            ];
          }
          if (e.b >= 0 && cell(s, e.b, e.a) === TOMBSTONE) {
            return [
              { text: 'Probe ' },
              { text: item, colour: THEME.compare },
              { text: ': a tombstone, go on', colour: THEME.muted },
            ];
          }
          if (e.b >= 0) {
            return [
              { text: 'Probe ' },
              { text: item, colour: THEME.compare },
              { text: ': taken, go on', colour: THEME.muted },
            ];
          }
          return [{ text: 'Walk to ' }, { text: item, colour: THEME.compare }];
        case StructMarkKind.Focus: {
          const op = s.ops[s.ops.length - 1];
          if (kind === StructureKind.HashChaining || kind === StructureKind.HashProbing) {
            return [
              { text: `${op.value} mod ${s.arrays[0].length} = ${e.a}: ` },
              { text: `start at ${item}`, colour: THEME.frontier },
            ];
          }
          if (kind === StructureKind.Heap) {
            return [
              { text: 'siftDown(' },
              { text: String(e.a), colour: THEME.frontier },
              { text: ')' },
            ];
          }
          if (kind === StructureKind.Avl && e.line === 9) {
            return [
              { text: 'Check ' },
              { text: item, colour: THEME.frontier },
              { text: ': update its height, check its balance', colour: THEME.muted },
            ];
          }
          if (kind === StructureKind.RedBlack && e.line === 2) {
            return [
              { text: item, colour: THEME.frontier },
              { text: ' has a red parent: fix it', colour: THEME.muted },
            ];
          }
          if (kind === StructureKind.RedBlack && e.line === 20) {
            return [
              { text: 'The paths through ' },
              { text: item, colour: THEME.frontier },
              { text: ' are one black node short', colour: THEME.muted },
            ];
          }
          return [
            { text: 'The smallest key on the right: ' },
            { text: item, colour: THEME.frontier },
          ];
        }
        default:
          return [{ text: 'Clear the mark of ' }, { text: item }];
      }
    }
    case EventType.Message:
      return [{ text: c.messages[e.a] ?? '…' }];
    default:
      return [{ text: '…' }];
  }
}

/** The quiz's answer for an event; empty = no question there */
export function structureDescribe(e: Event, s: StructureState, kind: StructureKind): string {
  switch (e.type) {
    case EventType.StructCompare:
      return e.b < 0
        ? `compare ${e.value} with node ${nodeKey(s, e.a)}`
        : `compare ${e.value} with ${cellName(kind, e.b, e.a)}`;
    case EventType.StructMark:
      if ((e.value as StructMarkKind) === StructMarkKind.Pivot) {
        const left = e.line === 19 || e.line === 32;
        return `rotate ${left ? 'left' : 'right'} at ${nodeKey(s, e.a)}`;
      }
      return '';
    case EventType.StructCell:
      return e.flags === 1
        ? `swap ${cellName(kind, e.b, e.a)} and ${cellName(kind, e.b, e.c)}`
        : '';
    case EventType.StructInfo:
      return e.b === COLOUR_LABEL
        ? `${nodeKey(s, e.a)} turns ${e.value === RED ? 'red' : 'black'}`
        : '';
    default:
      return '';
  }
}
