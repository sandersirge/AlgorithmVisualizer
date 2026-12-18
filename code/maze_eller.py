import random


def eller_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    sets, new_set = [None] * width, 0  # the set of each room of the row
    for r in range(height):  # @1
        for c in range(width):  # @2
            grid[2 * r + 1][2 * c + 1] = '.'  # @2
            if sets[c] is None:  # @3
                sets[c], new_set = new_set, new_set + 1  # @3
        last = r == height - 1
        for c in range(width - 1):  # @4
            if sets[c] != sets[c + 1] and (last or random.random() < 0.5):  # @5
                old = sets[c + 1]  # @5
                sets = [sets[c] if s == old else s for s in sets]  # @5
                grid[2 * r + 1][2 * c + 2] = '.'  # @6
        if not last:  # @7
            below = [None] * width  # @8
            for s in set(sets):  # @8
                cols = [c for c in range(width) if sets[c] == s]  # @8
                for c in random.sample(cols, random.randint(1, len(cols))):  # @8
                    grid[2 * r + 2][2 * c + 1] = '.'  # @8
                    below[c] = s  # @9
            sets = below  # @10
    return [''.join(row) for row in grid]
