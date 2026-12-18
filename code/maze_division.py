import random


def division_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    rows, cols = 2 * height + 1, 2 * width + 1
    grid = [['#' if r in (0, rows - 1) or c in (0, cols - 1) else '.' for c in range(cols)]  # @1
            for r in range(rows)]  # @1
    chambers = [(0, 0, width, height)]  # in rooms: left, top, width, height  # @2
    while chambers:  # @3
        x, y, w, h = chambers.pop()  # @4
        if w == 1 and h == 1:  # @4
            continue  # @4
        if w > h or (w == h and random.random() < 0.5):  # a wall from top to bottom  # @5
            k, gap = random.randint(1, w - 1), random.randrange(h)  # @5,7
            cells = [(r, 2 * (x + k)) for r in range(2 * y + 1, 2 * (y + h))]  # @6
            door = (2 * (y + gap) + 1, 2 * (x + k))  # @7
            halves = [(x, y, k, h), (x + k, y, w - k, h)]  # @8
        else:  # a wall from left to right  # @5
            k, gap = random.randint(1, h - 1), random.randrange(w)  # @5,7
            cells = [(2 * (y + k), c) for c in range(2 * x + 1, 2 * (x + w))]  # @6
            door = (2 * (y + k), 2 * (x + gap) + 1)  # @7
            halves = [(x, y, w, k), (x, y + k, w, h - k)]  # @8
        for r, c in cells:  # @6
            grid[r][c] = '#'  # @6
        grid[door[0]][door[1]] = '.'  # @7
        chambers += halves  # @8
    return [''.join(row) for row in grid]
