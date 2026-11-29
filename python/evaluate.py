#!/usr/bin/env python3
# Copyright 2021-2026 Abd Errahmane Kiouche
# SPDX-License-Identifier: Apache-2.0
"""Quality metrics of a sparsified graph (Section 5 of the paper).

* sparsification ratio      Sr    = (|E| - |Es|) / |E|                       (Eq. 1)
* degree entropy            I(G)  = -sum_u d(u)/D log(d(u)/D), D = sum_u d(u)  (Eq. 3)
* entropy loss              Eloss = |I(G) - I(Gs)| / I(G)                     (Eq. 4)
* trade-off utility         Tr    = exp(-Eloss / Sr)                           (Section 5.2)
* with --pairs N: shortest paths and reachability on N random node pairs
  (Section 5.5): average relative increase of the shortest-path length
  (d_Gs - d_G) / d_G over the pairs still connected in Gs, and failure rate
  (fraction of pairs connected in G but not in Gs).

Pairs are drawn reproducibly from --seed: a source uniformly among the
non-isolated nodes, then a target uniformly among the nodes reachable from
it in G. For directed graphs paths follow the arcs and degrees are in+out
degrees.

Example:
    python3 python/evaluate.py --original g.txt --sparsified gs.txt --pairs 10000 --json metrics.json
"""

from __future__ import annotations

import argparse
import json
import math
import random
import sys
from typing import Optional

import numpy as np
from scipy import sparse
from scipy.sparse.csgraph import shortest_path

from edgelist import EdgeList, read_edge_list


def degree_entropy(num_nodes: int, edges) -> float:
    deg = np.zeros(num_nodes, dtype=np.float64)
    for u, v in edges:
        deg[u] += 1
        deg[v] += 1
    total = deg.sum()
    if total == 0:
        return 0.0
    q = deg[deg > 0] / total
    return float(-(q * np.log(q)).sum())


def adjacency(num_nodes: int, edges, directed: bool):
    if not edges:
        return sparse.csr_matrix((num_nodes, num_nodes))
    e = np.asarray(edges, dtype=np.int64)
    a = sparse.csr_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(num_nodes, num_nodes))
    if not directed:
        a = a + a.T
    a.data[:] = 1.0
    return a


def path_metrics(g: EdgeList, s: EdgeList, num_pairs: int, seed: int):
    n = s.num_nodes  # s reuses (and possibly extends) the numbering of g
    ag = adjacency(n, g.edges, g.directed)
    as_ = adjacency(n, s.edges, g.directed)
    candidates = [u for u in range(g.num_nodes) if ag.indptr[u + 1] > ag.indptr[u]]
    if not candidates or num_pairs <= 0:
        return None
    rng = random.Random(seed)
    batch = max(1, min(256, (1 << 25) // max(n, 1)))
    increases, stretches, failures, pairs = [], [], 0, 0
    attempts = 0
    while pairs < num_pairs:
        sources = [candidates[rng.randrange(len(candidates))] for _ in range(min(batch, num_pairs - pairs))]
        dg = shortest_path(ag, method="D", directed=g.directed, unweighted=True, indices=sources)
        ds = shortest_path(as_, method="D", directed=g.directed, unweighted=True, indices=sources)
        for row, src in enumerate(sources):
            attempts += 1
            reachable = np.flatnonzero(np.isfinite(dg[row]))
            reachable = reachable[reachable != src]
            if len(reachable) == 0:
                continue
            dst = int(reachable[rng.randrange(len(reachable))])
            d0, d1 = dg[row, dst], ds[row, dst]
            pairs += 1
            if math.isinf(d1):
                failures += 1
            else:
                increases.append((d1 - d0) / d0)
                stretches.append(d1 / d0)
        if attempts > 100 * num_pairs:  # only isolated components of size 1
            break
    return {
        "pairs": pairs,
        "seed": seed,
        "mean_relative_increase": float(np.mean(increases)) if increases else None,
        "max_stretch": float(np.max(stretches)) if stretches else None,
        "failure_rate": failures / pairs if pairs else None,
    }


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--original", required=True, help="original edge list")
    ap.add_argument("--sparsified", required=True, help="sparsified edge list")
    ap.add_argument("--directed", action="store_true", help="treat the graphs as directed")
    ap.add_argument("--pairs", type=int, default=0, help="number of random node pairs for the shortest-path "
                    "metrics (the paper uses 10000; default: 0 = skip)")
    ap.add_argument("--seed", type=int, default=0, help="seed for the pair sampling (default: 0)")
    ap.add_argument("--json", help="write the metrics to this JSON file")
    args = ap.parse_args(argv)

    g = read_edge_list(args.original, args.directed)
    s = read_edge_list(args.sparsified, args.directed, base=g)

    canon = (lambda e: e) if args.directed else (lambda e: (min(e), max(e)))
    original_edges = {canon(e) for e in g.edges}
    foreign = sum(1 for e in s.edges if canon(e) not in original_edges)
    if foreign:
        print(f"warning: {foreign} edges of the sparsified graph are not in the original graph", file=sys.stderr)

    m, ms = g.num_edges, s.num_edges
    sr = (m - ms) / m if m else 0.0
    ig = degree_entropy(s.num_nodes, g.edges)
    is_ = degree_entropy(s.num_nodes, s.edges)
    eloss = abs(ig - is_) / ig if ig > 0 else 0.0
    tr: Optional[float] = math.exp(-eloss / sr) if sr > 0 else None

    metrics = {
        "original": args.original,
        "sparsified": args.sparsified,
        "directed": args.directed,
        "nodes": g.num_nodes,
        "edges": m,
        "sparsified_edges": ms,
        "edges_not_in_original": foreign,
        "sparsification_ratio": sr,
        "entropy_original": ig,
        "entropy_sparsified": is_,
        "entropy_loss": eloss,
        "tradeoff_utility": tr,
    }
    if args.pairs > 0:
        metrics["shortest_paths"] = path_metrics(g, s, args.pairs, args.seed)

    print(f"edges                 {m} -> {ms}")
    print(f"sparsification ratio  {100 * sr:.2f}%")
    print(f"entropy loss          {100 * eloss:.2f}%")
    print(f"trade-off Tr          {tr:.3f}" if tr is not None else "trade-off Tr          n/a (Sr = 0)")
    sp = metrics.get("shortest_paths")
    if sp:
        inc = sp["mean_relative_increase"]
        print(f"shortest paths        +{100 * inc:.2f}% on average over {sp['pairs']} pairs" if inc is not None
              else "shortest paths        n/a")
        print(f"reachability failures {100 * sp['failure_rate']:.2f}%")
    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(metrics, f, indent=2)
            f.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
