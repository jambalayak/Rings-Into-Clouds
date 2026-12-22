#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Create an isolated generated Rings/stmlib tree with TEST-only drain probes."""
from pathlib import Path
import os
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
EURORACK = ROOT / "third_party/eurorack"
STMLIB = EURORACK / "stmlib"
EXPECTED_EURORACK = "08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4"
EXPECTED_STMLIB = "e3bd7c9cc00e4364166f9905c0509b6ffd0535ec"
DEST_VALUE = os.environ.get("RINGS_HOST_ROOT")
if not DEST_VALUE:
    raise SystemExit("set RINGS_HOST_ROOT to a fresh generated host-test directory")
DEST = Path(DEST_VALUE)

def revision(path):
    return subprocess.check_output(["git", "-C", str(path), "rev-parse", "HEAD"],
                                   text=True).strip()

if revision(EURORACK) != EXPECTED_EURORACK:
    raise SystemExit("unexpected pinned eurorack revision")
if revision(STMLIB) != EXPECTED_STMLIB:
    raise SystemExit("unexpected pinned stmlib revision")
if DEST.exists() and any(DEST.iterdir()):
    raise SystemExit("RINGS_HOST_ROOT must be empty; refusing to overwrite generated files")
DEST.mkdir(parents=True, exist_ok=True)
(DEST / "rings").mkdir()
(DEST / "stmlib").mkdir()
shutil.copytree(EURORACK / "rings/dsp", DEST / "rings/dsp")
# TEST-only active-mode count: Resonator filters above the last computed mode
# are not processed and must not keep a lane artificially alive forever.
resonator_header = DEST / "rings/dsp/resonator.h"
resonator_text = resonator_header.read_text()
resonator_text = resonator_text.replace(
    "  DISALLOW_COPY_AND_ASSIGN(Resonator);",
    "#ifdef TEST\n  int32_t host_num_modes_;\n#endif\n"
    "  DISALLOW_COPY_AND_ASSIGN(Resonator);")
resonator_header.write_text(resonator_text)
resonator_source = DEST / "rings/dsp/resonator.cc"
resonator_text = resonator_source.read_text()
resonator_text = resonator_text.replace(
    "  set_resolution(kMaxModes);",
    "  set_resolution(kMaxModes);\n#ifdef TEST\n  host_num_modes_ = 0;\n#endif")
resonator_text = resonator_text.replace(
    "  int32_t num_modes = ComputeFilters();",
    "  int32_t num_modes = ComputeFilters();\n#ifdef TEST\n  host_num_modes_ = num_modes;\n#endif")
resonator_source.write_text(resonator_text)
# Exercise the same lane-local sympathetic-feedback overlay used by the
# target DSP source-generation pipeline. The main host job may already have
# applied it to the pinned checkout before this isolated copy was made.
scratch_header = (DEST / "rings/dsp/part.h").read_text()
if "float sympathetic_resonator_input_[kMaxPolyphony][kMaxBlockSize];" not in scratch_header:
    scratch_overlay_env = os.environ.copy()
    scratch_overlay_env["RINGS_DSP_ROOT"] = str(DEST / "rings/dsp")
    subprocess.run([str(ROOT / "tools/apply_rings_per_voice_scratch.py")],
                   check=True, env=scratch_overlay_env)
else:
    print("Lane-local sympathetic-feedback overlay already present in copied source.")
# Apply the same production FMVoice Init overlay to this isolated generated copy.
fm_overlay_env = os.environ.copy()
fm_overlay_env["RINGS_DSP_ROOT"] = str(DEST / "rings/dsp")
subprocess.run(["python3", str(ROOT / "tools/apply_rings_fm_voice_init_reset.py")],
               check=True, env=fm_overlay_env)
subprocess.run(["python3", str(ROOT / "tools/apply_rings_string_init_phase_reset.py")],
               check=True, env=fm_overlay_env)
subprocess.run(["python3", str(ROOT / "tools/apply_rings_voice_reset.py")],
               check=True, env=fm_overlay_env)
# The project event overlay uses a checkout-relative include. Re-root it
# for the isolated generated copy while keeping the source tree untouched.
part_cc = DEST / "rings/dsp/part.cc"
part_source = part_cc.read_text()
part_source = part_source.replace(
    '"../../../../firmware/src/rings_voice_event_scheduler.h"',
    '"rings_voice_event_scheduler.h"')
part_source = part_source.replace(
    '"../../../../firmware/src/rings_lane_command_cursor.h"',
    '"../../firmware/src/rings_lane_command_cursor.h"')
part_source = part_source.replace(
    '#include "rings/dsp/part.h"',
    '#include "rings/dsp/part.h"\n'
    '#ifdef TEST\n'
    'static double rings_host_modal_post_configure_state[8] = {};\n'
    'static double rings_host_string_post_configure_state[8] = {};\n'
    'static double rings_host_string_delay_post_configure_state = 0.0;\n'
    'static float rings_host_fm_voice_post_configure_previous_sample[8] = {};\n'
    'extern "C" float RingsHostFMVoicePostConfigurePreviousSample(int voice) {\n'
    '  return rings_host_fm_voice_post_configure_previous_sample[voice];\n'
    '}\n'
    'extern "C" double RingsHostStringDelayPostConfigureState() {\n'
    '  return rings_host_string_delay_post_configure_state;\n'
    '}\n'
    'extern "C" double RingsHostModalPostConfigureState(int voice) {\n'
    '  return rings_host_modal_post_configure_state[voice];\n'
    '}\n'
    'extern "C" double RingsHostStringPostConfigureState(int voice) {\n'
    '  return rings_host_string_post_configure_state[voice];\n'
    '}\n'
    '#endif')
part_source = part_source.replace(
    '  ConfigureResonators();',
    '  ConfigureResonators();\n'
    '#ifdef TEST\n'
    '  if (model_ == RESONATOR_MODEL_MODAL) {\n'
    '    for (int32_t voice = 0; voice < polyphony_; ++voice) {\n'
    '      rings_host_modal_post_configure_state[voice] = resonator_[voice].HostModeStateSumSquares();\n'
    '    }\n'
    '  }\n'
    '  if (model_ == RESONATOR_MODEL_STRING || model_ == RESONATOR_MODEL_SYMPATHETIC_STRING || model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {\n'
    '    for (int32_t voice = 0; voice < kNumStrings; ++voice) {\n'
    '      rings_host_string_post_configure_state[voice] = lfo_[voice].HostPhaseStateSumSquares();\n'
    '    }\n'
    '    rings_host_string_delay_post_configure_state = HostStringDelayStateSumSquares();\n'
    '  }\n'
    '  if (model_ == RESONATOR_MODEL_FM_VOICE) {\n'
    '    for (int32_t voice = 0; voice < polyphony_; ++voice) {\n'
    '      rings_host_fm_voice_post_configure_previous_sample[voice] = fm_voice_[voice].HostPreviousSample();\n'
    '    }\n'
    '  }\n'
    '#endif')
part_cc.write_text(part_source)
shutil.copytree(STMLIB / "dsp", DEST / "stmlib/dsp")
shutil.copy2(ROOT / "firmware/src/rings_voice_event_scheduler.h",
             DEST / "rings_voice_event_scheduler.h")
# The owner-addressed Part renderer is compiled from this isolated tree too.
shutil.copytree(ROOT / "firmware/src", DEST / "firmware/src")

def add_accessor(path, class_name, accessor, required_anchor, label):
    source = path.read_text()
    if accessor.split("(")[0].split()[-1] in source:
        print(label + " accessor already present in generated copy")
        return
    start = source.find("class " + class_name + " {")
    if start < 0:
        raise SystemExit("missing " + label + " class")
    pos = source.find(required_anchor, start)
    if pos < 0:
        raise SystemExit("missing " + label + " insertion anchor")
    source = source[:pos] + "\n#ifdef TEST\n" + accessor + "\n#endif\n" + source[pos:]
    path.write_text(source)

# Instrument the generated DelayLine copy with an incremental energy
# accumulator. This mirrors every real Write(), including Allpass writes,
# while the independent HostSumSquares() remains the full-scan oracle.
delay_path = DEST / "stmlib/dsp/delay_line.h"
delay_source = delay_path.read_text()
delay_source = delay_source.replace(
    "  void Reset() {\n    std::fill(&line_[0], &line_[max_delay], T(0));",
    "  void Reset() {\n    host_energy_ = 0.0;\n    std::fill(&line_[0], &line_[max_delay], T(0));")
delay_source = delay_source.replace(
    "  inline void Write(const T sample) {\n    line_[write_ptr_] = sample;",
    "  inline void Write(const T sample) {\n"
    "    const double old_sample = static_cast<double>(line_[write_ptr_]);\n"
    "    const double new_sample = static_cast<double>(sample);\n"
    "    host_energy_ += new_sample * new_sample - old_sample * old_sample;\n"
    "    line_[write_ptr_] = sample;")
delay_source = delay_source.replace(
    " private:\n  size_t write_ptr_;",
    "#ifdef TEST\n"
    " public:\n"
    "  double HostRollingEnergy() const { return host_energy_; }\n"
    " private:\n"
    "  double host_energy_;\n"
    "#endif\n"
    " private:\n  size_t write_ptr_;")
if "HostRollingEnergy()" not in delay_source:
    raise SystemExit("failed to instrument generated DelayLine")
delay_path.write_text(delay_source)

add_accessor(
    DEST / "stmlib/dsp/delay_line.h", "DelayLine",
    "  double HostSumSquares() const {\n"
    "    double sum = 0.0;\n"
    "    for (size_t i = 0; i < max_delay; ++i) {\n"
    "      const double sample = static_cast<double>(line_[i]);\n"
    "      sum += sample * sample;\n"
    "    }\n"
    "    return sum;\n"
    "  }",
    "\n private:", "DelayLine")
add_accessor(
    DEST / "rings/dsp/string.h", "DampingFilter",
    "  double HostHistorySumSquares() const { return static_cast<double>(x_) * x_ + static_cast<double>(x__) * x__; }\n"
    "  double HostStateSumSquares() const {\n"
    "    const double values[] = { x_, x__, brightness_, brightness_increment_, damping_, damping_increment_ };\n"
    "    double sum = 0.0;\n"
    "    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) sum += values[i] * values[i];\n"
    "    return sum;\n"
    "  }",
    "\n private:", "DampingFilter")
add_accessor(
    DEST / "stmlib/dsp/cosine_oscillator.h", "CosineOscillator",
    "  double HostStateSumSquares() const {\n"
    "    const double a = y1_;\n"
    "    const double b = y0_;\n"
    "    const double c = iir_coefficient_;\n"
    "    const double d = initial_amplitude_;\n"
    "    return a * a + b * b + c * c + d * d;\n"
    "  }\n"
    "  double HostPhaseStateSumSquares() const {\n"
    "    const double a = y1_;\n"
    "    const double b = y0_;\n"
    "    return a * a + b * b;\n"
    "  }",
    "\n private:", "CosineOscillator")

add_accessor(
    DEST / "rings/dsp/string.h", "String",
    "  double HostDynamicTailStateSumSquares() const {\n"
    "    double sum = string_.HostSumSquares() + stretch_.HostSumSquares();\n"
    "    sum += fir_damping_filter_.HostHistorySumSquares();\n"
    "    sum += iir_damping_filter_.HostState1() * iir_damping_filter_.HostState1() + iir_damping_filter_.HostState2() * iir_damping_filter_.HostState2();\n"
    "    sum += dc_blocker_.HostStateSumSquares();\n"
    "    const double values[] = { out_sample_[0], out_sample_[1], aux_sample_[0], aux_sample_[1], curved_bridge_ };\n"
    "    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) sum += values[i] * values[i];\n"
    "    return sum;\n"
    "  }",
    "\n private:", "String dynamic tail state")

add_accessor(
    DEST / "rings/dsp/string.h", "String",
    "  double HostMainDelaySumSquares() const { return string_.HostSumSquares(); }\n"
    "  double HostStiffnessDelaySumSquares() const { return stretch_.HostSumSquares(); }\n"
    "  double HostMainDelayRollingEnergy() const { return string_.HostRollingEnergy(); }\n"
    "  double HostStiffnessDelayRollingEnergy() const { return stretch_.HostRollingEnergy(); }\n"
    "  double HostDampingFirHistorySumSquares() const { return fir_damping_filter_.HostHistorySumSquares(); }\n"
    "  double HostIirDampingStateSumSquares() const { return iir_damping_filter_.HostState1() * iir_damping_filter_.HostState1() + iir_damping_filter_.HostState2() * iir_damping_filter_.HostState2(); }\n"
    "  double HostDispersionDcBlockerStateSumSquares() const { return dc_blocker_.HostStateSumSquares(); }\n"
    "  float HostSrcPhase() const { return src_phase_; }\n"
    "  double HostControlStateSumSquares() const {\n"
    "    const double values[] = { frequency_, dispersion_, brightness_, damping_, position_, delay_, clamped_position_, previous_dispersion_, previous_damping_compensation_, dispersion_noise_, src_phase_, out_sample_[0], out_sample_[1], aux_sample_[0], aux_sample_[1], curved_bridge_ };\n"
    "    double sum = fir_damping_filter_.HostStateSumSquares() + iir_damping_filter_.HostState1() * iir_damping_filter_.HostState1() + iir_damping_filter_.HostState2() * iir_damping_filter_.HostState2() + dc_blocker_.HostStateSumSquares();\n"
    "    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) sum += values[i] * values[i];\n"
    "    return sum;\n"
    "  }",
    "\n private:", "String")
add_accessor(
    DEST / "rings/dsp/plucker.h", "Plucker",
    "  size_t HostRemainingSamples() const { return remaining_samples_; }\n"
    "  double HostCombSumSquares() const { return comb_filter_.HostSumSquares(); }\n  double HostCombRollingEnergy() const { return comb_filter_.HostRollingEnergy(); }\n"
    "  double HostStateSumSquares() const { return comb_filter_.HostSumSquares() + svf_.HostState1() * svf_.HostState1() + svf_.HostState2() * svf_.HostState2(); }",
    "\n private:", "Plucker")

# Add the same read-only filter-state seams used by the dedicated filter tests,
# but only to this generated stmlib copy.
env = os.environ.copy()
env["STMLIB_DSP_ROOT"] = str(DEST / "stmlib/dsp")
subprocess.run(["python3", str(ROOT / "tools/apply_rings_filter_state_test_accessors.py")],
               check=True, env=env)

add_accessor(
    DEST / "stmlib/dsp/filter.h", "DCBlocker",
    "  double HostStateSumSquares() const {\n"
    "    const double x = x_;\n"
    "    const double y = y_;\n"
    "    return x * x + y * y;\n"
    "  }",
    "\n private:", "DCBlocker")
add_accessor(
    DEST / "rings/dsp/note_filter.h", "NoteFilter",
    "  double HostStateSumSquares() const {\n"
    "    double sum = delayed_stable_note_.HostSumSquares();\n"
    "    const double values[] = { note_, stable_note_, coefficient_, stable_coefficient_ };\n"
    "    for (size_t i = 0; i < N; ++i) sum += previous_values_[i] * previous_values_[i];\n"
    "    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) sum += values[i] * values[i];\n"
    "    return sum;\n"
    "  }\n"
    "  float HostCurrentNote() const { return note_; }\n"
    "  float HostStableNote() const { return stable_note_; }",
    "private:", "NoteFilter")
add_accessor(
    DEST / "rings/dsp/part.h", "Part",
    "  double HostSharedExcitationFilterSumSquares() const {\n"
    "    double sum = 0.0;\n"
    "    for (int32_t i = 0; i < polyphony_; ++i) {\n"
    "      const double a = excitation_filter_[i].HostState1();\n"
    "      const double b = excitation_filter_[i].HostState2();\n"
    "      sum += a * a + b * b;\n"
    "    }\n"
    "    return sum;\n"
    "  }\n"
    "  double HostSharedDcBlockerStateSumSquares() const {\n"
    "    double sum = 0.0;\n"
    "    for (int32_t i = 0; i < polyphony_; ++i) sum += dc_blocker_[i].HostStateSumSquares();\n"
    "    return sum;\n"
    "  }\n"
    "  double HostNoteFilterStateSumSquares() const { return note_filter_.HostStateSumSquares(); }\n"
    "  float HostLimiterPeak() const { return limiter_.HostPeak(); }",
    "\n private:", "Part shared state")
add_accessor(
    DEST / "rings/dsp/limiter.h", "Limiter",
    "  float HostPeak() const { return peak_; }",
    "private:", "Limiter")

add_accessor(
    DEST / "rings/dsp/resonator.h", "Resonator",
    "  double HostModeStateSumSquares() const {\n"
    "    double sum = 0.0;\n"
    "    for (int32_t i = 0; i < host_num_modes_; ++i) {\n"
    "      const double a = f_[i].HostState1();\n"
    "      const double b = f_[i].HostState2();\n"
    "      sum += a * a + b * b;\n"
    "    }\n"
    "    return sum;\n"
    "  }\n"
    "  double HostModeStateMaxAbs() const {\n"
    "    double maximum = 0.0;\n"
    "    for (int32_t i = 0; i < kMaxModes; ++i) {\n"
    "      maximum = std::max(maximum, std::fabs(static_cast<double>(f_[i].HostState1())));\n"
    "      maximum = std::max(maximum, std::fabs(static_cast<double>(f_[i].HostState2())));\n"
    "    }\n"
    "    return maximum;\n"
    "  }",
    "private:", "Resonator")


add_accessor(
    DEST / "rings/dsp/part.h", "Part",
    "  double HostStringDelayStateSumSquares() const {\n"
    "    double sum = 0.0;\n"
    "    for (int32_t i = 0; i < kNumStrings; ++i) sum += string_[i].HostMainDelaySumSquares() + string_[i].HostStiffnessDelaySumSquares();\n"
    "    return sum;\n"
    "  }",
    "\n private:", "Part String delay state")

add_accessor(
    DEST / "rings/dsp/part.h", "Part",
    "  double HostStringStateSumSquares() const {\n"
    "    double sum = 0.0;\n"
    "    for (int32_t i = 0; i < kNumStrings; ++i) sum += string_[i].HostControlStateSumSquares() + string_[i].HostMainDelaySumSquares() + string_[i].HostStiffnessDelaySumSquares() + lfo_[i].HostStateSumSquares();\n"
    "    return sum;\n"
    "  }",
    "\n private:", "Part String/LFO state")

add_accessor(
    DEST / "rings/dsp/part.h", "Part",
    "  bool HostVoicePendingExcitation(int32_t voice) const { return plucker_[voice].HostRemainingSamples() != 0; }\n"    "  double HostVoiceTailStateSumSquares(int32_t voice) const {\n"
    "    const double a = excitation_filter_[voice].HostState1();\n"
    "    const double b = excitation_filter_[voice].HostState2();\n"
    "    double sum = a * a + b * b;\n"
    "    if (model_ == RESONATOR_MODEL_MODAL) return sum + resonator_[voice].HostModeStateSumSquares();\n"
    "    if (model_ == RESONATOR_MODEL_FM_VOICE) return sum + fm_voice_[voice].HostStateSumSquares();\n"
    "    sum += dc_blocker_[voice].HostStateSumSquares();\n"
    "    sum += plucker_[voice].HostStateSumSquares();\n"
    "    const int32_t num_strings = model_ == RESONATOR_MODEL_STRING ? 1 : 2 * kMaxPolyphony / polyphony_;\n"
    "    for (int32_t string = 0; string < num_strings; ++string) {\n"
    "      const int32_t index = voice + string * polyphony_;\n"
    "      sum += string_[index].HostDynamicTailStateSumSquares();\n"
    "    }\n"
    "    return sum;\n"
    "  }",
    "\n private:", "Part per-voice model tail state")

add_accessor(
    DEST / "rings/dsp/part.h", "Part",
    "  double HostResonatorVoiceStateSumSquares(int32_t voice) const { return resonator_[voice].HostModeStateSumSquares(); }\n"
    "  double HostFMVoiceStateSumSquares(int32_t voice) const { return fm_voice_[voice].HostStateSumSquares(); }\n"
    "  double HostPluckerVoiceStateSumSquares(int32_t voice) const { return plucker_[voice].HostStateSumSquares(); }\n"
    "  size_t HostPluckerVoiceRemainingSamples(int32_t voice) const { return plucker_[voice].HostRemainingSamples(); }",
    "\n private:", "Part model transition state")

add_accessor(
    DEST / "rings/dsp/follower.h", "Follower",
    "  double HostStateSumSquares() const {\n"
    "    double sum = 0.0;\n"
    "    const double values[] = {\n"
    "      low_mid_filter_.HostLowPassState(), low_mid_filter_.HostBandPassState(),\n"
    "      mid_high_filter_.HostLowPassState(), mid_high_filter_.HostBandPassState(),\n"
    "      detector_[0], detector_[1], detector_[2], centroid_\n"
    "    };\n"
    "    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) sum += values[i] * values[i];\n"
    "    return sum;\n"
    "  }",
    "private:", "Follower")
add_accessor(
    DEST / "rings/dsp/fm_voice.h", "FMVoice",
    "  double HostStateSumSquares() const {\n"
    "    const double values[] = { amplitude_envelope_, brightness_envelope_, gain_, fm_amount_, previous_sample_ };\n"
    "    double sum = follower_.HostStateSumSquares();\n"
    "    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) sum += values[i] * values[i];\n"
    "    return sum;\n"
    "  }\n"
    "  void HostSetPreviousSample(float value) { previous_sample_ = value; }\n"
    "  float HostAmplitudeEnvelope() const { return amplitude_envelope_; }\n"
    "  float HostBrightnessEnvelope() const { return brightness_envelope_; }\n"
    "  float HostGain() const { return gain_; }\n"
    "  float HostPreviousSample() const { return previous_sample_; }",
    "private:", "FMVoice")
print("Generated isolated Rings/stmlib host tree with TEST-only Plucker/String/Modal/FMVoice drain probes.")
