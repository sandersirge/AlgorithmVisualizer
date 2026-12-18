def dfs(graph, start, goal):
    """graph[u] = [(v, cost), ...]; returns some path or None"""
    parent, visited = {start: None}, set()
    stack = [start]  # @1
    while stack:  # @2
        u = stack.pop()  # @3
        if u in visited:  # @4
            continue  # @4
        visited.add(u)  # @4
        if u == goal:  # @4
            return path_to(parent, goal)  # @4
        for v, _ in graph[u]:  # @5
            if v not in visited:  # @5
                parent[v] = u  # @5
                stack.append(v)  # @5
    return None  # @6


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
