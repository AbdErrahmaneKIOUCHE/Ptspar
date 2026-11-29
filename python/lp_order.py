#!/usr/bin/env python3
# Copyright 2021-2026 Abd Errahmane Kiouche
# SPDX-License-Identifier: Apache-2.0
"""Exact (ILP) and LP-relaxation edge orderings for ptSpar.

Implements the integer linear program of Section 4.1 of
"Neighborhood-Preserving Graph Sparsification" (PVLDB 17(13), 2024).
For an undirected graph G = (V, E) and a (p, t)-sparsification:

    minimise    sum_{e in E} x_e
    subject to  sum_{v in N(u)} sum_{w in W^i_uv} x_w >= p(i) |N(u)|   for all u in V, 1 <= i <= t
                sum_{w in W_uv} x_w <= 1                                for all uv in E
                x_w <= x_e                                              for all paths w, e in w
                x_e, x_w in {0, 1}

where W_uv are the simple paths of length <= t joining the endpoints of the
edge uv and W^i_uv those of length <= i. ``--mode ilp`` solves it exactly
(x_e = 1 iff e belongs to a minimum (p, t)-sparsification), ``--mode lp``
solves the linear relaxation (0 <= x <= 1).

The output lists every edge with its value x_e, by decreasing x_e (ties in
input order): ``u<TAB>v<TAB>x_e``. Feed it to the C++ tool with
``ptspar --algorithm score``. With ``--sparsified-output`` the edges with
x_e = 1 of the ILP solution (the exact sparsifier) are written as well.

Compared with the original script (src_pl_order/PL_order.py): the model is
the same, but only paths between adjacent nodes get a variable (paths between
non-adjacent nodes appear in no objective or covering constraint, so they do
not change the optimum), rows with p(i) = 0 are dropped (always satisfied),
the solver is HiGHS (through SciPy, no CBC/CyLP needed) with a zero MIP gap,
and the input file, t and p are command-line arguments.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from typing import List

import numpy as np
import scipy
from scipy import sparse
from scipy.optimize import Bounds, LinearConstraint, milp

from edgelist import read_edge_list


def enumerate_paths(num_nodes: int, edges, t: int):
    """For every edge j = (u, v), the simple paths of length <= t from u to v,
    each given as a list of edge indices. Deterministic order."""
    adj: List[List[int]] = [[] for _ in range(num_nodes)]
    eid = {}
    for j, (u, v) in enumerate(edges):
        adj[u].append(v)
        adj[v].append(u)
        eid[(u, v) if u < v else (v, u)] = j
    for lst in adj:
        lst.sort()

    def paths_between(src: int, dst: int):
        found = []
        on_path = {src}
        path: List[int] = []

        def dfs(x: int) -> None:
            for y in adj[x]:
                if y in on_path:
                    continue
                e = eid[(x, y) if x < y else (y, x)]
                if y == dst:
                    found.append(path + [e])
                elif len(path) + 1 < t:
                    on_path.add(y)
                    path.append(e)
                    dfs(y)
                    path.pop()
                    on_path.discard(y)

        dfs(src)
        return found

    return [paths_between(u, v) for (u, v) in edges]


def build_model(num_nodes: int, edges, t: int, p: List[float]):
    m = len(edges)
    paths_of_edge = enumerate_paths(num_nodes, edges, t)

    # Path variables are numbered after the m edge variables.
    path_edges: List[List[int]] = []
    path_owner: List[int] = []      # index of the edge uv joined by the path
    for j, plist in enumerate(paths_of_edge):
        for w in plist:
            path_edges.append(w)
            path_owner.append(j)
    num_paths = len(path_edges)
    num_vars = m + num_paths

    rows, cols, vals, lb, ub = [], [], [], [], []
    r = 0
    # x_w - x_e <= 0 for every edge e of every path w.
    for k, w in enumerate(path_edges):
        for e in w:
            rows += [r, r]
            cols += [m + k, e]
            vals += [1.0, -1.0]
            lb.append(-np.inf)
            ub.append(0.0)
            r += 1
    # At most one path per adjacent pair.
    first_path = 0
    for j, plist in enumerate(paths_of_edge):
        for k in range(first_path, first_path + len(plist)):
            rows.append(r)
            cols.append(m + k)
            vals.append(1.0)
        lb.append(-np.inf)
        ub.append(1.0)
        first_path += len(plist)
        r += 1
    # Neighbourhood constraints: for each node u and depth i,
    # sum over neighbours v and paths of length <= i >= p(i) deg(u).
    degree = [0] * num_nodes
    incident: List[List[int]] = [[] for _ in range(num_nodes)]  # paths "seen" by each node
    for k, j in enumerate(path_owner):
        u, v = edges[j]
        incident[u].append(k)
        incident[v].append(k)
    for (u, v) in edges:
        degree[u] += 1
        degree[v] += 1
    for u in range(num_nodes):
        if degree[u] == 0:
            continue
        for i in range(1, t + 1):
            if p[i - 1] <= 0.0:
                continue  # always satisfied
            for k in incident[u]:
                if len(path_edges[k]) <= i:
                    rows.append(r)
                    cols.append(m + k)
                    vals.append(1.0)
            lb.append(p[i - 1] * degree[u])
            ub.append(np.inf)
            r += 1

    A = sparse.csr_matrix((np.asarray(vals), (np.asarray(rows), np.asarray(cols))), shape=(r, num_vars))
    c = np.concatenate([np.ones(m), np.zeros(num_paths)])
    return c, A, np.asarray(lb), np.asarray(ub), num_paths


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-i", "--input", required=True, help="undirected edge list (u v per line)")
    ap.add_argument("-o", "--output", required=True, help="edge ordering 'u v x_e', by decreasing x_e")
    ap.add_argument("-t", "--depth", type=int, required=True, help="number of hops t >= 1")
    ap.add_argument("-p", "--proportions", type=float, nargs="+", required=True, help="p(1) ... p(t) in [0, 1]")
    ap.add_argument("--mode", choices=["ilp", "lp"], default="ilp",
                    help="ilp: exact integer program (default); lp: linear relaxation")
    ap.add_argument("--time-limit", type=float, default=None, help="solver time limit in seconds")
    ap.add_argument("--sparsified-output", help="(ilp) write the edges with x_e = 1, i.e. the optimal sparsifier")
    ap.add_argument("--stats", help="write a JSON report")
    ap.add_argument("--verbose", action="store_true", help="show the solver log")
    args = ap.parse_args(argv)

    t, p = args.depth, list(args.proportions)
    if t < 1:
        ap.error("--depth must be >= 1")
    if len(p) == t + 1:  # old format p(0) p(1) ... p(t)
        print("warning: t+1 proportions given, p(0) is ignored", file=sys.stderr)
        p = p[1:]
    if len(p) != t:
        ap.error(f"--proportions expects {t} values p(1) ... p(t)")
    if any(not (0.0 <= x <= 1.0) for x in p):
        ap.error("proportions must be in [0, 1]")
    if args.sparsified_output and args.mode != "ilp":
        ap.error("--sparsified-output requires --mode ilp")

    g = read_edge_list(args.input, directed=False)
    m = g.num_edges
    print(f"[lp_order] {args.input}: {g.num_nodes} nodes, {m} edges "
          f"({g.self_loops} self-loops, {g.duplicates} duplicates removed)", file=sys.stderr)

    start = time.perf_counter()
    c, A, lb, ub, num_paths = build_model(g.num_nodes, g.edges, t, p)
    build_time = time.perf_counter() - start
    print(f"[lp_order] model: {A.shape[1]} variables ({m} edges + {num_paths} paths), {A.shape[0]} constraints, "
          f"built in {build_time:.3f} s", file=sys.stderr)

    integrality = np.ones(A.shape[1]) if args.mode == "ilp" else np.zeros(A.shape[1])
    options = {"disp": args.verbose, "presolve": True}
    if args.mode == "ilp":
        options["mip_rel_gap"] = 0.0
    if args.time_limit is not None:
        options["time_limit"] = args.time_limit
    start = time.perf_counter()
    res = milp(c, constraints=LinearConstraint(A, lb, ub), integrality=integrality, bounds=Bounds(0.0, 1.0),
               options=options)
    solve_time = time.perf_counter() - start
    if res.x is None:
        print(f"[lp_order] error: no solution ({res.message})", file=sys.stderr)
        return 1
    optimal = res.status == 0
    if not optimal:
        print(f"[lp_order] warning: solver stopped before optimality ({res.message}); "
              f"the ordering uses the best solution found", file=sys.stderr)

    x = np.clip(res.x[:m], 0.0, 1.0)
    if args.mode == "ilp":
        x = np.where(x > 0.5, 1.0, 0.0)
    order = sorted(range(m), key=lambda j: -x[j])  # stable: ties keep input order
    with open(args.output, "w", encoding="utf-8") as f:
        for j in order:
            u, v = g.edges[j]
            f.write(f"{g.labels[u]}\t{g.labels[v]}\t{float(x[j])!r}\n")
    if args.sparsified_output:
        with open(args.sparsified_output, "w", encoding="utf-8") as f:
            for j in range(m):
                if x[j] == 1.0:
                    u, v = g.edges[j]
                    f.write(f"{g.labels[u]}\t{g.labels[v]}\n")

    objective = float(res.fun)
    print(f"[lp_order] {args.mode} {'optimal' if optimal else 'non-optimal'} objective = {objective:.6g} "
          f"(solved in {solve_time:.3f} s)", file=sys.stderr)
    if args.mode == "ilp":
        kept = int(x.sum())
        print(f"[lp_order] exact sparsifier: {kept} / {m} edges, sparsification ratio "
              f"{(m - kept) / m if m else 0.0:.6f}", file=sys.stderr)
    if args.stats:
        report = {
            "input": args.input, "mode": args.mode, "t": t, "p": p,
            "nodes": g.num_nodes, "edges": m, "path_variables": num_paths,
            "constraints": int(A.shape[0]), "status": int(res.status), "optimal": optimal,
            "message": str(res.message), "objective": objective,
            "build_time_s": build_time, "solve_time_s": solve_time,
            "scipy_version": scipy.__version__, "numpy_version": np.__version__,
        }
        if args.mode == "ilp":
            report["kept_edges"] = int(x.sum())
        with open(args.stats, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=2)
            f.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
