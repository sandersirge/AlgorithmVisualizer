import math


def bellman_ford(graph, start, goal):
    """graph[u] = [(v, cost), ...], costs may be negative; returns the cheapest path or None"""
    dist, parent = {u: math.inf for u in graph}, {start: None}
    dist[start] = 0  # @1
    for _ in range(len(graph) - 1):  # @2
        changed = False  # @3
        for u in graph:  # @4
            for v, w in graph[u]:  # @4
                if dist[u] + w < dist[v]:  # @5
                    dist[v], parent[v] = dist[u] + w, u  # @5
                    changed = True  # @5
        if not changed:  # @6
            break  # @6
    for u in graph:  # @7
        for v, w in graph[u]:  # @7
            if dist[u] + w < dist[v]:  # @7
                raise ValueError('negative cycle')  # @7
    return path_to(parent, goal) if dist[goal] < math.inf else None  # @8


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
