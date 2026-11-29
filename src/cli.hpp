// Copyright 2021-2026 Abd Errahmane Kiouche
// SPDX-License-Identifier: Apache-2.0
//
// Command-line parsing (dependency-free replacement of Boost.Program_options).

#ifndef PTSPAR_CLI_HPP
#define PTSPAR_CLI_HPP

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "ordering.hpp"

namespace ptspar {

enum class Algorithm { Random, Centrality, Annealing, Score };

/// Canonical (lower-case) name of an algorithm.
const char* algorithm_name(Algorithm a);

struct UsageError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Options {
    std::string input;
    std::string output;
    std::string stats;       ///< JSON report (optional)
    std::string save_order;  ///< processing order of the best trial (optional)
    bool directed = false;
    Algorithm algorithm = Algorithm::Random;
    int t = 2;
    std::vector<double> proportions;  ///< p(1), ..., p(t)
    bool legacy_proportions = false;  ///< t+1 values were given (old format)
    std::uint64_t seed = 42;
    int trials = 1;
    int threads = 1;
    bool verify = false;
    bool quiet = false;
    bool verbose = false;
    bool help = false;
    bool version = false;
    AnnealingOptions annealing;
};

/// Parses the command line. Throws UsageError on invalid input.
Options parse_options(int argc, const char* const* argv);

/// Help text.
std::string usage(const std::string& program);

}  // namespace ptspar

#endif  // PTSPAR_CLI_HPP
