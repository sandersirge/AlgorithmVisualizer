import random


def kruskal_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    sets = {}
    for r in range(height):  # @1
        for c in range(width):  # @1
            grid[2 * r + 1][2 * c + 1] = '.'  # @1
            sets[r, c] = (r, c)  # @1

    def find(room):  # the set's representative
        while sets[room] != room:
            room = sets[room]
        return room

    walls = [((r, c), (r, c + 1)) for r in range(height) for c in range(width - 1)]  # @2
    walls += [((r, c), (r + 1, c)) for r in range(height - 1) for c in range(width)]  # @2
    random.shuffle(walls)  # @2
    for a, b in walls:  # @3
        sa, sb = find(a), find(b)  # @4
        if sa == sb:  # @7
            continue  # keep it: removing it would close a loop  # @7
        grid[a[0] + b[0] + 1][a[1] + b[1] + 1] = '.'  # @5
        sets[sa] = sb  # @6
    return [''.join(row) for row in grid]
