from collections import deque


def bipartite(graph):
    """graph[u] = [(v, weight), ...], undirected (both ways listed); returns (True, sides)
    or (False, an odd cycle)"""
    side, parent = {}, {}
    for v in graph:  # @1
        if v in side:  # @1
            continue  # @1
        side[v], parent[v] = 0, None  # @1
        queue = deque([v])  # @1
        while queue:  # @2
            u = queue.popleft()  # @2
            for w, _ in graph[u]:  # @3
                if w not in side:  # @3
                    side[w], parent[w] = 1 - side[u], u  # @3
                    queue.append(w)  # @3
                elif side[w] == side[u]:  # @4
                    return False, odd_cycle(parent, u, w)  # @5
    return True, side  # @6


def odd_cycle(parent, u, w):  # @5
    """The tree paths from u and w up to where they meet, closed by the edge (u, w)"""
    up_u, up_w = [u], [w]  # @5
    while up_u[-1] is not None:  # @5
        up_u.append(parent[up_u[-1]])  # @5
    while up_w[-1] not in up_u:  # @5
        up_w.append(parent[up_w[-1]])  # @5
    meet = up_w[-1]  # @5
    return up_u[:up_u.index(meet) + 1] + up_w[-2::-1]  # @5
