# also: weighted_astar
import heapq
import math


def astar(graph, start, goal, h, w=1):
    """graph[u] = [(v, cost), ...], h(v) = estimated cost to the goal; w > 1: weighted A*"""
    g, parent, closed = {start: 0}, {start: None}, set()  # @1
    queue = [(w * h(start), start)]  # @1
    while queue:  # @2
        _, u = heapq.heappop(queue)  # @3
        if u in closed:  # @4
            continue  # @4
        closed.add(u)  # @5
        if u == goal:  # @5
            return path_to(parent, goal)  # @5
        for v, cost in graph[u]:  # @6
            if g[u] + cost < g.get(v, math.inf):  # @7
                g[v], parent[v] = g[u] + cost, u  # @7
                heapq.heappush(queue, (g[v] + w * h(v), v))  # @7
    return None  # @8


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
