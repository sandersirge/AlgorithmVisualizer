import heapq
import math


class DStarLite:
    """D* Lite: a robot walks from start to goal and replans when costs change.
    graph[u] = {v: cost, ...}; h(a, b) = estimated cost from a to b."""

    def __init__(self, graph, start, goal, h):
        self.graph, self.start, self.goal, self.h = graph, start, goal, h
        self.pred = {u: {} for u in graph}
        for u in graph:
            for v, c in graph[u].items():
                self.pred[v][u] = c
        self.g, self.rhs, self.km, self.last = {}, {goal: 0}, 0, start  # @1
        self.open = [(self.key(goal), goal)]  # @1

    def key(self, u):
        m = min(self.g.get(u, math.inf), self.rhs.get(u, math.inf))  # @3
        return (m + self.h(self.start, u) + self.km, m)  # @3

    def compute(self):  # @2
        g, rhs = self.g, self.rhs
        while self.open and (self.open[0][0] < self.key(self.start)  # @2
                             or rhs.get(self.start, math.inf) != g.get(self.start, math.inf)):  # @2
            k, u = heapq.heappop(self.open)  # @3
            if g.get(u, math.inf) == rhs.get(u, math.inf) or k > self.key(u):  # @3
                continue  # an outdated entry  # @3
            if k < self.key(u):  # @4
                heapq.heappush(self.open, (self.key(u), u))  # @4
            elif g.get(u, math.inf) > rhs[u]:  # @5
                g[u] = rhs[u]  # @5
                for v in self.pred[u]:  # @7
                    self.update(v)  # @7
            else:  # @6
                g[u] = math.inf  # @6
                for v in [u, *self.pred[u]]:  # @6,7
                    self.update(v)  # @6,7

    def plan(self):  # @8
        """The cheapest path from where the robot stands, or None"""
        self.compute()  # @8
        path, g = [self.start], self.g
        while path[-1] != self.goal:  # @8
            u = path[-1]  # @8
            if g.get(u, math.inf) == math.inf:  # @8
                return None  # @8
            path.append(min(self.graph[u], key=lambda s: self.graph[u][s] + g.get(s, math.inf)))  # @9
        return path

    def step(self):  # @9
        """Moves the robot one cell along the plan"""
        u = self.start  # @9
        self.start = min(self.graph[u], key=lambda s: self.graph[u][s] + self.g.get(s, math.inf))  # @9

    def change_cost(self, u, v, cost):  # @10
        self.km += self.h(self.last, self.start)  # @10
        self.last = self.start  # @10
        self.graph[u][v] = self.pred[v][u] = cost  # @10
        self.update(u)  # @10

    def update(self, u):  # @11
        if u != self.goal:  # @11
            self.rhs[u] = min((c + self.g.get(s, math.inf) for s, c in self.graph[u].items()),  # @11
                              default=math.inf)  # @11
        if self.g.get(u, math.inf) != self.rhs.get(u, math.inf):  # @12
            heapq.heappush(self.open, (self.key(u), u))  # @12
