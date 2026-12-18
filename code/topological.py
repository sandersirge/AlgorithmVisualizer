from collections import deque


def topological_sort(graph):
    """graph[u] = [(v, weight), ...], directed; returns the nodes in an order where every
    edge goes forward"""
    indegree = {u: 0 for u in graph}  # @1
    for u in graph:  # @1
        for v, _ in graph[u]:  # @1
            indegree[v] += 1  # @1
    queue = deque(u for u in graph if indegree[u] == 0)  # @2
    order = []
    while queue:  # @3
        u = queue.popleft()  # @4
        order.append(u)  # @4
        for v, _ in graph[u]:  # @5
            indegree[v] -= 1  # @5
            if indegree[v] == 0:  # @5
                queue.append(v)  # @5
    if len(order) < len(graph):  # @6
        raise ValueError('the graph has a cycle')  # @6
    return order
