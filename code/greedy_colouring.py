def greedy_colouring(graph):
    """graph[u] = [(v, weight), ...], undirected (both ways listed); returns the number of
    colours and each node's colour (0, 1, 2, ...)"""
    colour = {}
    for v in graph:  # @1
        taken = {colour[w] for w, _ in graph[v] if w in colour}  # @2
        c = 0  # @3
        while c in taken:  # @3
            c += 1  # @3
        colour[v] = c  # @3
    return max(colour.values(), default=-1) + 1, colour  # @4
