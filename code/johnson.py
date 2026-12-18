import heapq
import math


def johnson(graph):
    """graph[u] = [(v, weight), ...], weights may be negative; returns dist[u][v]"""
    h = {v: 0 for v in graph}  # a new node q with 0-weight edges to all: h(v) = 0 so far  # @1
    for _ in range(len(graph)):  # Bellman-Ford from q  # @2
        for u in graph:  # @2
            for v, w in graph[u]:  # @2
                h[v] = min(h[v], h[u] + w)  # @2
    if any(h[u] + w < h[v] for u in graph for v, w in graph[u]):  # @2
        raise ValueError('negative cycle')  # @2
    dist = {}
    for s in graph:  # @4
        d, queue, done = {s: 0}, [(0, s)], set()  # @4
        while queue:  # @4
            du, u = heapq.heappop(queue)  # @4
            if u in done:  # @4
                continue  # @4
            done.add(u)  # @4
            for v, w in graph[u]:  # @4
                w2 = w + h[u] - h[v]  # reweighted: never negative  # @3
                if du + w2 < d.get(v, math.inf):  # @4
                    d[v] = du + w2  # @4
                    heapq.heappush(queue, (d[v], v))  # @4
        dist[s] = {v: d[v] - h[s] + h[v] for v in d}  # @5
    return dist
