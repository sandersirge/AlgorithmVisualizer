import random


def growing_tree_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    grid[1][1] = '.'  # @1
    active = [(0, 0)]  # @1
    while active:  # @2
        i = len(active) - 1 if random.random() < 0.5 else random.randrange(len(active))  # @3
        r, c = active[i]  # @3
        choices = [(r + dr, c + dc) for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1))  # @4
                   if 0 <= r + dr < height and 0 <= c + dc < width  # @4
                   and grid[2 * (r + dr) + 1][2 * (c + dc) + 1] == '#']  # @4
        if not choices:  # @5
            active.pop(i)  # @5
            continue  # @5
        nr, nc = random.choice(choices)  # @6
        grid[r + nr + 1][c + nc + 1] = '.'  # the wall between  # @6
        grid[2 * nr + 1][2 * nc + 1] = '.'  # @6
        active.append((nr, nc))  # @7
    return [''.join(row) for row in grid]
