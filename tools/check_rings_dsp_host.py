#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build and run the pinned Rings/Clouds DSP lifecycle smoke test on the host."""
import os
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PATCHES = ROOT / "build/upstream-dsp-compile/source-patches"
if not (PATCHES / "rings/dsp/part.h").is_file():
    raise SystemExit("run check_upstream_dsp_compile.py first to prepare pinned source overlays")

eur = ROOT / "third_party/eurorack"
stm = ROOT / "third_party/stmlib"
sources = []
for pattern, base in (
    ("rings/dsp/*.cc", eur), ("rings/resources.cc", eur),
    ("clouds/dsp/**/*.cc", eur), ("clouds/resources.cc", eur),
    ("dsp/*.cc", stm), ("utils/*.cc", stm),
):
    sources.extend(base.glob(pattern))
sources = sorted(set(p for p in sources if "string_synth" not in p.name))
if not sources:
    raise SystemExit("no pinned Rings/Clouds/stmlib sources found")

# Compile the same reviewed source overlays as the target compile check. Headers
# alone are insufficient: part.cc, string.cc and granular_processor.cc also have
# FM-1-specific source changes in the overlay directory.
overrides = {
    eur / "rings/dsp/part.cc": PATCHES / "rings/dsp/part.cc",
    eur / "rings/dsp/string.cc": PATCHES / "rings/dsp/string.cc",
    eur / "clouds/dsp/granular_processor.cc": PATCHES / "clouds/dsp/granular_processor.cc",
}
sources = [overrides.get(src, src) for src in sources]

build = ROOT / "build/host/rings-dsp-lifecycle"
objdir = build / "objects"
objdir.mkdir(parents=True, exist_ok=True)
cxx = os.environ.get("CXX", "c++")
common = [
    cxx, "-O1", "-g", "-std=gnu++11", "-DTEST", "-fno-math-errno",
    "-fsanitize=address", "-fno-omit-frame-pointer",
    "-ffunction-sections", "-fdata-sections",
    "-I" + str(PATCHES), "-I" + str(ROOT / "firmware/src"),
    "-I" + str(ROOT / "third_party"),
    "-I" + str(ROOT / "third_party/eurorack"),
    "-I" + str(ROOT / "third_party/stmlib"),
]
objects = []
for src in sources:
    obj = objdir / (str(src.relative_to(ROOT)).replace("/", "__") + ".o")
    subprocess.run(common + ["-c", str(src.relative_to(ROOT)), "-o", str(obj.relative_to(ROOT))],
                   cwd=ROOT, check=True)
    objects.append(obj)

test_obj = objdir / "rings_dsp_lifecycle_test.o"
subprocess.run(common + ["-c", "tests/rings_dsp_lifecycle_test.cpp",
                         "-o", str(test_obj.relative_to(ROOT))], cwd=ROOT, check=True)
abi_obj = objdir / "rings_clouds_abi.o"
subprocess.run(common + ["-c", "firmware/cxx/rings_clouds_abi.cc",
                         "-o", str(abi_obj.relative_to(ROOT))], cwd=ROOT, check=True)

binary = build / "rings_dsp_lifecycle_test"
subprocess.run([cxx, *[str(p.relative_to(ROOT)) for p in objects],
                str(test_obj.relative_to(ROOT)), str(abi_obj.relative_to(ROOT)),
                "-fsanitize=address", "-Wl,--gc-sections", "-lm", "-o", str(binary.relative_to(ROOT))],
               cwd=ROOT, check=True)
env = dict(os.environ)
env["ASAN_OPTIONS"] = "detect_leaks=0:halt_on_error=1"
subprocess.run([str(binary)], cwd=ROOT, check=True, env=env)
