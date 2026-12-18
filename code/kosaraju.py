def kosaraju(graph):
    """graph[u] = [(v, weight), ...], directed; returns each node's component number"""
    marked, order, component = set(), [], {}

    def dfs1(v):  # @2
        marked.add(v)  # @2
        for w, _ in graph[v]:  # @2
            if w not in marked:  # @2
                dfs1(w)  # @2
        order.append(v)  # @3

    def dfs2(v, c):  # @6
        component[v] = c  # @6
        for w in back[v]:  # @7
            if w not in component:  # @7
                dfs2(w, c)  # @7

    for v in graph:  # @1
        if v not in marked:  # @1
            dfs1(v)  # @1
    back = {v: [] for v in graph}  # the edges reversed
    for v in graph:
        for w, _ in graph[v]:
            back[w].append(v)
    c = 0
    for v in reversed(order):  # @4
        if v not in component:  # @5
            dfs2(v, c)  # @5
            c += 1  # @5
    return component
