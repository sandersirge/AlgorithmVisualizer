import random


def backtracker_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    grid[1][1] = '.'  # @1
    stack = [(0, 0)]  # @1
    while stack:  # @2
        r, c = stack[-1]  # @3
        choices = [(r + dr, c + dc) for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1))  # @4
                   if 0 <= r + dr < height and 0 <= c + dc < width  # @4
                   and grid[2 * (r + dr) + 1][2 * (c + dc) + 1] == '#']  # @4
        if not choices:  # @5
            stack.pop()  # @5
            continue  # @5
        nr, nc = random.choice(choices)  # @6
        grid[r + nr + 1][c + nc + 1] = '.'  # the wall between  # @7
        grid[2 * nr + 1][2 * nc + 1] = '.'  # @7
        stack.append((nr, nc))  # @8
    return [''.join(row) for row in grid]
