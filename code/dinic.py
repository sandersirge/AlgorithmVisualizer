from collections import defaultdict, deque


def dinic(capacity, s, t):
    """capacity[u][v] = capacity of the edge u -> v; returns the maximum flow and the
    source side of a minimum cut"""
    room = defaultdict(lambda: defaultdict(int))  # flow 0: all capacity is room  # @1
    for u in capacity:  # @1
        for v, c in capacity[u].items():  # @1
            room[u][v] += c  # @1
            room[v][u] += 0  # @1
    total = 0

    def push(u, limit):  # @4
        if u == t:  # @5
            return limit  # @5
        for v, r in room[u].items():  # @4
            if r > 0 and level.get(v) == level[u] + 1 and v not in dead:  # @4
                b = push(v, min(limit, r))  # @4
                if b > 0:  # @5
                    room[u][v] -= b  # @5
                    room[v][u] += b  # @5
                    return b  # @5
        dead.add(u)  # @6
        return 0  # @6

    while True:  # @2
        level, queue = {s: 0}, deque([s])  # @3
        while queue:  # @3
            u = queue.popleft()  # @3
            for v, r in room[u].items():  # @3
                if r > 0 and v not in level:  # @3
                    level[v] = level[u] + 1  # @3
                    queue.append(v)  # @3
        if t not in level:  # @2
            return total, set(level)  # @7
        dead = set()  # @4
        while b := push(s, float('inf')):  # @4,5
            total += b  # @5
