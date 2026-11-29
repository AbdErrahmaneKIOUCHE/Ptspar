// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0
//
// (p, t)-sparsification: Algorithm 1 (ptSpar) of
//   A. E. Kiouche, J. Baste, M. Haddad, H. Seba, A. Bonifati,
//   "Neighborhood-Preserving Graph Sparsification", PVLDB 17(13), 2024.
//
// Given a graph G = (V, E), an integer t >= 1 and proportions p(1..t), a
// (p, t)-sparsification is a subgraph Gs = (V, Es), Es ⊆ E, such that for
// every node u and every 1 <= i <= t, at least p(i)·|N_G(u)| of the direct
// neighbours of u in G are within distance i of u in Gs.

#ifndef PTSPAR_PTSPAR_HPP
#define PTSPAR_PTSPAR_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "graph.hpp"

namespace ptspar {

struct Params {
    int t = 2;                  ///< depth (number of hops)
    std::vector<double> p;      ///< p[i] for 1 <= i <= t; p[0] is unused (0)
    bool directed = false;      ///< for directed graphs N(u) = out-neighbours

    /// Builds parameters from the user values p(1), ..., p(t).
    static Params make(int t, const std::vector<double>& proportions, bool directed);
};

/// Tests the neighbourhood constraints of single nodes. Re-usable scratch
/// memory (time-stamped marks) makes every test cost O(size of the explored
/// t-hop ball) instead of O(|V|).
class ConstraintChecker {
public:
    ConstraintChecker(const Params& params, NodeId num_nodes);

    /// True iff `u` violates a constraint, i.e. there is 1 <= i <= t with
    ///   |N^i_sparse(u) ∩ N_ref(u)| < p(i) · |N_ref(u)|
    /// where N_ref(u) are the direct neighbours of u in `ref` and N^i_sparse
    /// the nodes within distance i of u in `sparse` (lines 8-15 of Alg. 1).
    template <typename RefGraph, typename SparseGraph>
    bool violates(NodeId u, const RefGraph& ref, const SparseGraph& sparse);

private:
    std::uint32_t next_stamp();

    Params params_;
    std::vector<double> suffix_max_;  ///< max_{j >= i} p(j), for early exits
    std::vector<std::uint32_t> visited_;
    std::vector<std::uint32_t> target_;
    std::uint32_t stamp_ = 0;
    std::vector<NodeId> frontier_;
    std::vector<NodeId> next_;
};

/// Incremental state of Algorithm 1: G' (edges processed so far) and Gs.
class Sparsifier {
public:
    Sparsifier(const Params& params, NodeId num_nodes);

    /// Empties G' and Gs (keeps allocated memory).
    void reset();

    /// Processes the next edge of the ordering (lines 3-18 of Algorithm 1):
    /// adds it to G' and keeps it in Gs iff dropping it would violate the
    /// constraints of one of its endpoints. Returns true if it is kept.
    bool process(const Edge& e);

    /// Replays a decision already known (used by simulated annealing to skip
    /// the unchanged prefix of an ordering).
    void replay(const Edge& e, bool keep);

private:
    Params params_;
    Adjacency processed_;  ///< G'
    Adjacency sparse_;     ///< Gs
    ConstraintChecker checker_;
};

/// Runs ptSpar on `graph` processing edges in `order` (a permutation of edge
/// indices). Returns keep[i] = 1 iff edge i belongs to the sparsified graph.
/// `progress`, if set, is called from time to time with the number of edges
/// processed so far.
std::vector<char> run_ptspar(const EdgeList& graph, const Params& params, const std::vector<std::size_t>& order,
                             const std::function<void(std::size_t)>& progress = {});

struct VerifyResult {
    std::size_t violating_nodes = 0;
    bool ok() const { return violating_nodes == 0; }
};

/// Checks that the edges with keep[i] != 0 form a (p, t)-sparsification of
/// `graph` (every node is tested). Runs on `threads` OpenMP threads.
VerifyResult verify(const EdgeList& graph, const std::vector<char>& keep, const Params& params, int threads);

}  // namespace ptspar

#endif  // PTSPAR_PTSPAR_HPP
