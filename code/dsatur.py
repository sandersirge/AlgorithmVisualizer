def dsatur(graph):
    """graph[u] = [(v, weight), ...], undirected (both ways listed); returns the number of
    colours and each node's colour (0, 1, 2, ...)"""
    colour = {}
    seen = {v: set() for v in graph}  # the colours around v: saturation = len(seen[v])  # @1
    while len(colour) < len(graph):
        v = max((u for u in graph if u not in colour),  # @2
                key=lambda u: (len(seen[u]), len(graph[u])))  # @2
        c = 0  # @3
        while c in seen[v]:  # @3
            c += 1  # @3
        colour[v] = c  # @3
        for w, _ in graph[v]:  # @4
            if w not in colour:  # @4
                seen[w].add(c)  # a set: only a new colour raises the saturation  # @4
    return max(colour.values(), default=-1) + 1, colour  # @5
