#!/usr/bin/env python3
"""Exact stage-one Resonator routing profile on the accepted Locus source."""
import argparse
from pathlib import Path
import subprocess
import storage_pool_variant as storage

ENGINE = "firmware/apps/locus/locus_engine.cc"
OLD = b"    0, 0, 707, 707, 0, 707,                             // the routing"
NEW = b"    0, 0, 0, 707, 707, 0,                               // Resonator dry output; Sky send retained"

def git(root, *args):
    return subprocess.check_output(["git", "-C", str(root), *args])

def expected(root):
    assert git(root, "rev-parse", "HEAD").decode().strip() == storage.PIN
    original = git(root, "show", f"HEAD:{ENGINE}")
    assert original.count(OLD) == 1
    return original.replace(OLD, NEW)

def verify(root, apply=False):
    if apply:
        storage.verify(root)
        assert (root / ENGINE).read_bytes() == git(root, "show", f"HEAD:{ENGINE}")
        (root / ENGINE).write_bytes(expected(root))
    assert (root / ENGINE).read_bytes() == expected(root)
    original = git(root, "show", f"HEAD:{storage.PATH}")
    assert original.count(storage.OLD) == 1
    assert (root / storage.PATH).read_bytes() == original.replace(storage.OLD, storage.NEW)
    assert set(git(root, "diff", "--name-only", "HEAD", "--", "firmware", "third_party", "tools", "host").decode().splitlines()) == {ENGINE, storage.PATH}
    assert not git(root, "ls-files", "--others", "--exclude-standard", "--", "firmware", "third_party", "tools", "host")

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("root", type=Path)
    p.add_argument("--apply", action="store_true")
    args = p.parse_args()
    verify(args.root.resolve(), args.apply)
