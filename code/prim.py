# also: grid_prim
import heapq


def prim(graph, start):
    """graph[u] = [(v, weight), ...], undirected (both ways listed); on the grid the open cells
    are the nodes. Returns the edges of a minimum spanning tree of start's component."""
    in_tree, tree = {start}, []  # @1
    queue = [(w, start, v) for v, w in graph[start]]  # @1
    heapq.heapify(queue)  # @1
    while queue:  # @2
        w, u, v = heapq.heappop(queue)  # @3
        if v in in_tree:  # @4
            continue  # @4
        in_tree.add(v)  # @5
        tree.append((u, v, w))  # @5
        for x, wx in graph[v]:  # @6
            if x not in in_tree:  # @6
                heapq.heappush(queue, (wx, v, x))  # @6
    return tree
