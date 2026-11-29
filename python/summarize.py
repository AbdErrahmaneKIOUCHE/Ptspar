#!/usr/bin/env python3
# Copyright 2021-2026 Abd Errahmane Kiouche
# SPDX-License-Identifier: Apache-2.0
"""Collects the JSON reports of an experiment directory into one CSV table.

Reads, recursively:
  * ``<name>.stats.json``   written by ``ptspar --stats``
  * ``<name>.metrics.json`` written by ``evaluate.py --json`` (merged into the
                            row of ``<name>.stats.json``)
  * ``<name>.lp.json``      written by ``lp_order.py --stats``
The dataset name is the name of the directory containing the files.

usage: python3 python/summarize.py RESULTS_DIR > summary.csv
"""

from __future__ import annotations

import csv
import json
import os
import sys

COLUMNS = [
    "dataset", "run", "algorithm", "t", "p", "trials", "edges", "kept_edges_mean", "kept_edges_std",
    "best_kept_edges", "sparsification_ratio", "time_mean_s", "feasible", "entropy_loss", "tradeoff_utility",
    "sp_mean_relative_increase", "sp_failure_rate",
]


def rows(root: str):
    for directory, _, files in sorted(os.walk(root)):
        dataset = os.path.basename(directory)
        for name in sorted(files):
            path = os.path.join(directory, name)
            if name.endswith(".stats.json"):
                stem = name[: -len(".stats.json")]
                with open(path, encoding="utf-8") as f:
                    s = json.load(f)
                feasible = [r.get("feasible") for r in s["runs"]]
                row = {
                    "dataset": dataset, "run": stem, "algorithm": s["algorithm"], "t": s["t"],
                    "p": " ".join(str(x) for x in s["p"]), "trials": s["trials"], "edges": s["graph"]["edges"],
                    "kept_edges_mean": s["summary"]["kept_edges_mean"],
                    "kept_edges_std": s["summary"]["kept_edges_std"],
                    "best_kept_edges": s["summary"]["best_kept_edges"],
                    "sparsification_ratio": s["summary"]["sparsification_ratio_mean"],
                    "time_mean_s": s["summary"]["time_mean_s"],
                    "feasible": "" if None in feasible else all(feasible),
                }
                metrics_path = os.path.join(directory, stem + ".metrics.json")
                if os.path.exists(metrics_path):
                    with open(metrics_path, encoding="utf-8") as f:
                        m = json.load(f)
                    row["entropy_loss"] = m["entropy_loss"]
                    row["tradeoff_utility"] = m["tradeoff_utility"]
                    sp = m.get("shortest_paths") or {}
                    row["sp_mean_relative_increase"] = sp.get("mean_relative_increase")
                    row["sp_failure_rate"] = sp.get("failure_rate")
                yield row
            elif name.endswith(".lp.json"):
                with open(path, encoding="utf-8") as f:
                    s = json.load(f)
                kept = s.get("kept_edges", s["objective"])
                yield {
                    "dataset": dataset, "run": name[: -len(".lp.json")],
                    "algorithm": "exact-ilp" if s["mode"] == "ilp" else "lp-relaxation",
                    "t": s["t"], "p": " ".join(str(x) for x in s["p"]), "trials": 1, "edges": s["edges"],
                    "kept_edges_mean": kept, "kept_edges_std": 0.0, "best_kept_edges": kept,
                    "sparsification_ratio": (s["edges"] - kept) / s["edges"] if s["edges"] else 0.0,
                    "time_mean_s": s["build_time_s"] + s["solve_time_s"],
                    "feasible": s["optimal"] if s["mode"] == "ilp" else "",
                }


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 2
    writer = csv.DictWriter(sys.stdout, fieldnames=COLUMNS, extrasaction="ignore")
    writer.writeheader()
    for row in rows(argv[0]):
        writer.writerow(row)
    return 0


if __name__ == "__main__":
    sys.exit(main())
