# also: grid_boruvka
def boruvka(graph):
    """graph[u] = [(v, weight), ...], undirected (both ways listed); on the grid the open cells
    are the nodes. Returns the edges of a minimum spanning forest."""
    parent = {v: v for v in graph}  # @1

    def find(v):  # the component's representative
        while parent[v] != v:
            parent[v] = parent[parent[v]]
            v = parent[v]
        return v

    tree = []
    while True:  # @2
        cheapest = {}  # @3
        for u in graph:  # @3
            for v, w in graph[u]:  # @3
                cu, edge = find(u), (w, min(u, v), max(u, v))  # @3
                if cu != find(v) and (cu not in cheapest or edge < cheapest[cu]):  # @3
                    cheapest[cu] = edge  # @3
        if not cheapest:  # @2
            return tree  # @2
        for w, u, v in cheapest.values():  # @4
            if find(u) != find(v):  # @4
                tree.append((u, v, w))  # @4
                parent[find(u)] = find(v)  # @5
