// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0
//
// Edge orderings for ptSpar (Section 4.2 of the paper). The size of the
// sparsified graph depends on the order in which edges are processed; there
// always exists an order that yields an optimal sparsification (Theorem 3).

#ifndef PTSPAR_ORDERING_HPP
#define PTSPAR_ORDERING_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <numeric>
#include <vector>

#include "graph.hpp"
#include "ptspar.hpp"
#include "rng.hpp"

namespace ptspar {

/// Algorithm 2: uniformly random permutation of the edge indices.
std::vector<std::size_t> random_order(std::size_t num_edges, Rng& rng);

/// Edge centrality score of Algorithm 3. For an edge e = uv:
///   s(e) = #{x : x reachable from u in <= max(t-1, 1) hops without visiting v, and x -> v is an edge}
///        + #{x : x reachable from v in <= max(t-1, 1) hops without visiting u, and x -> u is an edge}
/// i.e. the number of alternative paths of length <= t joining the two
/// endpoints (each counted through its last intermediate node). For t = 2 it
/// is twice the number of triangles containing e. Computed on `threads`
/// OpenMP threads; the result does not depend on the number of threads.
std::vector<std::uint64_t> centrality_scores(const EdgeList& graph, int t, int threads);

/// Edge indices sorted by decreasing score; ties keep the canonical (input)
/// order, so the result is deterministic.
template <typename Score>
std::vector<std::size_t> order_by_decreasing(const std::vector<Score>& scores) {
    std::vector<std::size_t> order(scores.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) { return scores[a] > scores[b]; });
    return order;
}

/// Parameters of the simulated annealing ordering (Algorithm 4). The
/// defaults are those used in the paper (T0 = 10, N = 1000, alpha = 0.99) and
/// in the original implementation (two random swaps per perturbation).
struct AnnealingOptions {
    int iterations = 1000;
    double initial_temperature = 10.0;
    double alpha = 0.99;
    int swaps = 2;
};

struct AnnealingResult {
    std::vector<std::size_t> order;  ///< best ordering found
    std::vector<char> keep;          ///< ptSpar output for that ordering
    std::size_t kept = 0;            ///< |Es| of the best ordering
    std::size_t initial_kept = 0;    ///< |Es| of the initial random ordering
    std::size_t accepted = 0;        ///< number of accepted moves
    std::size_t improvements = 0;    ///< number of times the best was improved
};

/// Algorithm 4: simulated annealing over edge orderings, starting from a
/// random ordering. Neighbour orderings are obtained by swapping random
/// pairs of positions; ptSpar decisions before the first modified position
/// are reused (they cannot change), which saves part of each evaluation.
/// `progress`, if set, is called after each iteration with
/// (iteration, current |Es|, best |Es|).
AnnealingResult simulated_annealing(const EdgeList& graph, const Params& params, const AnnealingOptions& options,
                                    Rng& rng,
                                    const std::function<void(int, std::size_t, std::size_t)>& progress = {});

}  // namespace ptspar

#endif  // PTSPAR_ORDERING_HPP
