import math


def floyd_warshall(graph):
    """graph[u] = [(v, weight), ...]; returns dist[u][v] for every pair"""
    dist = {u: {v: 0 if u == v else math.inf for v in graph} for u in graph}  # @1
    for u in graph:  # @1
        for v, w in graph[u]:  # @1
            dist[u][v] = min(dist[u][v], w)  # @1
    for k in graph:  # @2
        for i in graph:  # @3
            for j in graph:  # @3
                if dist[i][k] + dist[k][j] < dist[i][j]:  # @4
                    dist[i][j] = dist[i][k] + dist[k][j]  # @4
    if any(dist[v][v] < 0 for v in graph):  # @5
        raise ValueError('negative cycle')  # @5
    return dist
