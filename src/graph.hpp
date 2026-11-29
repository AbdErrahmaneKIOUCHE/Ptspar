// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0
//
// Graph containers and edge-list I/O.

#ifndef PTSPAR_GRAPH_HPP
#define PTSPAR_GRAPH_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ptspar {

/// Dense node identifier (0 .. n-1). Original labels are kept separately.
using NodeId = std::uint32_t;

struct Edge {
    NodeId u;
    NodeId v;
};

/// Statistics collected while reading an edge list.
struct LoadStats {
    std::size_t lines = 0;             ///< number of lines in the file
    std::size_t data_lines = 0;        ///< lines that contain an edge
    std::size_t self_loops = 0;        ///< removed self-loops (u == v)
    std::size_t duplicate_edges = 0;   ///< removed repeated edges
};

/// An input graph given as a list of edges, after cleaning:
///  * node labels are relabelled to dense ids in order of first appearance;
///  * self-loops are removed;
///  * repeated edges are removed (for undirected graphs {u,v} and {v,u} are
///    the same edge); the first occurrence is kept;
///  * the relative order of the remaining edges is the order of the file.
///    This order is the canonical edge order used by every algorithm, so a
///    run only depends on the file content, never on hash-table iteration
///    order.
struct EdgeList {
    bool directed = false;
    std::vector<std::uint64_t> labels;  ///< dense id -> original label
    std::vector<Edge> edges;            ///< cleaned edges, canonical order
    std::vector<double> scores;         ///< optional 3rd column (edge score)
    bool has_scores = false;            ///< every edge line had a score
    LoadStats stats;

    NodeId num_nodes() const { return static_cast<NodeId>(labels.size()); }
    std::size_t num_edges() const { return edges.size(); }
};

/// Reads a whitespace (or comma) separated edge list: `u v [score]` per line.
/// Empty lines and lines starting with '#' or '%' are ignored.
/// Throws std::runtime_error on I/O or parse errors.
EdgeList read_edge_list(const std::string& path, bool directed);

/// Writes the edges `edges[i]` with `keep[i] != 0` as `u<TAB>v` lines using
/// the original node labels, in canonical order.
void write_edge_list(const std::string& path, const EdgeList& graph,
                     const std::vector<char>& keep);

/// Writes edges in the given processing order with a score column, in the
/// format accepted back by `--algorithm score` (u<TAB>v<TAB>score).
void write_order(const std::string& path, const EdgeList& graph,
                 const std::vector<std::size_t>& order,
                 const std::vector<double>& scores_by_position);

/// Append-only adjacency lists (edges are only ever added by ptSpar).
class Adjacency {
public:
    explicit Adjacency(NodeId n = 0) : lists_(n) {}

    /// Removes every edge but keeps the allocated memory.
    void clear() {
        for (auto& l : lists_) l.clear();
    }

    void add_arc(NodeId u, NodeId v) { lists_[u].push_back(v); }

    void add_edge(NodeId u, NodeId v, bool directed) {
        lists_[u].push_back(v);
        if (!directed) lists_[v].push_back(u);
    }

    const std::vector<NodeId>& neighbors(NodeId u) const { return lists_[u]; }
    std::size_t degree(NodeId u) const { return lists_[u].size(); }
    NodeId num_nodes() const { return static_cast<NodeId>(lists_.size()); }

private:
    std::vector<std::vector<NodeId>> lists_;
};

/// Immutable compressed sparse row graph with sorted neighbour lists.
class CsrGraph {
public:
    /// A contiguous range of neighbours (usable in range-for loops).
    struct Range {
        const NodeId* first;
        const NodeId* last;
        const NodeId* begin() const { return first; }
        const NodeId* end() const { return last; }
        std::size_t size() const { return static_cast<std::size_t>(last - first); }
        bool empty() const { return first == last; }
    };

    /// Builds the graph from the edges `edges[i]` with `keep[i] != 0`
    /// (all edges if `keep` is empty).
    CsrGraph(NodeId n, const std::vector<Edge>& edges, bool directed,
             const std::vector<char>& keep = {});

    NodeId num_nodes() const { return static_cast<NodeId>(offsets_.size() - 1); }
    std::size_t degree(NodeId u) const { return offsets_[u + 1] - offsets_[u]; }
    const NodeId* begin(NodeId u) const { return targets_.data() + offsets_[u]; }
    const NodeId* end(NodeId u) const { return targets_.data() + offsets_[u + 1]; }
    Range neighbors(NodeId u) const { return {begin(u), end(u)}; }
    /// O(log deg(u)) arc test.
    bool has_arc(NodeId u, NodeId v) const;

private:
    std::vector<std::size_t> offsets_;
    std::vector<NodeId> targets_;
};

}  // namespace ptspar

#endif  // PTSPAR_GRAPH_HPP
