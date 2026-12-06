#!/usr/bin/env python3
"""Validate data/bodies.json and print each body's audible tones.

Usage:
    python tools/pipeline/validate_bodies.py [path/to/bodies.json]

Exits non-zero if the file breaks the schema the plugin expects.
"""

import json
import math
import sys
from pathlib import Path

WINDOW_LOW_HZ = 200.0
MEDIA = {"air", "thin_air", "ground", "gas_giant", "vacuum"}
KINDS = {"planet", "dwarf_planet", "moon"}
NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def audible(period_s: float) -> tuple[float, int]:
    f = 1.0 / period_s
    n = max(0, math.ceil(math.log2(WINDOW_LOW_HZ / f)))
    return f * 2**n, n


def note_name(hz: float, a4: float = 440.0) -> str:
    midi = round(69 + 12 * math.log2(hz / a4))
    return f"{NOTE_NAMES[midi % 12]}{midi // 12 - 1}"


def validate(doc: dict) -> list[str]:
    errors = []
    if doc.get("schema_version") != 1:
        errors.append("schema_version must be 1")

    bodies = doc.get("bodies")
    if not isinstance(bodies, list) or not bodies:
        return errors + ["'bodies' must be a non-empty list"]

    ids = set()
    for b in bodies:
        bid = b.get("id", "<missing id>")
        if not b.get("id") or not b.get("name"):
            errors.append(f"{bid}: id and name are required")
        if bid in ids:
            errors.append(f"{bid}: duplicate id")
        ids.add(bid)
        for key in ("rotation_period_s", "orbit_period_s"):
            v = b.get(key)
            if not isinstance(v, (int, float)) or v <= 0:
                errors.append(f"{bid}: {key} must be a positive number")
        if b.get("medium") not in MEDIA:
            errors.append(f"{bid}: medium must be one of {sorted(MEDIA)}")
        if b.get("kind") not in KINDS:
            errors.append(f"{bid}: kind must be one of {sorted(KINDS)}")
        ecc = b.get("eccentricity")
        if ecc is not None and not (0.0 <= ecc < 1.0):
            errors.append(f"{bid}: eccentricity must be in [0, 1)")
        if b.get("kind") == "moon" and not (isinstance(b.get("radius_km"), (int, float)) and b["radius_km"] > 0):
            errors.append(f"{bid}: moons need radius_km > 0")
        if not b.get("approximate", True) and not b.get("sources"):
            errors.append(f"{bid}: verified bodies (approximate=false) need at least one source")

    for b in bodies:
        parent = b.get("parent_id")
        if parent not in (None, "sun") and parent not in ids:
            errors.append(f"{b.get('id')}: parent_id '{parent}' not found")

    for r in doc.get("resonances", []):
        if r.get("a") not in ids or r.get("b") not in ids:
            errors.append(f"resonance {r.get('a')}-{r.get('b')}: unknown body")
        ratio = r.get("ratio")
        if not (isinstance(ratio, list) and len(ratio) == 2 and all(isinstance(x, int) and x > 0 for x in ratio)):
            errors.append(f"resonance {r.get('a')}-{r.get('b')}: ratio must be two positive integers")

    for c in doc.get("resonance_chains", []):
        members, mult = c.get("bodies", []), c.get("period_multiples", [])
        if len(members) != len(mult) or len(members) < 2:
            errors.append(f"resonance chain {c.get('system')}: bodies and period_multiples must match, at least 2")
        for m in members:
            if m not in ids:
                errors.append(f"resonance chain {c.get('system')}: unknown body {m}")
        if not all(isinstance(x, int) and x > 0 for x in mult):
            errors.append(f"resonance chain {c.get('system')}: period_multiples must be positive integers")

    return errors


def moon_systems(doc: dict) -> None:
    by_parent = {}
    for b in doc["bodies"]:
        if b.get("kind") == "moon":
            by_parent.setdefault(b["parent_id"], []).append(b)
    print("\nMoon systems (frequencies relative to the slowest moon, cents from it):")
    for parent, moons in by_parent.items():
        moons.sort(key=lambda m: -m["orbit_period_s"])
        slow = moons[0]["orbit_period_s"]
        parts = [f"{m['name']} {slow / m['orbit_period_s']:.3f} ({1200 * math.log2(slow / m['orbit_period_s']):.0f}c)" for m in moons]
        print(f"  {parent:8s} " + ", ".join(parts))


def main() -> int:
    path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / "data" / "bodies.json"
    doc = json.loads(path.read_text(encoding="utf-8"))

    errors = validate(doc)
    if errors:
        print("bodies.json is INVALID:")
        for e in errors:
            print(f"  - {e}")
        return 1

    print(f"{'Body':<10} {'Spin tone':>10} {'2^n':>5} {'Note':>5}   {'Orbit tone':>10} {'2^n':>5}  approx")
    for b in doc["bodies"]:
        spin_hz, spin_n = audible(b["rotation_period_s"])
        orb_hz, orb_n = audible(b["orbit_period_s"])
        flag = "yes" if b.get("approximate", True) else "no"
        print(f"{b['name']:<10} {spin_hz:>9.1f}  {spin_n:>5} {note_name(spin_hz):>5}   {orb_hz:>9.1f}  {orb_n:>5}  {flag}")
    moon_systems(doc)
    print(f"\nOK: {len(doc['bodies'])} bodies, {len(doc.get('resonances', []))} resonances, "
          f"{len(doc.get('resonance_chains', []))} resonance chains")
    return 0


if __name__ == "__main__":
    sys.exit(main())
