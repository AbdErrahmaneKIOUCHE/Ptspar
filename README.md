# ptSpar

**(p, t)-Spar**sification: neighborhood-preserving sparsification of large graphs.

[![CI](https://github.com/AbdErrahmaneKIOUCHE/Ptspar/actions/workflows/ci.yml/badge.svg)](https://github.com/AbdErrahmaneKIOUCHE/Ptspar/actions/workflows/ci.yml)
[![Paper](https://img.shields.io/badge/PVLDB-10.14778%2F3704965.3704988-blue)](https://doi.org/10.14778/3704965.3704988)

This repository contains the reference implementation of $(p, t)$-sparsification, introduced in

> A. E. Kiouche, J. Baste, M. Haddad, H. Seba, A. Bonifati.
> **Neighborhood-Preserving Graph Sparsification.**
> *Proceedings of the VLDB Endowment (PVLDB)* 17(13), 2024. [10.14778/3704965.3704988](https://doi.org/10.14778/3704965.3704988)
> · open access: [hal-04705442](https://hal.science/hal-04705442)
> · proofs and complexity analysis: [supplementary material](docs/Supplementary_material.pdf)

ptSpar removes edges from a graph while guaranteeing, for **every** node, that a chosen proportion of its
neighbours stays reachable within a few hops. The sparsified graph (the *skeleton*) can replace the original
graph in tasks that rely on local neighbourhoods — reachability and shortest-path queries, node embedding,
node and graph classification — and the user controls the trade-off between size and information loss with
two parameters, $p$ and $t$.

---

## Contents

- [The method](#the-method)
- [Repository layout](#repository-layout)
- [Installation](#installation)
- [Quick start](#quick-start)
- [Command-line reference](#command-line-reference)
- [Exact (ILP) and LP orderings](#exact-ilp-and-lp-orderings)
- [Evaluating a sparsified graph](#evaluating-a-sparsified-graph)
- [Reproducing the experiments of the paper](#reproducing-the-experiments-of-the-paper)
- [Reproducibility guarantees](#reproducibility-guarantees)
- [Changes with respect to the first version](#changes-with-respect-to-the-first-version)
- [Citation](#citation)

---

## The method

### (p, t)-sparsification

Let $G = (V, E)$ be a graph, $t \ge 1$ an integer and $p(1) \le p(2) \le \dots \le p(t)$ proportions in $[0, 1]$.
We write $N_G(u)$ for the neighbours of a node $u$ in $G$ and $N^i_G(u)$ for the nodes at distance at most $i$ from
$u$ in $G$. A **$(p, t)$-sparsification** of $G$ is a subgraph $G_s = (V, E_s)$ with $E_s \subseteq E$ such that

```math
\forall u \in V,\ \forall i \in \{1, \dots, t\} : \qquad \left| N^i_{G_s}(u) \cap N_G(u) \right| \;\ge\; p(i) \cdot \left| N_G(u) \right| ,
```

i.e. for every node $u$ and every $i \le t$, at least a proportion $p(i)$ of the neighbours of $u$ in $G$ are at
distance at most $i$ from $u$ in $G_s$. For example, with $t = 2$ and $p = (0.5, 1)$, every node keeps at least half
of its neighbours as direct neighbours, and all its other neighbours are reachable in two hops. Some consequences:

* if $p(t) = 1$, every edge $uv \in E$ is replaced by a path of length at most $t$ in $G_s$: connectivity and
  reachability are fully preserved and $d_{G_s}(x, y) \le t \cdot d_G(x, y)$ for all nodes $x, y$
  ($G_s$ is a $t$-spanner of $G$);
* $\left\vert E_s \right\vert \ge p(1) \cdot \left\vert E \right\vert$ (handshaking lemma), and smaller values of $p$ give smaller skeletons;
* finding a minimum $(p, t)$-sparsification is NP-hard for $t \ge 2$ (Theorem 1, by reduction from $k$-spanners).

### The ptSpar algorithm (Algorithm 1)

ptSpar processes the edges one by one in a given order $E^\pi$. It maintains $G'$, the graph of the edges processed
so far, and the skeleton $G_s$, both initially without edges. When the edge $uv$ arrives, it is added to $G'$, and
it is **kept** in $G_s$ if and only if, without it, $u$ or $v$ would violate a constraint with respect to $G'$:

```math
\exists\, w \in \{u, v\},\ \exists\, i \in \{1, \dots, t\} : \qquad \left| N^i_{G_s}(w) \cap N_{G'}(w) \right| \;<\; p(i) \cdot \left| N_{G'}(w) \right| ,
```

which is tested with a breadth-first search of depth $t$ in $G_s$ from $u$ and from $v$. The output is always a valid
$(p, t)$-sparsification (Theorem 2), and for every graph there is an edge order for which it is optimal
(Theorem 3): the quality of the result depends on the **edge ordering**.

| Ordering | `--algorithm` | Description | Cost |
|---|---|---|---|
| Random (Alg. 2) | `random` | uniformly random order | $O(\left\vert E \right\vert)$, then ptSpar in $O(\left\vert E \right\vert\, d^t)$ |
| Edge centrality (Alg. 3) | `centrality` | decreasing centrality score $s(e)$ (below) | $O(\left\vert E \right\vert\,(d^t + \log \left\vert E \right\vert))$ |
| Simulated annealing (Alg. 4) | `annealing` | random swaps of edges, keeping the order that gives the smallest skeleton | $N$ runs of ptSpar |
| Exact ILP / LP relaxation (Sec. 4.1) | `score` + [`python/lp_order.py`](python/lp_order.py) | decreasing value of $x_e$ in the integer program (exact) or in its relaxation | exponential / polynomial |

Here $d$ is the average degree. The random order is the fastest and the one used for large graphs in the paper;
the centrality order offers the best quality/time trade-off; simulated annealing and the ILP are for small graphs.
Directed graphs are supported (neighbourhoods are then out-neighbourhoods).

**Edge centrality.** The score of an edge $e = uv$ counts the alternative paths of length at most $t$ that join its
endpoints (Equation 2 of the paper). As implemented, each path is counted through its last intermediate node:

```math
s(uv) \;=\; \left| \{ x \in N^{t-1}_{G - v}(u) \;:\; xv \in E \} \right| \;+\; \left| \{ x \in N^{t-1}_{G - u}(v) \;:\; xu \in E \} \right| ,
```

where $G - v$ is $G$ without the node $v$ (for $t = 1$ the depth $t - 1$ is replaced by 1). For $t = 2$, $s(uv)$ is
twice the number of triangles that contain $uv$.

**Simulated annealing.** Starting from a random order with temperature $T_0$, each of the $N$ iterations swaps
random pairs of positions, runs ptSpar on the new order and accepts it if its skeleton is smaller, or otherwise with
probability $\exp\big((\left\vert E_s^{\mathrm{cur}} \right\vert - \left\vert E_s^{\mathrm{new}} \right\vert)/T\big)$; then $T \leftarrow \alpha T$. The best
order found is returned. Defaults: $T_0 = 10$, $N = 1000$, $\alpha = 0.99$ (as in the paper), two swaps per iteration.

**Typical parameters** (Section 5.2): $t = 2,\ p = (0.5, 1)$ and $t = 3,\ p = (0.5, 0.7, 1)$ give a good trade-off
between sparsification ratio and entropy loss; $t = 2,\ p = (0, 0.5)$ is the setting of the ordering comparison
(Table 3).

## Repository layout

```
src/                    C++17 implementation (no dependency besides the standard library; OpenMP optional)
  ptspar.{hpp,cpp}        Algorithm 1 and the constraint verification
  ordering.{hpp,cpp}      random, edge-centrality and simulated-annealing orderings (Alg. 2-4)
  graph.{hpp,cpp}         edge-list I/O and graph containers
  cli.{hpp,cpp}, main.cpp command-line tool
  rng.hpp                 portable seeded random number generation
python/
  lp_order.py             exact ILP and LP-relaxation orderings (Section 4.1), SciPy/HiGHS
  evaluate.py             sparsification ratio, entropy loss, Tr, shortest paths and reachability
  generate_synthetic.py   seeded random graphs with the sizes of SYNTH1-3
  summarize.py            gathers the JSON reports of an experiment into a CSV table
scripts/
  reproduce_orderings.sh  protocol of Table 3 (edge orderings)
  reproduce_parameters.sh protocol of Tables 4 and 6 (parameters p and t, shortest paths)
examples/karate.txt     Zachary's karate club (34 nodes, 78 edges)
tests/                  CTest suite (C++ and Python tools)
docs/                   supplementary material of the paper
Dockerfile              pinned build and runtime environment
```

## Installation

### Requirements

* A C++17 compiler (tested with GCC 11.4; the CI also uses GCC 13) and CMake ≥ 3.14. OpenMP is optional (parallel
  trials, centrality scores and verification); results are identical with or without it.
* Python ≥ 3.9 with NumPy and SciPy ≥ 1.9 for the scripts of `python/` (versions used for this release are pinned in
  [`requirements.txt`](requirements.txt)).

### Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure   # optional: 23 tests, a few seconds
```

The binary is `build/ptspar`. Add `-DPTSPAR_NATIVE=ON` to optimise for the build machine, `-DPTSPAR_OPENMP=OFF` to
build without OpenMP.

```bash
python3 -m pip install -r requirements.txt   # for the Python tools
```

### Docker

The image pins the operating system (Ubuntu 22.04 by digest), the compiler and the Python packages, builds ptspar
and runs the tests:

```bash
docker build -t ptspar .
docker run --rm -v "$PWD":/data ptspar -i graph.txt -o sparsified.txt -t 2 -p 0.5 1.0
docker run --rm -v "$PWD":/data --entrypoint python3 ptspar /opt/ptspar/python/evaluate.py --original graph.txt --sparsified sparsified.txt
```

## Quick start

```bash
./build/ptspar -i examples/karate.txt -o karate_sparse.txt -t 2 -p 0.5 1.0 --trials 10 --verify --stats karate_stats.json
```

```
[ptspar] ptSpar 2.0.0 (<git revision>): t = 2, p = (0.5, 1), algorithm = random, seed = 42, trials = 10, undirected
[ptspar] loaded examples/karate.txt: 34 nodes, 78 edges (0 self-loops and 0 duplicate edges removed)
[ptspar] trial 0 (seed 11847145784382725549): kept 54 / 78 edges, sparsification ratio 0.307692, ..., constraints verified
...
kept edges (best trial 0): 54
sparsification ratio (best trial): 0.307692
kept edges (mean over 10 trials): 57.5
```

`karate_sparse.txt` contains the 54 edges of the smallest skeleton found, and `karate_stats.json` the parameters,
the seed of every trial, the code revision, sizes and timings. The same command gives the same result on any
machine. Other orderings on the same graph:

```bash
./build/ptspar -i examples/karate.txt -o out.txt -t 2 -p 0.5 1.0 -a centrality      # 55 edges
./build/ptspar -i examples/karate.txt -o out.txt -t 2 -p 0.5 1.0 -a annealing       # 46 edges
python3 python/lp_order.py -i examples/karate.txt -o order.txt -t 2 -p 0.5 1.0 --mode ilp
./build/ptspar -i order.txt -o out.txt -t 2 -p 0.5 1.0 -a score                     # 46 edges (optimum)
python3 python/evaluate.py --original examples/karate.txt --sparsified out.txt --pairs 10000
```

## Command-line reference

```
ptspar --input GRAPH --output SPARSIFIED --depth T --proportions P1 ... PT [options]
```

| Option | Default | Description |
|---|---|---|
| `-i`, `--input FILE` | *required* | edge list (see below) |
| `-o`, `--output FILE` | *required* | sparsified edge list (`--output_file` is accepted) |
| `-t`, `--depth T` | 2 (or the number of proportions) | number of hops $t \ge 1$ |
| `-p`, `--proportions P…` | *required* | $p(1), \dots, p(t) \in [0, 1]$, non-decreasing |
| `-d`, `--directed [BOOL]` | false | directed graph (neighbourhoods are out-neighbourhoods) |
| `-a`, `--algorithm NAME` | `random` | `random`, `centrality` (alias `greedy`), `annealing` (alias `sa`), `score` (alias `lp`) |
| `--sa-iterations N`, `--sa-temperature T0`, `--sa-alpha A`, `--sa-swaps K` | 1000, 10, 0.99, 2 | simulated annealing: $N$, $T_0$, $\alpha$, swaps per iteration |
| `-s`, `--seed S` | 42 | random seed; trial $i$ uses a seed derived from $S$ and $i$ |
| `--trials N` | 1 | independent runs; the smallest skeleton is written (ties: lowest trial) |
| `--threads N` | 1 | OpenMP threads, `0` = all cores. Trials run in parallel when `N > 1` and `--trials > 1` |
| `--verify` | off | check every constraint on the result (exit code 3 if violated) |
| `--stats FILE` | | JSON report: parameters, seeds, per-trial sizes and timings, mean/std, code version |
| `--save-order FILE` | | edge order of the best trial (`u v score`); `-a score` on this file replays it exactly |
| `-q`, `--quiet` / `-v`, `--verbose` | | less / more logging (logs go to stderr) |

**Input format.** One edge per line, `u v` or `u v score`, separated by spaces, tabs or commas; node ids are
non-negative integers (below $2^{64}$, at most $2^{32} - 1$ distinct nodes). Lines starting with `#` or `%` and empty
lines are ignored, as well as columns after the third one. Self-loops and repeated edges (for undirected graphs,
`u v` and `v u` are the same edge) are removed, keeping the first occurrence. The third column is only used by
`--algorithm score`, which processes edges by decreasing score (ties in file order).

**Output format.** The kept edges, `u<TAB>v` with the original ids, in input order — a valid input file.

**Exit codes.** `0` success, `1` error (I/O, invalid file), `2` invalid command line, `3` `--verify` found a
violated constraint.

## Exact (ILP) and LP orderings

[`python/lp_order.py`](python/lp_order.py) solves the integer linear program of Section 4.1 with HiGHS through SciPy.
With $W_{uv}$ the simple paths of length at most $t$ joining the endpoints of an edge $uv$, $W^i_{uv}$ those of length
at most $i$ and $W = \bigcup_{uv \in E} W_{uv}$, there is a binary variable $x_e$ per edge ($x_e = 1$ iff
$e \in E_s$) and $x_w$ per path ($x_w = 1$ iff the path $w$ is used to reach a neighbour):

```math
\begin{aligned}
\min \quad & \sum_{e \in E} x_e \\
\text{s.t.} \quad & \sum_{v \in N(u)} \; \sum_{w \in W^i_{uv}} x_w \;\ge\; p(i) \cdot \left\vert N(u) \right\vert && \forall u \in V,\ \forall i \in \{1, \dots, t\} \\
& \sum_{w \in W_{uv}} x_w \;\le\; 1 && \forall uv \in E \\
& x_w \;\le\; x_e && \forall w \in W,\ \forall e \in w \\
& x_e,\, x_w \in \{0, 1\} && \forall e \in E,\ \forall w \in W
\end{aligned}
```

`--mode ilp` solves it exactly; `--mode lp` solves its linear relaxation ($0 \le x \le 1$). The output lists the
edges by decreasing $x_e$ and is used by ptSpar as an ordering:

```bash
# exact minimum (p, t)-sparsification (small graphs only), and the corresponding ordering
python3 python/lp_order.py -i graph.txt -o order.txt -t 2 -p 0.0 0.5 --mode ilp --sparsified-output exact.txt
# linear relaxation, much faster; edges are ordered by their fractional value
python3 python/lp_order.py -i graph.txt -o order.txt -t 2 -p 0.0 0.5 --mode lp
./build/ptspar -i order.txt -o sparsified.txt -t 2 -p 0.0 0.5 -a score
```

Options: `--time-limit SECONDS`, `--stats FILE` (JSON report), `--verbose` (solver log). The MIP gap is set to 0,
so `--mode ilp` returns a proven optimum unless the time limit is reached (a warning is then printed). Undirected
graphs only.

## Evaluating a sparsified graph

[`python/evaluate.py`](python/evaluate.py) computes the metrics of Section 5: the sparsification ratio (Eq. 1), the
degree entropy of a graph and the entropy loss (Eqs. 3–4), and the trade-off utility of Section 5.2:

```math
S_r = \frac{\left\vert E \right\vert - \left\vert E_s \right\vert}{\left\vert E \right\vert}, \qquad
I(G) = -\sum_{u \in V} \frac{d(u)}{D} \log \frac{d(u)}{D} \quad \text{with } D = \sum_{u \in V} d(u), \qquad
E_{\mathrm{loss}} = \frac{\left| I(G) - I(G_s) \right|}{I(G)}, \qquad
T_r = e^{-E_{\mathrm{loss}} / S_r} .
```

With `--pairs N`, it also draws $N$ random pairs $(x, y)$ connected in $G$ (seeded by `--seed`) and reports, as in
Table 6, the mean relative increase of the shortest-path length $\big(d_{G_s}(x, y) - d_G(x, y)\big) / d_G(x, y)$ over
the pairs still connected in $G_s$, and the failure rate of reachability queries, i.e. the fraction of pairs with
$d_{G_s}(x, y) = \infty$.

```bash
python3 python/evaluate.py --original graph.txt --sparsified sparsified.txt --pairs 10000 --seed 0 --json metrics.json
```

## Reproducing the experiments of the paper

### Datasets

The paper uses 20 public datasets (Table 2). An archive of the preprocessed files was distributed through
[Google Drive](https://drive.google.com/file/d/1mNmB8hG6LtvWn3fwNp-U5GIF0xcztdtL/view?usp=drive_link); the original
sources are:

| Dataset | $\left\vert V \right\vert$ | $\left\vert E \right\vert$ | Source |
|---|---|---|---|
| CA-ASTROPH, CA-HEPTH | 18.8K / 9.9K | 198K / 26K | SNAP: [ca-AstroPh](https://snap.stanford.edu/data/ca-AstroPh.html), [ca-HepTh](https://snap.stanford.edu/data/ca-HepTh.html) |
| LIVEJOURNAL | 4.0M | 34.7M | SNAP: [com-LiveJournal](https://snap.stanford.edu/data/com-LiveJournal.html) |
| FRIENDSTER | 65.6M | 1.8B | SNAP: [com-Friendster](https://snap.stanford.edu/data/com-Friendster.html) |
| TWITTER | 41.6M | 1.4B | LAW: [twitter-2010](https://law.di.unimi.it/webdata/twitter-2010/) |
| GSH-HOST | 68.6M | 1.8B | LAW: [gsh-2015-host](https://law.di.unimi.it/webdata/gsh-2015-host/) |
| CORA, CITESEER, PUBMED | 2.7K / 3.2K / 19.7K | 5.4K / 4.5K / 44.3K | Planetoid citation graphs (e.g. PyTorch Geometric `Planetoid`) |
| FLICKR | 89K | 899K | GraphSAINT (e.g. PyTorch Geometric `Flickr`) |
| BLOG-CATALOG, FLICKR-Large | 10.3K / 80.5K | 334K / 5.9M | Tang & Liu social networks, as used by node2vec |
| COLLAB, ENZYMES, IMDB-BINARY, MSRC-21C, PROTEINS | (many graphs) | | [TUDataset](https://chrsmrrs.github.io/datasets/) graph classification benchmarks |
| SYNTH1, SYNTH2, SYNTH3 | 20 / 50 / 100 | 60 / 350 / 1.4K | 30 random graphs each, see below |

Convert each graph to an edge list (`u v` per line) before running ptSpar. To rerun the synthetic experiments
without the archive, `python3 python/generate_synthetic.py data/` produces 30 seeded random graphs $G(n, m)$ with the
sizes of SYNTH1–3 (not the exact graphs of the paper, but the same protocol).

### Experiments

| Paper | Setting | Command |
|---|---|---|
| Table 3 — edge orderings | $t = 2$, $p = (0, 0.5)$, about 30 runs per ordering, SA with $T_0 = 10$, $N = 1000$, $\alpha = 0.99$ | `scripts/reproduce_orderings.sh -n 30 [-e] GRAPH...` |
| Table 4 — parameters $p$ and $t$ | the 8 configurations of Table 4, random order | `scripts/reproduce_parameters.sh GRAPH...` |
| Fig. 3, Table 6 — shortest paths and reachability | $t = 2$, $p = (0.5, 1)$, 10,000 random pairs | `scripts/reproduce_parameters.sh -P 10000 GRAPH...` (row `t2_p0.5_1.0`) |
| Table 5 — entropy loss | ptSpar column | `python3 python/evaluate.py` on the sparsified graphs |

Each script writes the sparsified graphs and JSON reports to `results/` and prints a CSV summary
(`python/summarize.py`). `-e` adds the exact ILP (`python/lp_order.py`; only practical on the SYNTH graphs: the
paper reports time-outs on all real datasets). `-j N` runs the trials on `N` threads.

Not included in this repository: the baselines (Random Edge, Local Degree, Edge Forest Fire, Algebraic Distance,
L-Spar, Simmelian and Quadrilateral Simmelian backbones, available in [NetworKit](https://networkit.github.io/);
Salient backbone; SparRL), and the downstream learning pipelines of Section 5.5 (graph kernels with an SVM, GAT,
node2vec), which consume the sparsified edge lists produced here.

As a sanity check, here is the ordering protocol (30 runs, seed 42) on one regenerated graph of each of the first
two synthetic sizes ($\left\vert E_s \right\vert$, mean of the runs; exact = ILP optimum). The ranking is the one of Table 3:

| Graph | Random | Centrality | Annealing | Exact |
|---|---|---|---|---|
| `synth1_00` (20 nodes, 60 edges) | 27.6 | 21 | 21.0 | 18 (6 s) |
| `synth2_00` (50 nodes, 350 edges) | 120.0 | 103 | 102.4 | — |

## Reproducibility guarantees

* **Determinism.** For a given input file, parameters and `--seed`, ptspar produces byte-identical outputs on every
  platform and for every number of threads: the random generator is `std::mt19937_64` (whose sequence is fixed by
  the C++ standard) with hand-written bounded sampling and shuffling (the `std::` distributions and `std::shuffle`
  are implementation-defined), the edge order never depends on hash-table iteration, every sort is stable, and each
  trial has its own seed derived from `--seed`. `--save-order` exports the exact processing order, which can be
  replayed with `--algorithm score`.
* **Provenance.** `--version` and the `--stats` report include the version and the git revision the binary was
  built from, the seeds of all trials, the cleaned graph size and all parameters.
* **Pinned environment.** `requirements.txt` pins NumPy/SciPy; the `Dockerfile` pins the base image by digest.
  `generate_synthetic.py` only relies on `random.random()`, whose sequence Python guarantees across versions.
* **Faithfulness to the paper.** For the same edge order, the new implementation keeps exactly the same edges as
  the original code of the paper (checked on 768 configurations: random, scale-free and small-world graphs,
  directed and undirected, $t = 1, \dots, 4$, various $p$), and computes the same centrality scores for $t \le 2$.
  The ILP was checked against brute force on small graphs.
* **Tests.** `ctest` checks the constraints of the outputs of every ordering, determinism across thread counts,
  order replay, input cleaning, error handling, the optimality of the ILP and the evaluation metrics; the GitHub
  Actions workflow runs them with and without OpenMP.

## Changes with respect to the first version

The algorithms are those of the paper; the code was rewritten for correctness, speed and reproducibility.

* **The sparsified graph was never written**: the call writing `--output_file` was commented out. It is now
  written, along with an optional JSON report.
* **Non-reproducible runs**: seeds came from `time(NULL)`, `rand()` was shared by 10 trials running concurrently,
  which also all wrote the same result variable (data race), and edge orders depended on `unordered_map`
  iteration. Runs are now seeded (`--seed`) and deterministic (see above).
* **Build**: the documented command (`g++ -std=c++11 main.cpp …`) could not work (C++17 code, other source files
  and `-fopenmp` missing, missing `<cstdint>` with GCC ≥ 11). The project now uses CMake and has no dependency
  (Boost.Program_options was replaced by a small parser).
* **Proportions**: the old format expected $t + 1$ values, an unused $p(0)$ followed by $p(1), \dots, p(t)$, so
  the documented example `--depth 2 --proportions 0.5 0.5` crashed. `--proportions` now takes $p(1), \dots, p(t)$;
  the old format is still accepted (with a warning).
* **Edge-centrality ordering**: for $t \ge 3$ the BFS was not depth-limited (a level counter was never incremented)
  and explored the whole connected component, which changed the scores and cost $O(\left\vert E \right\vert \cdot \left\vert V \right\vert)$.
  Fixed; the scores are unchanged for $t \le 2$ (all the experiments of Table 3). Ties are now broken by input order.
* **Simulated annealing** ignored `--directed` (edges and checks were always undirected) and evaluated every
  accepted solution twice. Fixed; in addition the ptSpar decisions before the first swapped position are reused.
  $T_0$, $N$, $\alpha$ and the number of swaps are now options (defaults unchanged).
* **Input parsing**: comment or malformed lines produced garbage edges, and a missing score column was read as an
  uninitialised value. The reader now validates every line and reports errors with line numbers.
* **Defaults**: the graph is undirected by default (previously `--directed true`), as in the paper. The constraint
  check, previously always run (and timed), is now optional (`--verify`) and timed separately.
* **Performance**: dense node ids, append-only adjacency arrays and time-stamped marks instead of hash maps and
  sets, early termination of the BFS once the remaining constraints are guaranteed. On a 1M-edge graph ptSpar is
  about 30× faster and uses 5× less memory than the first version, with identical output.
* **LP/ILP script** (`src_pl_order/PL_order.py` → `python/lp_order.py`): command-line arguments instead of
  hard-coded files, $t$ and $p$; HiGHS (SciPy) instead of CyLP/CBC; path variables only for adjacent pairs (the
  original enumerated paths between all pairs of nodes, which does not change the optimum); zero MIP gap.
* Licence files cleaned up (`LICENSE-Apache2.0` was an HTML page; the docopt notice referred to code that is not
  used).

## Citation

```bibtex
@article{kiouche2024neighborhood,
  title   = {Neighborhood-Preserving Graph Sparsification},
  author  = {Kiouche, Abd Errahmane and Baste, Julien and Haddad, Mohammed and Seba, Hamida and Bonifati, Angela},
  journal = {Proceedings of the VLDB Endowment},
  volume  = {17},
  number  = {13},
  year    = {2024},
  doi     = {10.14778/3704965.3704988}
}
```

The source code and data were also published with the paper at
[gitlab.liris.cnrs.fr/coregraphie/ptspar](https://gitlab.liris.cnrs.fr/coregraphie/ptspar).
This work was supported by the Agence Nationale de la Recherche (ANR) under grant ANR-20-CE23-0002.

## License

Apache License 2.0 — see [LICENSE](LICENSE) and [NOTICE](NOTICE).
