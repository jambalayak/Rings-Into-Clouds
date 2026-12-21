#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Compile pinned Rings/Clouds/stmlib translation units for the FM-1 target only.

No DSP objects are constructed and no audio path or firmware memory is changed.
"""
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLCHAIN = Path(os.environ.get("JIELI_TOOLCHAIN", Path.home() / ".jieli/toolchain")).expanduser()
BIN = TOOLCHAIN / "pi32v2" / "bin"
DOCKER_IMAGE = os.environ.get("JIELI_DOCKER_IMAGE", "debian:bookworm-slim")
BUILD = ROOT / "build" / "upstream-dsp-compile"
RINGS_ONLY = os.environ.get("FELUCCA_RIC_RINGS_ONLY") == "1"


def invoke(args):
    docker = os.environ.get("JIELI_DOCKER", "0" if platform.system() == "Linux" and platform.machine() in ("x86_64", "AMD64") else "1") == "1"
    if docker:
        if not shutil.which("docker"):
            raise SystemExit("Docker is required for the target compiler on this host.")
        cmd = ["docker", "run", "--rm", "--platform", "linux/amd64",
               "-v", f"{ROOT}:/work", "-v", f"{TOOLCHAIN}:/opt/jieli:ro",
               "-w", "/work", DOCKER_IMAGE, "/opt/jieli/pi32v2/bin/clang++", *args]
    else:
        cmd = [str(BIN / "clang++"), *args]
    result = subprocess.run(cmd, cwd=ROOT, text=True, capture_output=True)
    if result.stdout:
        print(result.stdout, end="")
    if result.stderr:
        print(result.stderr, end="", file=sys.stderr)
    if result.returncode:
        raise SystemExit(f"upstream DSP compile failed: {cmd[-1]}")


def main():
    if not (BIN / "clang++").is_file():
        raise SystemExit(f"Missing target C++ compiler: {BIN / 'clang++'}")
    eur = ROOT / "third_party" / "eurorack"
    stm = ROOT / "third_party" / "stmlib"
    if not (eur / "rings/dsp/part.cc").is_file() or not (stm / "stmlib.h").is_file():
        raise SystemExit("Pinned Rings/Clouds and stmlib submodules were not checked out.")
    sources = []
    for pattern in (
        "rings/dsp/*.cc", "rings/resources.cc",
        "clouds/dsp/**/*.cc", "clouds/resources.cc",
        "dsp/*.cc", "utils/*.cc",
    ):
        root = eur if pattern.startswith(("rings/", "clouds/")) else stm
        sources.extend(root.glob(pattern))
    sources = sorted(p for p in set(sources) if "string_synth" not in p.name)
    if RINGS_ONLY:
        # Keep all Rings and shared stmlib translation units, but omit Clouds DSP/resources.
        sources = [p for p in sources if p.is_relative_to(eur / "rings") or p.is_relative_to(stm)]
    if not sources:
        raise SystemExit("No pinned DSP translation units found.")

    # Apply reviewed FM-1 source overlays without modifying either pinned submodule.
    patch_root = BUILD / "source-patches"

    # The STM32 debug-pin include is unused by the DSP and has no FM-1 equivalent.
    clouds_original = eur / "clouds/dsp/granular_processor.cc"
    clouds_patched = patch_root / "clouds/dsp/granular_processor.cc"
    clouds_patched.parent.mkdir(parents=True, exist_ok=True)
    clouds_text = clouds_original.read_text()
    debug_include = '#include "clouds/drivers/debug_pin.h"'
    if debug_include not in clouds_text:
        raise SystemExit("expected upstream Clouds debug-pin include was not found")
    clouds_patched.write_text("\n".join(line for line in clouds_text.splitlines() if line.strip() != debug_include) + "\n")

    # Preserve the complete stock Clouds processor: Granular, Stretch, Looping Delay,
    # and Spectral playback modes, including their filters, pitch shifting, and persistent
    # state. Remove any stale granular-only header overlay from earlier experimental builds.
    clouds_header_original = eur / "clouds/dsp/granular_processor.h"
    clouds_header_patched = patch_root / "clouds/dsp/granular_processor.h"
    clouds_header_patched.unlink(missing_ok=True)
    clouds_header = clouds_header_original.read_text()
    for mode in ("PLAYBACK_MODE_GRANULAR", "PLAYBACK_MODE_STRETCH",
                 "PLAYBACK_MODE_LOOPING_DELAY", "PLAYBACK_MODE_SPECTRAL"):
        if mode not in clouds_header:
            raise SystemExit("pinned Clouds mode is missing: " + mode)
    if "playback_mode_ = playback_mode;" not in clouds_header:
        raise SystemExit("pinned Clouds mode setter does not preserve mode selection")

    # Generate the product-owned Clouds Spectral workspace overlay in the same
    # source-patch tree used by the target compiler. The pinned submodule remains untouched.
    clouds_header_patched = patch_root / "clouds/dsp/granular_processor.h"
    clouds_header_patched.parent.mkdir(parents=True, exist_ok=True)
    clouds_header_patched.write_text(
        (eur / "clouds/dsp/granular_processor.h").read_text())
    clouds_env = os.environ.copy()
    clouds_env["CLOUDS_DSP_ROOT"] = str(patch_root / "clouds/dsp")
    clouds_overlay = subprocess.run(
        [sys.executable, str(ROOT / "tools" / "apply_clouds_spectral_overlay.py")],
        cwd=ROOT, env=clouds_env, text=True, capture_output=True)
    if clouds_overlay.stdout:
        print(clouds_overlay.stdout, end="")
    if clouds_overlay.stderr:
        print(clouds_overlay.stderr, end="", file=sys.stderr)
    if clouds_overlay.returncode:
        raise SystemExit("Clouds target overlay failed")


    # Memory-only experiment: store Rings' eight String and stiffness delay lines as Q3.13.
    # This overlay is used only by the compile/size probe and the unconnected C ABI memory
    # diagnostic; the normal firmware build still uses upstream float delay lines.
    compact_delay_original = ROOT / "firmware" / "cxx" / "compact_delay_line.h"
    compact_delay_patched = patch_root / "rings/dsp/compact_delay_line.h"
    compact_delay_patched.parent.mkdir(parents=True, exist_ok=True)
    compact_delay_patched.write_text(compact_delay_original.read_text())
    string_original = eur / "rings/dsp/string.cc"
    string_patched = patch_root / "rings/dsp/string.cc"
    string_header_original = eur / "rings/dsp/string.h"
    string_header_patched = patch_root / "rings/dsp/string.h"
    string_header_patched.parent.mkdir(parents=True, exist_ok=True)
    string_header = string_header_original.read_text()
    for line in (
        '#include "stmlib/dsp/delay_line.h"',
        "typedef stmlib::DelayLine<float, kDelayLineSize> StringDelayLine;",
        "typedef stmlib::DelayLine<float, kDelayLineSize / 2> StiffnessDelayLine;",
    ):
        if line not in string_header.splitlines():
            raise SystemExit("expected upstream Rings String delay declaration not found: " + line)
    string_header = string_header.replace(
        '#include "stmlib/dsp/delay_line.h"',
        '#include "stmlib/dsp/delay_line.h"\n#include "compact_delay_line.h"')
    string_header = string_header.replace(
        "typedef stmlib::DelayLine<float, kDelayLineSize> StringDelayLine;",
        "typedef CompactDelayLine<kDelayLineSize, 8192> StringDelayLine;")
    string_header = string_header.replace(
        "typedef stmlib::DelayLine<float, kDelayLineSize / 2> StiffnessDelayLine;",
        "typedef CompactDelayLine<kDelayLineSize / 2, 8192> StiffnessDelayLine;")
    string_header_patched.write_text(string_header)
    string_patched.write_text(string_original.read_text())

    # The pinned stmlib header contains ARM/NEON inline assembly (ssat/usat/vsqrt),
    # which is not valid for the FM-1 pi32v2 target. Use the same saturating C and
    # sqrtf implementations already used by upstream's TEST branch; this preserves
    # numerical semantics while making the production target translation units valid.
    stmlib_dsp_original = ROOT / "third_party" / "stmlib" / "dsp" / "dsp.h"
    stmlib_dsp_patched = patch_root / "stmlib" / "dsp" / "dsp.h"
    stmlib_dsp_patched.parent.mkdir(parents=True, exist_ok=True)
    stmlib_dsp = stmlib_dsp_original.read_text()
    clip_start = stmlib_dsp.find("#ifdef TEST\n  inline int32_t Clip16")
    sqrt_start = stmlib_dsp.find("#ifdef TEST\n  inline float Sqrt", clip_start)
    end_marker = "\n\ninline int16_t SoftConvert"
    block_end = stmlib_dsp.find(end_marker, sqrt_start)
    if clip_start < 0 or sqrt_start < 0 or block_end < 0:
        raise SystemExit("expected pinned stmlib Clip16/ClipU16/Sqrt implementations were not found")
    portable_clip_sqrt = """  inline int32_t Clip16(int32_t x) {
    if (x < -32768) {
      return -32768;
    } else if (x > 32767) {
      return 32767;
    } else {
      return x;
    }
  }
  inline uint32_t ClipU16(int32_t x) {
    if (x < 0) {
      return 0;
    } else if (x > 65535) {
      return 65535;
    } else {
      return static_cast<uint32_t>(x);
    }
  }
  inline float Sqrt(float x) {
    return sqrtf(x);
  }"""
    stmlib_dsp = stmlib_dsp[:clip_start] + portable_clip_sqrt + stmlib_dsp[block_end:]
    stmlib_dsp_patched.write_text(stmlib_dsp)

    # Product-approved scope: five Rings models only. Remove the sixth String-and-Reverb
    # model and its embedded Reverb member; do not pass NULL or reserve a dummy 64 KiB buffer.
    part_h_original = eur / "rings/dsp/part.h"
    part_cc_original = eur / "rings/dsp/part.cc"
    part_h_patched = patch_root / "rings/dsp/part.h"
    part_cc_patched = patch_root / "rings/dsp/part.cc"
    part_h_patched.parent.mkdir(parents=True, exist_ok=True)
    part_h = part_h_original.read_text()
    for line in (
        '#include "rings/dsp/fx/reverb.h"',
        "  RESONATOR_MODEL_STRING_AND_REVERB,",
        "  Reverb reverb_;",
    ):
        if line not in part_h.splitlines():
            raise SystemExit("expected upstream Rings Part header line not found: " + line)
    part_h = "\n".join(line for line in part_h.splitlines()
                       if line not in (
                           '#include "rings/dsp/fx/reverb.h"',
                           "  RESONATOR_MODEL_STRING_AND_REVERB,",
                           "  Reverb reverb_;",
                       )) + "\n"
    signature = "  void Init(uint16_t* reverb_buffer);"
    if signature not in part_h:
        raise SystemExit("expected upstream Rings Init declaration not found")
    part_h_patched.write_text(part_h.replace(signature, "  void Init();"))

    part_cc = part_cc_original.read_text()
    part_cc = part_cc.replace("void Part::Init(uint16_t* reverb_buffer) {", "void Part::Init() {")
    lines = part_cc.splitlines()
    lines = [line for line in lines if line.strip() not in (
        "reverb_.Init(reverb_buffer);",
        "case RESONATOR_MODEL_STRING_AND_REVERB:",
        "1.4f,  // RESONATOR_MODEL_STRING_AND_REVERB",
    )]
    part_cc = "\n".join(lines) + "\n"
    has_dispersion_old = (
        "bool has_dispersion = model_ == RESONATOR_MODEL_STRING || " + chr(92) +
        "\n              model_ == RESONATOR_MODEL_STRING_AND_REVERB;"
    )
    if has_dispersion_old not in part_cc:
        raise SystemExit("expected Rings String dispersion selector not found")
    part_cc = part_cc.replace(has_dispersion_old, "bool has_dispersion = model_ == RESONATOR_MODEL_STRING;")
    damping_block = (
        "    if (model_ == RESONATOR_MODEL_STRING_AND_REVERB) {\n"
        "      damping *= (2.0f - damping);\n"
        "    }\n"
    )
    if damping_block not in part_cc:
        raise SystemExit("expected Rings String-and-Reverb damping block not found")
    part_cc = part_cc.replace(damping_block, "")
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
        raise SystemExit("expected Rings String-and-Reverb processing block not found")
    part_cc = part_cc.replace(reverb_block, "")
    if "RESONATOR_MODEL_STRING_AND_REVERB" in part_cc or "reverb_" in part_cc:
        raise SystemExit("Rings Reverb references remain in five-model source overlay")
    part_cc_patched.write_text(part_cc)

    # Copy the Resonator translation unit/header so the additive event API
    # is compiled from the same generated five-model source tree as Part.
    resonator_h_original = eur / "rings/dsp/resonator.h"
    resonator_cc_original = eur / "rings/dsp/resonator.cc"
    resonator_h_patched = patch_root / "rings/dsp/resonator.h"
    resonator_cc_patched = patch_root / "rings/dsp/resonator.cc"
    resonator_h_patched.parent.mkdir(parents=True, exist_ok=True)
    resonator_h_patched.write_text(resonator_h_original.read_text())
    resonator_cc_patched.write_text(resonator_cc_original.read_text())

    # Copy the remaining Rings headers/translation unit modified by the host
    # overlays. All overlay scripts operate only inside this generated tree.
    onset_header_patched = patch_root / "rings/dsp/onset_detector.h"
    onset_header_patched.write_text(
        (eur / "rings/dsp/onset_detector.h").read_text())
    fm_header_patched = patch_root / "rings/dsp/fm_voice.h"
    fm_source_patched = patch_root / "rings/dsp/fm_voice.cc"
    fm_header_patched.write_text((eur / "rings/dsp/fm_voice.h").read_text())
    fm_source_patched.write_text((eur / "rings/dsp/fm_voice.cc").read_text())
    plucker_header_patched = patch_root / "rings/dsp/plucker.h"
    plucker_header_patched.write_text((eur / "rings/dsp/plucker.h").read_text())

    # Apply the same Rings overlays and in the same order as the host harness,
    # but only to the generated target source-patch tree.
    overlay_env = os.environ.copy()
    overlay_env["RINGS_DSP_ROOT"] = str(patch_root / "rings/dsp")
    overlay_env["RINGS_SCHEDULER_HEADER"] = "rings_voice_event_scheduler.h"
    parameter_interpolator_original = (
        ROOT / "third_party" / "stmlib" / "dsp" / "parameter_interpolator.h")
    parameter_interpolator_patched = (
        patch_root / "stmlib" / "dsp" / "parameter_interpolator.h")
    parameter_interpolator_patched.parent.mkdir(parents=True, exist_ok=True)
    parameter_interpolator_patched.write_text(
        parameter_interpolator_original.read_text())
    overlay_env["STMLIB_DSP_ROOT"] = str(patch_root / "stmlib/dsp")
    overlays = [
        ROOT / "tools" / "apply_rings_event_api.py",
        ROOT / "tools" / "apply_rings_modal_voice_timeline.py",
        ROOT / "tools" / "apply_rings_fm_event_cursor.py",
        ROOT / "tools" / "apply_rings_plucker_event_cursor.py",
        ROOT / "tools" / "apply_rings_string_frequency_cursor.py",
        ROOT / "tools" / "apply_rings_fm_frequency_cursor.py",
        ROOT / "tools" / "apply_rings_part_pitch_events.py",
    ]
    # build.py and the target-link workflow may already have expanded this
    # header in the pinned source tree before it was copied. Apply it here
    # only when the generated copy is still pristine.
    if "kMaxOnsetBlockSize" not in onset_header_patched.read_text():
        overlays.insert(0, ROOT / "tools" / "apply_rings_onset_block.py")
    for overlay in overlays:
        result = subprocess.run(
            [sys.executable, str(overlay)], cwd=ROOT, env=overlay_env,
            text=True, capture_output=True)
        if result.stdout:
            print(result.stdout, end="")
        if result.stderr:
            print(result.stderr, end="", file=sys.stderr)
        if result.returncode:
            raise SystemExit("Rings target overlay failed: " + overlay.name)

    sources = [clouds_patched if p == clouds_original else
               part_cc_patched if p == part_cc_original else
               string_patched if p == string_original else
               resonator_cc_patched if p == resonator_cc_original else
               fm_source_patched if p == eur / "rings/dsp/fm_voice.cc" else p
               for p in sources]
    BUILD.mkdir(parents=True, exist_ok=True)
    common = [
        "-target", "pi32v2", "-mcpu=r3", "-mfprev1", os.environ.get("FELUCCA_CODE_OPT", "-Os"), "-std=gnu++11", "-DTEST",
        "-fno-math-errno", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
        "-fno-use-cxa-atexit", "-nostdinc++", "-ffunction-sections", "-fdata-sections",
        "-Wall", "-Wno-unused-function", "-Wno-unused-variable", "-Wno-unused-local-typedef",
        "-Wframe-larger-than=1024", "-Ibuild/upstream-dsp-compile/source-patches", "-Ifirmware/cxx", "-Ifirmware/src", "-Ifirmware/sys",
        "-Ithird_party", "-Ithird_party/eurorack",
        "-isystem", "/opt/jieli/pi32v2/include" if os.environ.get("JIELI_DOCKER", "0") == "1" else str(TOOLCHAIN / "pi32v2/include"),
    ]
    if os.environ.get("MARBLES_ONLY") != "1":
        for src in sources:
            rel = src.relative_to(ROOT)
            obj = BUILD / (str(rel).replace("/", "__") + ".o")
            obj.parent.mkdir(parents=True, exist_ok=True)
            invoke([*common, "-c", str(rel), "-o", str(obj.relative_to(ROOT))])
    # Marbles' distributions.h uses std::upper_bound but the FM-1 target build
    # intentionally uses -nostdinc++ and has no standard C++ algorithm header.
    # Replace that one operation with an equivalent bounded binary search in a
    # build-only overlay; never edit the pinned upstream submodule.
    marbles_header_original = eur / "marbles/random/distributions.h"
    marbles_header = patch_root / "marbles/random/distributions.h"
    marbles_header.parent.mkdir(parents=True, exist_ok=True)
    marbles_header_text = marbles_header_original.read_text()
    upper_bound_call = "    int n = std::upper_bound(&cdf_[1], &cdf_[num_tokens_ + 1], u) - &cdf_[0];"
    upper_bound_replacement = """    int lower = 1;
    int upper = num_tokens_ + 1;
    while (lower < upper) {
      int middle = lower + (upper - lower) / 2;
      if (u < cdf_[middle]) {
        upper = middle;
      } else {
        lower = middle + 1;
      }
    }
    int n = lower;"""
    if upper_bound_call not in marbles_header_text:
        raise SystemExit("expected pinned Marbles upper_bound call was not found")
    marbles_header_text = marbles_header_text.replace(upper_bound_call, upper_bound_replacement, 1)
    marbles_header.write_text(marbles_header_text)

    # Compile the pinned Marbles algorithm core for pi32v2 as an isolated gate.
    # Do not compile the STM32 application wrapper, drivers, UI, or storage backend,
    # and do not add these objects to the Rings/Clouds firmware link manifest.
    marbles_sources = [
        eur / "marbles/random/discrete_distribution_quantizer.cc",
        eur / "marbles/random/lag_processor.cc",
        eur / "marbles/random/output_channel.cc",
        eur / "marbles/random/quantizer.cc",
        eur / "marbles/random/t_generator.cc",
        eur / "marbles/random/x_y_generator.cc",
        eur / "marbles/ramp/ramp_extractor.cc",
        eur / "marbles/resources.cc",
    ]
    missing_marbles = [p for p in marbles_sources if not p.is_file()]
    if missing_marbles:
        raise SystemExit("Pinned Marbles core source is missing: " +
                         ", ".join(str(p.relative_to(ROOT)) for p in missing_marbles))
    marbles_build = BUILD / "marbles"
    marbles_build.mkdir(parents=True, exist_ok=True)
    # The existing Rings/Clouds compile pass uses -DTEST for its portable
    # compatibility overlays. Marbles must be checked in production mode:
    # the stmlib overlay above already replaces target-incompatible ARM asm.
    # Compile with the production target flags, without the host-test define.
    marbles_common = [arg for arg in common if arg != "-DTEST"]
    for src in marbles_sources:
        rel = src.relative_to(ROOT)
        obj = marbles_build / (str(rel).replace("/", "__") + ".o")
        invoke([*marbles_common, "-c", str(rel), "-o", str(obj.relative_to(ROOT))])
    print(f"PASS: compiled {len(marbles_sources)} pinned Marbles algorithm/resource translation units for pi32v2 (compile-only; not linked).")
    # Compile the FM-1 wrapper against the real pinned upstream declarations.
    # This catches API/layout drift without linking or activating the generators.
    adapter_smoke = ROOT / "tools" / "cpp_smoke" / "marbles_upstream_adapter_smoke.cc"
    adapter_smoke_obj = marbles_build / "marbles_upstream_adapter_smoke.o"
    invoke([*marbles_common, "-c", str(adapter_smoke.relative_to(ROOT)),
            "-o", str(adapter_smoke_obj.relative_to(ROOT))])
    print("PASS: compiled FM-1 Marbles upstream adapter wrapper (compile-only; not linked).")
    if os.environ.get("MARBLES_ONLY") == "1":
        return

    # Measure both the untouched six-model upstream class and the five-model FM-1 overlay.
    # Each probe is compile-time symbol extent only; neither constructs a DSP object.
    upstream_size_src = ROOT / "tools" / "cpp_smoke" / "size_probe.cc"
    upstream_size_obj = BUILD / "size_probe_upstream.o"
    upstream_common = [x for x in common if x != "-Ibuild/upstream-dsp-compile/source-patches"]
    invoke([*upstream_common, "-c", str(upstream_size_src.relative_to(ROOT)),
            "-o", str(upstream_size_obj.relative_to(ROOT))])

    five_size_src = ROOT / "tools" / "cpp_smoke" / "size_probe_five_model.cc"
    five_size_obj = BUILD / "size_probe_five_model.o"
    # Match the real firmware link: TEST changes the target class layout, so
    # the diagnostic storage size must be measured without the host-test define.
    five_size_common = [x for x in common if x != "-DTEST"]
    invoke([*five_size_common, "-c", str(five_size_src.relative_to(ROOT)),
            "-o", str(five_size_obj.relative_to(ROOT))])

    docker = os.environ.get("JIELI_DOCKER", "0" if platform.system() == "Linux" and platform.machine() in ("x86_64", "AMD64") else "1") == "1"
    if docker:
        dump_prefix = ["docker", "run", "--rm", "--platform", "linux/amd64",
                       "-v", f"{ROOT}:/work", "-v", f"{TOOLCHAIN}:/opt/jieli:ro",
                       "-w", "/work", DOCKER_IMAGE, "/opt/jieli/common/bin/objdump", "-t"]
    else:
        dump_prefix = [str(TOOLCHAIN / "common/bin/objdump"), "-t"]
    sizes = {}
    wanted = {
        "ric_upstream_size_rings_part", "ric_upstream_size_rings_string",
        "ric_upstream_size_rings_strummer", "ric_upstream_size_clouds_processor",
        "ric_five_size_rings_part", "ric_five_size_rings_string",
        "ric_five_size_rings_strummer", "ric_five_size_clouds_processor",
    }
    for obj in (upstream_size_obj, five_size_obj):
        dumped = subprocess.run([*dump_prefix, str(obj.relative_to(ROOT))],
                                cwd=ROOT, text=True, capture_output=True)
        if dumped.returncode:
            sys.stderr.write(dumped.stdout + dumped.stderr)
            raise SystemExit("could not read target DSP sizeof symbols")
        for line in dumped.stdout.splitlines():
            fields = line.split()
            if len(fields) >= 5 and fields[-1] in wanted:
                sizes[fields[-1]] = int(fields[-2], 16)
    missing = wanted - sizes.keys()
    if missing:
        raise SystemExit("missing target sizeof symbols: " + ", ".join(sorted(missing)))
    for name in sorted(sizes):
        print(f"TARGET SIZE {name}: {sizes[name]} bytes")

    if "--link-objects" in sys.argv:
        # Recompile the exact patched source set without the host-test-only TEST define.
        # These objects are consumed by the real FM-1 app link; no audio routing is added.
        link_build = ROOT / "build" / ("rings-only-link" if RINGS_ONLY else "rings-clouds-link")
        link_build.mkdir(parents=True, exist_ok=True)
        link_common = [x for x in common if x != "-DTEST"]
        if RINGS_ONLY:
            link_common.append("-DRIC_RINGS_ONLY=1")
        link_objects = []
        for src in sources:
            rel = src.relative_to(ROOT)
            obj = link_build / (str(rel).replace("/", "__") + ".o")
            obj.parent.mkdir(parents=True, exist_ok=True)
            invoke([*link_common, "-Ifirmware/src", "-c", str(rel),
                    "-o", str(obj.relative_to(ROOT))])
            link_objects.append(obj)
        bridge_src = ROOT / "firmware" / "cxx" / "rings_clouds_abi.cc"
        bridge_obj = link_build / "rings_clouds_abi.o"
        invoke([*link_common, "-Ifirmware/src", "-c",
                str(bridge_src.relative_to(ROOT)), "-o", str(bridge_obj.relative_to(ROOT))])
        link_objects.append(bridge_obj)
        (link_build / "objects.txt").write_text(
            "\n".join(str(p.relative_to(ROOT)) for p in link_objects) + "\n")
        label = "Rings-only" if RINGS_ONLY else "Rings/Clouds"
        print(f"LINK OBJECTS: {len(link_objects)} {label} DSP and C ABI objects in {link_build.relative_to(ROOT)}/objects.txt")
    label = "Rings-only" if RINGS_ONLY else "Rings/Clouds"
    print(f"PASS: compiled {len(sources)} pinned {label}/stmlib C++ translation units for pi32v2.")
    if "--link-objects" in sys.argv:
        print("DSP link objects prepared for the FM-1 app link; no DSP objects are constructed or processed.")
    else:
        print("Compile-only: no DSP objects are constructed, linked into firmware, or run.")
    

if __name__ == "__main__":
    main()
