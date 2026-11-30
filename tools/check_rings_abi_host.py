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
c_test_obj = root / "build/host/project_runtime_adapter_test.o"
state_obj = root / "build/host/rings_clouds_control_state.o"
subprocess.run([
    os.environ.get("CC", "cc"), "-O1", "-std=gnu11", "-DTEST",
    "-Ifirmware/src", "-c", "tests/project_runtime_adapter_test.c",
    "-o", str(c_test_obj),
], cwd=root, check=True)
subprocess.run([
    os.environ.get("CC", "cc"), "-O1", "-std=gnu11", "-DTEST",
    "-Ifirmware/src", "-c", "firmware/src/rings_clouds_control_state.c",
    "-o", str(state_obj),
], cwd=root, check=True)
cmd = [
    os.environ.get("CXX", "c++"), "-O1", "-std=gnu++11", "-DTEST",
    "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
    "-I" + str(patches), "-Ifirmware/src",
    "-Ithird_party", "-Ithird_party/eurorack", "-Ithird_party/stmlib",
    "tests/rings_clouds_abi_test.cpp", str(c_test_obj), str(state_obj), "firmware/cxx/rings_clouds_abi.cc",
    "-lm", "-o", str(out),
]
subprocess.run(cmd, cwd=root, check=True)
subprocess.run([str(out)], cwd=root, check=True)
