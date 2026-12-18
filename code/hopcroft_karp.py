from collections import deque


def hopcroft_karp(graph):
    """graph[u] = [(v, weight), ...], undirected (both ways listed); returns a maximum
    matching {u: v, v: u, ...}, or None when the graph is not bipartite"""
    side = {}  # @1
    for r in graph:  # @1
        if r in side:  # @1
            continue  # @1
        side[r], queue = 0, deque([r])  # @1
        while queue:  # @1
            u = queue.popleft()  # @1
            for v, _ in graph[u]:  # @1
                if v not in side:  # @1
                    side[v] = 1 - side[u]  # @1
                    queue.append(v)  # @1
                elif side[v] == side[u]:  # @1
                    return None  # @1
    left, match = [u for u in graph if side[u] == 0], {}

    def dfs(u):  # @5
        for v, _ in graph[u]:  # @5
            if v not in match or (dist.get(match[v]) == dist[u] + 1 and dfs(match[v])):  # @5
                match[u], match[v] = v, u  # @6
                return True  # @6
        dist[u] = None  # a dead end  # @5
        return False  # @5

    while True:  # @2
        dist = {u: 0 for u in left if u not in match}  # @3
        queue, found = deque(dist), False  # @3
        while queue:  # @3
            u = queue.popleft()  # @3
            for v, _ in graph[u]:  # @3
                if v not in match:  # @3
                    found = True  # a free right node  # @3
                elif match[v] not in dist:  # @3
                    dist[match[v]] = dist[u] + 1  # @3
                    queue.append(match[v])  # @3
        if not found:  # @4
            return match  # @4,7
        for u in left:  # @5
            if u not in match:  # @5
                dfs(u)  # @5
