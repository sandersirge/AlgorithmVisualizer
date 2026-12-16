// Sorts that are famous for being slow
import { Rng } from '../random';
import { SortTracer } from '../sort-state';
import { Run, SortAlgorithm, complexity, div, finish } from './common';

function* stoogeRange(t: SortTracer, lo: number, hi: number, callLine: number): Run {
  yield t.call(0, lo, hi, -1, 0);
  yield t.compare(lo, hi, 1);
  if (t.greater()) yield t.swap(lo, hi, 1);
  if (hi - lo + 1 > 2) {
    const third = div(hi - lo + 1, 3);
    yield t.range(lo, hi - third, 4);
    yield* stoogeRange(t, lo, hi - third, 4);
    yield t.range(lo + third, hi, 5);
    yield* stoogeRange(t, lo + third, hi, 5);
    yield t.range(lo, hi - third, 6);
    yield* stoogeRange(t, lo, hi - third, 6);
  }
  yield t.ret(callLine);
}

function* stoogeSort(t: SortTracer): Run {
  if (t.size() > 1) yield* stoogeRange(t, 0, t.size() - 1, 0);
  yield* finish(t);
}

function* bogoSort(t: SortTracer): Run {
  const n = t.size();
  const rng = new Rng(0xb0605eedn + BigInt(n)); // the same shuffles every run
  for (let shuffles = 0; ; shuffles++) {
    t.beginStep();
    let sorted = true;
    for (let i = 0; i + 1 < n; i++) {
      yield t.compare(i, i + 1, 0);
      if (t.greater()) {
        sorted = false;
        break;
      }
    }
    if (sorted) {
      yield t.message(`sorted after ${shuffles} shuffles`, 0);
      break;
    }
    for (let i = n - 1; i > 0; i--) {
      const j = rng.uniform(0, i);
      if (j !== i) yield t.swap(i, j, 1);
    }
  }
  yield* finish(t);
}

/**
 * Sleep sort, simulated: every value is a thread that sleeps for `value` ticks and then appends
 * itself to the output (aux). The simulated scheduler checks every sleeping thread at every tick.
 * Threads that wake at the same tick leave in index order, so here it is even stable.
 */
function* sleepSort(t: SortTracer): Run {
  const n = t.size();
  const awake = new Uint8Array(n);
  let out = 0;
  yield t.message(`${n} threads sleep`, 0);
  for (let tick = 0; out < n; tick++) {
    t.beginStep();
    yield t.message(`tick ${tick}`, 1);
    for (let i = 0; i < n; i++) {
      if (awake[i] !== 0) continue;
      // The timer in the array's units (the tests store key * divisor + index)
      yield t.compareValue(i, tick * t.keyDivisor, 2);
      if (t.equal()) {
        awake[i] = 1;
        yield t.setAux(out, t.at(i), 3, i);
        out++;
      }
    }
  }
  t.beginStep();
  for (let i = 0; i < n; i++) yield t.set(i, t.auxAt(i), 4, i);
  yield* finish(t);
}

export const noveltySorts: SortAlgorithm[] = [
  {
    id: 'stooge',
    name: 'Stooge sort',
    family: 'Slow on purpose',
    description:
      'Sorts the first two thirds, then the last two thirds, then the first two thirds again. Correct, but each call makes three calls on 2/3 of the data: O(n^(log 3 / log 1.5)) = O(n^2.71).',
    pseudocode: [
      'stooge(lo, hi):',
      '  if a[lo] > a[hi]: swap a[lo], a[hi]',
      '  if hi - lo + 1 > 2:',
      '    t = (hi - lo + 1) / 3',
      '    stooge(lo, hi - t)',
      '    stooge(lo + t, hi)',
      '    stooge(lo, hi - t)',
    ],
    complexity: complexity('O(n^2.71)', 'O(n^2.71)', 'O(n^2.71)', 'O(log n)'),
    maxSize: 64,
    calls: [{ name: 'stooge', params: ['lo', 'hi'] }],
    run: stoogeSort,
  },
  {
    id: 'bogo',
    name: 'Bogo sort',
    family: 'Slow on purpose',
    description:
      'Shuffles the array at random until it happens to be sorted. On average n! shuffles; with no upper bound in the worst case. Limited to 7 values.',
    pseudocode: ['while a is not sorted:', '  shuffle a'],
    complexity: complexity('O(n)', 'O(n * n!)', 'unbounded', 'O(1)'),
    maxSize: 7,
    stepUnit: 'attempt',
    run: bogoSort,
  },
  {
    id: 'sleep',
    name: 'Sleep sort',
    family: 'Slow on purpose',
    description:
      "A joke: start one thread per value that sleeps for that many ticks and then writes its value out, so small values come first. Simulated here tick by tick. It looks O(n), but it takes max-value ticks however few values there are, and the real sorting is done by the operating system's timer queue. k = the largest value.",
    pseudocode: [
      'for each a[i]: start a thread: sleep(a[i]); aux[out++] = a[i]',
      'for tick = 0, 1, 2, ... until every thread is awake:',
      '  for each sleeping thread i: is its time a[i] == tick?',
      '    wake up: aux[out++] = a[i]',
      'copy aux back to a',
    ],
    complexity: complexity('O(n k)', 'O(n k)', 'O(n k)', 'O(n)'),
    stable: true,
    inPlace: false,
    usesAux: true,
    maxSize: 64,
    stepUnit: 'tick',
    run: sleepSort,
  },
];
