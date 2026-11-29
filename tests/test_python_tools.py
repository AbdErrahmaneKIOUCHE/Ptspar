# Copyright 2021-2026 Abd Errahmane Kiouche
# SPDX-License-Identifier: Apache-2.0
"""Tests of python/lp_order.py and python/evaluate.py (run by ctest, or with
`python3 -m unittest -v test_python_tools` from this directory)."""

import itertools
import json
import math
import os
import random
import subprocess
import sys
import tempfile
import unittest
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PYTHON_DIR = os.path.join(ROOT, "python")
KARATE = os.path.join(ROOT, "examples", "karate.txt")
PTSPAR = os.environ.get("PTSPAR", os.path.join(ROOT, "build", "ptspar"))


def run_tool(script, *args):
    return subprocess.run([sys.executable, os.path.join(PYTHON_DIR, script), *map(str, args)],
                          check=True, capture_output=True, text=True)


def is_sparsification(n, edges, keep, t, p):
    """Direct check of Definition 1 (undirected graphs)."""
    sparse = [[] for _ in range(n)]
    full = [[] for _ in range(n)]
    for (u, v), k in zip(edges, keep):
        full[u].append(v)
        full[v].append(u)
        if k:
            sparse[u].append(v)
            sparse[v].append(u)
    for u in range(n):
        if not full[u]:
            continue
        dist = {u: 0}
        queue = deque([u])
        while queue:
            x = queue.popleft()
            if dist[x] < t:
                for y in sparse[x]:
                    if y not in dist:
                        dist[y] = dist[x] + 1
                        queue.append(y)
        for i in range(1, t + 1):
            if sum(1 for v in full[u] if dist.get(v, t + 1) <= i) < p[i - 1] * len(full[u]):
                return False
    return True


class LpOrderTest(unittest.TestCase):
    def test_ilp_is_optimal_on_tiny_graphs(self):
        rng = random.Random(2024)
        with tempfile.TemporaryDirectory() as tmp:
            for _ in range(6):
                n = 6
                pairs = list(itertools.combinations(range(n), 2))
                edges = rng.sample(pairs, rng.randint(6, 9))
                t = rng.choice([2, 3])
                p = sorted(rng.choice([0.0, 0.5, 1.0]) for _ in range(t))
                path = os.path.join(tmp, "g.txt")
                with open(path, "w") as f:
                    f.writelines(f"{u} {v}\n" for u, v in edges)
                stats = os.path.join(tmp, "s.json")
                sparsified = os.path.join(tmp, "sp.txt")
                run_tool("lp_order.py", "-i", path, "-o", os.path.join(tmp, "o.txt"), "-t", t, "-p", *p,
                         "--sparsified-output", sparsified, "--stats", stats)
                with open(stats) as f:
                    objective = json.load(f)["objective"]
                best = next(k for k in range(len(edges) + 1)
                            if any(is_sparsification(n, edges, [int(j in s) for j in range(len(edges))], t, p)
                                   for s in itertools.combinations(range(len(edges)), k)))
                self.assertEqual(round(objective), best)
                with open(sparsified) as f:
                    kept = {tuple(sorted(map(int, line.split()))) for line in f if line.strip()}
                keep = [int(tuple(sorted(e)) in kept) for e in edges]
                self.assertEqual(sum(keep), best)
                self.assertTrue(is_sparsification(n, edges, keep, t, p))

    @unittest.skipUnless(os.path.exists(PTSPAR), "ptspar binary not built")
    def test_ilp_order_with_ptspar(self):
        with tempfile.TemporaryDirectory() as tmp:
            order = os.path.join(tmp, "order.txt")
            stats = os.path.join(tmp, "s.json")
            run_tool("lp_order.py", "-i", KARATE, "-o", order, "-t", 2, "-p", 0.5, 1.0, "--stats", stats)
            with open(stats) as f:
                report = json.load(f)
            self.assertTrue(report["optimal"])
            self.assertEqual(report["kept_edges"], 46)
            out = os.path.join(tmp, "sp.txt")
            subprocess.run([PTSPAR, "-i", order, "-o", out, "-a", "score", "-t", "2", "-p", "0.5", "1.0",
                            "--verify", "-q"], check=True)
            with open(out) as f:
                self.assertGreaterEqual(sum(1 for line in f if line.strip()), 46)

    def test_lp_relaxation_runs(self):
        with tempfile.TemporaryDirectory() as tmp:
            order = os.path.join(tmp, "order.txt")
            run_tool("lp_order.py", "-i", KARATE, "-o", order, "-t", 2, "-p", 0.5, 1.0, "--mode", "lp")
            with open(order) as f:
                scores = [float(line.split()[2]) for line in f if line.strip()]
            self.assertEqual(len(scores), 78)
            self.assertEqual(scores, sorted(scores, reverse=True))
            self.assertTrue(all(0.0 <= s <= 1.0 for s in scores))


class EvaluateTest(unittest.TestCase):
    @staticmethod
    def entropy(degrees):
        total = sum(degrees)
        return -sum(d / total * math.log(d / total) for d in degrees if d)

    def test_metrics(self):
        with tempfile.TemporaryDirectory() as tmp:
            original = os.path.join(tmp, "g.txt")
            sparsified = os.path.join(tmp, "s.txt")
            out = os.path.join(tmp, "m.json")
            with open(original, "w") as f:
                f.write("1 2\n2 3\n1 3\n3 4\n")  # triangle with a pendant node
            with open(sparsified, "w") as f:
                f.write("1 2\n3 4\n")  # disconnected
            run_tool("evaluate.py", "--original", original, "--sparsified", sparsified, "--pairs", 200,
                     "--json", out)
            with open(out) as f:
                m = json.load(f)
            self.assertAlmostEqual(m["sparsification_ratio"], 0.5)
            ig, is_ = self.entropy([2, 2, 3, 1]), self.entropy([1, 1, 1, 1])
            self.assertAlmostEqual(m["entropy_loss"], abs(ig - is_) / ig)
            self.assertAlmostEqual(m["tradeoff_utility"], math.exp(-m["entropy_loss"] / 0.5))
            sp = m["shortest_paths"]
            self.assertEqual(sp["pairs"], 200)
            self.assertGreater(sp["failure_rate"], 0.0)
            self.assertEqual(sp["mean_relative_increase"], 0.0)  # remaining pairs keep their distance


if __name__ == "__main__":
    unittest.main()
