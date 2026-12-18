import random


def prim_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    frontier = []  # (room, the carved room it was reached from)

    def carve(r, c):  # @7
        grid[2 * r + 1][2 * c + 1] = '.'  # @7
        for nr, nc in ((r - 1, c), (r + 1, c), (r, c - 1), (r, c + 1)):  # @8
            if 0 <= nr < height and 0 <= nc < width and grid[2 * nr + 1][2 * nc + 1] == '#':  # @8
                frontier.append(((nr, nc), (r, c)))  # @8

    carve(0, 0)  # @1
    while frontier:  # @2
        (r, c), (fr, fc) = frontier.pop(random.randrange(len(frontier)))  # @3
        if grid[2 * r + 1][2 * c + 1] == '.':  # @4
            continue  # @4
        grid[r + fr + 1][c + fc + 1] = '.'  # the wall between  # @5
        carve(r, c)  # @6
    return [''.join(row) for row in grid]
