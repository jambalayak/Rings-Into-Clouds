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
    clouds_patched.write_text("\n".join(line for line in clouds_text.splitlines() if line.strip() != debug_include) + "\n")

    # Keep the stock Clouds granular processor, but compile out the unused Stretch,
    # Looping Delay and Spectral playback engines. The Rings effect uses granular
    # playback only; retain stereo buffers, 16-bit resolution, feedback, diffusion,
    # and the Clouds reverb. The persistent-state layout is unchanged.
    clouds_header_original = eur / "clouds/dsp/granular_processor.h"
    clouds_header_patched = patch_root / "clouds/dsp/granular_processor.h"
    clouds_header = clouds_header_original.read_text()
    for line in (
        '#include "clouds/dsp/correlator.h"',
        '#include "clouds/dsp/fx/pitch_shifter.h"',
        '#include "clouds/dsp/looping_sample_player.h"',
        '#include "clouds/dsp/pvoc/phase_vocoder.h"',
        '#include "clouds/dsp/wsola_sample_player.h"',
        "  Correlator correlator_;",
        "  WSOLASamplePlayer ws_player_;",
        "  LoopingSamplePlayer looper_;",
        "  PhaseVocoder phase_vocoder_;",
        "  PitchShifter pitch_shifter_;",
        "  stmlib::Svf hp_filter_[2];",
        "  stmlib::Svf lp_filter_[2];",
    ):
        if line not in clouds_header.splitlines():
            raise SystemExit("expected upstream Clouds granular header line not found: " + line)
        clouds_header = "\n".join(x for x in clouds_header.splitlines() if x != line) + "\n"
    mode_setter = """  inline void set_playback_mode(PlaybackMode playback_mode) {
    playback_mode_ = playback_mode;
  }"""
    if mode_setter not in clouds_header:
        raise SystemExit("expected Clouds playback-mode setter not found")
    clouds_header = clouds_header.replace(mode_setter, """  inline void set_playback_mode(PlaybackMode playback_mode) {
    (void)playback_mode;
    playback_mode_ = PLAYBACK_MODE_GRANULAR;
  }""")
    clouds_header_patched.parent.mkdir(parents=True, exist_ok=True)
    clouds_header_patched.write_text(clouds_header)

    def replace_clouds_method(source, start_marker, end_marker, replacement, label):
        start = source.find(start_marker)
        end = source.find(end_marker, start + len(start_marker)) if start >= 0 else -1
        if start < 0 or end < 0:
            raise SystemExit("expected upstream Clouds method boundary not found: " + label)
        return source[:start] + replacement + "\n\n" + source[end:]

    clouds_text = clouds_patched.read_text()
    init_channels = "  num_channels_ = 2;"
    if clouds_text.count(init_channels) != 1:
        raise SystemExit("expected Clouds stereo initialization was not found")
    clouds_text = clouds_text.replace(
        init_channels,
        init_channels + "\n  playback_mode_ = PLAYBACK_MODE_GRANULAR;\n  silence_ = false;")
    clouds_text = replace_clouds_method(
        clouds_text,
        "void GranularProcessor::ResetFilters() {",
        "void GranularProcessor::ProcessGranular(",
        """void GranularProcessor::ResetFilters() {
      for (int32_t i = 0; i < 2; ++i) {
        fb_filter_[i].Init();
      }
    }""",
        "ResetFilters")
    clouds_text = replace_clouds_method(
        clouds_text,
        "void GranularProcessor::ProcessGranular(",
        "void GranularProcessor::Process(",
        """void GranularProcessor::ProcessGranular(
        FloatFrame* input,
        FloatFrame* output,
        size_t size) {
      const float* input_samples = &input[0].l;
      for (int32_t i = 0; i < num_channels_; ++i) {
        if (resolution() == 8) {
          buffer_8_[i].WriteFade(
              &input_samples[i], size, 2, !parameters_.freeze);
        } else {
          buffer_16_[i].WriteFade(
              &input_samples[i], size, 2, !parameters_.freeze);
        }
      }

      if (resolution() == 8) {
        player_.Play(buffer_8_, parameters_, &output[0].l, size);
      } else {
        player_.Play(buffer_16_, parameters_, &output[0].l, size);
      }
    }""",
        "ProcessGranular")
    clouds_text = replace_clouds_method(
        clouds_text,
        "void GranularProcessor::Process(",
        "void GranularProcessor::PreparePersistentData()",
        """void GranularProcessor::Process(
        ShortFrame* input,
        ShortFrame* output,
        size_t size) {
      if (bypass_) {
        copy(&input[0], &input[size], &output[0]);
        return;
      }

      if (silence_ || reset_buffers_ ||
          previous_playback_mode_ != playback_mode_) {
        short* output_samples = &output[0].l;
        fill(&output_samples[0], &output_samples[size << 1], 0);
        return;
      }

      for (size_t i = 0; i < size; ++i) {
        in_[i].l = static_cast<float>(input[i].l) / 32768.0f;
        in_[i].r = static_cast<float>(input[i].r) / 32768.0f;
      }
      if (num_channels_ == 1) {
        for (size_t i = 0; i < size; ++i) {
          in_[i].l = (in_[i].l + in_[i].r) * 0.5f;
          in_[i].r = in_[i].l;
        }
      }

      ONE_POLE(freeze_lp_, parameters_.freeze ? 1.0f : 0.0f, 0.0005f)
      float feedback = parameters_.feedback;
      float cutoff = (20.0f + 100.0f * feedback * feedback) / sample_rate();
      fb_filter_[0].set_f_q<FREQUENCY_FAST>(cutoff, 1.0f);
      fb_filter_[1].set(fb_filter_[0]);
      fb_filter_[0].Process<FILTER_MODE_HIGH_PASS>(&fb_[0].l, &fb_[0].l, size, 2);
      fb_filter_[1].Process<FILTER_MODE_HIGH_PASS>(&fb_[0].r, &fb_[0].r, size, 2);
      float fb_gain = feedback * (1.0f - freeze_lp_);
      for (size_t i = 0; i < size; ++i) {
        in_[i].l += fb_gain * (
            SoftLimit(fb_gain * 1.4f * fb_[i].l + in_[i].l) - in_[i].l);
        in_[i].r += fb_gain * (
            SoftLimit(fb_gain * 1.4f * fb_[i].r + in_[i].r) - in_[i].r);
      }

      if (low_fidelity_) {
        size_t downsampled_size = size / kDownsamplingFactor;
        src_down_.Process(in_, in_downsampled_, size);
        ProcessGranular(in_downsampled_, out_downsampled_, downsampled_size);
        src_up_.Process(out_downsampled_, out_, downsampled_size);
      } else {
        ProcessGranular(in_, out_, size);
      }

      float texture = parameters_.texture;
      float diffusion = texture > 0.75f ? (texture - 0.75f) * 4.0f : 0.0f;
      diffuser_.set_amount(diffusion);
      diffuser_.Process(out_, size);

      copy(&out_[0], &out_[size], &fb_[0]);

      float reverb_amount = parameters_.reverb * 0.95f;
      reverb_amount += feedback * (2.0f - feedback) * freeze_lp_;
      CONSTRAIN(reverb_amount, 0.0f, 1.0f);
      reverb_.set_amount(reverb_amount * 0.54f);
      reverb_.set_diffusion(0.7f);
      reverb_.set_time(0.35f + 0.63f * reverb_amount);
      reverb_.set_input_gain(0.2f);
      reverb_.set_lp(0.6f + 0.37f * feedback);
      reverb_.Process(out_, size);

      const float post_gain = 1.2f;
      ParameterInterpolator dry_wet_mod(&dry_wet_, parameters_.dry_wet, size);
      for (size_t i = 0; i < size; ++i) {
        float dry_wet = dry_wet_mod.Next();
        float fade_in = Interpolate(lut_xfade_in, dry_wet, 16.0f);
        float fade_out = Interpolate(lut_xfade_out, dry_wet, 16.0f);
        float l = static_cast<float>(input[i].l) / 32768.0f * fade_out;
        float r = static_cast<float>(input[i].r) / 32768.0f * fade_out;
        l += out_[i].l * post_gain * fade_in;
        r += out_[i].r * post_gain * fade_in;
        output[i].l = SoftConvert(l);
        output[i].r = SoftConvert(r);
      }
    }""",
        "Process")
    clouds_text = replace_clouds_method(
        clouds_text,
        "void GranularProcessor::PreparePersistentData() {",
        "void GranularProcessor::GetPersistentData(",
        """void GranularProcessor::PreparePersistentData() {
      persistent_state_.write_head[0] = low_fidelity_ ?
          buffer_8_[0].head() : buffer_16_[0].head();
      persistent_state_.write_head[1] = low_fidelity_ ?
          buffer_8_[1].head() : buffer_16_[1].head();
      persistent_state_.quality = quality();
      persistent_state_.spectral = 0;
    }""",
        "PreparePersistentData")
    clouds_text = replace_clouds_method(
        clouds_text,
        "bool GranularProcessor::LoadPersistentData(",
        "void GranularProcessor::Prepare()",
        """bool GranularProcessor::LoadPersistentData(const uint32_t* data) {
      silence_ = true;
      PersistentBlock block[4];
      size_t num_blocks;
      GetPersistentData(block, &num_blocks);

      for (size_t i = 0; i < num_blocks; ++i) {
        if (block[i].tag != data[0] || block[i].size != data[1]) {
          silence_ = false;
          return false;
        }
        data += 2;
        memcpy(block[i].data, data, block[i].size);
        data += block[i].size / sizeof(uint32_t);

        if (i == 0) {
          set_quality(persistent_state_.quality);
          Prepare();
          GetPersistentData(block, &num_blocks);
        }
      }

      if (low_fidelity_) {
        buffer_8_[0].Resync(persistent_state_.write_head[0]);
        buffer_8_[1].Resync(persistent_state_.write_head[1]);
      } else {
        buffer_16_[0].Resync(persistent_state_.write_head[0]);
        buffer_16_[1].Resync(persistent_state_.write_head[1]);
      }
      parameters_.freeze = true;
      silence_ = false;
      return true;
    }""",
        "LoadPersistentData")
    clouds_text = replace_clouds_method(
        clouds_text,
        "void GranularProcessor::Prepare() {",
        "}  // namespace clouds",
        """void GranularProcessor::Prepare() {
      if (!reset_buffers_) {
        return;
      }

      parameters_.freeze = false;
      void* buffer[2];
      size_t buffer_size[2];
      void* workspace;
      size_t workspace_size;
      if (num_channels_ == 1) {
        buffer[0] = buffer_[0];
        buffer_size[0] = buffer_size_[0];
        buffer[1] = NULL;
        buffer_size[1] = 0;
        workspace = buffer_[1];
        workspace_size = buffer_size_[1];
      } else {
        buffer_size[0] = buffer_size[1] = buffer_size_[1];
        buffer[0] = buffer_[0];
        buffer[1] = buffer_[1];
        workspace_size = buffer_size_[0] - buffer_size_[1];
        workspace = static_cast<uint8_t*>(buffer[0]) + buffer_size[0];
      }

      BufferAllocator allocator(workspace, workspace_size);
      diffuser_.Init(allocator.Allocate<float>(2048));
      reverb_.Init(allocator.Allocate<uint16_t>(16384));

      for (int32_t i = 0; i < num_channels_; ++i) {
        if (resolution() == 8) {
          buffer_8_[i].Init(buffer[i], buffer_size[i], tail_buffer_[i]);
        } else {
          buffer_16_[i].Init(buffer[i], buffer_size[i] >> 1, tail_buffer_[i]);
        }
      }
      int32_t num_grains = (num_channels_ == 1 ? 40 : 32) *
          (low_fidelity_ ? 23 : 16) >> 4;
      player_.Init(num_channels_, num_grains);
      ResetFilters();
      reset_buffers_ = false;
      playback_mode_ = PLAYBACK_MODE_GRANULAR;
      previous_playback_mode_ = PLAYBACK_MODE_GRANULAR;
    }""",
        "Prepare")
    clouds_patched.write_text(clouds_text)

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
               part_cc_patched if p == part_cc_original else p for p in sources]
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
