# Copyright 2021-2026 Abd Errahmane Kiouche
# SPDX-License-Identifier: Apache-2.0
"""Edge-list reading shared by the Python tools.

The format and the cleaning rules are the same as in the C++ tool:
``u v [score]`` per line (whitespace or comma separated), ``#``/``%`` comment
lines, self-loops and repeated edges removed (first occurrence kept), nodes
numbered in order of first appearance.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple


@dataclass
class EdgeList:
    directed: bool
    labels: List[int] = field(default_factory=list)          # dense id -> label
    index: Dict[int, int] = field(default_factory=dict)      # label -> dense id
    edges: List[Tuple[int, int]] = field(default_factory=list)
    scores: List[Optional[float]] = field(default_factory=list)
    self_loops: int = 0
    duplicates: int = 0

    @property
    def num_nodes(self) -> int:
        return len(self.labels)

    @property
    def num_edges(self) -> int:
        return len(self.edges)

    def node(self, label: int) -> int:
        """Dense id of `label`, created if needed."""
        i = self.index.get(label)
        if i is None:
            i = self.index[label] = len(self.labels)
            self.labels.append(label)
        return i


def read_edge_list(path: str, directed: bool = False, base: Optional[EdgeList] = None) -> EdgeList:
    """Reads an edge list. If `base` is given, its node numbering is reused
    (and extended), which makes it easy to compare a graph and its
    sparsification."""
    g = EdgeList(directed=directed)
    if base is not None:
        g.labels = list(base.labels)
        g.index = dict(base.index)
    seen = set()
    with open(path, "r", encoding="utf-8") as f:
        for lineno, line in enumerate(f, 1):
            s = line.strip()
            if not s or s[0] in "#%":
                continue
            parts = s.replace(",", " ").split()
            if len(parts) < 2:
                raise ValueError(f"{path}:{lineno}: expected two node ids")
            try:
                a, b = int(parts[0]), int(parts[1])
                score = float(parts[2]) if len(parts) > 2 else None
            except ValueError as e:
                raise ValueError(f"{path}:{lineno}: {e}") from None
            if a == b:
                g.self_loops += 1
                continue
            u, v = g.node(a), g.node(b)
            key = (u, v) if directed or u < v else (v, u)
            if key in seen:
                g.duplicates += 1
                continue
            seen.add(key)
            g.edges.append((u, v))
            g.scores.append(score)
    return g
