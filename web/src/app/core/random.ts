// SplitMix64, as in the desktop app (inc/core/random.hpp): the same seed gives the same data as the
// desktop app, so a scenario looks the same in both.

const MASK = (1n << 64n) - 1n;
const MAX = MASK; // UINT64_MAX

export class Rng {
  private state: bigint;

  constructor(seed: number | bigint) {
    this.state = BigInt(seed) & MASK;
  }

  next(): bigint {
    this.state = (this.state + 0x9e3779b97f4a7c15n) & MASK;
    let z = this.state;
    z = ((z ^ (z >> 30n)) * 0xbf58476d1ce4e5b9n) & MASK;
    z = ((z ^ (z >> 27n)) * 0x94d049bb133111ebn) & MASK;
    return z ^ (z >> 31n);
  }

  /** Uniform integer in [lo, hi] */
  uniform(lo: number, hi: number): number {
    const span = BigInt(hi - lo) + 1n;
    const limit = MAX - (MAX % span); // reject the uneven tail
    let x: bigint;
    do {
      x = this.next();
    } while (x >= limit);
    return lo + Number(x % span);
  }

  /** True with the given probability */
  chance(probability: number): boolean {
    return Number(this.next() >> 11n) * 2 ** -53 < probability;
  }

  shuffle<T>(items: T[]): void {
    for (let i = items.length; i > 1; i--) {
      const j = this.uniform(0, i - 1);
      [items[i - 1], items[j]] = [items[j], items[i - 1]];
    }
  }
}

export enum Distribution {
  Random,
  NearlySorted,
  Reversed,
  FewUnique,
  Sorted,
}

export const ALL_DISTRIBUTIONS = [
  Distribution.Random,
  Distribution.NearlySorted,
  Distribution.Reversed,
  Distribution.FewUnique,
  Distribution.Sorted,
];

export function distributionName(d: Distribution): string {
  return ['Random', 'Nearly sorted', 'Reversed', 'Few unique', 'Sorted'][d];
}

/** Input data for the sorting view: values 1..n so that bar heights fill the view */
export function makeData(size: number, distribution: Distribution, seed: number): number[] {
  const rng = new Rng(seed);
  const data = Array.from({ length: Math.max(0, size) }, (_, i) => i + 1);
  switch (distribution) {
    case Distribution.Random:
      rng.shuffle(data);
      break;
    case Distribution.NearlySorted:
      for (let k = 0; k < Math.trunc(size / 10) + 1 && size > 1; k++) {
        const i = rng.uniform(0, size - 1);
        const j = Math.min(Math.max(i + rng.uniform(-3, 3), 0), size - 1);
        [data[i], data[j]] = [data[j], data[i]];
      }
      break;
    case Distribution.Reversed:
      data.reverse();
      break;
    case Distribution.FewUnique:
      for (let i = 0; i < data.length; i++) {
        data[i] = Math.max(1, Math.trunc((size * rng.uniform(1, 4)) / 4));
      }
      break;
    case Distribution.Sorted:
      break;
  }
  return data;
}
