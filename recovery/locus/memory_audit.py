#!/usr/bin/env python3
"""Read-only Stage 9L native memory audit. No firmware bytes are modified."""
import argparse
import json
from pathlib import Path
import re

APP_SHA = "324e05d8e35e989d95df910a687563b79add01e188955ad6a4f7850e485312cf"
LOADER_SHA = "42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4"
# GNU/JieLi objdump -t rows: address, variable-width flags, section, size, name.
ROW = re.compile(r"^([0-9a-fA-F]+)\s+.*?\s(\.[\w.]+)\s+([0-9a-fA-F]+)\s+(.+?)\s*$")
BOUND = re.compile(r"^([0-9a-fA-F]+)\s+.*\s(_bss_end|_pool_start|_pool_end)\s*$")


def audit(symbols, result):
    if (result["app_sha256"], result["loader_ota_sha256"]) != (APP_SHA, LOADER_SHA):
        raise ValueError("not the exact approved Stage 9L native binaries")
    bounds = {}
    rows = []
    for line in symbols.splitlines():
        b = BOUND.match(line)
        if b:
            name = b[2]
            if name in bounds:
                raise ValueError("duplicate boundary: " + name)
            bounds[name] = int(b[1], 16)
        m = ROW.match(line)
        if m:
            start, section, size, name = m.groups()
            start, size = int(start, 16), int(size, 16)
            if size:
                rows.append((start, start + size, section, name))
    ram = (0x01C08000, bounds["_bss_end"])
    pool = (bounds["_pool_start"], bounds["_pool_end"])
    regions = {}
    for name, (start, end), capacity, floor in (
        ("ram", ram, 98304, 4096), ("pool", pool, 344064, 8192)
    ):
        used = end - start
        free = capacity - used
        if used != result[name + "_used"] or free != result[name + "_free"]:
            raise ValueError("region bounds disagree with native verifier")
        # Report named byte intervals without double-counting alias/overlapping symbols.
        found = {}
        for a, b, section, sym in rows:
            if start <= a < b <= end:
                found.setdefault((a, b, section), []).append(sym)
        intervals = sorted({(a, b) for a, b, _ in found})
        covered = 0
        cursor = start
        for a, b in intervals:
            covered += max(0, b - max(a, cursor))
            cursor = max(cursor, b)
        if not found:
            raise ValueError("no nonzero symbols in " + name)
        top = sorted(found.items(), key=lambda item: (-(item[0][1]-item[0][0]),item[0]))
        regions[name] = {
            "capacity": capacity, "used": used, "free": free,
            "headroom_above_floor": free-floor,
            "named_interval_union": covered,
            "unattributed_bytes": used-covered,
            "largest_symbols": [
                {"address": hex(a), "bytes": b-a, "section": sec, "names": sorted(set(syms))}
                for (a,b,sec),syms in top[:40]
            ],
        }
    return regions


def main():
    p = argparse.ArgumentParser()
    p.add_argument("build", type=Path)
    args = p.parse_args()
    root = args.build
    result = json.loads((root / "resonant-sky-reference.json").read_text())
    report = audit((root / "app.sym").read_text(), result)
    output = {"approved_app_sha256": APP_SHA, "approved_loader_sha256": LOADER_SHA, "regions": report}
    (root / "stage9l-memory-audit.json").write_text(json.dumps(output, indent=2)+"\n")
    print(json.dumps(output, indent=2))


if __name__ == "__main__":
    main()
