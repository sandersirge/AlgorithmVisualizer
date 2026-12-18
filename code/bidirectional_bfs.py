def bidirectional_bfs(graph, start, goal):
    """graph[u] = [(v, cost), ...]; returns the path with the fewest steps or None"""
    if start == goal:
        return [start]
    back = {u: [] for u in graph}  # the edges reversed, for the goal side
    for u in graph:
        for v, _ in graph[u]:
            back[v].append((u, 0))
    parent = [{start: None}, {goal: None}]  # @1
    depth = [{start: 0}, {goal: 0}]  # @1
    front = [[start], [goal]]  # @1
    while front[0] and front[1]:  # @2
        s = 0 if len(front[0]) <= len(front[1]) else 1  # @3
        best, layer = None, []  # @3
        for u in front[s]:  # @3
            for v, _ in (graph if s == 0 else back)[u]:  # @4
                if v in parent[1 - s]:  # @5
                    steps = depth[s][u] + 1 + depth[1 - s][v]  # @5
                    if best is None or steps < best[0]:  # @5
                        best = (steps, u, v)  # @5
                elif v not in parent[s]:  # @6
                    parent[s][v], depth[s][v] = u, depth[s][u] + 1  # @6
                    layer.append(v)  # @6
        if best:  # @7
            _, u, v = best  # @7
            a, b = (u, v) if s == 0 else (v, u)  # @7
            return path_to(parent[0], a) + path_to(parent[1], b)[::-1]  # @7
        front[s] = layer
    return None  # @8


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
