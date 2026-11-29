// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0
//
// ptSpar command-line tool.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#ifdef _OPENMP
#include <omp.h>
#endif

#include "cli.hpp"
#include "graph.hpp"
#include "ordering.hpp"
#include "ptspar.hpp"
#include "rng.hpp"

#ifndef PTSPAR_VERSION
#define PTSPAR_VERSION "unknown"
#endif
#ifndef PTSPAR_GIT_REVISION
#define PTSPAR_GIT_REVISION "unknown"
#endif

namespace {

using namespace ptspar;
using Clock = std::chrono::steady_clock;

double seconds_since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

struct Logger {
    bool quiet = false;
    bool verbose = false;
    template <typename... Args>
    void info(const Args&... args) const {
        if (quiet) return;
        std::ostringstream s;
        s << "[ptspar] ";
        (s << ... << args);
        s << '\n';
        std::cerr << s.str();  // a single write: lines of parallel trials do not interleave
    }
    template <typename... Args>
    void debug(const Args&... args) const {
        if (verbose && !quiet) info(args...);
    }
    template <typename... Args>
    void warn(const Args&... args) const {
        std::ostringstream s;
        s << "[ptspar] warning: ";
        (s << ... << args);
        s << '\n';
        std::cerr << s.str();
    }
};

struct TrialResult {
    int trial = 0;
    std::uint64_t seed = 0;
    std::size_t kept = 0;
    double order_time = 0;     ///< time spent computing the edge ordering
    double ptspar_time = 0;    ///< time spent in Algorithm 1
    double verify_time = 0;
    int feasible = -1;         ///< -1: not verified, 0: infeasible, 1: feasible
    std::size_t violating_nodes = 0;
    std::size_t sa_initial_kept = 0;
    std::size_t sa_accepted = 0;
    std::size_t sa_improvements = 0;
    std::string error;
};

std::string json_string(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    return out + "\"";
}

std::string json_number(double x) {
    if (!std::isfinite(x)) return "null";
    std::ostringstream s;
    s << std::setprecision(17) << x;
    return s.str();
}

double ratio(std::size_t kept, std::size_t total) {
    return total == 0 ? 0.0 : static_cast<double>(total - kept) / static_cast<double>(total);
}

void write_stats(const std::string& path, const Options& o, const Params& params, const EdgeList& g,
                 double load_time, const std::vector<TrialResult>& runs, int best, int threads) {
    std::ofstream f(path);
    if (!f) throw std::runtime_error("cannot open '" + path + "' for writing");
    const std::size_t m = g.num_edges();

    auto mean_std = [&](auto get) {
        double sum = 0;
        double sq = 0;
        for (const auto& r : runs) sum += get(r);
        const double mean = sum / static_cast<double>(runs.size());
        for (const auto& r : runs) sq += (get(r) - mean) * (get(r) - mean);
        const double sd = runs.size() > 1 ? std::sqrt(sq / static_cast<double>(runs.size() - 1)) : 0.0;
        return std::pair<double, double>(mean, sd);
    };

    f << "{\n";
    f << "  \"ptspar_version\": " << json_string(PTSPAR_VERSION) << ",\n";
    f << "  \"git_revision\": " << json_string(PTSPAR_GIT_REVISION) << ",\n";
    f << "  \"input\": " << json_string(o.input) << ",\n";
    f << "  \"output\": " << json_string(o.output) << ",\n";
    f << "  \"directed\": " << (params.directed ? "true" : "false") << ",\n";
    f << "  \"algorithm\": " << json_string(algorithm_name(o.algorithm)) << ",\n";
    f << "  \"t\": " << params.t << ",\n";
    f << "  \"p\": [";
    for (int i = 1; i <= params.t; ++i) f << (i > 1 ? ", " : "") << json_number(params.p[i]);
    f << "],\n";
    f << "  \"seed\": " << o.seed << ",\n";
    f << "  \"trials\": " << o.trials << ",\n";
    f << "  \"threads\": " << threads << ",\n";
    if (o.algorithm == Algorithm::Annealing) {
        f << "  \"annealing\": {\"iterations\": " << o.annealing.iterations
          << ", \"initial_temperature\": " << json_number(o.annealing.initial_temperature)
          << ", \"alpha\": " << json_number(o.annealing.alpha) << ", \"swaps\": " << o.annealing.swaps << "},\n";
    }
    f << "  \"graph\": {\"nodes\": " << g.num_nodes() << ", \"edges\": " << m
      << ", \"self_loops_removed\": " << g.stats.self_loops
      << ", \"duplicate_edges_removed\": " << g.stats.duplicate_edges << "},\n";
    f << "  \"load_time_s\": " << json_number(load_time) << ",\n";
    f << "  \"runs\": [\n";
    for (std::size_t k = 0; k < runs.size(); ++k) {
        const TrialResult& r = runs[k];
        f << "    {\"trial\": " << r.trial << ", \"seed\": " << r.seed << ", \"kept_edges\": " << r.kept
          << ", \"sparsification_ratio\": " << json_number(ratio(r.kept, m))
          << ", \"order_time_s\": " << json_number(r.order_time)
          << ", \"ptspar_time_s\": " << json_number(r.ptspar_time)
          << ", \"time_s\": " << json_number(r.order_time + r.ptspar_time);
        if (o.algorithm == Algorithm::Annealing)
            f << ", \"initial_kept_edges\": " << r.sa_initial_kept << ", \"accepted_moves\": " << r.sa_accepted
              << ", \"improvements\": " << r.sa_improvements;
        if (r.feasible >= 0)
            f << ", \"feasible\": " << (r.feasible == 1 ? "true" : "false")
              << ", \"violating_nodes\": " << r.violating_nodes
              << ", \"verify_time_s\": " << json_number(r.verify_time);
        f << "}" << (k + 1 < runs.size() ? "," : "") << "\n";
    }
    f << "  ],\n";
    const auto kept = mean_std([](const TrialResult& r) { return static_cast<double>(r.kept); });
    const auto time = mean_std([](const TrialResult& r) { return r.order_time + r.ptspar_time; });
    const auto sr = mean_std([&](const TrialResult& r) { return ratio(r.kept, m); });
    f << "  \"best_trial\": " << best << ",\n";
    f << "  \"summary\": {\"kept_edges_mean\": " << json_number(kept.first)
      << ", \"kept_edges_std\": " << json_number(kept.second)
      << ", \"sparsification_ratio_mean\": " << json_number(sr.first)
      << ", \"sparsification_ratio_std\": " << json_number(sr.second)
      << ", \"time_mean_s\": " << json_number(time.first) << ", \"time_std_s\": " << json_number(time.second)
      << ", \"best_kept_edges\": " << runs[static_cast<std::size_t>(best)].kept << "}\n";
    f << "}\n";
    if (!f) throw std::runtime_error("error while writing '" + path + "'");
}

int run(const Options& o) {
    Logger log{o.quiet, o.verbose};

    int threads = o.threads;
#ifdef _OPENMP
    if (threads == 0) threads = omp_get_max_threads();
#else
    if (threads != 1) log.warn("compiled without OpenMP: --threads is ignored");
    threads = 1;
#endif

    if (o.legacy_proportions)
        log.warn("--proportions received t+1 values (old format p(0) p(1) ... p(t)); p(0) is ignored");
    const Params params = Params::make(o.t, o.proportions, o.directed);
    for (int i = 2; i <= params.t; ++i)
        if (params.p[i] < params.p[i - 1])
            log.warn("p is not non-decreasing (p(", i, ") < p(", i - 1, ")); the paper assumes it is");

    {
        std::ostringstream p;
        for (int i = 1; i <= params.t; ++i) p << (i > 1 ? ", " : "") << params.p[i];
        log.info("ptSpar ", PTSPAR_VERSION, " (", PTSPAR_GIT_REVISION, "): t = ", params.t, ", p = (", p.str(),
                 "), algorithm = ", algorithm_name(o.algorithm), ", seed = ", o.seed, ", trials = ", o.trials,
                 ", ", (params.directed ? "directed" : "undirected"));
    }

    // ---- Load
    const auto load_start = Clock::now();
    const EdgeList graph = read_edge_list(o.input, o.directed);
    const double load_time = seconds_since(load_start);
    const std::size_t m = graph.num_edges();
    log.info("loaded ", o.input, ": ", graph.num_nodes(), " nodes, ", m, " edges (", graph.stats.self_loops,
             " self-loops and ", graph.stats.duplicate_edges, " duplicate edges removed) in ", load_time, " s");
    if (o.algorithm == Algorithm::Score && !graph.has_scores)
        throw std::runtime_error("--algorithm score needs a score (third column) on every edge of the input");

    // ---- Trials
    const bool parallel_trials = o.trials > 1 && threads > 1;
    const int inner_threads = parallel_trials ? 1 : threads;
    std::vector<TrialResult> runs(static_cast<std::size_t>(o.trials));
    std::vector<char> best_keep;
    std::vector<std::size_t> best_order;
    std::vector<double> best_order_scores;
    int best = -1;

    auto run_trial = [&](int trial) {
        TrialResult r;
        r.trial = trial;
        r.seed = derive_seed(o.seed, static_cast<std::uint64_t>(trial));
        Rng rng(r.seed);
        std::vector<std::size_t> order;
        std::vector<char> keep;
        std::vector<double> order_scores;  // only filled with --save-order
        const bool want_order = !o.save_order.empty();

        auto progress = [&](std::size_t done) {
            if (!parallel_trials) log.debug("trial ", trial, ": ", done, " / ", m, " edges processed");
        };

        auto start = Clock::now();
        switch (o.algorithm) {
            case Algorithm::Random:
                order = random_order(m, rng);
                break;
            case Algorithm::Centrality: {
                const auto scores = centrality_scores(graph, params.t, inner_threads);
                order = order_by_decreasing(scores);
                if (want_order)
                    for (std::size_t i : order) order_scores.push_back(static_cast<double>(scores[i]));
                break;
            }
            case Algorithm::Score:
                order = order_by_decreasing(graph.scores);
                if (want_order)
                    for (std::size_t i : order) order_scores.push_back(graph.scores[i]);
                break;
            case Algorithm::Annealing: {
                auto sa_progress = [&](int it, std::size_t current, std::size_t best_cost) {
                    if (!parallel_trials && o.verbose && (it % 100 == 0 || it == o.annealing.iterations))
                        log.debug("trial ", trial, ": annealing iteration ", it, ", current |Es| = ", current,
                                  ", best |Es| = ", best_cost);
                };
                AnnealingResult sa = simulated_annealing(graph, params, o.annealing, rng, sa_progress);
                order = std::move(sa.order);
                keep = std::move(sa.keep);
                r.sa_initial_kept = sa.initial_kept;
                r.sa_accepted = sa.accepted;
                r.sa_improvements = sa.improvements;
                break;
            }
        }
        r.order_time = seconds_since(start);

        if (o.algorithm != Algorithm::Annealing) {
            start = Clock::now();
            keep = run_ptspar(graph, params, order, o.verbose ? std::function<void(std::size_t)>(progress)
                                                              : std::function<void(std::size_t)>());
            r.ptspar_time = seconds_since(start);
        }
        if (want_order && order_scores.empty()) {
            // Random / annealing orders: decreasing rank, so that replaying the
            // file with --algorithm score reproduces the same order.
            order_scores.resize(order.size());
            for (std::size_t pos = 0; pos < order.size(); ++pos) order_scores[pos] = static_cast<double>(m - pos);
        }
        r.kept = static_cast<std::size_t>(std::count(keep.begin(), keep.end(), 1));

        if (o.verify) {
            start = Clock::now();
            const VerifyResult v = verify(graph, keep, params, inner_threads);
            r.verify_time = seconds_since(start);
            r.feasible = v.ok() ? 1 : 0;
            r.violating_nodes = v.violating_nodes;
        }

        log.info("trial ", trial, " (seed ", r.seed, "): kept ", r.kept, " / ", m, " edges, sparsification ratio ",
                 ratio(r.kept, m), ", time ", r.order_time + r.ptspar_time, " s",
                 (r.feasible == 1 ? ", constraints verified" : (r.feasible == 0 ? ", CONSTRAINTS VIOLATED" : "")));

#pragma omp critical(ptspar_best)
        {
            runs[static_cast<std::size_t>(trial)] = r;
            const bool better = best < 0 || r.kept < runs[static_cast<std::size_t>(best)].kept ||
                                (r.kept == runs[static_cast<std::size_t>(best)].kept && trial < best);
            if (better) {
                best = trial;
                best_keep.swap(keep);
                best_order.swap(order);
                best_order_scores.swap(order_scores);
            }
        }
    };

    if (parallel_trials) {
        std::vector<std::string> errors(static_cast<std::size_t>(o.trials));
#pragma omp parallel for schedule(dynamic, 1) num_threads(threads)
        for (int trial = 0; trial < o.trials; ++trial) {
            try {
                run_trial(trial);
            } catch (const std::exception& e) {
                errors[static_cast<std::size_t>(trial)] = e.what();
            }
        }
        for (const auto& e : errors)
            if (!e.empty()) throw std::runtime_error(e);
    } else {
        for (int trial = 0; trial < o.trials; ++trial) run_trial(trial);
    }

    // ---- Outputs
    write_edge_list(o.output, graph, best_keep);
    if (!o.save_order.empty()) write_order(o.save_order, graph, best_order, best_order_scores);
    if (!o.stats.empty()) write_stats(o.stats, o, params, graph, load_time, runs, best, threads);

    const TrialResult& b = runs[static_cast<std::size_t>(best)];
    double mean_kept = 0;
    double mean_time = 0;
    for (const auto& r : runs) {
        mean_kept += static_cast<double>(r.kept) / o.trials;
        mean_time += (r.order_time + r.ptspar_time) / o.trials;
    }
    if (!o.quiet) {
        std::cout << "edges: " << m << "\n"
                  << "kept edges (best trial " << best << "): " << b.kept << "\n"
                  << "sparsification ratio (best trial): " << ratio(b.kept, m) << "\n";
        if (o.trials > 1)
            std::cout << "kept edges (mean over " << o.trials << " trials): " << mean_kept << "\n";
        std::cout << "time per trial (mean, s): " << mean_time << "\n"
                  << "output: " << o.output << "\n";
    }

    int infeasible = 0;
    for (const auto& r : runs) infeasible += r.feasible == 0 ? 1 : 0;
    if (infeasible > 0) {
        log.warn(infeasible, " trial(s) produced a graph violating the (p, t) constraints");
        return 3;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const ptspar::Options options = ptspar::parse_options(argc, argv);
        if (options.help) {
            std::cout << ptspar::usage(argv[0]);
            return 0;
        }
        if (options.version) {
            std::cout << "ptspar " << PTSPAR_VERSION << " (" << PTSPAR_GIT_REVISION << ")\n";
            return 0;
        }
        return run(options);
    } catch (const ptspar::UsageError& e) {
        std::cerr << "ptspar: " << e.what() << "\nTry '" << argv[0] << " --help'.\n";
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "ptspar: error: " << e.what() << '\n';
        return 1;
    }
}
