def tsp_two_opt(graph, start):
    """graph[u] = [(v, weight), ...]; returns a closed tour (start ... start) of all nodes"""
    dist = all_pairs(graph)  # @1
    tour = [start]  # the nearest neighbour tour  # @2
    while len(tour) < len(graph):  # @2
        tour.append(min((v for v in graph if v not in tour), key=lambda v: dist[tour[-1]][v]))  # @2
    tour.append(start)  # @2
    improved = True  # @3
    while improved:  # @3
        improved = False  # @3
        for i in range(1, len(tour) - 2):  # @4
            for j in range(i + 1, len(tour) - 1):  # @4
                a, b, c, d = tour[i - 1], tour[i], tour[j], tour[j + 1]  # @4
                if dist[a][c] + dist[b][d] < dist[a][b] + dist[c][d]:  # @5
                    tour[i:j + 1] = reversed(tour[i:j + 1])  # @6
                    improved = True  # @6
    return tour  # @7


def all_pairs(graph):
    """Floyd-Warshall: the shortest-path distance between every two nodes"""
    dist = {u: {v: 0 if u == v else float('inf') for v in graph} for u in graph}
    for u in graph:
        for v, w in graph[u]:
            dist[u][v] = min(dist[u][v], w)
    for k in graph:
        for i in graph:
            for j in graph:
                dist[i][j] = min(dist[i][j], dist[i][k] + dist[k][j])
    return dist
