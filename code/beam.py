def beam_search(graph, start, goal, h, width=4):
    """graph[u] = [(v, cost), ...], h(v) = estimated cost to the goal; may miss the goal"""
    parent = {start: None}
    beam = [start]  # @1
    while beam:  # @2
        layer = []
        for u in beam:  # @3
            if u == goal:  # @3
                return path_to(parent, goal)  # @3
            for v, _ in graph[u]:  # @4
                if v not in parent:  # @4
                    parent[v] = u  # @4
                    layer.append(v)  # @4
        beam = sorted(layer, key=h)[:width]  # @5
    return None  # @6


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
