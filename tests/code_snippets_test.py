"""Runs the Python snippets of the code view (code/*.py) on small inputs and checks the results
against simple reference implementations: sorts sort, searches find paths of the right cost,
spanning trees have the right weight, mazes are perfect, data structures keep their invariants, ...

    python3 tests/code_snippets_test.py [code directory]

ctest runs it when CMake finds a Python 3 interpreter (see CMakeLists.txt)."""
import heapq
import itertools
import math
import pathlib
import random
import sys

CODE = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path(__file__).parent.parent / 'code')
failures = []
checks = 0


def check(condition, what):
    global checks
    checks += 1
    if not condition:
        failures.append(what)
        if len(failures) <= 30:
            print('  FAILED:', what)


def load(name):
    """The snippet's names (functions, classes) after running it"""
    namespace = {'__name__': 'snippet_' + name}
    exec(compile((CODE / (name + '.py')).read_text(encoding='utf-8'), name + '.py', 'exec'), namespace)
    return namespace


def entry(name):
    """The snippet's first function or class: the one to call"""
    namespace = load(name)
    source = (CODE / (name + '.py')).read_text(encoding='utf-8')
    for line in source.splitlines():
        if line.startswith(('def ', 'class ')):
            return namespace[line.split()[1].split('(')[0].rstrip(':')]
    raise ValueError(name + ': no function')


# ---- Sorts -------------------------------------------------------------------------------------

SORTS = ['bubble', 'cocktail', 'odd_even', 'gnome', 'comb', 'selection', 'cycle', 'pancake', 'heap',
         'insertion', 'binary_insertion', 'shell', 'merge', 'tim', 'inplace_merge', 'quick', 'quick3',
         'dual_pivot_quick', 'intro', 'pdq', 'bitonic', 'counting', 'radix_lsd', 'radix_msd', 'bucket',
         'bead', 'stooge', 'bogo', 'sleep']


def inputs(max_size, max_value):
    rng = random.Random(7)
    yield []
    for n in list(range(1, 12)) + [max_size // 2, max_size]:
        yield [rng.randint(0, max_value) for _ in range(n)]
        yield [rng.randint(0, 3) for _ in range(n)]
        yield list(range(n))
        yield list(range(n, 0, -1))
        yield [min(i, n - i) for i in range(n)]  # organ pipe


def test_sorts():
    for name in SORTS:
        sort = entry(name)
        max_size = {'bogo': 7, 'stooge': 40, 'bead': 60, 'sleep': 60}.get(name, 300)
        for a in inputs(max_size, 99):
            if name == 'bogo' and len(a) > 7:
                continue
            b = list(a)
            sort(b)
            check(b == sorted(a), f'{name} sorts {a[:12]}... (n = {len(a)})')
    radix = entry('radix_lsd')
    for base in (2, 10, 16, 256):
        for a in inputs(300, 70000):
            b = list(a)
            radix(b, base)
            check(b == sorted(a), f'radix_lsd base {base} sorts (n = {len(a)})')
    # pdq and intro on larger inputs with patterns: their fallbacks (heap sort, pattern breaking)
    rng = random.Random(3)
    for name in ('pdq', 'intro', 'tim', 'inplace_merge'):
        sort = entry(name)
        for n in (500, 1500):
            for a in ([rng.randint(0, 10 ** 6) for _ in range(n)], [rng.randint(0, 5) for _ in range(n)],
                      list(range(n)), list(range(n, 0, -1)), [i % 37 for i in range(n)],
                      [min(i, n - i) for i in range(n)], [7] * n):
                b = list(a)
                sort(b)
                check(b == sorted(a), f'{name} sorts a pattern of {n}')
    intro = load('intro')
    a = [rng.randint(0, 100) for _ in range(200)]
    b = list(a)
    intro['intro'](b, 0, len(b) - 1, 0)  # depth 0: the heap sort fallback
    check(b == sorted(a), 'intro sorts with the heap sort fallback')
    pdq = load('pdq')
    for bad in (1, 2):
        b = list(range(400, 0, -1)) + list(range(400))
        pdq['pdq'](b, 0, len(b) - 1, bad, True)
        check(b == sorted(b), f'pdq with {bad} bad partitions left')
    # stable sorts keep equal keys in order
    for name in ('bubble', 'cocktail', 'odd_even', 'gnome', 'insertion', 'binary_insertion', 'merge',
                 'tim', 'inplace_merge'):
        sort = entry(name)
        pairs = [Key(rng.randint(0, 5), i) for i in range(300 if name not in ('odd_even',) else 100)]
        b = list(pairs)
        sort(b)
        check([(p.key, p.index) for p in b] == sorted((p.key, p.index) for p in pairs), f'{name} is stable')


class Key:
    """A value compared by key only, to test stability"""

    def __init__(self, key, index):
        self.key, self.index = key, index

    def __lt__(self, other):
        return self.key < other.key

    def __gt__(self, other):
        return self.key > other.key

    def __le__(self, other):
        return self.key <= other.key

    def __ge__(self, other):
        return self.key >= other.key

    def __eq__(self, other):
        return self.key == other.key


# ---- Graphs and grids --------------------------------------------------------------------------

def random_graph(rng, n, p, directed, weights=(1, 9)):
    nodes = list(range(n))
    graph = {u: [] for u in nodes}
    for u, v in itertools.combinations(nodes, 2):
        if rng.random() < p:
            w = rng.randint(*weights)
            if directed:
                a, b = (u, v) if rng.random() < 0.5 else (v, u)
                graph[a].append((b, w))
            else:
                graph[u].append((v, w))
                graph[v].append((u, w))
    return graph


def random_grid(rng, rows, cols, density):
    grid = [''.join('#' if rng.random() < density else '.' for _ in range(cols)) for _ in range(rows)]
    grid[0] = '.' + grid[0][1:]
    grid[-1] = grid[-1][:-1] + '.'
    return grid


def grid_graph(grid, weights=None):
    """4-neighbour graph of the open cells; a move costs the weight of the cell entered"""
    graph = {}
    for r, row in enumerate(grid):
        for c, ch in enumerate(row):
            if ch == '#':
                continue
            graph[r, c] = []
            for nr, nc in ((r - 1, c), (r + 1, c), (r, c - 1), (r, c + 1)):
                if 0 <= nr < len(grid) and 0 <= nc < len(row) and grid[nr][nc] != '#':
                    graph[r, c].append(((nr, nc), weights[nr][nc] if weights else 1))
    return graph


def dijkstra_all(graph, source):
    dist, queue = {source: 0}, [(0, 0, source)]
    order = itertools.count(1)
    while queue:
        d, _, u = heapq.heappop(queue)
        if d > dist[u]:
            continue
        for v, w in graph[u]:
            if d + w < dist.get(v, math.inf):
                dist[v] = d + w
                heapq.heappush(queue, (d + w, next(order), v))
    return dist


def hops(graph, source):
    return dijkstra_all({u: [(v, 1) for v, _ in graph[u]] for u in graph}, source)


def path_cost(graph, path):
    """The cost of the path along the graph's edges, None when a step is not an edge"""
    total = 0
    for u, v in zip(path, path[1:]):
        costs = [w for x, w in graph[u] if x == v]
        if not costs:
            return None
        total += min(costs)
    return total


def test_path_searches():
    rng = random.Random(11)
    exact = ['dijkstra', 'bidijkstra', 'bellman_ford']
    some_path = ['dfs', 'greedy', 'beam']
    for trial in range(60):
        rows, cols = rng.randint(1, 9), rng.randint(1, 9)
        grid = random_grid(rng, rows, cols, 0.25)
        weights = [[rng.randint(1, 5) for _ in range(cols)] for _ in range(rows)]
        graph = grid_graph(grid, weights)
        start, goal = (0, 0), (rows - 1, cols - 1)
        best = dijkstra_all(graph, start).get(goal)
        fewest = hops(graph, start).get(goal)

        def h(v, target=goal):
            return abs(v[0] - target[0]) + abs(v[1] - target[1])

        def h2(a, b):
            return abs(a[0] - b[0]) + abs(a[1] - b[1])

        calls = {
            'bfs': lambda f: f(graph, start, goal),
            'bidirectional_bfs': lambda f: f(graph, start, goal),
            'dfs': lambda f: f(graph, start, goal),
            'dijkstra': lambda f: f(graph, start, goal),
            'bidijkstra': lambda f: f(graph, start, goal),
            'bellman_ford': lambda f: f(graph, start, goal),
            'greedy': lambda f: f(graph, start, goal, h),
            'astar': lambda f: f(graph, start, goal, h),
            'idastar': lambda f: f(graph, start, goal, h),
            'bidirectional_astar': lambda f: f(graph, start, goal, h2),
            'beam': lambda f: f(graph, start, goal, h),
        }
        for name, call in calls.items():
            if name == 'idastar' and rows * cols > 30:
                continue
            path = call(entry(name))
            where = f'{name} on grid {trial} {grid}'
            if best is None:
                check(path is None, where + ': no path')
                continue
            if name == 'beam' and path is None:
                continue  # beam search may lose the goal
            check(path is not None and path[0] == start and path[-1] == goal, where + ': a path')
            if not path:
                continue
            cost = path_cost(graph, path)
            check(cost is not None, where + ': the path follows edges')
            if name in ('bfs', 'bidirectional_bfs'):
                check(len(path) - 1 == fewest, where + f': {len(path) - 1} steps, fewest {fewest}')
            elif name not in some_path:
                check(cost == best, where + f': cost {cost}, cheapest {best}')
        if best is not None:
            weighted = entry('astar')(graph, start, goal, h, 2)
            check(path_cost(graph, weighted) <= 2 * best, 'weighted A* within w times the cheapest')
    # directed graphs without a goal path, negative weights for Bellman-Ford
    for trial in range(40):
        graph = random_graph(rng, rng.randint(2, 9), 0.35, True)
        start, goal = 0, len(graph) - 1
        best = dijkstra_all(graph, start).get(goal)
        for name in exact + ['bfs', 'bidirectional_bfs', 'dfs']:
            path = entry(name)(graph, start, goal)
            if best is None:
                check(path is None, f'{name}: no path on directed graph {trial}')
            else:
                check(path is not None and path[0] == start and path[-1] == goal,
                      f'{name}: a path on directed graph {trial}')
                if name in exact:
                    check(path_cost(graph, path) == best, f'{name}: cheapest on directed graph {trial}')
                if name in ('bfs', 'bidirectional_bfs'):
                    check(len(path) - 1 == hops(graph, start)[goal], f'{name}: fewest steps, graph {trial}')
        dag = {u: [(v, rng.randint(-5, 9)) for v in range(u + 1, 8) if rng.random() < 0.4] for u in range(8)}
        dist = {0: 0}
        for u in range(8):
            for v, w in dag[u]:
                if u in dist:
                    dist[v] = min(dist.get(v, math.inf), dist[u] + w)
        path = entry('bellman_ford')(dag, 0, 7)
        check((path is None) == (7 not in dist), 'bellman_ford: reaches the goal on a DAG')
        if path:
            check(path_cost(dag, path) == dist[7], 'bellman_ford: cheapest with negative weights')
    cycle = {0: [(1, 1)], 1: [(2, -3)], 2: [(0, 1), (3, 1)], 3: []}
    try:
        entry('bellman_ford')(cycle, 0, 3)
        check(False, 'bellman_ford reports a negative cycle')
    except ValueError:
        check(True, '')


def octile_moves(grid):
    """8-neighbour graph, diagonal steps only between two open cells; costs 10 and 14"""
    def ok(r, c):
        return 0 <= r < len(grid) and 0 <= c < len(grid[0]) and grid[r][c] != '#'

    graph = {}
    for r, row in enumerate(grid):
        for c, ch in enumerate(row):
            if ch != '#':
                graph[r, c] = [((r + dr, c + dc), 14 if dr and dc else 10)
                               for dr in (-1, 0, 1) for dc in (-1, 0, 1)
                               if (dr or dc) and ok(r + dr, c + dc) and ok(r + dr, c) and ok(r, c + dc)]
    return graph


def test_grid_searches():
    rng = random.Random(5)
    jps = entry('jps')
    theta = load('theta_star')
    for trial in range(150):
        rows, cols = rng.randint(1, 12), rng.randint(1, 12)
        grid = random_grid(rng, rows, cols, rng.choice((0.1, 0.25, 0.4)))
        start, goal = (0, 0), (rows - 1, cols - 1)
        moves = octile_moves(grid)
        best = dijkstra_all(moves, start).get(goal)
        path = jps(grid, start, goal)
        if best is None:
            check(path is None, f'jps: no path on {grid}')
        else:
            check(path is not None and path[0] == start and path[-1] == goal, f'jps: a path on {grid}')
            check(path is not None and path_cost(moves, path) == best,
                  f'jps: cost {path and path_cost(moves, path)}, cheapest {best} on {grid}')
        path = theta['theta_star'](grid, start, goal)
        check((path is None) == (best is None), f'theta*: finds a path when there is one on {grid}')
        if path and best is not None:
            check(path[0] == start and path[-1] == goal, 'theta*: ends')
            check(all(theta['line_of_sight'](grid, a, b) for a, b in zip(path, path[1:])),
                  f'theta*: straight segments see each other on {grid}')
            length = sum(math.dist(a, b) for a, b in zip(path, path[1:]))
            grid_length = dijkstra_all({u: [(v, w / 10 if w == 10 else math.sqrt(2)) for v, w in moves[u]]
                                        for u in moves}, start)[goal]
            check(length <= grid_length + 1e-9, f'theta*: {length} not longer than the grid path {grid_length}')
    # maze solvers on perfect mazes and open grids
    maze = entry('maze_backtracker')
    dead_end = entry('dead_end_filling')
    follower = entry('wall_follower_left')
    random.seed(1)
    for trial in range(30):
        grid = maze(rng.randint(1, 8), rng.randint(1, 8))
        start, goal = (1, 1), (len(grid) - 2, len(grid[0]) - 2)
        graph = grid_graph(grid)
        fewest = hops(graph, start)[goal]
        path = dead_end(grid, start, goal)
        check(path is not None and len(path) - 1 == fewest and path_cost(graph, path) is not None,
              'dead_end_filling solves a maze')
        for hand in ('left', 'right'):
            path = follower(grid, start, goal, hand)
            check(path is not None and path[0] == start and path[-1] == goal
                  and path_cost(graph, path) is not None, f'wall follower ({hand}) solves a maze')
            check(path is not None and len(path) - 1 == fewest, 'a perfect maze has one path')
    for trial in range(40):
        grid = random_grid(rng, rng.randint(1, 9), rng.randint(1, 9), 0.3)
        start, goal = (0, 0), (len(grid) - 1, len(grid[0]) - 1)
        graph = grid_graph(grid)
        reach = hops(graph, start).get(goal)
        path = dead_end(grid, start, goal)
        check((path is None) == (reach is None), f'dead_end_filling: a path iff reachable {grid}')
        if path:
            check(path_cost(graph, path) is not None and path[-1] == goal, 'dead_end_filling: valid')
        for hand in ('left', 'right'):
            path = follower(grid, start, goal, hand)
            if path is not None:
                check(path[0] == start and path[-1] == goal and path_cost(graph, path) is not None,
                      f'wall follower ({hand}): a valid path')
                check(len(set(path)) == len(path), 'wall follower: the path has no loops')
            elif reach is None:
                check(True, '')
    count, component = entry('grid_components')(['..#.', '###.', '.#..', '.#.#'])
    check(count == 3 and component[0, 0] == component[0, 1] and component[2, 0] == component[3, 0]
          and component[0, 3] == component[3, 2], 'grid_components labels the components')


def test_incremental():
    rng = random.Random(9)
    for trial in range(40):
        rows, cols = rng.randint(2, 7), rng.randint(2, 7)
        cells = [(r, c) for r in range(rows) for c in range(cols)]
        cost = {u: rng.randint(1, 5) for u in cells}

        def graph_of(cost):
            return {(r, c): {(nr, nc): cost[nr, nc] for nr, nc in ((r - 1, c), (r + 1, c), (r, c - 1), (r, c + 1))
                             if (nr, nc) in cost} for r, c in cells}

        def cheapest(graph, a, b):
            return dijkstra_all({u: list(graph[u].items()) for u in graph}, a).get(b, math.inf)

        def plan_cost(graph, path):
            return sum(graph[u][v] for u, v in zip(path, path[1:]))

        start, goal = (0, 0), (rows - 1, cols - 1)
        graph = graph_of(cost)
        lpa = entry('lpastar')(graph, start, goal, lambda v: abs(v[0] - goal[0]) + abs(v[1] - goal[1]))
        path = lpa.plan()
        check(path[0] == start and path[-1] == goal and plan_cost(graph, path) == cheapest(graph, start, goal),
              'LPA*: the cheapest path')
        for _ in range(5):
            u = rng.choice(cells)
            new = rng.choice((1, 2, 9, 50))
            for v in graph[u]:
                lpa.change_cost(v, u, new)
            path = lpa.plan()
            check(path is not None and path[0] == start and path[-1] == goal
                  and plan_cost(graph, path) == cheapest(graph, start, goal), 'LPA*: repaired after a change')
        graph = graph_of(cost)
        dstar = entry('dstar_lite')(graph, start, goal, lambda a, b: abs(a[0] - b[0]) + abs(a[1] - b[1]))
        path = dstar.plan()
        check(plan_cost(graph, path) == cheapest(graph, start, goal), 'D* Lite: the cheapest path')
        while dstar.start != goal:
            dstar.step()
            u = rng.choice(cells)
            new = rng.choice((1, 3, 40))
            for v in graph[u]:
                dstar.change_cost(v, u, new)
            path = dstar.plan()
            check(path is not None and path[0] == dstar.start and path[-1] == goal
                  and plan_cost(graph, path) == cheapest(graph, dstar.start, goal),
                  'D* Lite: replanned from where the robot stands')


def undirected(graph):
    return {u: list(graph[u]) for u in graph}


def components(graph):
    seen, result = set(), []
    for s in graph:
        if s not in seen:
            comp = set(hops(graph, s))
            seen |= comp
            result.append(comp)
    return result


def mst_weight(graph):
    total = 0
    for comp in components(graph):
        s = next(iter(comp))
        in_tree, queue = set(), [(0, s)]
        while queue:
            w, u = heapq.heappop(queue)
            if u in in_tree:
                continue
            in_tree.add(u)
            total += w
            for v, wv in graph[u]:
                if v not in in_tree:
                    heapq.heappush(queue, (wv, v))
    return total


def test_graph_algorithms():
    rng = random.Random(13)
    for trial in range(60):
        n = rng.randint(1, 9)
        graph = random_graph(rng, n, rng.choice((0.2, 0.4, 0.7)), False)
        digraph = random_graph(rng, n, 0.4, True)
        # all pairs
        for name in ('floyd_warshall', 'johnson'):
            for g in (graph, digraph):
                dist = entry(name)(g)
                for s in g:
                    ref = dijkstra_all(g, s)
                    check(all(dist[s].get(v, math.inf) == ref.get(v, math.inf) for v in g),
                          f'{name}: distances from {s}')
        # spanning trees
        weight = mst_weight(graph)
        for name in ('kruskal', 'boruvka'):
            tree = entry(name)(graph)
            check(sum(w for _, _, w in tree) == weight, f'{name}: minimum spanning forest weight')
            check(len(tree) == n - len(components(graph)), f'{name}: a forest')
        comp0 = next(c for c in components(graph) if 0 in c)
        tree = entry('prim')(graph, 0)
        sub = {u: [(v, w) for v, w in graph[u] if v in comp0] for u in comp0}
        check(sum(w for _, _, w in tree) == mst_weight(sub) and len(tree) == len(comp0) - 1,
              'prim: minimum spanning tree of the start component')
        # topological sort
        dag = {u: [(v, 1) for v in range(u + 1, n) if rng.random() < 0.4] for u in range(n)}
        shuffled = dict(rng.sample(sorted(dag.items()), n))
        order = entry('topological')(shuffled)
        position = {u: i for i, u in enumerate(order)}
        check(sorted(order) == list(range(n)) and all(position[u] < position[v] for u in dag for v, _ in dag[u]),
              'topological: every edge goes forward')
        if n >= 2:
            cyclic = {u: list(dag[u]) for u in dag}
            cyclic[n - 1].append((0, 1))
            cyclic[0].append((n - 1, 1))
            try:
                entry('topological')(cyclic)
                check(False, 'topological: reports a cycle')
            except ValueError:
                check(True, '')
        # strongly connected components
        reach = {u: set(hops(digraph, u)) for u in digraph}
        same = {(u, v) for u in digraph for v in digraph if v in reach[u] and u in reach[v]}
        comps = entry('tarjan')(digraph)
        check(sum(len(c) for c in comps) == n and all((u, v) in same for c in comps for u in c for v in c)
              and len(comps) == len({frozenset(v for v in digraph if (u, v) in same) for u in digraph}),
              'tarjan: the strongly connected components')
        number = entry('kosaraju')(digraph)
        check(all((number[u] == number[v]) == ((u, v) in same) for u in digraph for v in digraph),
              'kosaraju: the strongly connected components')
        # cut vertices and bridges, by removing them
        cuts, bridges = entry('articulation')(graph)
        count = len(components(graph))
        for v in graph:
            rest = {u: [(x, w) for x, w in graph[u] if x != v] for u in graph if u != v}
            check((v in cuts) == (len(components(rest)) > count), f'articulation: cut vertex {v} of {graph}')
        bridge_set = {frozenset(e) for e in bridges}
        for u in graph:
            for v, _ in graph[u]:
                rest = {x: [(y, w) for y, w in graph[x] if {x, y} != {u, v}] for x in graph}
                check((frozenset((u, v)) in bridge_set) == (len(components(rest)) > count),
                      f'articulation: bridge {u}-{v}')
        # colourings
        for name in ('greedy_colouring', 'dsatur'):
            k, colour = entry(name)(graph)
            check(all(colour[u] != colour[v] for u in graph for v, _ in graph[u]) and k == len(set(colour.values()))
                  or (n == 0), f'{name}: a proper colouring')
        # bipartite
        ok, result = entry('bipartite')(graph)
        brute = any(all((mask >> u & 1) != (mask >> v & 1) for u in graph for v, _ in graph[u])
                    for mask in range(1 << n))
        check(ok == brute, f'bipartite: the right answer for {graph}')
        if ok:
            check(set(result) == set(graph) and all(result[u] != result[v] for u in graph for v, _ in graph[u]),
                  'bipartite: the sides')
        else:
            cycle = result
            check(len(cycle) % 2 == 1 and all(any(x == b for x, _ in graph[a])
                                              for a, b in zip(cycle, cycle[1:] + cycle[:1])),
                  f'bipartite: an odd cycle {cycle}')
        # TSP
        if n >= 2:
            connected = {u: [(v, rng.randint(1, 9)) for v in range(n) if v != u] for u in range(n)}
            for u in connected:
                for i, (v, w) in enumerate(connected[u]):
                    if v < u:
                        connected[u][i] = (v, next(x for y, x in connected[v] if y == u))
            dist = {u: dijkstra_all(connected, u) for u in connected}
            near = entry('tsp_nearest')(connected, 0)
            better = entry('tsp_2opt')(connected, 0)
            for tour in (near, better):
                check(tour[0] == tour[-1] == 0 and sorted(tour[:-1]) == list(range(n)), 'tsp: a tour of all nodes')
            length = lambda tour: sum(dist[a][b] for a, b in zip(tour, tour[1:]))
            check(length(better) <= length(near), 'tsp: 2-opt is not worse than nearest neighbour')
        # flows
        capacity = {u: {v: w for v, w in digraph[u]} for u in digraph}
        if n >= 2:
            flows = [entry(name)(capacity, 0, n - 1) for name in ('edmonds_karp', 'dinic')]
            reference = max_flow(capacity, 0, n - 1)
            for (value, cut), name in zip(flows, ('edmonds_karp', 'dinic')):
                cut_capacity = sum(c for u in capacity for v, c in capacity[u].items() if u in cut and v not in cut)
                check(value == reference and cut_capacity == value and 0 in cut and n - 1 not in cut,
                      f'{name}: maximum flow {value}, expected {reference}')
        # matching
        matching = entry('hopcroft_karp')(graph)
        if brute:
            pairs = {frozenset((u, v)) for u, v in matching.items()}
            check(all(matching[v] == u for u, v in matching.items()) and all(
                any(x == v for x, _ in graph[u]) for u, v in matching.items()), 'hopcroft_karp: a matching')
            check(len(pairs) == max_matching(graph), 'hopcroft_karp: maximum')
        else:
            check(matching is None, 'hopcroft_karp: refuses a graph that is not bipartite')
    # negative weights for the all-pairs algorithms
    for trial in range(20):
        dag = {u: [(v, rng.randint(-5, 9)) for v in range(u + 1, 7) if rng.random() < 0.5] for u in range(7)}
        expected = entry('floyd_warshall')(dag)
        got = entry('johnson')(dag)
        check(all(got[s].get(v, math.inf) == expected[s][v] for s in dag for v in dag),
              'johnson: equals floyd_warshall with negative weights')
    for name in ('floyd_warshall', 'johnson'):
        try:
            entry(name)({0: [(1, 1)], 1: [(0, -2)]})
            check(False, f'{name}: reports a negative cycle')
        except ValueError:
            check(True, '')
    test_euler(rng)


def max_flow(capacity, s, t):
    room = {}
    for u in capacity:
        for v, c in capacity[u].items():
            room.setdefault(u, {}).setdefault(v, 0)
            room[u][v] += c
            room.setdefault(v, {}).setdefault(u, 0)
    total = 0
    while True:
        seen, stack = {s: None}, [s]
        while stack:
            u = stack.pop()
            for v, r in room.get(u, {}).items():
                if r > 0 and v not in seen:
                    seen[v] = u
                    stack.append(v)
        if t not in seen:
            return total
        v, b = t, math.inf
        while seen[v] is not None:
            b = min(b, room[seen[v]][v])
            v = seen[v]
        v = t
        while seen[v] is not None:
            room[seen[v]][v] -= b
            room[v][seen[v]] += b
            v = seen[v]
        total += b


def max_matching(graph):
    edges = sorted({tuple(sorted((u, v))) for u in graph for v, _ in graph[u]})
    best = 0
    for k in range(len(edges) + 1):
        for chosen in itertools.combinations(edges, k):
            nodes = [x for e in chosen for x in e]
            if len(nodes) == len(set(nodes)):
                best = k
                break
        else:
            break
    return best


def test_euler(rng):
    euler = entry('hierholzer')
    for trial in range(60):
        directed = trial % 2 == 1
        walk = [rng.randint(0, 5)]
        for _ in range(rng.randint(1, 12)):
            walk.append(rng.choice([v for v in range(6) if v != walk[-1]]))
        edges = list(zip(walk, walk[1:]))
        rng.shuffle(edges)
        if not directed:
            edges = [(u, v) if rng.random() < 0.5 else (v, u) for u, v in edges]
        path = euler(edges, directed)
        check(path is not None and len(path) == len(edges) + 1, f'hierholzer: a path for {edges}')
        if path:
            used = list(zip(path, path[1:]))
            if directed:
                ok = sorted(used) == sorted(edges)
            else:
                ok = sorted(tuple(sorted(e)) for e in used) == sorted(tuple(sorted(e)) for e in edges)
            check(ok, f'hierholzer: every edge once ({directed=}) {edges} -> {path}')
    check(euler([(0, 1), (0, 2), (0, 3), (0, 4)]) is None, 'hierholzer: no path with four odd nodes')
    check(euler([(0, 1), (1, 0), (2, 3), (3, 2)]) is None, 'hierholzer: no path in two parts')
    check(euler([(0, 1), (0, 2)], True) is None, 'hierholzer: no directed path from a node with out - in = 2')


# ---- Mazes -------------------------------------------------------------------------------------

PERFECT = ['maze_backtracker', 'maze_prim', 'maze_kruskal', 'maze_division', 'maze_wilson',
           'maze_aldous_broder', 'maze_growing_tree', 'maze_sidewinder', 'maze_binary_tree', 'maze_eller']


def test_mazes():
    random.seed(4)
    for name in PERFECT:
        generate = entry(name)
        for width, height in ((1, 1), (1, 6), (6, 1), (2, 2), (7, 4), (10, 10), (13, 6)):
            for _ in range(3):
                grid = generate(width, height)
                where = f'{name} {width}x{height}'
                check(len(grid) == 2 * height + 1 and all(len(row) == 2 * width + 1 for row in grid),
                      where + ': size')
                check(all(grid[r][c] == '#' for r in range(len(grid)) for c in range(len(grid[0]))
                          if r in (0, len(grid) - 1) or c in (0, len(grid[0]) - 1)), where + ': border')
                rooms = width * height
                cells = sum(row.count('.') for row in grid)
                check(all(grid[2 * r + 1][2 * c + 1] == '.' for r in range(height) for c in range(width)),
                      where + ': every room is open')
                check(cells == 2 * rooms - 1, where + f': a tree ({cells} open cells for {rooms} rooms)')
                graph = grid_graph(grid)
                check(len(hops(graph, (1, 1))) == cells, where + ': connected')
    walls = entry('maze_random_walls')
    random.seed(2)
    grid = walls(30, 20, (0, 0), (19, 29))
    count = sum(row.count('#') for row in grid)
    check(len(grid) == 20 and len(grid[0]) == 30 and grid[0][0] == '.' and grid[19][29] == '.'
          and 100 < count < 260, f'random walls: about 30% walls ({count})')
    weights = entry('maze_random_weights')(40, 25)
    values = [w for row in weights for w in row]
    check(len(weights) == 25 and all(1 <= w <= 9 for w in values) and max(values) > 2,
          'random weights: hills of weights 1..9')


# ---- Data structures ---------------------------------------------------------------------------

def key_lists(rng):
    """Random keys, sorted keys (a long path for the plain tree), duplicates"""
    for trial in range(60):
        n = rng.randint(0, 40)
        keys = [rng.randint(1, 99) for _ in range(n)]
        if trial % 6 == 1:
            keys.sort()
        if trial % 6 == 2:
            keys.sort(reverse=True)
        yield keys


def operation_list(rng, keys):
    """Inserts, finds and deletes of present and missing keys, mixed"""
    ops = [('insert', k) for k in keys]
    ops += [('find', rng.randint(1, 99)) for _ in range(5)]
    ops += [('delete', k) for k in rng.sample(keys, len(keys) // 2)] if keys else []
    ops += [('delete', rng.randint(1, 99)) for _ in range(3)]
    rng.shuffle(ops)
    return ops


def tree_nodes(root):
    """The nodes in order, checking the parent links and the search order on the way"""
    out = []

    def walk(x, parent, low, high):
        if x is None:
            return True
        ok = x.parent is parent and (low is None or x.key > low) and (high is None or x.key < high)
        ok = walk(x.left, x, low, x.key) and ok
        out.append(x)
        return walk(x.right, x, x.key, high) and ok

    return out, walk(root, None, None, None)


def test_heap(rng):
    heap = entry('binary_heap')
    for keys in key_lists(rng):
        h = heap()
        half = len(keys) // 2
        h.build(keys[:half])
        reference = sorted(keys[:half])
        for k in keys[half:]:
            h.insert(k)
            reference.append(k)
            if rng.random() < 0.3:
                reference.sort()
                check(h.extract_min() == reference.pop(0), 'binary_heap: extract-min returns the smallest')
        a = h.a
        check(all(a[(i - 1) // 2] <= a[i] for i in range(1, len(a))), f'binary_heap: heap order {a}')
        check(sorted(a) == sorted(reference), 'binary_heap: the keys')
        out = [h.extract_min() for _ in range(len(a))]
        check(out == sorted(reference) and h.extract_min() is None, 'binary_heap: drains in order')


def black_height(x, where):
    """The red-black rules below x; the number of black nodes on each path down"""
    if x is None:
        return 1
    if x.red:
        check(not (x.left and x.left.red) and not (x.right and x.right.red), where + ': no red-red')
    left, right = black_height(x.left, where), black_height(x.right, where)
    check(left == right, where + ': equal black heights')
    return left + (0 if x.red else 1)


def test_trees(rng):
    for name, class_name in (('bst', 'SearchTree'), ('avl', 'AVLTree'), ('red_black', 'RedBlackTree')):
        tree_class = load(name)[class_name]
        for keys in key_lists(rng):
            tree, reference = tree_class(), set()
            for op, k in operation_list(rng, keys):
                where = f'{name} {op} {k}'
                if op == 'insert':
                    tree.insert(k)
                    reference.add(k)
                elif op == 'delete':
                    tree.delete(k)
                    reference.discard(k)
                else:
                    found = tree.find(k)
                    check((found is not None) == (k in reference) and (found is None or found.key == k),
                          where + ': finds it')
                nodes, ordered = tree_nodes(tree.root)
                check(ordered, where + ': search order and parent links')
                check([x.key for x in nodes] == sorted(reference), where + ': the keys')
                if name == 'avl':
                    def height(x):
                        if x is None:
                            return 0
                        hl, hr = height(x.left), height(x.right)
                        check(abs(hl - hr) <= 1, where + f': balanced at {x.key}')
                        check(x.height == 1 + max(hl, hr), where + f': height of {x.key}')
                        return 1 + max(hl, hr)

                    height(tree.root)
                if name == 'red_black':
                    check(tree.root is None or not tree.root.red, where + ': the root is black')
                    black_height(tree.root, where)


def test_hash_tables(rng):
    chaining = load('hash_chaining')['ChainedHashTable']
    probing = load('hash_probing')['ProbingHashTable']
    for keys in key_lists(rng):
        for name, table_class in (('hash_chaining', chaining), ('hash_probing', probing)):
            table, reference = table_class(), set()
            for op, k in operation_list(rng, keys):
                where = f'{name} {op} {k}'
                if op == 'insert':
                    table.insert(k)
                    reference.add(k)
                elif op == 'delete':
                    table.delete(k)
                    reference.discard(k)
                else:
                    check((table.find(k) is not None) == (k in reference), where + ': finds it')
                if name == 'hash_chaining':
                    m = len(table.buckets)
                    stored = []
                    for b, x in enumerate(table.buckets):
                        while x is not None:
                            check(x.key % m == b, where + f': {x.key} in its bucket')
                            stored.append(x.key)
                            x = x.next
                    check(table.n == len(stored) and table.n <= m, where + ': the count and load factor')
                else:
                    m = len(table.slots)
                    stored = [s for s in table.slots if isinstance(s, int)]
                    used = sum(s is not None for s in table.slots)
                    check(used * 10 <= 7 * m, where + ': at most 70% used')
                    # every key is reachable: no empty slot between its home slot and it
                    for i, s in enumerate(table.slots):
                        if isinstance(s, int):
                            j = s % m
                            while j != i and table.slots[j] is not None:
                                j = (j + 1) % m
                            check(j == i, where + f': {s} is reachable')
                check(sorted(stored) == sorted(reference), where + ': the keys are the set')
    # the sizes the app uses: 5 buckets and 7 slots at first, 2m + 1 when full
    t = chaining()
    for k in range(6):
        t.insert(k)
    check(len(t.buckets) == 11, 'hash_chaining: 6 keys in 5 buckets rehash into 11')
    t = probing()
    for k in range(5):
        t.insert(k * 7)
    check(len(t.slots) == 15, 'hash_probing: 5 keys in 7 slots rehash into 15')


def test_union_find(rng):
    union_find = entry('union_find')
    for trial in range(80):
        n = rng.randint(1, 32)
        sets = union_find(n)
        reference = [{i} for i in range(n)]
        for _ in range(rng.randint(0, 2 * n)):
            a, b = rng.randrange(n), rng.randrange(n)
            sa = next(s for s in reference if a in s)
            sb = next(s for s in reference if b in s)
            merged = sets.union(a, b)
            check(merged == (sa is not sb), f'union_find: union {a} {b} merges two sets or none')
            if sa is not sb:
                reference.remove(sb)
                sa |= sb
        groups = {}
        for i in range(n):
            groups.setdefault(sets.find(i), set()).add(i)
        check(sorted(map(sorted, groups.values())) == sorted(map(sorted, reference)),
              f'union_find: the sets of trial {trial}')
        check(all(sets.parent[i] == sets.find(i) for i in range(n)), 'union_find: paths are compressed')
        for r in groups:
            check(sets.rank[r] <= len(groups[r]).bit_length() - 1, 'union_find: rank at most log2 of the size')


def test_structures():
    rng = random.Random(11)
    test_heap(rng)
    test_trees(rng)
    test_hash_tables(rng)
    test_union_find(rng)


if __name__ == '__main__':
    sys.setrecursionlimit(10000)
    for test in (test_sorts, test_path_searches, test_grid_searches, test_incremental, test_graph_algorithms,
                 test_mazes, test_structures):
        test()
    print(f'code_snippets_test: {checks - len(failures)} / {checks} checks passed')
    sys.exit(1 if failures else 0)
