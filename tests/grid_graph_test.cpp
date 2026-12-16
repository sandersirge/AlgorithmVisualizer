// Graph algorithms on the grid's cells (milestone 3.6): the cell graph has the grid's moves as edges,
// the spanning trees weigh what a reference Kruskal finds and span every component, and the
// components are the grid's regions. web/src/app/core/grid-graph.spec.ts checks the same.
#include "check.hpp"
#include "core/grid.hpp"
#include "core/grid_graph.hpp"
#include "core/paths.hpp"
#include "core/random.hpp"

#include <algorithm>
#include <deque>
#include <format>
#include <numeric>
#include <string>
#include <vector>

using test::check;

namespace {

// Plain union-find for the references
struct Sets {
	std::vector<int> parent;
	explicit Sets(int n) : parent(static_cast<size_t>(n)) { std::iota(parent.begin(), parent.end(), 0); }
	int find(int v) {
		while (parent[static_cast<size_t>(v)] != v) {
			v = parent[static_cast<size_t>(v)] = parent[static_cast<size_t>(parent[static_cast<size_t>(v)])];
		}
		return v;
	}
	bool join(int a, int b) {
		a = find(a);
		b = find(b);
		parent[static_cast<size_t>(a)] = b;
		return a != b;
	}
};

// Reference: Kruskal's minimum spanning forest weight on the cell graph
long long referenceForest(const GridGraph& g) {
	std::vector<int> order(static_cast<size_t>(g.edgeCount()));
	std::iota(order.begin(), order.end(), 0);
	std::ranges::stable_sort(order, {}, [&g](int e) { return g.edge(e).weight; });
	Sets sets(g.nodeCount());
	long long total = 0;
	for (int e : order) {
		if (sets.join(g.edge(e).a, g.edge(e).b)) {
			total += g.edge(e).weight;
		}
	}
	return total;
}

// Reference: the region (number by breadth-first fill) of each open cell, -1 for walls
std::vector<int> regions(const Grid& grid, int& count) {
	std::vector<int> region(static_cast<size_t>(grid.nodeCount()), -1);
	std::vector<Arc> arcs;
	count = 0;
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (grid.isWall(cell) || region[static_cast<size_t>(cell)] != -1) {
			continue;
		}
		std::deque<int> queue{cell};
		region[static_cast<size_t>(cell)] = count;
		while (!queue.empty()) {
			int u = queue.front();
			queue.pop_front();
			grid.neighbors(u, arcs);
			for (const Arc& arc : arcs) {
				if (region[static_cast<size_t>(arc.to)] == -1) {
					region[static_cast<size_t>(arc.to)] = count;
					queue.push_back(arc.to);
				}
			}
		}
		count++;
	}
	return region;
}

Grid randomGrid(Rng& rng, int round) {
	Grid grid(rng.uniform(2, 16), rng.uniform(2, 12));
	grid.setDiagonal(round % 2 == 0);
	double walls = round % 5 == 0 ? 0.0 : 0.1 * rng.uniform(1, 5);
	bool weights = round % 3 == 1;
	for (int cell = 0; cell < grid.nodeCount(); cell++) {
		if (rng.chance(walls)) {
			grid.setWeight(cell, Grid::WALL);
		} else if (weights) {
			grid.setWeight(cell, rng.uniform(1, Grid::MAX_WEIGHT));
		}
	}
	return grid;
}

// The cell graph: an edge per pair of cells a move connects, weighing the mean of both moves
void testCellGraph() {
	Rng rng(36);
	bool edgesOk = true;
	bool incidentOk = true;
	for (int round = 0; round < 60; round++) {
		Grid grid = randomGrid(rng, round);
		GridGraph g(grid);
		std::vector<Arc> arcs;
		std::vector<Arc> back;
		int arcCount = 0;
		int open = 0;
		for (int cell = 0; cell < grid.nodeCount(); cell++) {
			open += grid.isWall(cell) ? 0 : 1;
			grid.neighbors(cell, arcs);
			arcCount += static_cast<int>(arcs.size());
			for (const Arc& arc : arcs) {
				grid.neighbors(arc.to, back);
				long long reverse = std::ranges::find(back, cell, &Arc::to)->cost;
				auto at =
				    std::ranges::find_if(g.incident(cell), [&](int e) { return g.other(e, cell) == arc.to; });
				edgesOk =
				    edgesOk && at != g.incident(cell).end() && 2 * g.edge(*at).weight == arc.cost + reverse;
			}
			incidentOk = incidentOk && std::ranges::is_sorted(g.incident(cell)) &&
			             static_cast<int>(g.incident(cell).size()) == static_cast<int>(arcs.size());
		}
		edgesOk = edgesOk && g.edgeCount() * 2 == arcCount && g.openCells() == open;
		for (const GridEdge& e : g.edges()) {
			edgesOk = edgesOk && e.a < e.b;
		}
	}
	check(edgesOk, "an edge per move, a < b, weighing the mean of both directions");
	check(incidentOk, "each cell lists its edges by id, one per move");
	Grid grid(3, 2);
	GridGraph straight(grid);
	check(straight.edgeCount() == 11 && straight.edge(0).b == 1 && straight.edge(1).b == 3 &&
	          straight.edge(2).b == 4 && straight.edge(2).weight == DIAGONAL_COST,
	      "3x2 with diagonals: 11 edges in order right, down, down-right, down-left");
	grid.setDiagonal(false);
	check(GridGraph(grid).edgeCount() == 7, "3x2 without diagonals: the 7 straight edges");
}

// Runs an algorithm of the grid tab's family "Graph algorithms on the grid"; checks replay and undo
struct Result {
	GraphTracer tracer;
	bool replayOk = true;
};

Result run(const PathAlgorithm& algorithm, const Grid& grid, const GridGraph& g) {
	Result result{GraphTracer(grid.nodeCount(), g.edgeCount()), true};
	SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
	std::vector<Event> events;
	for (const Event& event : algorithm.run(result.tracer, problem)) {
		events.push_back(event);
	}
	GraphState start = GraphState::initial(grid.nodeCount(), g.edgeCount());
	GraphState state = start;
	for (const Event& event : events) {
		apply(state, event);
		result.replayOk = result.replayOk && event.line < static_cast<int>(algorithm.pseudocode.size());
	}
	result.replayOk = result.replayOk && state == result.tracer.state();
	for (auto it = events.rbegin(); it != events.rend(); ++it) {
		undo(state, *it);
	}
	result.replayOk = result.replayOk && state == start && result.tracer.path().empty();
	return result;
}

// Prim, Kruskal and Boruvka: a minimum spanning forest, one tree per region
void testSpanningTrees() {
	Rng rng(1209);
	for (std::string_view id : {"grid_prim", "grid_kruskal", "grid_boruvka"}) {
		const PathAlgorithm& algorithm = *findGridAlgorithm(id);
		check(algorithm.cellGraph && algorithm.gridOnly, std::format("{}: a cell graph algorithm", id));
		bool weightOk = true;
		bool spanningOk = true;
		bool replayOk = true;
		for (int round = 0; round < 80; round++) {
			Grid grid = randomGrid(rng, round);
			if (round % 7 == 3) {
				generateMaze(grid, ALL_MAZES[static_cast<size_t>(round % 4)],
				             static_cast<std::uint64_t>(round));
			}
			GridGraph g(grid);
			Result r = run(algorithm, grid, g);
			replayOk = replayOk && r.replayOk;
			long long weight = 0;
			int treeEdges = 0;
			Sets sets(grid.nodeCount());
			for (int e = 0; e < g.edgeCount(); e++) {
				if (r.tracer.edgeMarkOf(e) == EdgeMark::Tree) {
					weight += g.edge(e).weight;
					treeEdges++;
					spanningOk = spanningOk && sets.join(g.edge(e).a, g.edge(e).b); // no cycle
				}
			}
			int count = 0;
			std::vector<int> region = regions(grid, count);
			// Spanning per region: the tree edges join exactly the cells of each region
			for (int a = 0; a < grid.nodeCount(); a++) {
				for (int b = a + 1; b < grid.nodeCount() && region[static_cast<size_t>(a)] >= 0; b++) {
					if (region[static_cast<size_t>(b)] >= 0) {
						spanningOk = spanningOk &&
						             (region[static_cast<size_t>(a)] == region[static_cast<size_t>(b)]) ==
						                 (sets.find(a) == sets.find(b));
					}
				}
			}
			spanningOk = spanningOk && treeEdges == g.openCells() - count;
			if (weight != referenceForest(g)) {
				weightOk = false;
				check(false, std::format("{} round {}: weight {} vs Kruskal {}", id, round, weight,
				                         referenceForest(g)));
			}
			const std::string& last = r.tracer.messages().back();
			spanningOk = spanningOk &&
			             (count <= 1 ? last.starts_with("Spanning tree complete")
			                         : last.starts_with(std::format("Spanning forest of {} trees", count)));
		}
		check(weightOk, std::format("{}: weight = a reference Kruskal on the cell graph", id));
		check(spanningOk, std::format("{}: no cycles, one tree spanning each region", id));
		check(replayOk, std::format("{}: lines in the pseudocode, replays and undoes", id));
	}
}

void testComponents() {
	const PathAlgorithm& algorithm = *findGridAlgorithm("grid_components");
	Rng rng(77);
	bool sameOk = true;
	bool replayOk = true;
	for (int round = 0; round < 80; round++) {
		Grid grid = randomGrid(rng, round);
		GridGraph g(grid);
		Result r = run(algorithm, grid, g);
		replayOk = replayOk && r.replayOk;
		int count = 0;
		std::vector<int> region = regions(grid, count);
		// The same partition, and the start's region is component 0
		for (int a = 0; a < grid.nodeCount(); a++) {
			int ga = r.tracer.groupOf(a);
			sameOk = sameOk && (region[static_cast<size_t>(a)] == -1) == (ga == -1);
			for (int b = a + 1; b < grid.nodeCount(); b++) {
				if (ga >= 0 && region[static_cast<size_t>(b)] >= 0) {
					sameOk = sameOk && (region[static_cast<size_t>(a)] == region[static_cast<size_t>(b)]) ==
					                       (ga == r.tracer.groupOf(b));
				}
			}
		}
		sameOk = sameOk && r.tracer.groupOf(grid.start()) == 0 &&
		         r.tracer.messages().back().contains(std::format("form {} component", count));
	}
	check(sameOk, "components: the grid's regions, the start's first");
	check(replayOk, "components: lines in the pseudocode, replays and undoes");
}

// A tracer without the cell graph's edges is refused, not overrun
void testWrongTracer() {
	Grid grid(6, 5);
	SearchProblem problem{grid, &grid, grid.start(), grid.goal()};
	for (std::string_view id : {"grid_prim", "grid_kruskal", "grid_boruvka", "grid_components"}) {
		GraphTracer tracer(grid.nodeCount());
		int events = 0;
		for ([[maybe_unused]] const Event& event : findGridAlgorithm(id)->run(tracer, problem)) {
			events++;
		}
		check(events == 1, std::format("{}: refuses a tracer without edges", id));
	}
}

} // namespace

int main() {
	testCellGraph();
	testSpanningTrees();
	testComponents();
	testWrongTracer();
	return test::report("grid_graph_test");
}
