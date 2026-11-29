#!/usr/bin/env bash
# Effect of the parameters p and t (Section 5.2, Table 4 of the paper):
# sparsification ratio Sr, entropy loss Eloss and trade-off Tr = exp(-Eloss/Sr)
# of ptSpar (random ordering) for the eight (t, p) configurations of Table 4.
# With -P, also measures shortest paths / reachability on random pairs
# (Sections 5.3 and 5.5, Table 6 uses t = 2, p = (0.5, 1.0) and 10000 pairs).
#
# usage: scripts/reproduce_parameters.sh [options] GRAPH...
#   -s SEED     seed of ptSpar and of the pair sampling; default 42
#   -P PAIRS    random node pairs for the shortest-path metrics; default 0 (skip)
#   -j THREADS  OpenMP threads; default 1
#   -o DIR      output directory; default results/parameters
#
# Environment: PTSPAR (path of the binary, default build/ptspar), PYTHON.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PTSPAR="${PTSPAR:-$ROOT/build/ptspar}"
PYTHON="${PYTHON:-python3}"
SEED=42 PAIRS=0 THREADS=1 OUT=results/parameters

# t | p(1) ... p(t)
CONFIGS=(
  "2|0.2 1.0" "2|0.5 1.0" "2|0.7 1.0" "2|0.9 1.0"
  "3|0.0 0.2 1.0" "3|0.2 0.5 1.0" "3|0.5 0.7 1.0" "3|0.7 0.9 1.0"
)

usage() { sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
while getopts "s:P:j:o:h" opt; do
  case "$opt" in
    s) SEED="$OPTARG" ;; P) PAIRS="$OPTARG" ;; j) THREADS="$OPTARG" ;; o) OUT="$OPTARG" ;;
    h) usage 0 ;; *) usage 2 ;;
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
  for config in "${CONFIGS[@]}"; do
    t="${config%%|*}"
    read -r -a p <<< "${config#*|}"
    stem="t${t}_p$(IFS=_; echo "${p[*]}")"
    "$PTSPAR" -i "$graph" -o "$dir/$stem.edges" -t "$t" -p "${p[@]}" -a random --seed "$SEED" \
      --threads "$THREADS" --stats "$dir/$stem.stats.json" -q
    "$PYTHON" "$ROOT/python/evaluate.py" --original "$graph" --sparsified "$dir/$stem.edges" \
      --pairs "$PAIRS" --seed "$SEED" --json "$dir/$stem.metrics.json" > /dev/null
    echo "   t=$t p=(${p[*]}) done" >&2
  done
done

"$PYTHON" "$ROOT/python/summarize.py" "$OUT" | tee "$OUT/summary.csv"
