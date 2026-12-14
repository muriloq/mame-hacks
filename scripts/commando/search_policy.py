#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""Pure beam-search policy: rank routes, retain diversity and propose inputs.

Directions are 16 clockwise sectors starting at up; -1 centers movement.
This module performs no file access and never launches the emulator.
"""

import math

COUNTERS = (
    "grenades_collected",
    "pickups_collected",
    "officers_killed",
    "structures_destroyed",
    "structure_hits",
    "air_calls",
    "air_overstock_calls",
)


def extend_node(parent, observation, identifier):
    """Accumulate confirmed events along one route; old checkpoints default to zero."""
    previous = parent.get("objectives", {})
    objectives = {key: previous.get(key, 0) + observation.get(key, 0) for key in COUNTERS}
    stages = set(previous.get("air_end_stages", []))
    if observation.get("air_fort_stage", -1) >= 0:
        stages.add(observation["air_fort_stage"])
    objectives["air_end_stages"] = sorted(stages)
    return {
        "id": identifier,
        "obs": observation,
        "path": parent["path"] + [identifier],
        "elapsed": parent["elapsed"] + observation["frames"],
        "air_used": parent["air_used"] or observation["air_used"],
        "objectives": objectives,
    }


def sector(dx, dy):
    """Game Y increases upward; map a target vector onto clockwise 16-way movement."""
    return math.floor(math.atan2(dx, dy) * 16 / (2 * math.pi) + 0.5) % 16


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
    objectives = node.get("objectives", {})
    score += objectives.get("grenades_collected", 0) * 900
    score += objectives.get("pickups_collected", 0) * 1000
    score += objectives.get("officers_killed", 0) * 2500
    score += objectives.get("structures_destroyed", 0) * 5000
    score += objectives.get("structure_hits", 0) * 400
    score += len(objectives.get("air_end_stages", [])) * 2500
    score += objectives.get("air_overstock_calls", 0) * 500
    # Approach rewards bridge the gap to a delayed pickup/kill reward.
    if o.get("pickup_distance") is not None:
        score += max(0, 160 - o["pickup_distance"]) * 12
    if o.get("officer_distance") is not None:
        score += max(0, 160 - o["officer_distance"]) * 3
    if o.get("structure_distance") is not None and o.get("grenades", 0) > 0:
        score += max(0, 144 - o["structure_distance"]) * 4
    score += min(o.get("grenades", 0), 16) * 20
    return score


def select(nodes, width, explore=False):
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
            break
    used = {n["id"] for n in selected}
    selected.extend(n for n in ordered if n["id"] not in used)
    selected = selected[:width]
    if explore and width >= 2:
        # Crossing a trench can require a sideways detour whose intermediate
        # reward is worse than remaining close to an emplacement. Keep lanes
        # on both sides until forward scrolling resumes.
        stage = max(n["obs"]["stage"] for n in nodes)
        progress = max(n["obs"]["progress"] for n in nodes if n["obs"]["stage"] == stage)
        eligible = [
            n for n in nodes if n["obs"]["stage"] == stage and n["obs"]["progress"] >= progress - 96
        ]
        extremes = [
            min(eligible, key=lambda n: n["obs"]["x"]),
            max(eligible, key=lambda n: n["obs"]["x"]),
        ]
        reserve = {n["id"] for n in extremes}
        selected = [n for n in selected if n["id"] not in reserve][: width - len(reserve)]
        selected += list({n["id"]: n for n in extremes}.values())
    return selected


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
    end_stages = node.get("objectives", {}).get("air_end_stages", [])
    needs_end_support = bool(o["fort"]) and o["stage"] not in end_stages
    air = int(
        not o["air_active"] and o["grenades"] > 0 and (o["grenades"] > 16 or needs_end_support)
    )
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
    if stagnant >= 6:
        result += [
            {"move": move, "aim": "auto", "air": air, "grenade": 0, "frames": 120}
            for move in (4, 12)
        ]
    if o.get("pickup_distance") is not None:
        toward = sector(o["pickup_dx"], o["pickup_dy"])
        for move in (toward, (toward - 1) % 16, (toward + 1) % 16):
            result.append(
                {"move": move, "aim": "auto", "air": air, "grenade": 0, "frames": min(frames, 24)}
            )
    if o.get("officer_distance") is not None:
        for move in (0, -1):
            result.append(
                {"move": move, "aim": "officer", "air": air, "grenade": 0, "frames": frames}
            )
    if o.get("structure_distance") is not None and o["grenades"] > 0:
        toward = sector(o["structure_dx"], o["structure_dy"])
        # Grenades use native movement-facing, so include a steering approach
        # before throwing; the right stick independently targets the structure.
        result.append(
            {
                "move": toward,
                "aim": "structure",
                "air": air,
                "grenade": 0,
                "frames": min(frames, 24),
            }
        )
        if 28 <= o["structure_distance"] <= 112:
            for move in (toward, -1):
                result.append(
                    {"move": move, "aim": "structure", "air": 0, "grenade": 1, "frames": frames}
                )
    # Keep the expansion deterministic without evaluating duplicate macros.
    unique = {tuple(action.items()): action for action in result}
    return list(unique.values())
