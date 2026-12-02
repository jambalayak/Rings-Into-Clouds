#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compare retained generated C table declarations before/after FM6 table removal."""
import hashlib
import re
import sys
from pathlib import Path

ARRAY = re.compile(r"^static const [^\n]+?\s+([A-Z][A-Z0-9_]*)\[\d+\] = \{.*?^\};",
                   re.MULTILINE | re.DOTALL)


def arrays(path):
    text = Path(path).read_text()
    return {m.group(1): m.group(0).encode("utf-8") for m in ARRAY.finditer(text)}


def main(before, after):
    old, new = arrays(before), arrays(after)
    retained = {name for name in old if not name.startswith("FM6_")}
    if retained != set(new):
        missing = sorted(retained - set(new))
        added = sorted(set(new) - retained)
        raise SystemExit(f"retained table symbol mismatch: missing={missing}, added={added}")
    for name in sorted(retained):
        if old[name] != new[name]:
            raise SystemExit(f"retained table changed: {name}")
        print(f"{name}: byte-identical sha256={hashlib.sha256(old[name]).hexdigest()}")
    print(f"PASS: {len(retained)} retained generated tables are byte-identical")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: retained_tables_compare.py BEFORE.h AFTER.h")
    main(sys.argv[1], sys.argv[2])
