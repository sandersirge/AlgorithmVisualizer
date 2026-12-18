from collections import Counter, defaultdict, deque


def euler_path(edges, directed=False):
    """edges = [(u, v), ...]; returns the nodes of an Euler path (or circuit), or None"""
    if not edges:
        return []
    adj = defaultdict(list)  # node -> [(neighbour, edge number), ...]
    for i, (u, v) in enumerate(edges):
        adj[u].append((v, i))
        if not directed:
            adj[v].append((u, i))
    if directed:  # @2
        balance = Counter(u for u, _ in edges)  # @2
        balance.subtract(v for _, v in edges)  # out - in  # @2
        odd = {v: d for v, d in balance.items() if d}  # @2
        ok = not odd or sorted(odd.values()) == [-1, 1]  # @2
        start = next((v for v, d in odd.items() if d == 1), edges[0][0])  # @2
    else:  # @1
        odd = [v for v in adj if len(adj[v]) % 2]  # @1
        ok = len(odd) in (0, 2)  # @1
        start = odd[0] if odd else edges[0][0]  # @1
    if not ok:  # @1,2
        return None  # @1,2
    used, tour = [False] * len(edges), deque()

    def walk(v):  # @5
        while adj[v]:  # @5
            w, i = adj[v].pop()  # @5
            if not used[i]:  # @6
                used[i] = True  # @6
                walk(w)  # @6
        tour.appendleft(v)  # @7

    walk(start)  # @4
    if len(tour) != len(edges) + 1:  # @3
        return None  # not all edges in one connected part  # @3
    return list(tour)  # @4
