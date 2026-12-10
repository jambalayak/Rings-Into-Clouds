#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compile pinned five-model Rings with packed-24 delays for PI32v2 only."""
import os, re, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOOLCHAIN = Path(os.environ.get("JIELI_TOOLCHAIN", Path.home() / ".jieli/toolchain")).expanduser()
BIN = TOOLCHAIN / "pi32v2" / "bin"
COMMON = TOOLCHAIN / "common/bin/objdump"
BUILD = ROOT / "build/pi32v2-packed24"
PATCH = BUILD / "source-patches"
EUR = ROOT / "third_party/eurorack"
STM = EUR / "stmlib"

def run(args):
    p = subprocess.run(args, cwd=ROOT, text=True, capture_output=True)
    if p.stdout: print(p.stdout, end="")
    if p.stderr: print(p.stderr, end="", file=sys.stderr)
    if p.returncode:
        raise SystemExit("PI32v2 packed-24 diagnostic command failed: " + " ".join(args[:4]))

def compile_source(src, output, flags, assembly=False):
    run([str(BIN / "clang++"), *flags, "-S" if assembly else "-c",
         str(src.relative_to(ROOT)), "-o", str(output.relative_to(ROOT))])

def main():
    if not (BIN / "clang++").is_file() or not COMMON.is_file():
        raise SystemExit("JieLi PI32v2 clang++/objdump toolchain is missing")
    if not (EUR / "rings/dsp/part.cc").is_file() or not (STM / "stmlib.h").is_file():
        raise SystemExit("Pinned Rings or stmlib submodule is missing")
    expected = {
        EUR: "08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4",
        STM: "e3bd7c9cc00e4364166f9905c0509b6ffd0535ec",
    }
    for path, sha in expected.items():
        actual = subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"], text=True).strip()
        if actual != sha: raise SystemExit(f"Unexpected pinned source revision at {path}: {actual}")
    (PATCH / "rings/dsp").mkdir(parents=True, exist_ok=True)
    (PATCH / "stmlib/dsp").mkdir(parents=True, exist_ok=True)
    (PATCH / "rings/dsp/pi32v2_packed24_delay_line.h").write_text(
        (ROOT / "tools/rings_delay_test/pi32v2_packed24_delay_line.h").read_text())

    # Substitute only the two Rings String delay storage types in generated overlay files.
    sh = (EUR / "rings/dsp/string.h").read_text()
    old_decls = (
        '#include "stmlib/dsp/delay_line.h"',
        'typedef stmlib::DelayLine<float, kDelayLineSize> StringDelayLine;',
        'typedef stmlib::DelayLine<float, kDelayLineSize / 2> StiffnessDelayLine;',
    )
    for old in old_decls:
        if old not in sh: raise SystemExit("Pinned String declaration changed: " + old)
    sh = sh.replace(old_decls[0], old_decls[0] + '\n#include "rings/dsp/pi32v2_packed24_delay_line.h"')
    sh = sh.replace(old_decls[1], 'typedef RicPackedFloat24DelayLine<kDelayLineSize> StringDelayLine;')
    sh = sh.replace(old_decls[2], 'typedef RicPackedFloat24DelayLine<kDelayLineSize / 2> StiffnessDelayLine;')
    (PATCH / "rings/dsp/string.h").write_text(sh)

    # Same portable TEST-only stmlib implementation used by the established target audit.
    dh = (STM / "dsp/dsp.h").read_text()
    a = dh.find("#ifdef TEST\n  inline int32_t Clip16")
    b = dh.find("#ifdef TEST\n  inline float Sqrt", a)
    c = dh.find("\n\ninline int16_t SoftConvert", b)
    if min(a, b, c) < 0: raise SystemExit("Pinned stmlib portable DSP patch anchors changed")
    portable = """  inline int32_t Clip16(int32_t x) {
    if (x < -32768) return -32768;
    if (x > 32767) return 32767;
    return x;
  }
  inline uint32_t ClipU16(int32_t x) {
    if (x < 0) return 0;
    if (x > 65535) return 65535;
    return static_cast<uint32_t>(x);
  }
  inline float Sqrt(float x) { return sqrtf(x); }"""
    (PATCH / "stmlib/dsp/dsp.h").write_text(dh[:a] + portable + dh[c:])

    # Match the product-approved five-model overlay; no String-and-Reverb model.
    ph = (EUR / "rings/dsp/part.h").read_text()
    for line in ('#include "rings/dsp/fx/reverb.h"', '  RESONATOR_MODEL_STRING_AND_REVERB,', '  Reverb reverb_;'):
        if line not in ph.splitlines(): raise SystemExit("Pinned Part declaration changed: " + line)
    ph = "\n".join(x for x in ph.splitlines() if x not in (
        '#include "rings/dsp/fx/reverb.h"', '  RESONATOR_MODEL_STRING_AND_REVERB,', '  Reverb reverb_;')) + "\n"
    signature = "  void Init(uint16_t* reverb_buffer);"
    if signature not in ph: raise SystemExit("Pinned Part::Init declaration changed")
    (PATCH / "rings/dsp/part.h").write_text(ph.replace(signature, "  void Init();"))

    pc = (EUR / "rings/dsp/part.cc").read_text().replace(
        "void Part::Init(uint16_t* reverb_buffer) {", "void Part::Init() {")
    pc_lines = [x for x in pc.splitlines() if x.strip() not in (
        "reverb_.Init(reverb_buffer);", "case RESONATOR_MODEL_STRING_AND_REVERB:",
        "1.4f,  // RESONATOR_MODEL_STRING_AND_REVERB")]
    pc = "\n".join(pc_lines) + "\n"
    old_selector = ("bool has_dispersion = model_ == RESONATOR_MODEL_STRING || " +
                    chr(92) + "\n              model_ == RESONATOR_MODEL_STRING_AND_REVERB;")
    if old_selector not in pc: raise SystemExit("Part String dispersion selector changed")
    pc = pc.replace(old_selector, "bool has_dispersion = model_ == RESONATOR_MODEL_STRING;")
    damping = ("    if (model_ == RESONATOR_MODEL_STRING_AND_REVERB) {\n"
               "      damping *= (2.0f - damping);\n"
               "    }\n")
    if damping not in pc: raise SystemExit("Part String-and-Reverb damping block changed")
    pc = pc.replace(damping, "")
    reverb = """  if (model_ == RESONATOR_MODEL_STRING_AND_REVERB) {
    for (size_t i = 0; i < size; ++i) {
      float l = out[i];
      float r = aux[i];
      out[i] = l * patch.position + (1.0f - patch.position) * r;
      aux[i] = r * patch.position + (1.0f - patch.position) * l;
    }
    reverb_.set_amount(0.1f + patch.damping * 0.5f);
    reverb_.set_diffusion(0.625f);
    reverb_.set_time(0.35f + 0.63f * patch.damping);
    reverb_.set_input_gain(0.2f);
    reverb_.set_lp(0.3f + patch.brightness * 0.6f);
    reverb_.Process(out, aux, size);
    for (size_t i = 0; i < size; ++i) {
      aux[i] = -aux[i];
    }
  }
"""
    if reverb not in pc: raise SystemExit("Part String-and-Reverb processing block changed")
    pc = pc.replace(reverb, "")
    if "RESONATOR_MODEL_STRING_AND_REVERB" in pc or "reverb_" in pc:
        raise SystemExit("Unremoved String-and-Reverb implementation")
    (PATCH / "rings/dsp/part.cc").write_text(pc)

    flags = [
        "-target", "pi32v2", "-mcpu=r3", "-mfprev1", os.environ.get("FELUCCA_CODE_OPT", "-Os"),
        "-std=gnu++11", "-DTEST", "-fno-math-errno", "-fno-exceptions", "-fno-rtti",
        "-fno-threadsafe-statics", "-fno-use-cxa-atexit", "-nostdinc++",
        "-ffunction-sections", "-fdata-sections", "-Wall", "-Wno-unused-function",
        "-Wno-unused-variable", "-Wno-unused-local-typedef", "-Wframe-larger-than=1024",
        "-Ibuild/pi32v2-packed24/source-patches", "-Ifirmware/cxx", "-Ifirmware/sys",
        "-Ithird_party/eurorack", "-isystem", str(TOOLCHAIN / "pi32v2/include"),
    ]
    sources = sorted(set(list((EUR / "rings/dsp").glob("*.cc")) + [EUR / "rings/resources.cc"] +
                            list((STM / "dsp").glob("*.cc")) + list((STM / "utils").glob("*.cc"))))
    sources = [p for p in sources if "string_synth" not in p.name]
    sources = [PATCH / "rings/dsp/part.cc" if p == EUR / "rings/dsp/part.cc" else p for p in sources]
    for src in sources:
        obj = BUILD / "objects" / (src.relative_to(ROOT).as_posix().replace("/", "__") + ".o")
        obj.parent.mkdir(parents=True, exist_ok=True)
        compile_source(src, obj, flags)

    # Compile the same isolated benchmark runner against the packed-24 overlay.
    # This is compile-only: it does not link, construct, or execute the runner.
    runner_obj = BUILD / "packed24_benchmark_runner.o"
    compile_source(ROOT / "tools/rings_delay_test/benchmark_runner.cc",
                   runner_obj, flags)

    size_obj = BUILD / "packed24_size_probe.o"
    compile_source(ROOT / "tools/rings_delay_test/pi32v2_packed24_size_probe.cc", size_obj, flags)
    dumped = subprocess.run([str(COMMON), "-t", str(size_obj.relative_to(ROOT))],
                            cwd=ROOT, text=True, capture_output=True)
    if dumped.returncode: raise SystemExit(dumped.stderr or "objdump size probe failed")
    wanted = {"ric_packed24_rings_part_size", "ric_packed24_rings_string_size",
              "ric_packed24_rings_strummer_size"}
    sizes = {}
    for line in dumped.stdout.splitlines():
        fields = line.split()
        if len(fields) >= 5 and fields[-1] in wanted:
            sizes[fields[-1]] = int(fields[-2], 16)
    if wanted - sizes.keys(): raise SystemExit("Missing target size symbols: " + ", ".join(sorted(wanted - sizes.keys())))
    for name, value in sorted(sizes.items()): print(f"TARGET SIZE {name}: {value} bytes")

    asm = BUILD / "packed24_probe_pi32v2.s"
    compile_source(ROOT / "tools/rings_delay_test/pi32v2_packed24_profile.cc", asm, flags, assembly=True)

    # Compile the same five-model Part and isolated API probes with upstream float delays.
    float_patch = BUILD / "float-source-patches"
    (float_patch / "rings/dsp").mkdir(parents=True, exist_ok=True)
    (float_patch / "rings/dsp/part.h").write_text((PATCH / "rings/dsp/part.h").read_text())
    (float_patch / "rings/dsp/part.cc").write_text((PATCH / "rings/dsp/part.cc").read_text())
    # Both variants need the portable PI32v2 stmlib Clip/Sqrt overlay.
    # The float source path takes precedence for Rings headers, while this
    # copied stmlib header prevents the ARM inline-assembly fallback.
    (float_patch / "stmlib/dsp").mkdir(parents=True, exist_ok=True)
    (float_patch / "stmlib/dsp/dsp.h").write_text(
        (PATCH / "stmlib/dsp/dsp.h").read_text())
    float_flags = list(flags)
    float_flags[float_flags.index("-Ibuild/pi32v2-packed24/source-patches")] = (
        "-Ibuild/pi32v2-packed24/float-source-patches")
    # Compile the identical runner against upstream float delay storage.
    float_runner_obj = BUILD / "float_benchmark_runner.o"
    compile_source(ROOT / "tools/rings_delay_test/benchmark_runner.cc",
                   float_runner_obj, float_flags)

    if "--link-objects" in sys.argv:
        # Build separate target link sets. Never mix float Part storage with
        # packed-24 String delay-line translation units.
        packed_root = ROOT / "build/rings-bench-packed24"
        packed_flags = [x for x in flags if x != "-DTEST"]
        packed_objects = []
        for src in sources:
            obj = packed_root / "objects" / (src.relative_to(ROOT).as_posix().replace("/", "__") + ".o")
            obj.parent.mkdir(parents=True, exist_ok=True)
            compile_source(src, obj, packed_flags)
            packed_objects.append(obj)
        packed_runner = packed_root / "benchmark_runner.o"
        compile_source(ROOT / "tools/rings_delay_test/benchmark_runner.cc",
                       packed_runner, packed_flags)
        packed_objects.append(packed_runner)
        (packed_root / "objects.txt").write_text(
            "".join(str(p.relative_to(ROOT)) + "\n" for p in packed_objects))

        float_root = ROOT / "build/rings-bench-float"
        float_flags_link = [x for x in float_flags if x != "-DTEST"]
        float_objects = []
        for src in sources:
            float_src = float_patch / "rings/dsp/part.cc" if src == PATCH / "rings/dsp/part.cc" else src
            obj = float_root / "objects" / (src.relative_to(ROOT).as_posix().replace("/", "__") + ".o")
            obj.parent.mkdir(parents=True, exist_ok=True)
            compile_source(float_src, obj, float_flags_link)
            float_objects.append(obj)
        float_runner = float_root / "benchmark_runner.o"
        compile_source(ROOT / "tools/rings_delay_test/benchmark_runner.cc",
                       float_runner, float_flags_link)
        float_objects.append(float_runner)
        (float_root / "objects.txt").write_text(
            "".join(str(p.relative_to(ROOT)) + "\n" for p in float_objects))
        print("LINK OBJECTS: float and packed-24 isolated Rings variants prepared.")
    float_size_obj = BUILD / "float_size_probe.o"
    compile_source(ROOT / "tools/rings_delay_test/pi32v2_float_size_probe.cc",
                   float_size_obj, float_flags)
    float_dump = subprocess.run([str(COMMON), "-t", str(float_size_obj.relative_to(ROOT))],
                                cwd=ROOT, text=True, capture_output=True)
    if float_dump.returncode: raise SystemExit(float_dump.stderr or "float objdump size probe failed")
    float_wanted = {"ric_float_rings_part_size", "ric_float_rings_string_size",
                    "ric_float_rings_strummer_size"}
    float_sizes = {}
    for line in float_dump.stdout.splitlines():
        fields = line.split()
        if len(fields) >= 5 and fields[-1] in float_wanted:
            float_sizes[fields[-1]] = int(fields[-2], 16)
    if float_wanted - float_sizes.keys():
        raise SystemExit("Missing float target size symbols: " + ", ".join(sorted(float_wanted - float_sizes.keys())))
    for name, value in sorted(float_sizes.items()):
        print(f"TARGET FLOAT SIZE {name}: {value} bytes")

    float_asm = BUILD / "float_probe_pi32v2.s"
    compile_source(ROOT / "tools/rings_delay_test/pi32v2_float_profile.cc",
                   float_asm, float_flags, assembly=True)

    def profile_metrics(path, prefix):
        text = path.read_text()
        result = {}
        current = None
        for raw in text.splitlines():
            label = raw.strip()
            if not raw[:1].isspace() and label.startswith(prefix) and ":" in label:
                current = label.split(":", 1)[0]
                result[current] = []
            elif current and raw[:1].isspace() and label and not label.startswith((".", "#", ";")):
                result[current].append(label)
        return {
            name: {
                "instructions": len(ins),
                "memory_loads": sum(" = [" in x or " = b[" in x for x in ins),
                "byte_loads": sum(" = b[" in x for x in ins),
                "memory_stores": sum("] =" in x for x in ins),
                "byte_stores": sum("b[" in x and "] =" in x for x in ins),
            }
            for name, ins in result.items()
        }
    packed_metrics = profile_metrics(asm, "ric_packed24_")
    float_metrics = profile_metrics(float_asm, "ric_float_")
    print("PI32V2 PACKED24 API METRICS " + repr(packed_metrics))
    print("PI32V2 FLOAT API METRICS " + repr(float_metrics))
    print("PI32V2 FLOAT ASSEMBLY BEGIN")
    print(float_asm.read_text(), end="")
    print("PI32V2 FLOAT ASSEMBLY END")
    asm_text = asm.read_text()
    asm_lines = asm_text.splitlines()
    byte_loads = sum(" = b[" in line for line in asm_lines)
    byte_stores = sum("b[" in line and "] =" in line for line in asm_lines)
    shifts = sum("<<" in line or ">>" in line for line in asm_lines)
    inserts = sum("<= insert(" in line for line in asm_lines)
    helpers = [name for name in ("__aeabi_", "__udivdi3", "__divdi3", "__muldi3")
               if name in asm_text]
    print("PACKED24 BYTE LOADS " + str(byte_loads))
    print("PACKED24 BYTE STORES " + str(byte_stores))
    print("PACKED24 SHIFT INSTRUCTIONS " + str(shifts))
    print("PACKED24 INSERT INSTRUCTIONS " + str(inserts))
    print("PACKED24 EXTERNAL ARITHMETIC HELPERS " + repr(helpers))
    print("PACKED24 PI32V2 ASSEMBLY BEGIN")
    print(asm_text, end="")
    print("PACKED24 PI32V2 ASSEMBLY END")
    print(f"PASS: compiled {len(sources)} pinned Rings/stmlib translation units for PI32v2.")
    print("Compile-only: float and packed-24 benchmark runner objects compiled; no firmware link, object construction, DSP processing or audio route.")

if __name__ == "__main__":
    main()
