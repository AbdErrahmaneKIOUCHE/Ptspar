// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0

#include "graph.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

namespace ptspar {

namespace {

bool is_separator(char c) { return c == ' ' || c == '\t' || c == ',' || c == '\r'; }

const char* skip_separators(const char* p, const char* end) {
    while (p < end && is_separator(*p)) ++p;
    return p;
}

[[noreturn]] void parse_error(const std::string& path, std::size_t line, const std::string& what) {
    throw std::runtime_error(path + ":" + std::to_string(line) + ": " + what);
}

/// Buffered writer on top of stdio (much faster than iostreams for big graphs).
class Writer {
public:
    explicit Writer(const std::string& path) : path_(path), file_(std::fopen(path.c_str(), "wb")) {
        if (file_ == nullptr) throw std::runtime_error("cannot open '" + path + "' for writing");
        buffer_.resize(1U << 20U);
    }
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    ~Writer() {
        if (file_ != nullptr) std::fclose(file_);
    }

    void number(std::uint64_t value) {
        reserve(32);
        auto res = std::to_chars(buffer_.data() + used_, buffer_.data() + buffer_.size(), value);
        used_ = static_cast<std::size_t>(res.ptr - buffer_.data());
    }

    void number(double value) {  // round-trip precision
        reserve(32);
        const int n = std::snprintf(buffer_.data() + used_, 32, "%.17g", value);
        used_ += static_cast<std::size_t>(n);
    }

    void put(char c) {
        reserve(1);
        buffer_[used_++] = c;
    }

    void close() {
        flush();
        const bool failed = std::fclose(file_) != 0;
        file_ = nullptr;
        if (failed) throw std::runtime_error("error while writing '" + path_ + "'");
    }

private:
    void reserve(std::size_t n) {
        if (used_ + n > buffer_.size()) flush();
    }
    void flush() {
        if (used_ > 0 && std::fwrite(buffer_.data(), 1, used_, file_) != used_)
            throw std::runtime_error("error while writing '" + path_ + "'");
        used_ = 0;
    }

    std::string path_;
    std::FILE* file_;
    std::vector<char> buffer_;
    std::size_t used_ = 0;
};

}  // namespace

EdgeList read_edge_list(const std::string& path, bool directed) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open '" + path + "'");

    EdgeList g;
    g.directed = directed;
    std::unordered_map<std::uint64_t, NodeId> ids;
    std::vector<Edge> raw;
    std::vector<double> raw_scores;

    auto intern = [&](std::uint64_t label) -> NodeId {
        auto it = ids.find(label);
        if (it != ids.end()) return it->second;
        if (g.labels.size() >= std::numeric_limits<NodeId>::max())
            throw std::runtime_error("too many nodes (more than 2^32 - 1)");
        const auto id = static_cast<NodeId>(g.labels.size());
        ids.emplace(label, id);
        g.labels.push_back(label);
        return id;
    };

    std::string line;
    std::size_t lineno = 0;
    while (std::getline(in, line)) {
        ++lineno;
        const char* p = line.data();
        const char* end = p + line.size();
        p = skip_separators(p, end);
        if (p == end || *p == '#' || *p == '%') continue;

        std::uint64_t a = 0;
        std::uint64_t b = 0;
        auto ra = std::from_chars(p, end, a);
        if (ra.ec != std::errc()) parse_error(path, lineno, "expected a non-negative integer node id");
        p = skip_separators(ra.ptr, end);
        auto rb = std::from_chars(p, end, b);
        if (rb.ec != std::errc()) parse_error(path, lineno, "expected two node ids");
        p = skip_separators(rb.ptr, end);

        // Optional score; any further column (e.g. a timestamp) is ignored.
        // (strtod rather than std::from_chars<double>, unavailable in some
        // standard libraries; `line` is null-terminated.)
        double score = std::numeric_limits<double>::quiet_NaN();
        if (p < end) {
            char* score_end = nullptr;
            score = std::strtod(p, &score_end);
            if (score_end == p || (score_end < end && !is_separator(*score_end)))
                parse_error(path, lineno, "invalid edge score (third column)");
        }
        ++g.stats.data_lines;

        if (a == b) {
            ++g.stats.self_loops;
            continue;
        }
        raw.push_back({intern(a), intern(b)});
        raw_scores.push_back(score);
    }
    if (in.bad()) throw std::runtime_error("error while reading '" + path + "'");
    g.stats.lines = lineno;

    // Remove repeated edges, keeping the first occurrence (deterministic and
    // independent of any hash function: sort (key, position) pairs).
    std::vector<std::pair<std::uint64_t, std::size_t>> keys(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        NodeId x = raw[i].u;
        NodeId y = raw[i].v;
        if (!directed && x > y) std::swap(x, y);
        keys[i] = {(static_cast<std::uint64_t>(x) << 32U) | y, i};
    }
    std::sort(keys.begin(), keys.end());
    std::vector<char> duplicate(raw.size(), 0);
    for (std::size_t i = 1; i < keys.size(); ++i)
        if (keys[i].first == keys[i - 1].first) duplicate[keys[i].second] = 1;
    keys.clear();
    keys.shrink_to_fit();

    g.edges.reserve(raw.size());
    g.scores.reserve(raw.size());
    std::size_t kept_scored = 0;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (duplicate[i] != 0) {
            ++g.stats.duplicate_edges;
            continue;
        }
        g.edges.push_back(raw[i]);
        g.scores.push_back(raw_scores[i]);
        if (!std::isnan(raw_scores[i])) ++kept_scored;
    }
    g.has_scores = !g.edges.empty() && kept_scored == g.edges.size();
    return g;
}

void write_edge_list(const std::string& path, const EdgeList& graph, const std::vector<char>& keep) {
    Writer w(path);
    for (std::size_t i = 0; i < graph.edges.size(); ++i) {
        if (keep[i] == 0) continue;
        w.number(graph.labels[graph.edges[i].u]);
        w.put('\t');
        w.number(graph.labels[graph.edges[i].v]);
        w.put('\n');
    }
    w.close();
}

void write_order(const std::string& path, const EdgeList& graph, const std::vector<std::size_t>& order,
                 const std::vector<double>& scores_by_position) {
    Writer w(path);
    for (std::size_t pos = 0; pos < order.size(); ++pos) {
        const Edge& e = graph.edges[order[pos]];
        w.number(graph.labels[e.u]);
        w.put('\t');
        w.number(graph.labels[e.v]);
        w.put('\t');
        w.number(scores_by_position[pos]);
        w.put('\n');
    }
    w.close();
}

CsrGraph::CsrGraph(NodeId n, const std::vector<Edge>& edges, bool directed, const std::vector<char>& keep)
    : offsets_(static_cast<std::size_t>(n) + 1, 0) {
    auto kept = [&](std::size_t i) { return keep.empty() || keep[i] != 0; };
    for (std::size_t i = 0; i < edges.size(); ++i) {
        if (!kept(i)) continue;
        ++offsets_[edges[i].u + 1];
        if (!directed) ++offsets_[edges[i].v + 1];
    }
    for (std::size_t u = 0; u < n; ++u) offsets_[u + 1] += offsets_[u];
    targets_.resize(offsets_[n]);
    std::vector<std::size_t> fill(offsets_.begin(), offsets_.end() - 1);
    for (std::size_t i = 0; i < edges.size(); ++i) {
        if (!kept(i)) continue;
        targets_[fill[edges[i].u]++] = edges[i].v;
        if (!directed) targets_[fill[edges[i].v]++] = edges[i].u;
    }
    for (NodeId u = 0; u < n; ++u)
        std::sort(targets_.begin() + static_cast<std::ptrdiff_t>(offsets_[u]),
                  targets_.begin() + static_cast<std::ptrdiff_t>(offsets_[u + 1]));
}

bool CsrGraph::has_arc(NodeId u, NodeId v) const { return std::binary_search(begin(u), end(u), v); }

}  // namespace ptspar
