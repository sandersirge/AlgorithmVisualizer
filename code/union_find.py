class UnionFind:
    """Disjoint sets of 0..n-1: union by rank, find with path compression"""

    def __init__(self, n):  # makeSet for each element  # @1
        self.parent = list(range(n))  # @2
        self.rank = [0] * n  # @2

    def find(self, x):  # @3
        r = x  # @4
        while self.parent[r] != r:  # @5
            r = self.parent[r]  # @5
        while self.parent[x] != r:  # path compression  # @6
            after = self.parent[x]  # @7
            self.parent[x] = r  # @7
            x = after  # @7
        return r  # @8

    def union(self, x, y):  # @9
        rx, ry = self.find(x), self.find(y)  # @10
        if rx == ry:  # @11
            return False  # already in the same set  # @11
        if self.rank[rx] < self.rank[ry]:  # @12
            rx, ry = ry, rx  # @12
        self.parent[ry] = rx  # @13
        if self.rank[rx] == self.rank[ry]:  # @14
            self.rank[rx] += 1  # @14
        return True
