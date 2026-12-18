import heapq
import math


class LPAStar:
    """Lifelong Planning A*: graph[u] = {v: cost, ...}; h(v) = estimated cost to the goal.
    plan() finds the cheapest path; after change_cost() it repairs it."""

    def __init__(self, graph, start, goal, h):
        self.graph, self.start, self.goal, self.h = graph, start, goal, h
        self.pred = {u: {} for u in graph}
        for u in graph:
            for v, c in graph[u].items():
                self.pred[v][u] = c
        self.g, self.rhs = {}, {start: 0}  # g = rhs = inf elsewhere  # @1
        self.open = [(self.key(start), start)]  # @1

    def key(self, v):
        m = min(self.g.get(v, math.inf), self.rhs.get(v, math.inf))  # @3
        return (m + self.h(v), m)  # @3

    def plan(self):
        g, rhs = self.g, self.rhs
        while self.open and (self.open[0][0] < self.key(self.goal)  # @2
                             or rhs.get(self.goal, math.inf) != g.get(self.goal, math.inf)):  # @2
            k, u = heapq.heappop(self.open)  # @3
            if k != self.key(u) or g.get(u, math.inf) == rhs.get(u, math.inf):  # @3
                continue  # an outdated entry  # @3
            if g.get(u, math.inf) > rhs[u]:  # @4
                g[u] = rhs[u]  # @4
            else:  # @5
                g[u] = math.inf  # @5
                self.update(u)  # @5
            for v in self.graph[u]:  # @6
                self.update(v)  # @6
        if g.get(self.goal, math.inf) == math.inf:  # @7
            return None  # @7
        path = [self.goal]  # @7
        while path[-1] != self.start:  # @7
            v = path[-1]  # @7
            path.append(min(self.pred[v], key=lambda u: g.get(u, math.inf) + self.pred[v][u]))  # @7
        return path[::-1]  # @7

    def change_cost(self, u, v, cost):  # @8
        self.graph[u][v] = self.pred[v][u] = cost  # @8
        self.update(v)  # @8

    def update(self, v):  # @9
        if v != self.start:  # @9
            self.rhs[v] = min((self.g.get(u, math.inf) + c for u, c in self.pred[v].items()),  # @9
                              default=math.inf)  # @9
        if self.g.get(v, math.inf) != self.rhs.get(v, math.inf):  # @10
            heapq.heappush(self.open, (self.key(v), v))  # @10
