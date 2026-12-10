#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Host-only float vs Q2.75, binary16 and packed 24-bit Rings delay comparison."""
import csv
import pathlib
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[1]
EUR = ROOT / "third_party" / "eurorack"
STM = EUR / "stmlib"
TEST_DIR = ROOT / "tools" / "rings_delay_test"
BUILD = ROOT / "build" / "rings-delay-packed24-host"
PATCHES = {
    "float": BUILD / "patch-float",
    "qn": BUILD / "patch-qn",
    "half": BUILD / "patch-half",
    "packed24": BUILD / "patch-packed24",
}
SCALE = 11915  # Q2.75; fixed-scale comparison candidate.


def run(args):
    print("+", " ".join(map(str, args)), flush=True)
    subprocess.run(list(map(str, args)), cwd=ROOT, check=True)


def prepare_patch(root, storage):
    rings_dir = root / "rings" / "dsp"
    rings_dir.mkdir(parents=True, exist_ok=True)
    part_h = (EUR / "rings" / "dsp" / "part.h").read_text()
    part_cc = (EUR / "rings" / "dsp" / "part.cc").read_text()
    string_h = (EUR / "rings" / "dsp" / "string.h").read_text()
    dsp_h = (EUR / "rings" / "dsp" / "dsp.h").read_text()

    for line in (
        '#include "rings/dsp/fx/reverb.h"',
        "  RESONATOR_MODEL_STRING_AND_REVERB,",
        "  Reverb reverb_;",
    ):
        if line not in part_h.splitlines():
            raise SystemExit("Pinned Rings Part header changed; missing " + line)
    part_h = "\n".join(line for line in part_h.splitlines() if line not in (
        '#include "rings/dsp/fx/reverb.h"',
        "  RESONATOR_MODEL_STRING_AND_REVERB,",
        "  Reverb reverb_;",
    )) + "\n"
    signature = "  void Init(uint16_t* reverb_buffer);"
    if signature not in part_h:
        raise SystemExit("Pinned Rings Init signature changed")
    part_h = part_h.replace(signature, "  void Init();")

    part_cc = part_cc.replace("void Part::Init(uint16_t* reverb_buffer) {",
                              "void Part::Init() {")
    lines = part_cc.splitlines()
    lines = [line for line in lines if line.strip() not in (
        "reverb_.Init(reverb_buffer);",
        "case RESONATOR_MODEL_STRING_AND_REVERB:",
        "1.4f,  // RESONATOR_MODEL_STRING_AND_REVERB",
    )]
    part_cc = "\n".join(lines) + "\n"
    dispersion = (
        "bool has_dispersion = model_ == RESONATOR_MODEL_STRING || " + chr(92) +
        "\n              model_ == RESONATOR_MODEL_STRING_AND_REVERB;"
    )
    if dispersion not in part_cc:
        raise SystemExit("Pinned Rings dispersion selector changed")
    part_cc = part_cc.replace(dispersion,
                              "bool has_dispersion = model_ == RESONATOR_MODEL_STRING;")
    damping = (
        "    if (model_ == RESONATOR_MODEL_STRING_AND_REVERB) {\n"
        "      damping *= (2.0f - damping);\n"
        "    }\n"
    )
    if damping not in part_cc:
        raise SystemExit("Pinned Rings damping branch changed")
    part_cc = part_cc.replace(damping, "")
    reverb_block = """  if (model_ == RESONATOR_MODEL_STRING_AND_REVERB) {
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
    if reverb_block not in part_cc:
        raise SystemExit("Pinned Rings reverb processing block changed")
    part_cc = part_cc.replace(reverb_block, "")
    if "RESONATOR_MODEL_STRING_AND_REVERB" in part_cc or "reverb_" in part_cc:
        raise SystemExit("Rings reverb references remain after five-model overlay")

    if storage == "qn":
        include = '#include "stmlib/dsp/delay_line.h"'
        if include not in string_h:
            raise SystemExit("Pinned Rings String delay include changed")
        string_h = string_h.replace(include, include + '\n#include "qn_delay_line.h"')
        old_main = "typedef stmlib::DelayLine<float, kDelayLineSize> StringDelayLine;"
        old_stiff = "typedef stmlib::DelayLine<float, kDelayLineSize / 2> StiffnessDelayLine;"
        if old_main not in string_h or old_stiff not in string_h:
            raise SystemExit("Pinned Rings String delay typedefs changed")
        string_h = string_h.replace(
            old_main, f"typedef QNDelayLine<kDelayLineSize, {SCALE}> StringDelayLine;")
        string_h = string_h.replace(
            old_stiff, f"typedef QNDelayLine<kDelayLineSize / 2, {SCALE}> StiffnessDelayLine;")
        (rings_dir / "qn_delay_line.h").write_text(
            (TEST_DIR / "qn_delay_line.h").read_text())
    elif storage == "half":
        include = '#include "stmlib/dsp/delay_line.h"'
        if include not in string_h:
            raise SystemExit("Pinned Rings String delay include changed")
        string_h = string_h.replace(include, include + '\n#include "half_delay_line.h"')
        old_main = "typedef stmlib::DelayLine<float, kDelayLineSize> StringDelayLine;"
        old_stiff = "typedef stmlib::DelayLine<float, kDelayLineSize / 2> StiffnessDelayLine;"
        if old_main not in string_h or old_stiff not in string_h:
            raise SystemExit("Pinned Rings String delay typedefs changed")
        string_h = string_h.replace(old_main,
                                    "typedef HalfDelayLine<kDelayLineSize> StringDelayLine;")
        string_h = string_h.replace(old_stiff,
                                    "typedef HalfDelayLine<kDelayLineSize / 2> StiffnessDelayLine;")
        (rings_dir / "half_delay_line.h").write_text(
            (TEST_DIR / "half_delay_line.h").read_text())

    elif storage == "packed24":
        include = '#include "stmlib/dsp/delay_line.h"'
        if include not in string_h:
            raise SystemExit("Pinned Rings String delay include changed")
        string_h = string_h.replace(include, include + '\n#include "packed_float24_delay_line.h"')
        old_main = "typedef stmlib::DelayLine<float, kDelayLineSize> StringDelayLine;"
        old_stiff = "typedef stmlib::DelayLine<float, kDelayLineSize / 2> StiffnessDelayLine;"
        if old_main not in string_h or old_stiff not in string_h:
            raise SystemExit("Pinned Rings String delay typedefs changed")
        string_h = string_h.replace(old_main,
                                    "typedef PackedFloat24DelayLine<kDelayLineSize> StringDelayLine;")
        string_h = string_h.replace(old_stiff,
                                    "typedef PackedFloat24DelayLine<kDelayLineSize / 2> StiffnessDelayLine;")
        (rings_dir / "packed_float24_delay_line.h").write_text(
            (TEST_DIR / "packed_float24_delay_line.h").read_text())

    (rings_dir / "part.h").write_text(part_h)
    (rings_dir / "part.cc").write_text(part_cc)
    (rings_dir / "string.h").write_text(string_h)
    (rings_dir / "dsp.h").write_text(
        dsp_h.replace("48000.0f", "44117.6470588f"))


def compile_variant(name, patch_root, namespace, storage, build_dir):
    build_dir.mkdir(parents=True, exist_ok=True)
    include = ["-I" + str(patch_root), "-I" + str(TEST_DIR), "-I" + str(EUR)]
    common = ["c++", "-std=c++11", "-O2", "-DTEST", "-Wall", "-Wextra", *include]
    ring_sources = sorted((EUR / "rings" / "dsp").glob("*.cc"))
    ring_sources = [p for p in ring_sources if "string_synth" not in p.name]
    ring_sources.append(EUR / "rings" / "resources.cc")
    objects = []
    for index, src in enumerate(ring_sources):
        actual = patch_root / "rings" / "dsp" / "part.cc" if src.name == "part.cc" else src
        obj = build_dir / (src.stem + "_" + str(index) + ".o")
        run([*common, "-D" + "rings=" + namespace, "-c", actual, "-o", obj])
        objects.append(obj)
    wrapper_obj = build_dir / "variant_wrapper.o"
    wrapper_flags = [*common, "-D" + "rings=" + namespace,
                     "-DRIC_VARIANT=" + name]
    if storage == "qn":
        wrapper_flags.append("-DRIC_COMPACT=1")
    elif storage == "half":
        wrapper_flags.append("-DRIC_HALF=1")
    elif storage == "packed24":
        wrapper_flags.append("-DRIC_PACKED24=1")
    run([*wrapper_flags, "-c", TEST_DIR / "variant_wrapper.cc", "-o", wrapper_obj])
    objects.append(wrapper_obj)
    return objects


def main():
    if not (EUR / "rings" / "dsp" / "part.cc").is_file():
        raise SystemExit("Pinned eurorack submodule is missing")
    if not (STM / "dsp" / "dsp.h").is_file():
        raise SystemExit("Nested pinned stmlib submodule is missing")
    for storage, patch in PATCHES.items():
        prepare_patch(patch, storage)

    build_dir = BUILD / "objects"
    build_dir.mkdir(parents=True, exist_ok=True)
    stmlib_objects = []
    common = ["c++", "-std=c++11", "-O2", "-DTEST", "-Wall", "-Wextra",
              "-I" + str(EUR)]
    stmlib_sources = sorted(list((STM / "dsp").glob("*.cc")) +
                            list((STM / "utils").glob("*.cc")))
    for index, src in enumerate(stmlib_sources):
        obj = build_dir / ("stmlib_" + str(index) + ".o")
        run([*common, "-c", src, "-o", obj])
        stmlib_objects.append(obj)

    float_objects = compile_variant("ric_float", PATCHES["float"], "rings_float",
                                    "float", build_dir / "float")
    qn_objects = compile_variant("ric_compact", PATCHES["qn"], "rings_compact",
                                 "qn", build_dir / "qn")
    half_objects = compile_variant("ric_half", PATCHES["half"], "rings_half",
                                   "half", build_dir / "half")
    packed_objects = compile_variant("ric_packed", PATCHES["packed24"], "rings_packed",
                                     "packed24", build_dir / "packed24")
    main_obj = build_dir / "compare_main.o"
    run(["c++", "-std=c++11", "-O2", "-Wall", "-Wextra",
         "-c", TEST_DIR / "compare_packed24_main.cc", "-o", main_obj])
    exe = BUILD / "rings_delay_packed24_compare"
    run(["c++", "-O2", *float_objects, *qn_objects, *half_objects,
         *packed_objects, *stmlib_objects, main_obj, "-o", exe])
    csv_path = BUILD / "metrics.csv"
    run([exe, csv_path])

    rows = list(csv.DictReader(csv_path.open()))
    print("\nSUMMARY BY MODEL / POLYPHONY")
    for model in range(5):
        for poly in (1, 2, 4):
            group = [r for r in rows if int(r["model"]) == model and
                     int(r["polyphony"]) == poly]
            qn = [float(r["qn_snr"]) for r in group]
            half = [float(r["half_snr"]) for r in group]
            qn_sat = sum(int(r["qn_events"]) for r in group)
            half_sat = sum(int(r["half_events"]) for r in group)
            packed = [float(r["packed24_snr"]) for r in group]
            packed_nf = sum(int(r["packed24_nonfinite"]) for r in group)
            print(f"model={model} poly={poly} cases={len(group)} "
                  f"QN mean/worst={sum(qn)/len(qn):.1f}/{min(qn):.1f}dB sat={qn_sat} "
                  f"HALF mean/worst={sum(half)/len(half):.1f}/{min(half):.1f}dB sat={half_sat} "
                  f"PACKED24 mean/worst={sum(packed)/len(packed):.1f}/{min(packed):.1f}dB nonfinite={packed_nf}")
    print(f"Detailed metrics: {csv_path}")


if __name__ == "__main__":
    main()
