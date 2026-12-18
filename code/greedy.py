import heapq


def greedy_best_first(graph, start, goal, h):
    """graph[u] = [(v, cost), ...], h(v) = estimated cost to the goal; returns some path or None"""
    parent, visited = {start: None}, set()
    queue = [(h(start), start)]  # @1
    while queue:  # @2
        _, u = heapq.heappop(queue)  # @3
        if u in visited:  # @4
            continue  # @4
        visited.add(u)  # @4
        if u == goal:  # @4
            return path_to(parent, goal)  # @4
        for v, _ in graph[u]:  # @5
            if v not in parent:  # @5
                parent[v] = u  # @5
                heapq.heappush(queue, (h(v), v))  # @5
    return None  # @6


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
