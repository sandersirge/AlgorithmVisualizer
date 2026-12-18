import random


def wilson_maze(width, height):
    """A maze of width x height rooms: a grid of 2 height + 1 rows of 2 width + 1 cells,
    '#' = wall; room (r, c) is cell (2r + 1, 2c + 1), the walls lie between the rooms"""
    grid = [['#'] * (2 * width + 1) for _ in range(2 * height + 1)]
    rooms = [(r, c) for r in range(height) for c in range(width)]
    first = random.choice(rooms)  # @1
    grid[2 * first[0] + 1][2 * first[1] + 1] = '.'  # @1
    in_maze = {first}  # @1
    for room in rooms:  # @2
        walk = [room]  # @2
        while walk[-1] not in in_maze:  # @3
            r, c = walk[-1]  # @3
            nxt = random.choice([(r + dr, c + dc) for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1))  # @3
                                 if 0 <= r + dr < height and 0 <= c + dc < width])  # @3
            if nxt in walk:  # @4
                del walk[walk.index(nxt) + 1:]  # @4
            else:
                walk.append(nxt)  # @3
        for (r, c), (nr, nc) in zip(walk, walk[1:]):  # @5
            grid[2 * r + 1][2 * c + 1] = '.'  # @5
            grid[r + nr + 1][c + nc + 1] = '.'  # the wall between  # @5
            in_maze.add((r, c))  # @5
    return [''.join(row) for row in grid]
