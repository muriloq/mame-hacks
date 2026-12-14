#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""Pure beam-search policy: rank routes, retain diversity and propose inputs.

Directions are 16 clockwise sectors starting at up; -1 centers movement.
This module performs no file access and never launches the emulator.
"""


def rank(node):
    """Prefer completed stages, scrolling and fort progress over score and speed.

    This is a heuristic ordering, not a proof of optimal score or shortest play.
    See ALGORITHM.md for units, weights and transition-bonus limitations.
    """
    o = node["obs"]
    score = o["stage"] * 1_000_000_000 + o["progress"] * 10 + o["score"] * 0.002
    if o["fort"]:
        score += 2000 + max(0, 16 - o["remaining"]) * 300
    if o["phase"] > 4 or o["exit"]:
        score += 100_000
    score += o["y"] * 0.3 - node["elapsed"] * 0.004
    score -= max(0, 32 - o["threat"]) * 0.5
    score += 20 * bool(node["air_used"])
    return score


def select(nodes, width):
    """Keep distinct spatial/progress cells first, then fill spare beam slots."""
    ordered = sorted(nodes, key=rank, reverse=True)
    selected, cells = [], set()
    for node in ordered:
        o = node["obs"]
        cell = (
            o["stage"],
            int(o["progress"] // 24),
            int(o["x"] // 20),
            int(o["y"] // 12),
            o["remaining"],
            o["phase"],
        )
        if cell not in cells:
            selected.append(node)
            cells.add(cell)
        if len(selected) == width:
            return selected
    used = {n["id"] for n in selected}
    selected.extend(n for n in ordered if n["id"] not in used)
    return selected[:width]


def candidates(node, stagnant):
    """Propose held inputs; Lua resolves auto aim every emulated frame.

    Stagnation expands the movement/aim menu, while nearby enemy bullets shorten
    its horizon. A cutscene wait ends early when gameplay returns (beam.lua).
    """
    o = node["obs"]
    if o["phase"] > 4 or o["exit"]:
        return [{"move": -1, "aim": "auto", "air": 0, "grenade": 0, "frames": 240}]
    moves = [0, 1, 15, 2, 14, 4, 12, 8, -1]
    if stagnant >= 3:
        moves += [3, 13, 5, 11, 6, 10]
    frames = 24 if o["threat"] < 48 else 60
    air = int(not node["air_used"] and not o["air_active"] and o["grenades"] > 0)
    result = [
        {"move": move, "aim": "auto", "air": air, "grenade": 0, "frames": frames} for move in moves
    ]
    result += [
        {"move": move, "aim": "0", "air": air, "grenade": 0, "frames": frames} for move in (0, -1)
    ]
    if o["fort"] or stagnant >= 3:
        result += [
            {"move": move, "aim": "sweep", "air": air, "grenade": 0, "frames": frames}
            for move in (4, 12, -1)
        ]
    return result
