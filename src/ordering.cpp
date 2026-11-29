// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0

#include "ordering.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <utility>

namespace ptspar {

std::vector<std::size_t> random_order(std::size_t num_edges, Rng& rng) {
    std::vector<std::size_t> order(num_edges);
    std::iota(order.begin(), order.end(), std::size_t{0});
    rng.shuffle(order);
    return order;
}

std::vector<std::uint64_t> centrality_scores(const EdgeList& graph, int t, int threads) {
    const NodeId n = graph.num_nodes();
    const std::size_t m = graph.num_edges();
    const CsrGraph csr(n, graph.edges, graph.directed);
    // The original implementation explores max(t-1, 1) levels (for t = 1 it
    // still looks at direct neighbours, i.e. counts triangles).
    const int depth = std::max(t - 1, 1);
    std::vector<std::uint64_t> scores(m, 0);

#pragma omp parallel num_threads(threads)
    {
        std::vector<std::uint32_t> visited(n, 0);
        std::uint32_t stamp = 0;
        std::vector<NodeId> frontier;
        std::vector<NodeId> next;

        // Number of nodes x reachable from `a` within `depth` hops avoiding
        // `b`, such that x -> b is an edge.
        auto detours = [&](NodeId a, NodeId b) -> std::uint64_t {
            if (++stamp == 0) {
                std::fill(visited.begin(), visited.end(), 0);
                stamp = 1;
            }
            visited[a] = stamp;
            visited[b] = stamp;
            frontier.assign(1, a);
            std::uint64_t count = 0;
            for (int d = 1; d <= depth && !frontier.empty(); ++d) {
                next.clear();
                for (NodeId x : frontier) {
                    for (NodeId y : csr.neighbors(x)) {
                        if (visited[y] == stamp) continue;
                        visited[y] = stamp;
                        next.push_back(y);
                        if (csr.has_arc(y, b)) ++count;
                    }
                }
                frontier.swap(next);
            }
            return count;
        };

#pragma omp for schedule(dynamic, 1024)
        for (std::int64_t i = 0; i < static_cast<std::int64_t>(m); ++i) {
            const Edge& e = graph.edges[static_cast<std::size_t>(i)];
            scores[static_cast<std::size_t>(i)] = detours(e.u, e.v) + detours(e.v, e.u);
        }
    }
    (void)threads;  // unused when compiled without OpenMP
    return scores;
}

AnnealingResult simulated_annealing(const EdgeList& graph, const Params& params, const AnnealingOptions& options,
                                    Rng& rng, const std::function<void(int, std::size_t, std::size_t)>& progress) {
    const std::size_t m = graph.num_edges();
    Sparsifier sparsifier(params, graph.num_nodes());

    // Runs ptSpar on `order`; decisions at positions < `prefix` are copied
    // from `previous` (same edges at the same positions, hence same result).
    // Decisions are stored by position in `out`. Returns |Es|.
    auto evaluate = [&](const std::vector<std::size_t>& order, std::size_t prefix,
                        const std::vector<char>& previous, std::vector<char>& out) {
        sparsifier.reset();
        std::size_t kept = 0;
        for (std::size_t pos = 0; pos < prefix; ++pos) {
            const bool keep = previous[pos] != 0;
            sparsifier.replay(graph.edges[order[pos]], keep);
            out[pos] = keep ? 1 : 0;
            kept += keep ? 1 : 0;
        }
        for (std::size_t pos = prefix; pos < m; ++pos) {
            const bool keep = sparsifier.process(graph.edges[order[pos]]);
            out[pos] = keep ? 1 : 0;
            kept += keep ? 1 : 0;
        }
        return kept;
    };

    AnnealingResult result;
    std::vector<std::size_t> current = random_order(m, rng);
    std::vector<char> current_decisions(m, 0);
    std::vector<char> candidate_decisions(m, 0);
    std::size_t current_cost = evaluate(current, 0, current_decisions, current_decisions);

    std::vector<std::size_t> best = current;
    std::vector<char> best_decisions = current_decisions;
    std::size_t best_cost = current_cost;
    result.initial_kept = current_cost;

    double temperature = options.initial_temperature;
    std::vector<std::pair<std::size_t, std::size_t>> swaps(static_cast<std::size_t>(std::max(options.swaps, 0)));

    for (int it = 0; it < options.iterations && m >= 2; ++it) {
        // Perturbation: swap random pairs of positions.
        std::size_t first_changed = m;
        for (auto& s : swaps) {
            s.first = static_cast<std::size_t>(rng.below(m));
            s.second = static_cast<std::size_t>(rng.below(m));
            if (s.first != s.second) {
                std::swap(current[s.first], current[s.second]);
                first_changed = std::min({first_changed, s.first, s.second});
            }
        }
        const std::size_t cost = evaluate(current, first_changed, current_decisions, candidate_decisions);

        if (cost < best_cost) {
            best_cost = cost;
            best = current;
            best_decisions = candidate_decisions;
            ++result.improvements;
        }

        bool accept = cost < current_cost;
        if (!accept) {
            const double r = rng.uniform01();
            accept = std::exp((static_cast<double>(current_cost) - static_cast<double>(cost)) / temperature) > r;
        }
        if (accept) {
            current_cost = cost;
            current_decisions.swap(candidate_decisions);
            ++result.accepted;
        } else {
            for (auto s = swaps.rbegin(); s != swaps.rend(); ++s) std::swap(current[s->first], current[s->second]);
        }
        temperature *= options.alpha;
        if (progress) progress(it + 1, current_cost, best_cost);
    }

    result.keep.assign(m, 0);
    for (std::size_t pos = 0; pos < m; ++pos) result.keep[best[pos]] = best_decisions[pos];
    result.order = std::move(best);
    result.kept = best_cost;
    return result;
}

}  // namespace ptspar
