import heapq
import math


def jump_point_search(grid, start, goal):
    """grid: list of strings, '#' = wall; cells (row, column); 8 directions, a diagonal step
    only between two open cells; straight steps cost 10, diagonal ones 14"""
    def is_open(r, c):
        return 0 <= r < len(grid) and 0 <= c < len(grid[0]) and grid[r][c] != '#'

    def can_move(r, c, dr, dc):
        return is_open(r + dr, c + dc) and is_open(r + dr, c) and is_open(r, c + dc)

    def jump(r, c, dr, dc):  # @6
        while is_open(r, c):  # @6
            if (r, c) == goal:  # @6
                return r, c  # @6
            if dr and dc:  # diagonal: a jump point if a straight scan finds one  # @6
                if jump(r + dr, c, dr, 0) or jump(r, c + dc, 0, dc):  # @6
                    return r, c  # @6
            elif dr and (is_open(r, c - 1) and not is_open(r - dr, c - 1)  # @6
                         or is_open(r, c + 1) and not is_open(r - dr, c + 1)):  # @6
                return r, c  # a forced neighbour  # @6
            elif dc and (is_open(r - 1, c) and not is_open(r - 1, c - dc)  # @6
                         or is_open(r + 1, c) and not is_open(r + 1, c - dc)):  # @6
                return r, c  # a forced neighbour  # @6
            if not (is_open(r + dr, c) and is_open(r, c + dc)):  # @6
                return None  # @6
            r, c = r + dr, c + dc  # @6
        return None  # @6

    def directions(u, p):  # @5
        if p is None:  # @5
            return [(dr, dc) for dr in (-1, 0, 1) for dc in (-1, 0, 1)  # @5
                    if (dr or dc) and can_move(*u, dr, dc)]  # @5
        dr, dc = (u[0] > p[0]) - (u[0] < p[0]), (u[1] > p[1]) - (u[1] < p[1])  # @5
        if dr and dc:  # @5
            ds = [(dr, 0), (0, dc), (dr, dc)]  # @5
        elif dr:  # @5
            ds = [(dr, 0), (dr, -1), (dr, 1), (0, -1), (0, 1)]  # @5
        else:  # @5
            ds = [(0, dc), (-1, dc), (1, dc), (-1, 0), (1, 0)]  # @5
        return [d for d in ds if can_move(*u, *d)]  # @5

    g, parent, closed = {start: 0}, {start: None}, set()  # @1
    queue = [(octile(start, goal), start)]  # @1
    while queue:  # @2
        _, u = heapq.heappop(queue)  # @3
        if u in closed:  # @3
            continue  # @3
        closed.add(u)  # @3
        if u == goal:  # @4
            return fill_in(path_to(parent, goal))  # @4
        for dr, dc in directions(u, parent[u]):  # @5
            jp = jump(u[0] + dr, u[1] + dc, dr, dc)  # @6
            if jp and g[u] + octile(u, jp) < g.get(jp, math.inf):  # @7
                g[jp], parent[jp] = g[u] + octile(u, jp), u  # @7
                heapq.heappush(queue, (g[jp] + octile(jp, goal), jp))  # @7
    return None  # @8


def octile(a, b):
    dr, dc = abs(a[0] - b[0]), abs(a[1] - b[1])
    return 10 * max(dr, dc) + 4 * min(dr, dc)


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]


def fill_in(jump_points):  # @4
    cells = jump_points[:1]
    for r, c in jump_points[1:]:
        while cells[-1] != (r, c):
            pr, pc = cells[-1]
            cells.append((pr + (r > pr) - (r < pr), pc + (c > pc) - (c < pc)))
    return cells
