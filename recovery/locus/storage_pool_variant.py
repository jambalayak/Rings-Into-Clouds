#!/usr/bin/env python3
"""Exact, reversible placement-only overlay on the v0.2 release."""
from pathlib import Path
import argparse
import subprocess

PIN = "c76385794448a1f688e302674468ca41469696dd"
PATH = "firmware/sys/storage.c"
OLD = b"static uint8_t st_buf[ST_PAYLOAD_MAX] __attribute__((aligned(4)));"
NEW = b"static uint8_t st_buf[ST_PAYLOAD_MAX] FW_POOL __attribute__((aligned(4)));"

def verify(root, apply=False):
    def git(*args):
        return subprocess.check_output(["git", "-C", str(root), *args])
    assert git("rev-parse", "HEAD").decode().strip() == PIN
    original = git("show", f"HEAD:{PATH}")
    assert original.count(OLD) == 1
    path = root / PATH
    expected = original.replace(OLD, NEW)
    if apply:
        assert not git("diff", "--name-only", "HEAD", "--", "firmware", "third_party", "tools")
        assert path.read_bytes() == original
        path.write_bytes(expected)
    assert path.read_bytes() == expected
    assert git("diff", "--name-only", "HEAD", "--", "firmware", "third_party", "tools").decode().splitlines() == [PATH]

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("root", type=Path)
    p.add_argument("--apply", action="store_true")
    a = p.parse_args()
    verify(a.root.resolve(), a.apply)
