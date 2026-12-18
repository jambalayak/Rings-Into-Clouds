#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Non-fatal capability probe for JieLi PI32V2 Clang -fstack-usage support.

This compiles one isolated translation unit in a temporary directory. It does
not alter firmware sources, production compiler flags, or build outputs.
"""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path


def main():
    root = Path(os.environ.get("JIELI_TOOLCHAIN", Path.home() / ".jieli/toolchain"))
    compiler = root / "pi32v2" / "bin" / "clang"
    if not compiler.is_file():
        print(f"STACK_USAGE_PROBE: unavailable (compiler not found: {compiler})")
        return 0

    source = r"""
#include <stdint.h>
__attribute__((noinline)) uint32_t stack_usage_probe(uint32_t x) {
    volatile uint32_t scratch[16];
    uint32_t i;
    for (i = 0; i < 16u; ++i) scratch[i] = x + i;
    return scratch[0] ^ scratch[15];
}
"""
    with tempfile.TemporaryDirectory(prefix="pi32v2-stack-usage-") as tmp:
        work = Path(tmp)
        src = work / "probe.c"
        obj = work / "probe.o"
        src.write_text(source)
        command = [
            str(compiler), "-target", "pi32v2", "-mcpu=r3", "-mfprev1",
            "-Os", "-std=gnu11", "-fstack-usage", "-c", str(src),
            "-o", str(obj),
        ]
        result = subprocess.run(command, text=True, capture_output=True)
        if result.returncode:
            detail = (result.stderr or result.stdout).strip().splitlines()
            print("STACK_USAGE_PROBE: unsupported (compiler rejected -fstack-usage)")
            if detail:
                print("STACK_USAGE_PROBE_DETAIL: " + detail[-1])
            return 0
        reports = sorted(work.glob("*.su"))
        if not reports or not any(p.stat().st_size for p in reports):
            print("STACK_USAGE_PROBE: inconclusive (compile succeeded but no nonempty .su file appeared)")
            return 0
        print("STACK_USAGE_PROBE: supported")
        for report in reports:
            print(report.read_text().strip())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
