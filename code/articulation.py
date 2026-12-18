def articulation_points_and_bridges(graph):
    """graph[u] = [(v, weight), ...], undirected (both ways listed), no parallel edges;
    returns the cut vertices and the bridges"""
    disc, low, cuts, bridges = {}, {}, set(), []

    def visit(v, parent):  # @2
        disc[v] = low[v] = len(disc)  # @2
        children = 0
        for w, _ in graph[v]:  # @3
            if w == parent:  # @3
                continue  # @3
            if w not in disc:  # @4
                visit(w, v)  # @4
                children += 1  # @4
                low[v] = min(low[v], low[w])  # @4
                if low[w] > disc[v]:  # @5
                    bridges.append((v, w))  # @5
                if low[w] >= disc[v] and parent is not None:  # @6
                    cuts.add(v)  # @6
            else:  # @7
                low[v] = min(low[v], disc[w])  # @7
        if parent is None and children >= 2:  # @8
            cuts.add(v)  # @8

    for v in graph:  # @1
        if v not in disc:  # @1
            visit(v, None)  # @1
    return cuts, bridges
