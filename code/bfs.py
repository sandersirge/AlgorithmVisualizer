from collections import deque


def bfs(graph, start, goal):
    """graph[u] = [(v, cost), ...]; returns the path with the fewest steps or None"""
    parent = {start: None}  # @1
    queue = deque([start])  # @1
    while queue:  # @2
        u = queue.popleft()  # @3
        if u == goal:  # @4
            return path_to(parent, goal)  # @4
        for v, _ in graph[u]:  # @5
            if v not in parent:  # @6
                parent[v] = u  # @6
                queue.append(v)  # @6
    return None  # @7


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
