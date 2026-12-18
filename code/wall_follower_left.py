# also: wall_follower_right
def wall_follower(grid, start, goal, hand='left'):
    """grid: list of strings, '#' = wall; cells (row, column); 4 directions"""
    steps = [(-1, 0), (0, 1), (1, 0), (0, -1)]  # north, east, south, west
    turns = (-1, 0, 1, 2) if hand == 'left' else (1, 0, -1, 2)  # @4
    cell, facing = start, 0  # @1
    walk, been = [start], set()
    while cell != goal:  # @2
        if (cell, facing) in been:  # @3
            return None  # going in circles  # @3,7
        been.add((cell, facing))  # @3
        for turn in turns:  # @4
            d = (facing + turn) % 4  # @4
            r, c = cell[0] + steps[d][0], cell[1] + steps[d][1]  # @4
            if 0 <= r < len(grid) and 0 <= c < len(grid[0]) and grid[r][c] != '#':  # @4
                break  # @4
        else:
            return None  # walled in  # @4,7
        cell, facing = (r, c), d  # @5
        walk.append(cell)  # @5
    path = []  # @6
    for cell in walk:  # the walk without its loops  # @6
        if cell in path:  # @6
            del path[path.index(cell) + 1:]  # @6
        else:
            path.append(cell)  # @6
    return path  # @6
