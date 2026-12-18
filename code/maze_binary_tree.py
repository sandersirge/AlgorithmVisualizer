import random


def binary_tree_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    for r in range(height):  # @1
        for c in range(width):  # @1
            grid[2 * r + 1][2 * c + 1] = '.'  # @2
            walls = [(2 * r, 2 * c + 1)] if r > 0 else []  # north  # @3
            if c > 0:  # @3
                walls.append((2 * r + 1, 2 * c))  # west  # @3
            if walls:  # @3
                wr, wc = random.choice(walls)  # @3
                grid[wr][wc] = '.'  # @3
    return [''.join(row) for row in grid]
