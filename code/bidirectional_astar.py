import heapq
import math


def bidirectional_astar(graph, start, goal, h):
    """graph[u] = [(v, cost), ...], h(a, b) = estimated cost from a to b; returns the cheapest path"""
    if start == goal:
        return [start]
    back = {u: [] for u in graph}  # the edges reversed, for the goal side
    for u in graph:
        for v, w in graph[u]:
            back[v].append((u, w))
    dist, parent = [{start: 0}, {goal: 0}], [{start: None}, {goal: None}]  # @1
    mu, meet = math.inf, None  # @1
    p = lambda v: (h(v, goal) - h(start, v)) / 2  # @2
    queue, done = [[(p(start), start)], [(-p(goal), goal)]], [set(), set()]  # @2
    while queue[0] and queue[1]:  # @3
        if queue[0][0][0] + queue[1][0][0] >= mu:  # @7
            break  # @7
        s = 0 if queue[0][0][0] <= queue[1][0][0] else 1  # @4
        _, u = heapq.heappop(queue[s])  # @4
        if u in done[s]:  # @4
            continue  # @4
        done[s].add(u)  # @4
        d = dist[s][u]
        for v, w in (graph if s == 0 else back)[u]:  # @5
            if d + w < dist[s].get(v, math.inf):  # @5
                dist[s][v], parent[s][v] = d + w, u  # @5
                heapq.heappush(queue[s], (d + w + (p(v) if s == 0 else -p(v)), v))  # @5
            if v in dist[1 - s] and d + w + dist[1 - s][v] < mu:  # @6
                mu = d + w + dist[1 - s][v]  # @6
                meet = (u, v) if s == 0 else (v, u)  # @6
    if meet is None:  # @9
        return None  # @9
    a, b = meet  # @8
    return path_to(parent[0], a) + path_to(parent[1], b)[::-1]  # @8


def path_to(parent, v):
    path = []
    while v is not None:
        path.append(v)
        v = parent[v]
    return path[::-1]
