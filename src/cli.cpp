// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0

#include "cli.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <sstream>
#include <string>

namespace ptspar {

const char* algorithm_name(Algorithm a) {
    switch (a) {
        case Algorithm::Random: return "random";
        case Algorithm::Centrality: return "centrality";
        case Algorithm::Annealing: return "annealing";
        case Algorithm::Score: return "score";
    }
    return "?";
}

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool parse_double(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    errno = 0;
    out = std::strtod(s.c_str(), &end);
    return errno == 0 && end == s.c_str() + s.size();
}

double to_double(const std::string& option, const std::string& s) {
    double v = 0;
    if (!parse_double(s, v)) throw UsageError("invalid number '" + s + "' for " + option);
    return v;
}

long long to_int(const std::string& option, const std::string& s) {
    if (s.empty()) throw UsageError("missing integer for " + option);
    char* end = nullptr;
    errno = 0;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    if (errno != 0 || end != s.c_str() + s.size()) throw UsageError("invalid integer '" + s + "' for " + option);
    return v;
}

std::uint64_t to_u64(const std::string& option, const std::string& s) {
    if (s.empty() || s[0] == '-') throw UsageError("invalid seed '" + s + "' for " + option);
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(s.c_str(), &end, 10);
    if (errno != 0 || end != s.c_str() + s.size()) throw UsageError("invalid integer '" + s + "' for " + option);
    return v;
}

bool is_bool_literal(const std::string& s, bool& value) {
    const std::string l = lower(s);
    if (l == "true" || l == "1" || l == "yes" || l == "on") {
        value = true;
        return true;
    }
    if (l == "false" || l == "0" || l == "no" || l == "off") {
        value = false;
        return true;
    }
    return false;
}

Algorithm to_algorithm(const std::string& s) {
    const std::string l = lower(s);
    if (l == "random") return Algorithm::Random;
    if (l == "centrality" || l == "edge-centrality" || l == "greedy") return Algorithm::Centrality;
    if (l == "annealing" || l == "sa" || l == "simulated-annealing") return Algorithm::Annealing;
    if (l == "score" || l == "lp" || l == "ilp" || l == "exact") return Algorithm::Score;
    throw UsageError("unknown algorithm '" + s + "' (expected random, centrality, annealing or score)");
}

// Canonical option names.
std::string canonical(const std::string& name) {
    static const std::pair<const char*, const char*> aliases[] = {
        {"-h", "--help"},          {"-i", "--input"},         {"-o", "--output"},
        {"--output_file", "--output"}, {"--output-file", "--output"}, {"-d", "--directed"},
        {"-a", "--algorithm"},     {"-t", "--depth"},         {"--t", "--depth"},
        {"-p", "--proportions"},   {"--p", "--proportions"},  {"-s", "--seed"},
        {"-q", "--quiet"},         {"-v", "--verbose"},       {"--save_order", "--save-order"},
    };
    for (const auto& a : aliases)
        if (name == a.first) return a.second;
    return name;
}

}  // namespace

Options parse_options(int argc, const char* const* argv) {
    Options o;
    std::vector<std::string> args(argv + 1, argv + argc);
    bool depth_given = false;

    for (std::size_t k = 0; k < args.size(); ++k) {
        std::string token = args[k];
        if (token.size() < 2 || token[0] != '-') throw UsageError("unexpected argument '" + token + "'");

        std::string inline_value;
        bool has_inline = false;
        if (token.rfind("--", 0) == 0) {
            const auto eq = token.find('=');
            if (eq != std::string::npos) {
                inline_value = token.substr(eq + 1);
                token = token.substr(0, eq);
                has_inline = true;
            }
        }
        const std::string name = canonical(token);

        auto value = [&]() -> std::string {
            if (has_inline) return inline_value;
            if (k + 1 >= args.size()) throw UsageError("missing value for " + name);
            return args[++k];
        };

        if (name == "--help") {
            o.help = true;
        } else if (name == "--version") {
            o.version = true;
        } else if (name == "--input") {
            o.input = value();
        } else if (name == "--output") {
            o.output = value();
        } else if (name == "--stats") {
            o.stats = value();
        } else if (name == "--save-order") {
            o.save_order = value();
        } else if (name == "--directed") {
            bool b = true;
            if (has_inline) {
                if (!is_bool_literal(inline_value, b)) throw UsageError("invalid boolean '" + inline_value + "'");
            } else if (k + 1 < args.size() && is_bool_literal(args[k + 1], b)) {
                ++k;
            }
            o.directed = b;
        } else if (name == "--undirected") {
            o.directed = false;
        } else if (name == "--algorithm") {
            o.algorithm = to_algorithm(value());
        } else if (name == "--depth") {
            o.t = static_cast<int>(to_int(name, value()));
            depth_given = true;
        } else if (name == "--proportions") {
            o.proportions.clear();
            if (has_inline) {
                std::stringstream ss(inline_value);
                std::string item;
                while (std::getline(ss, item, ',')) o.proportions.push_back(to_double(name, item));
            }
            double v = 0;
            while (!has_inline && k + 1 < args.size() && parse_double(args[k + 1], v)) {
                o.proportions.push_back(v);
                ++k;
            }
            if (o.proportions.empty()) throw UsageError("missing values for --proportions");
        } else if (name == "--seed") {
            o.seed = to_u64(name, value());
        } else if (name == "--trials") {
            o.trials = static_cast<int>(to_int(name, value()));
        } else if (name == "--threads") {
            o.threads = static_cast<int>(to_int(name, value()));
        } else if (name == "--verify") {
            o.verify = true;
        } else if (name == "--quiet") {
            o.quiet = true;
        } else if (name == "--verbose") {
            o.verbose = true;
        } else if (name == "--sa-iterations") {
            o.annealing.iterations = static_cast<int>(to_int(name, value()));
        } else if (name == "--sa-temperature") {
            o.annealing.initial_temperature = to_double(name, value());
        } else if (name == "--sa-alpha") {
            o.annealing.alpha = to_double(name, value());
        } else if (name == "--sa-swaps") {
            o.annealing.swaps = static_cast<int>(to_int(name, value()));
        } else {
            throw UsageError("unknown option '" + token + "'");
        }
    }

    if (o.help || o.version) return o;
    if (o.input.empty()) throw UsageError("missing required option --input");
    if (o.output.empty()) throw UsageError("missing required option --output");
    if (o.t < 1) throw UsageError("--depth must be >= 1");
    if (o.proportions.empty()) throw UsageError("missing required option --proportions (p(1) ... p(t))");
    if (!depth_given && o.proportions.size() != static_cast<std::size_t>(o.t)) {
        // `--proportions` alone defines t.
        o.t = static_cast<int>(o.proportions.size());
    }
    if (o.proportions.size() == static_cast<std::size_t>(o.t) + 1) {
        // Format of the original implementation: p(0) p(1) ... p(t), where
        // p(0) is a placeholder that is never used.
        o.proportions.erase(o.proportions.begin());
        o.legacy_proportions = true;
    }
    if (o.proportions.size() != static_cast<std::size_t>(o.t))
        throw UsageError("--proportions expects t = " + std::to_string(o.t) + " values p(1) ... p(t)");
    for (double p : o.proportions)
        if (!(p >= 0.0 && p <= 1.0)) throw UsageError("proportions must be in [0, 1]");
    if (o.trials < 1) throw UsageError("--trials must be >= 1");
    if (o.threads < 0) throw UsageError("--threads must be >= 0 (0 = all available cores)");
    if (o.annealing.iterations < 0) throw UsageError("--sa-iterations must be >= 0");
    if (!(o.annealing.initial_temperature > 0.0)) throw UsageError("--sa-temperature must be > 0");
    if (!(o.annealing.alpha > 0.0 && o.annealing.alpha <= 1.0)) throw UsageError("--sa-alpha must be in (0, 1]");
    if (o.annealing.swaps < 1) throw UsageError("--sa-swaps must be >= 1");
    return o;
}

std::string usage(const std::string& program) {
    std::ostringstream s;
    s << "ptSpar - neighborhood-preserving graph sparsification ((p, t)-sparsification)\n"
         "\n"
         "Usage:\n"
         "  "
      << program
      << " --input GRAPH --output SPARSIFIED --depth T --proportions P1 ... PT [options]\n"
         "\n"
         "Keeps a subgraph in which, for every node u and every 1 <= i <= T, at least\n"
         "Pi * deg(u) of the neighbours of u in GRAPH are at distance <= i from u.\n"
         "\n"
         "Input / output:\n"
         "  -i, --input FILE          edge list, one 'u v [score]' per line (ids are non-negative\n"
         "                            integers; '#' and '%' start comment lines)\n"
         "  -o, --output FILE         sparsified edge list (alias: --output_file)\n"
         "  -d, --directed [BOOL]     treat the graph as directed (default: false)\n"
         "      --stats FILE          write a JSON report (parameters, per-trial results, timings)\n"
         "      --save-order FILE     write the edge order of the best trial ('u v score' lines);\n"
         "                            replay it with --algorithm score\n"
         "\n"
         "Sparsification parameters:\n"
         "  -t, --depth T             number of hops t >= 1 (default: 2)\n"
         "  -p, --proportions P...    p(1) ... p(t) in [0, 1], non-decreasing (e.g. -t 2 -p 0.5 1.0).\n"
         "                            The old format with t+1 values (first one ignored) is accepted.\n"
         "\n"
         "Edge ordering (Section 4.2 of the paper):\n"
         "  -a, --algorithm NAME      random      random order (Algorithm 2, default)\n"
         "                            centrality  decreasing edge centrality (Algorithm 3; alias: greedy)\n"
         "                            annealing   simulated annealing (Algorithm 4; alias: sa)\n"
         "                            score       decreasing score read from the 3rd column of the\n"
         "                                        input, e.g. the LP/ILP ordering of\n"
         "                                        python/lp_order.py (alias: lp)\n"
         "      --sa-iterations N     annealing iterations (default: 1000)\n"
         "      --sa-temperature T0   initial temperature (default: 10)\n"
         "      --sa-alpha A          temperature decrease factor (default: 0.99)\n"
         "      --sa-swaps K          random swaps per perturbation (default: 2)\n"
         "\n"
         "Reproducibility / experiments:\n"
         "  -s, --seed S              random seed (default: 42); results are identical across\n"
         "                            platforms and thread counts for a given seed\n"
         "      --trials N            independent runs (trial i uses a seed derived from S and i);\n"
         "                            the smallest sparsified graph is written (default: 1)\n"
         "      --threads N           OpenMP threads (0 = all cores, default: 1). With several\n"
         "                            trials, trials run in parallel; otherwise the centrality\n"
         "                            scores and the verification are parallelised\n"
         "      --verify              check the (p, t) constraints on the result (exit code 3 if\n"
         "                            violated)\n"
         "  -q, --quiet               only print errors\n"
         "  -v, --verbose             print progress\n"
         "  -h, --help                show this help\n"
         "      --version             show the version\n";
    return s.str();
}

}  // namespace ptspar
