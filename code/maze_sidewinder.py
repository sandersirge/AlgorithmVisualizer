import random


def sidewinder_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    grid[1][1:-1] = ['.'] * (2 * width - 1)  # @1
    for r in range(1, height):  # @2
        run = []
        for c in range(width):  # @3
            grid[2 * r + 1][2 * c + 1] = '.'  # @3
            run.append(c)  # @3
            if c == width - 1 or random.random() < 0.5:  # @4
                k = random.choice(run)  # @5
                grid[2 * r][2 * k + 1] = '.'  # north of room (r, k)  # @5
                run = []  # @6
            else:
                grid[2 * r + 1][2 * c + 2] = '.'  # east  # @7
    return [''.join(row) for row in grid]
