// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0

#include "ptspar.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace ptspar {

Params Params::make(int t, const std::vector<double>& proportions, bool directed) {
    if (t < 1) throw std::invalid_argument("the depth t must be >= 1");
    if (proportions.size() != static_cast<std::size_t>(t))
        throw std::invalid_argument("expected " + std::to_string(t) + " proportions p(1)..p(" + std::to_string(t) +
                                    "), got " + std::to_string(proportions.size()));
    for (double x : proportions)
        if (!(x >= 0.0 && x <= 1.0)) throw std::invalid_argument("proportions must be in [0, 1]");
    Params params;
    params.t = t;
    params.p.assign(1, 0.0);
    params.p.insert(params.p.end(), proportions.begin(), proportions.end());
    params.directed = directed;
    return params;
}

// ---------------------------------------------------------------------------
// ConstraintChecker

ConstraintChecker::ConstraintChecker(const Params& params, NodeId num_nodes)
    : params_(params), suffix_max_(static_cast<std::size_t>(params.t) + 2, 0.0), visited_(num_nodes, 0),
      target_(num_nodes, 0) {
    for (int i = params_.t; i >= 1; --i) suffix_max_[i] = std::max(params_.p[i], suffix_max_[i + 1]);
}

std::uint32_t ConstraintChecker::next_stamp() {
    if (++stamp_ == 0) {  // wrap-around: reset the marks
        std::fill(visited_.begin(), visited_.end(), 0);
        std::fill(target_.begin(), target_.end(), 0);
        stamp_ = 1;
    }
    return stamp_;
}

template <typename RefGraph, typename SparseGraph>
bool ConstraintChecker::violates(NodeId u, const RefGraph& ref, const SparseGraph& sparse) {
    const auto& targets = ref.neighbors(u);
    if (targets.size() == 0) return false;
    const double degree = static_cast<double>(targets.size());

    const std::uint32_t stamp = next_stamp();
    for (NodeId w : targets) target_[w] = stamp;
    visited_[u] = stamp;
    frontier_.clear();
    frontier_.push_back(u);

    // Level-synchronous BFS in the sparse graph; `found` counts the reference
    // neighbours of u seen so far, i.e. |N^depth_sparse(u) ∩ N_ref(u)|.
    std::size_t found = 0;
    const int t = params_.t;
    for (int depth = 1; depth <= t; ++depth) {
        next_.clear();
        const bool last = depth == t;
        for (NodeId x : frontier_) {
            for (NodeId y : sparse.neighbors(x)) {
                if (visited_[y] == stamp) continue;
                visited_[y] = stamp;
                if (target_[y] == stamp) ++found;
                if (!last) next_.push_back(y);
            }
        }
        const double f = static_cast<double>(found);
        if (f < degree * params_.p[depth]) return true;
        // Every deeper level i satisfies f_i >= f >= degree * max_{j>depth} p(j).
        if (f >= degree * suffix_max_[depth + 1]) return false;
        // No node left to explore: `found` stays the same at deeper levels and,
        // by the test above, some deeper level is violated.
        if (next_.empty()) return true;
        frontier_.swap(next_);
    }
    return false;
}

template bool ConstraintChecker::violates<Adjacency, Adjacency>(NodeId, const Adjacency&, const Adjacency&);
template bool ConstraintChecker::violates<CsrGraph, CsrGraph>(NodeId, const CsrGraph&, const CsrGraph&);

// ---------------------------------------------------------------------------
// Sparsifier (Algorithm 1)

Sparsifier::Sparsifier(const Params& params, NodeId num_nodes)
    : params_(params), processed_(num_nodes), sparse_(num_nodes), checker_(params, num_nodes) {}

void Sparsifier::reset() {
    processed_.clear();
    sparse_.clear();
}

bool Sparsifier::process(const Edge& e) {
    const bool directed = params_.directed;
    processed_.add_edge(e.u, e.v, directed);  // line 4: E' <- E' ∪ {uv}

    // Only u and v see their neighbourhood change. For directed graphs only
    // the out-neighbourhood of the source changes. The endpoint with the
    // smaller degree in G' is tested first (cheaper, same result).
    NodeId first = e.u;
    NodeId second = e.v;
    if (!directed && processed_.degree(first) > processed_.degree(second)) std::swap(first, second);

    const bool keep = checker_.violates(first, processed_, sparse_) ||
                      (!directed && checker_.violates(second, processed_, sparse_));
    if (keep) sparse_.add_edge(e.u, e.v, directed);  // line 17: Es <- Es ∪ {uv}
    return keep;
}

void Sparsifier::replay(const Edge& e, bool keep) {
    processed_.add_edge(e.u, e.v, params_.directed);
    if (keep) sparse_.add_edge(e.u, e.v, params_.directed);
}

std::vector<char> run_ptspar(const EdgeList& graph, const Params& params, const std::vector<std::size_t>& order,
                             const std::function<void(std::size_t)>& progress) {
    Sparsifier sparsifier(params, graph.num_nodes());
    std::vector<char> keep(graph.num_edges(), 0);
    constexpr std::size_t kReportEvery = std::size_t{1} << 20U;
    for (std::size_t pos = 0; pos < order.size(); ++pos) {
        const std::size_t i = order[pos];
        keep[i] = sparsifier.process(graph.edges[i]) ? 1 : 0;
        if (progress && (pos + 1) % kReportEvery == 0) progress(pos + 1);
    }
    if (progress) progress(order.size());
    return keep;
}

// ---------------------------------------------------------------------------
// Verification

VerifyResult verify(const EdgeList& graph, const std::vector<char>& keep, const Params& params, int threads) {
    const NodeId n = graph.num_nodes();
    const CsrGraph full(n, graph.edges, graph.directed);
    const CsrGraph sparse(n, graph.edges, graph.directed, keep);
    std::size_t violations = 0;
#pragma omp parallel num_threads(threads) reduction(+ : violations)
    {
        ConstraintChecker checker(params, n);
#pragma omp for schedule(dynamic, 1024)
        for (std::int64_t u = 0; u < static_cast<std::int64_t>(n); ++u)
            if (checker.violates(static_cast<NodeId>(u), full, sparse)) ++violations;
    }
    (void)threads;  // unused when compiled without OpenMP
    VerifyResult result;
    result.violating_nodes = violations;
    return result;
}

}  // namespace ptspar
