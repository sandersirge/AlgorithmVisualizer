# also: grid_kruskal
def kruskal(graph):
    """graph[u] = [(v, weight), ...], undirected (both ways listed); on the grid the open cells
    are the nodes. Returns the edges of a minimum spanning forest."""
    edges = sorted((w, u, v) for u in graph for v, w in graph[u] if u < v)  # @1
    parent = {v: v for v in graph}  # @2

    def find(v):  # the component's representative
        while parent[v] != v:
            parent[v] = parent[parent[v]]
            v = parent[v]
        return v

    tree = []
    for w, u, v in edges:  # @3
        ru, rv = find(u), find(v)  # @4
        if ru == rv:  # @5
            continue  # it would close a cycle  # @5
        parent[ru] = rv  # @4
        tree.append((u, v, w))  # @4
    return tree
