#!/usr/bin/env python3
"""Fail a completed firmware build if retired FM6/DIGITAL support remains.

This is an acceptance gate for the isolated no-FM6 experiment, not a source
rewriter. Run it against the firmware source tree, generated asset directory,
and an nm/readelf symbol dump from the final target ELF.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

SOURCE_TOKEN = re.compile(
    r"(?i)(?:\bfm6\b|\bfm4_convert\b|\bengi_fm6\b|"
    r"\bproj_fm6\b|\bfm6_packed\b|\bfm6_factory\b|"
    r"\bfm6_init\b|\bfun8\b|\bdigital\b|fm6_|fm4_)"
)
SYMBOL_TOKEN = re.compile(
    r"(?i)(?:^|[^a-z0-9])(?:fm6|fm4|digital)(?:$|[^a-z0-9])|"
    r"(?:fm6_|fm4_|digital_)"
)


def inspect_source(root: Path) -> list[str]:
    errors: list[str] = []
    if not root.is_dir():
        return [f"source directory does not exist: {root}"]
    for path in sorted(root.rglob("*")):
        if not path.is_file():
            continue
        if re.search(r"(?i)(?:fm6|fm4)", path.name):
            errors.append(f"retired source filename remains: {path}")
            continue
        try:
            text = path.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        for number, line in enumerate(text.splitlines(), 1):
            if SOURCE_TOKEN.search(line):
                errors.append(f"{path}:{number}: retired FM6/DIGITAL reference")
    return errors


def inspect_generated(root: Path) -> list[str]:
    if not root.exists():
        return []
    return [
        f"retired generated asset remains: {path}"
        for path in sorted(root.rglob("*"))
        if path.is_file() and re.search(r"(?i)(?:fm6|fm4|digital)", path.name)
    ]


def inspect_symbols(path: Path) -> list[str]:
    if not path.is_file():
        return [f"symbol report does not exist: {path}"]
    errors: list[str] = []
    for number, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
        if SYMBOL_TOKEN.search(line):
            errors.append(f"{path}:{number}: retired symbol: {line.strip()}")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, required=True)
    parser.add_argument("--generated-root", type=Path, required=True)
    parser.add_argument("--symbols", type=Path, required=True,
                        help="nm -C or readelf -Ws output for the final target ELF")
    args = parser.parse_args()

    errors = (
        inspect_source(args.source_root)
        + inspect_generated(args.generated_root)
        + inspect_symbols(args.symbols)
    )
    if errors:
        print(f"FM6 removal gate: FAIL ({len(errors)} finding(s))")
        for error in errors:
            print(f" - {error}")
        return 1
    print("FM6 removal gate: PASS (no FM6/DIGITAL source, assets, or symbols found)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
