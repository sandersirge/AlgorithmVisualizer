from collections import deque


def dead_end_filling(grid, start, goal):
    """grid: list of strings, '#' = wall; cells (row, column); 4 directions"""
    cells = {(r, c) for r, row in enumerate(grid) for c, ch in enumerate(row) if ch != '#'}

    def open_neighbours(u):
        r, c = u
        return [v for v in ((r - 1, c), (r + 1, c), (r, c - 1), (r, c + 1)) if v in cells]

    while True:  # @1
        dead = [u for u in cells if u not in (start, goal) and len(open_neighbours(u)) <= 1]  # @2
        if not dead:  # @3
            break  # @3
        cells -= set(dead)  # @3
    # the open cells left hold every path  # @4
    parent, queue = {start: None}, deque([start])  # @5
    while queue:  # @5
        u = queue.popleft()  # @5
        if u == goal:  # @5
            return path_to(parent, goal)  # @5
        for v in open_neighbours(u):  # @5
            if v not in parent:  # @5
                parent[v] = u  # @5
                queue.append(v)  # @5
    return None  # @6


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
