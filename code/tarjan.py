def tarjan(graph):
    """graph[u] = [(v, weight), ...], directed; returns the strongly connected components"""
    index, low, stack, on_stack, components = {}, {}, [], set(), []

    def visit(v):  # @2
        index[v] = low[v] = len(index)  # @2
        stack.append(v)  # @2
        on_stack.add(v)  # @2
        for w, _ in graph[v]:  # @3
            if w not in index:  # @4
                visit(w)  # @4
                low[v] = min(low[v], low[w])  # @4
            elif w in on_stack:  # @5
                low[v] = min(low[v], index[w])  # @5
        if low[v] == index[v]:  # @6
            component = []  # @6
            while not component or component[-1] != v:  # @6
                component.append(stack.pop())  # @6
                on_stack.discard(component[-1])  # @6
            components.append(component)  # @6

    for v in graph:  # @1
        if v not in index:  # @1
            visit(v)  # @1
    return components
