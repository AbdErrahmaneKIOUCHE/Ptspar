#!/usr/bin/env bash
# Comparison of the edge orderings (Section 5.1, Table 3 of the paper):
# ptSpar with the random, edge-centrality and simulated-annealing orderings,
# and optionally the exact ILP, with t = 2, p(1) = 0.0, p(2) = 0.5.
#
# usage: scripts/reproduce_orderings.sh [options] GRAPH...
#   -n RUNS     runs of the randomised orderings (random, annealing); default 30
#   -j THREADS  OpenMP threads (runs are executed in parallel); default 1
#   -s SEED     base seed; default 42
#   -e          also solve the exact ILP (python/lp_order.py; small graphs only)
#   -T SECONDS  time limit of the ILP solver; default 10800 (3 hours)
#   -A          skip simulated annealing (slow on large graphs)
#   -C          skip the edge-centrality ordering
#   -V          verify the (p, t) constraints of every result
#   -o DIR      output directory; default results/orderings
#
# Each GRAPH is an edge list; results go to DIR/<graph name>/ and a CSV
# summary is printed at the end (also written to DIR/summary.csv).
# Environment: PTSPAR (path of the binary, default build/ptspar), PYTHON.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PTSPAR="${PTSPAR:-$ROOT/build/ptspar}"
PYTHON="${PYTHON:-python3}"
RUNS=30 THREADS=1 SEED=42 EXACT=0 TIME_LIMIT=10800 ANNEALING=1 CENTRALITY=1 VERIFY="" OUT=results/orderings
T=2
P=(0.0 0.5)

usage() { sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
while getopts "n:j:s:eT:ACVo:h" opt; do
  case "$opt" in
    n) RUNS="$OPTARG" ;; j) THREADS="$OPTARG" ;; s) SEED="$OPTARG" ;; e) EXACT=1 ;;
    T) TIME_LIMIT="$OPTARG" ;; A) ANNEALING=0 ;; C) CENTRALITY=0 ;; V) VERIFY="--verify" ;;
    o) OUT="$OPTARG" ;; h) usage 0 ;; *) usage 2 ;;
  esac
done
shift $((OPTIND - 1))
[ $# -ge 1 ] || usage 2
[ -x "$PTSPAR" ] || { echo "ptspar not found at $PTSPAR; build it first (see README)" >&2; exit 1; }

for graph in "$@"; do
  name="$(basename "${graph%.*}")"
  dir="$OUT/$name"
  mkdir -p "$dir"
  echo "== $name" >&2
  run() {  # algorithm trials
    "$PTSPAR" -i "$graph" -o "$dir/$1.edges" -t "$T" -p "${P[@]}" -a "$1" --trials "$2" \
      --threads "$THREADS" --seed "$SEED" --stats "$dir/$1.stats.json" $VERIFY -q
    echo "   $1 done" >&2
  }
  run random "$RUNS"
  # The centrality ordering is deterministic: a single run is enough.
  if [ "$CENTRALITY" = 1 ]; then run centrality 1; fi
  if [ "$ANNEALING" = 1 ]; then run annealing "$RUNS"; fi
  if [ "$EXACT" = 1 ]; then
    "$PYTHON" "$ROOT/python/lp_order.py" -i "$graph" -o "$dir/exact.order" -t "$T" -p "${P[@]}" --mode ilp \
      --time-limit "$TIME_LIMIT" --sparsified-output "$dir/exact.edges" --stats "$dir/exact.lp.json" \
      || echo "   exact ILP failed on $graph" >&2
  fi
done

"$PYTHON" "$ROOT/python/summarize.py" "$OUT" | tee "$OUT/summary.csv"
