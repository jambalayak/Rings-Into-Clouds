#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Link and run the real Rings state C ABI on host; no DSP lifecycle/audio calls."""
import os
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
patches = root / "build/upstream-dsp-compile/source-patches"
if not (patches / "rings/dsp/part.h").is_file():
    raise SystemExit("run check_upstream_dsp_compile.py first to prepare pinned source overlays")
out = root / "build/host/rings_clouds_abi_test"
out.parent.mkdir(parents=True, exist_ok=True)
cmd = [
    os.environ.get("CXX", "c++"), "-O1", "-std=gnu++11", "-DTEST",
    "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
    "-I" + str(patches), "-Ifirmware/src", "-Ifirmware/cxx",
    "-Ithird_party", "-Ithird_party/eurorack", "-Ithird_party/stmlib",
    "tests/rings_clouds_abi_test.cpp", "firmware/cxx/rings_clouds_abi.cc",
    "-lm", "-o", str(out),
]
subprocess.run(cmd, cwd=root, check=True)
subprocess.run([str(out)], cwd=root, check=True)
