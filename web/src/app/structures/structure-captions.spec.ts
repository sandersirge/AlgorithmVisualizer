// The data structures tab's words (the same cases as testStructures in tests/gui_logic_test.cpp)
import { Player } from '../core/player';
import {
  StructureState,
  StructureTracer,
  initialStructureState,
  structureStateOps,
} from '../core/structure-state';
import {
  DATA_STRUCTURES,
  DataStructure,
  Operation,
  findDataStructure,
  parseOperations,
  randomOperations,
} from '../core/structures';
import { captionText } from '../shared/run-controller';
import { structureCaption, structureDescribe } from './structure-captions';

/** Every step's caption, in order (step 0 first) */
function captions(structure: DataStructure, operations: Operation[]): string[] {
  const tracer = new StructureTracer();
  const player = new Player<StructureState>(structureStateOps);
  player.load(initialStructureState(), structure.run(tracer, operations));
  const all: string[] = [];
  for (let step = 0; ; step++) {
    player.seek(step);
    if (player.cursor < step) break;
    player.prefetch(1); // knows whether the run ends here
    all.push(
      captionText(
        structureCaption(player.current(), {
          state: player.state,
          kind: structure.kind,
          operations,
          messages: tracer.messages,
          atEnd: player.atEnd(),
        }),
      ),
    );
  }
  return all;
}

function typed(id: string, text: string): string[] {
  const structure = findDataStructure(id)!;
  return captions(structure, parseOperations(text, structure.kind).operations);
}

describe('data structures captions', () => {
  it('has a caption at every step of every structure', () => {
    for (const structure of DATA_STRUCTURES) {
      const all = captions(structure, randomOperations(structure.kind, 12, 7));
      expect(all.length, structure.id).toBeGreaterThan(10);
      expect(
        all.filter((c) => c.length === 0 || c === '…'),
        structure.id,
      ).toEqual([]);
      expect(all[all.length - 1], structure.id).toContain('Done');
    }
  });

  it('says what the steps do', () => {
    const avl = typed('avl', 'insert 1 2 3');
    expect(avl).toContain('Rotate left at 1');
    expect(avl).toContain('Operation 3 of 3: insert 3');
    const probing = typed('hash_probing', 'insert 1 8 15, delete 8, find 15');
    expect(probing).toContain('slot[2] = tombstone  (was 8)');
    expect(probing).toContain('Probe slot[2]: a tombstone, go on');
    const red = typed('red_black', 'insert 1 2 3');
    expect(red.some((c) => c.endsWith('turns red'))).toBe(true);
    const sets = typed('union_find', 'union 1 2, union 3 4, union 1 3, find 4');
    expect(sets.some((c) => c.includes('(path compression)'))).toBe(true);
  });

  it('asks quiz questions about rotations, swaps, colours and comparisons', () => {
    const structure = findDataStructure('avl')!;
    const tracer = new StructureTracer();
    const events = [
      ...structure.run(tracer, parseOperations('insert 3 2 1', structure.kind).operations),
    ];
    const state = initialStructureState();
    const answers: string[] = [];
    for (const e of events) {
      const answer = structureDescribe(e, state, structure.kind);
      if (answer) answers.push(answer);
      structureStateOps.apply(state, e);
    }
    expect(answers).toContain('rotate right at 3');
    expect(answers).toContain('compare 1 with node 3');
  });
});
