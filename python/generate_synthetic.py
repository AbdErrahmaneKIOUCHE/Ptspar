#!/usr/bin/env python3
# Copyright 2021-2026 Abd Errahmane Kiouche
# SPDX-License-Identifier: Apache-2.0
"""Seeded uniform random graphs G(n, m) of the sizes of the SYNTH datasets.

The paper uses three synthetic datasets of 30 graphs each (Table 2):
SYNTH1 (20 nodes, 60 edges), SYNTH2 (50 nodes, 350 edges) and SYNTH3 (100
nodes, 1400 edges). This script regenerates graphs of the same sizes, which
is enough to rerun the edge-ordering protocol of Table 3 (including the exact
ILP). They are *not* the exact graphs of the paper.

The sampling only uses random.Random.random(), whose sequence Python
guarantees across versions for a given seed, so the files are identical on
every platform.

usage: python3 python/generate_synthetic.py OUTDIR [--seed 42] [--count 30]
       -> OUTDIR/synth1/synth1_00.txt ... OUTDIR/synth3/synth3_29.txt
"""

from __future__ import annotations

import argparse
import os
import random
import sys

SIZES = {"synth1": (20, 60), "synth2": (50, 350), "synth3": (100, 1400)}


def gnm(n: int, m: int, rng: random.Random):
    if m > n * (n - 1) // 2:
        raise ValueError("too many edges")
    edges, seen = [], set()
    while len(edges) < m:
        u, v = int(rng.random() * n), int(rng.random() * n)
        if u == v:
            continue
        key = (min(u, v), max(u, v))
        if key not in seen:
            seen.add(key)
            edges.append(key)
    return edges


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("outdir")
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--count", type=int, default=30, help="graphs per dataset (default: 30)")
    args = ap.parse_args(argv)
    for k, (name, (n, m)) in enumerate(SIZES.items()):
        directory = os.path.join(args.outdir, name)
        os.makedirs(directory, exist_ok=True)
        for i in range(args.count):
            rng = random.Random(args.seed * 1000003 + k * 1009 + i)
            path = os.path.join(directory, f"{name}_{i:02d}.txt")
            with open(path, "w", encoding="utf-8") as f:
                f.write(f"# {name} G(n={n}, m={m}) seed={args.seed} index={i}\n")
                f.writelines(f"{u}\t{v}\n" for u, v in gnm(n, m, rng))
        print(f"{directory}: {args.count} graphs with {n} nodes and {m} edges", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
