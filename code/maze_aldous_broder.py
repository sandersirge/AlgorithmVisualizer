import random


def aldous_broder_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    r, c = 0, 0  # @1
    grid[1][1] = '.'  # @1
    visited = {(0, 0)}  # @1
    while len(visited) < width * height:  # @2
        nr, nc = random.choice([(r + dr, c + dc) for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1))  # @3
                                if 0 <= r + dr < height and 0 <= c + dc < width])  # @3
        if (nr, nc) not in visited:  # @4
            grid[r + nr + 1][c + nc + 1] = '.'  # the wall between  # @4
            grid[2 * nr + 1][2 * nc + 1] = '.'  # @4
            visited.add((nr, nc))  # @4
        r, c = nr, nc  # @3
    return [''.join(row) for row in grid]
