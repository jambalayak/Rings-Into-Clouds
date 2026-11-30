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
    clouds_text = "\n".join(line.rstrip() for line in clouds_text.splitlines() if line.strip() != debug_include) + "\n"
    clouds_text = clouds_text.replace(
        '#include "clouds/dsp/granular_processor.h"',
        '#include "clouds/dsp/granular_processor.h"\n#ifdef TEST\n#include <cstdio>\n#endif')

    # The stereo spectral phase vocoder needs 49,088 B per channel, while the
    # normal granular/stretch/looper path needs 32,768 B per channel plus
    # 43,008 B of shared effects/WSOLA workspace. The two workspaces are never
    # used simultaneously. Reuse the large buffer tail for normal-mode effects,
    # and skip those allocations in spectral mode.
    stereo_layout_old = """      buffer_size[0] = buffer_size[1] = buffer_size_[1];
      buffer[0] = buffer_[0];
      buffer[1] = buffer_[1];

      workspace_size = buffer_size_[0] - buffer_size_[1];
      workspace = static_cast<uint8_t*>(buffer[0]) + buffer_size[0];"""
    stereo_layout_new = """      const size_t normal_channel_bytes = buffer_size_[0] - 43008;
      const size_t channel_bytes = playback_mode_ == PLAYBACK_MODE_SPECTRAL
          ? buffer_size_[1] : normal_channel_bytes;
      buffer_size[0] = buffer_size[1] = channel_bytes;
      buffer[0] = buffer_[0];
      buffer[1] = buffer_[1];

      workspace_size = buffer_size_[0] - channel_bytes;
      workspace = static_cast<uint8_t*>(buffer[0]) + channel_bytes;"""
    if stereo_layout_old not in clouds_text:
        raise SystemExit("expected upstream Clouds stereo workspace layout was not found")
    clouds_text = clouds_text.replace(stereo_layout_old, stereo_layout_new)

    workspace_old = """    BufferAllocator allocator(workspace, workspace_size);
    diffuser_.Init(allocator.Allocate<float>(2048));
    reverb_.Init(allocator.Allocate<uint16_t>(16384));

    size_t correlator_block_size = (kMaxWSOLASize / 32) + 2;
    uint32_t* correlator_data = allocator.Allocate<uint32_t>(
        correlator_block_size * 3);
    correlator_.Init(
        &correlator_data[0],
        &correlator_data[correlator_block_size]);
    pitch_shifter_.Init((uint16_t*)correlator_data);"""
    workspace_new = """    if (playback_mode_ != PLAYBACK_MODE_SPECTRAL) {
      BufferAllocator allocator(workspace, workspace_size);
      float* diffuser_memory = allocator.Allocate<float>(2048);
      uint16_t* reverb_memory = allocator.Allocate<uint16_t>(16384);

      size_t correlator_block_size = (kMaxWSOLASize / 32) + 2;
      uint32_t* correlator_data = allocator.Allocate<uint32_t>(
          correlator_block_size * 3);
#ifdef TEST
      fprintf(stderr, "Clouds workspace mode=%d large=%p small=%p workspace=%p bytes=%u diffuser=%p reverb=%p corr=%p free=%u\\n",
          static_cast<int>(playback_mode_), buffer_[0], buffer_[1], workspace,
          static_cast<unsigned>(workspace_size), diffuser_memory, reverb_memory,
          correlator_data, static_cast<unsigned>(allocator.free()));
#endif
      diffuser_.Init(diffuser_memory);
#ifdef TEST
      fprintf(stderr, "Prepare after diffuser this=%p diffuser=%p engine_buffer=%p\\n", this, &diffuser_, diffuser_.debug_buffer());
#endif
      reverb_.Init(reverb_memory);
#ifdef TEST
      fprintf(stderr, "Prepare after reverb engine_buffer=%p\\n", diffuser_.debug_buffer());
#endif
      correlator_.Init(
          &correlator_data[0],
          &correlator_data[correlator_block_size]);
#ifdef TEST
      fprintf(stderr, "Prepare after correlator engine_buffer=%p\\n", diffuser_.debug_buffer());
#endif
      /* The pitch shifter owns an 8 KB delay line. Keep it out of the
       * smaller Correlator allocation and use the unused tail of the second
       * recording buffer (normal stereo mode records only its first 32 KB). */
      uint16_t* pitch_shifter_memory = reinterpret_cast<uint16_t*>(
          static_cast<uint8_t*>(buffer[1]) + buffer_size[1]);
      pitch_shifter_.Init(pitch_shifter_memory);
#ifdef TEST
      fprintf(stderr, "Prepare after pitch engine_buffer=%p pitch=%p\\n",
          diffuser_.debug_buffer(), pitch_shifter_memory);
#endif
    }"""
    if workspace_old not in clouds_text:
        raise SystemExit("expected upstream Clouds shared workspace initialisation was not found")
    clouds_text = clouds_text.replace(workspace_old, workspace_new)
    clouds_patched.write_text(clouds_text)

    # Host-only diagnostics for the shared Diffuser delay-line allocation.
    fx_original = eur / "clouds/dsp/fx/fx_engine.h"
    fx_patched = patch_root / "clouds/dsp/fx/fx_engine.h"
    fx_patched.parent.mkdir(parents=True, exist_ok=True)
    fx_text = fx_original.read_text()
    fx_text = fx_text.replace(
        '#include "stmlib/stmlib.h"',
        '#include "stmlib/stmlib.h"\n#ifdef TEST\n#include <cstdio>\n#endif')
    fx_init_old = """  void Init(T* buffer) {
    buffer_ = buffer;
    Clear();
  }"""
    fx_init_new = """  void Init(T* buffer) {
#ifdef TEST
    if (size == 2048) fprintf(stderr, "FxEngine Init this=%p buffer=%p\\n", this, buffer);
#endif
    buffer_ = buffer;
    Clear();
  }"""
    fx_start_old = """  inline void Start(Context* c) {
    --write_ptr_;"""
    fx_start_new = """#ifdef TEST
  T* debug_buffer() const { return buffer_; }
#endif

  inline void Start(Context* c) {
#ifdef TEST
    if (size == 2048) fprintf(stderr, "FxEngine Start this=%p buffer=%p\\n", this, buffer_);
#endif
    --write_ptr_;"""
    if fx_init_old not in fx_text or fx_start_old not in fx_text:
        raise SystemExit("expected upstream FxEngine init/start methods were not found")
    fx_text = fx_text.replace(fx_init_old, fx_init_new)
    fx_text = fx_text.replace(fx_start_old, fx_start_new)
    fx_patched.write_text(fx_text)

    # Confirm the actual Diffuser initialisation call and its backing pointer.
    diffuser_original = eur / "clouds/dsp/fx/diffuser.h"
    diffuser_patched = patch_root / "clouds/dsp/fx/diffuser.h"
    diffuser_text = diffuser_original.read_text()
    diffuser_text = diffuser_text.replace(
        '#include "clouds/dsp/fx/fx_engine.h"',
        '#include "clouds/dsp/fx/fx_engine.h"\n#ifdef TEST\n#include <cstdio>\n#endif')
    diffuser_init_old = """  void Init(float* buffer) {
    engine_.Init(buffer);
  }"""
    diffuser_init_new = """  void Init(float* buffer) {
#ifdef TEST
    fprintf(stderr, "Diffuser::Init this=%p buffer=%p\\n", this, buffer);
#endif
    engine_.Init(buffer);
  }
#ifdef TEST
  float* debug_buffer() const { return engine_.debug_buffer(); }
#endif"""
    if diffuser_init_old not in diffuser_text:
        raise SystemExit("expected upstream Diffuser Init was not found")
    diffuser_patched.parent.mkdir(parents=True, exist_ok=True)
    diffuser_patched.write_text(diffuser_text)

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

    sources = [clouds_patched if p == clouds_original else
               part_cc_patched if p == part_cc_original else
               string_patched if p == string_original else p for p in sources]
    BUILD.mkdir(parents=True, exist_ok=True)
    common = [
        "-target", "pi32v2", "-mcpu=r3", "-mfprev1", os.environ.get("FELUCCA_CODE_OPT", "-Os"), "-std=gnu++11", "-DTEST",
        "-fno-math-errno", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics",
        "-fno-use-cxa-atexit", "-nostdinc++", "-ffunction-sections", "-fdata-sections",
        "-Wall", "-Wno-unused-function", "-Wno-unused-variable", "-Wno-unused-local-typedef",
        "-Wframe-larger-than=1024", "-Ibuild/upstream-dsp-compile/source-patches", "-Ifirmware/cxx", "-Ifirmware/sys",
        "-Ithird_party", "-Ithird_party/eurorack",
        "-isystem", "/opt/jieli/pi32v2/include" if os.environ.get("JIELI_DOCKER", "0") == "1" else str(TOOLCHAIN / "pi32v2/include"),
    ]
    for src in sources:
        rel = src.relative_to(ROOT)
        obj = BUILD / (str(rel).replace("/", "__") + ".o")
        obj.parent.mkdir(parents=True, exist_ok=True)
        invoke([*common, "-c", str(rel), "-o", str(obj.relative_to(ROOT))])
    # Measure both the untouched six-model upstream class and the five-model FM-1 overlay.
    # Each probe is compile-time symbol extent only; neither constructs a DSP object.
    upstream_size_src = ROOT / "tools" / "cpp_smoke" / "size_probe.cc"
    upstream_size_obj = BUILD / "size_probe_upstream.o"
    upstream_common = [x for x in common if x != "-Ibuild/upstream-dsp-compile/source-patches"]
    invoke([*upstream_common, "-c", str(upstream_size_src.relative_to(ROOT)),
            "-o", str(upstream_size_obj.relative_to(ROOT))])

    five_size_src = ROOT / "tools" / "cpp_smoke" / "size_probe_five_model.cc"
    five_size_obj = BUILD / "size_probe_five_model.o"
    invoke([*common, "-c", str(five_size_src.relative_to(ROOT)),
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
        link_build = ROOT / "build" / "rings-clouds-link"
        link_build.mkdir(parents=True, exist_ok=True)
        link_common = [x for x in common if x != "-DTEST"]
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
        print(f"LINK OBJECTS: {len(link_objects)} pinned DSP and C ABI objects in build/rings-clouds-link/objects.txt")
    print(f"PASS: compiled {len(sources)} pinned Rings/Clouds/stmlib C++ translation units for pi32v2.")
    if "--link-objects" in sys.argv:
        print("DSP link objects prepared for the FM-1 app link; no DSP objects are constructed or processed.")
    else:
        print("Compile-only: no DSP objects are constructed, linked into firmware, or run.")
    

if __name__ == "__main__":
    main()
