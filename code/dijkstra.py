import heapq
import math


def dijkstra(graph, start, goal):
    """graph[u] = [(v, cost), ...], costs >= 0; returns the cheapest path or None"""
    dist, parent = {start: 0}, {start: None}  # @1
    queue, visited = [(0, start)], set()  # @1
    while queue:  # @2
        d, u = heapq.heappop(queue)  # @3
        if u in visited:  # @4
            continue  # @4
        visited.add(u)  # @5
        if u == goal:  # @5
            return path_to(parent, goal)  # @5
        for v, w in graph[u]:  # @6
            if d + w < dist.get(v, math.inf):  # @7
                dist[v], parent[v] = d + w, u  # @7
                heapq.heappush(queue, (d + w, v))  # @7
    return None  # @8


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
