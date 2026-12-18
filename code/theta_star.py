import heapq
import math


def theta_star(grid, start, goal):
    """grid: list of strings, '#' = wall; cells (row, column); 8 directions, a diagonal step
    only between two open cells. The path may cut straight across open cells."""
    g, parent, closed = {start: 0}, {start: None}, set()  # @1
    queue = [(math.dist(start, goal), start)]  # @1
    while queue:  # @2
        _, u = heapq.heappop(queue)  # @3
        if u in closed:  # @3
            continue  # @3
        closed.add(u)  # @4
        if u == goal:  # @4
            return path_to(parent, goal)  # @4
        for v in neighbours(grid, u):  # @5
            if v in closed:  # @5
                continue  # @5
            p = parent[u]
            if p is not None and line_of_sight(grid, p, v):  # @6
                cost, via = g[p] + math.dist(p, v), p  # @6
            else:  # @7
                cost, via = g[u] + math.dist(u, v), u  # @7
            if cost < g.get(v, math.inf):  # @8
                g[v], parent[v] = cost, via  # @8
                heapq.heappush(queue, (cost + math.dist(v, goal), v))  # @8
    return None  # @9


def is_open(grid, r, c):
    return 0 <= r < len(grid) and 0 <= c < len(grid[0]) and grid[r][c] != '#'


def neighbours(grid, u):
    r, c = u
    return [(r + dr, c + dc) for dr in (-1, 0, 1) for dc in (-1, 0, 1) if (dr or dc)
            and is_open(grid, r + dr, c + dc) and is_open(grid, r + dr, c) and is_open(grid, r, c + dc)]


def line_of_sight(grid, a, b):  # @6
    """No wall touches the straight line between the centres of a and b"""
    for r in range(min(a[0], b[0]), max(a[0], b[0]) + 1):
        for c in range(min(a[1], b[1]), max(a[1], b[1]) + 1):
            if grid[r][c] == '#' and touches(a, b, r, c):
                return False
    return True


def touches(a, b, r, c):
    """The segment between the centres of a and b meets the square of cell (r, c)"""
    t0, t1 = 0.0, 1.0
    for p, d, lo in ((a[0] + 0.5, b[0] - a[0], r), (a[1] + 0.5, b[1] - a[1], c)):
        if d == 0:
            if not lo <= p <= lo + 1:
                return False
        else:
            ta, tb = (lo - p) / d, (lo + 1 - p) / d
            t0, t1 = max(t0, min(ta, tb)), min(t1, max(ta, tb))
    return t0 <= t1


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
