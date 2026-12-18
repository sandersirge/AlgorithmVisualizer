import math


def ida_star(graph, start, goal, h):
    """graph[u] = [(v, cost), ...], h(v) = estimated cost to the goal; returns the cheapest path"""
    bound, path = h(start), [start]  # @1
    while True:  # @2
        t = search(graph, path, 0, bound, goal, h)  # @3
        if t is True:  # @3
            return path  # @3
        if t == math.inf:  # @4
            return None  # @4
        bound = t  # @5


def search(graph, path, g, bound, goal, h):  # @6
    u = path[-1]
    f = g + h(u)  # @7
    if f > bound:  # @7
        return f  # @7
    if u == goal:  # @8
        return True  # @8
    smallest = math.inf
    for v, w in graph[u]:  # @9
        if v not in path:  # @9
            path.append(v)  # @9
            t = search(graph, path, g + w, bound, goal, h)  # @9
            if t is True:  # @9
                return True  # @9
            smallest = min(smallest, t)  # @10
            path.pop()  # @10
    return smallest  # @10
