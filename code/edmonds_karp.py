from collections import defaultdict, deque


def edmonds_karp(capacity, s, t):
    """capacity[u][v] = capacity of the edge u -> v; returns the maximum flow and the
    source side of a minimum cut"""
    room = defaultdict(lambda: defaultdict(int))  # flow 0: all capacity is room  # @1
    for u in capacity:  # @1
        for v, c in capacity[u].items():  # @1
            room[u][v] += c  # forward: capacity - flow  # @1
            room[v][u] += 0  # backward: the flow on u -> v  # @1
    total = 0
    while True:  # @2
        parent, queue = {s: None}, deque([s])  # @3
        while queue and t not in parent:  # @3
            u = queue.popleft()  # @3
            for v, r in room[u].items():  # @3
                if r > 0 and v not in parent:  # @3
                    parent[v] = u  # @3
                    queue.append(v)  # @3
        if t not in parent:  # @4
            return total, set(parent)  # @4,7
        path, v = [], t  # @5
        while parent[v] is not None:  # @5
            path.append((parent[v], v))  # @5
            v = parent[v]  # @5
        b = min(room[u][v] for u, v in path)  # @5
        for u, v in path:  # @6
            room[u][v] -= b  # @6
            room[v][u] += b  # @6
        total += b  # @6
