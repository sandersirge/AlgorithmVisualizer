from collections import deque


def grid_components(grid):
    """grid: list of strings, '#' = wall; returns the number of components and each open cell's"""
    cells = [(r, c) for r, row in enumerate(grid) for c, ch in enumerate(row) if ch != '#']
    is_open, component, count = set(cells), {}, 0
    for cell in cells:  # @1
        if cell in component:  # @1
            continue  # @1
        component[cell] = count  # new component  # @2
        queue = deque([cell])  # @2
        while queue:  # @3
            r, c = queue.popleft()  # @3
            for v in ((r - 1, c), (r + 1, c), (r, c - 1), (r, c + 1)):  # @4
                if v in is_open and v not in component:  # @4
                    component[v] = count  # @4
                    queue.append(v)  # @4
        count += 1  # the component is complete  # @5
    return count, component  # @6
