#!/usr/bin/env python3
"""Apply the staged Rings strum-event API to the pinned host-test checkout."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PART_H = ROOT / "third_party/eurorack/rings/dsp/part.h"
PART_CC = ROOT / "third_party/eurorack/rings/dsp/part.cc"
header = PART_H.read_text()
implementation = PART_CC.read_text()

if "struct StrumEvent" in header or "ProcessWithStrumEvents(" in implementation:
    raise SystemExit("Rings event API overlay appears to be already applied")

def once(source, old, new, label):
    if source.count(old) != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(source.count(old)))
    return source.replace(old, new, 1)

header = once(header, "namespace rings {\n", """namespace rings {

// One source or a coincident T1|T2 pair at a sample position.
struct StrumEvent {
  uint16_t sample_offset;
  uint8_t source_mask;  // bit 0 = T1, bit 1 = T2
};

""", "namespace")
header = once(header, "  inline bool bypass() const { return bypass_; }\n", """  // Additive host API. Non-zero offsets are currently supported for single-voice Modal only.
  bool ProcessWithStrumEvents(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const StrumEvent* events, size_t event_count);

  inline bool bypass() const { return bypass_; }
""", "public API")
header = once(header, """      float filter_cutoff,
      size_t size);
  void RenderStringVoice(""", """      float filter_cutoff,
      size_t size,
      size_t strum_offset);
  void RenderStringVoice(""", "modal declaration")
header = once(header, """  void ConfigureResonators();
  void RenderModalVoice(""", """  void ConfigureResonators();
  void ProcessInternal(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      size_t modal_strum_offset);
  void RenderModalVoice(""", "internal declaration")

implementation = once(implementation, """    float filter_cutoff,
    size_t size) {
  // Internal exciter is a pulse, pre-filter.""", """    float filter_cutoff,
    size_t size,
    size_t strum_offset) {
  // Internal exciter is a pulse, pre-filter.""", "modal definition")
implementation = once(implementation, "resonator_input_[0] += 0.25f * SemitonesToRatio(", "resonator_input_[strum_offset] += 0.25f * SemitonesToRatio(", "modal impulse index")
implementation = once(implementation, """void Part::Process(
    const PerformanceState& performance_state,""", """void Part::ProcessInternal(
    const PerformanceState& performance_state,""", "process definition")
implementation = once(implementation, """    float* aux,
    size_t size) {

  // Copy inputs to outputs when bypass mode is enabled.""", """    float* aux,
    size_t size,
    size_t modal_strum_offset) {

  // Copy inputs to outputs when bypass mode is enabled.""", "internal process signature")
modal_call = """          voice, performance_state, patch, frequency, filter_cutoff, size);"""
if implementation.count(modal_call) != 3:
    raise SystemExit("unexpected model render call layout")
implementation = implementation.replace(
    modal_call,
    """          voice, performance_state, patch, frequency, filter_cutoff, size,
          modal_strum_offset);""", 1)

event_api = """bool Part::ProcessWithStrumEvents(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const StrumEvent* events,
    size_t event_count) {
  // Validate the complete request before touching any DSP state.
  if (event_count > 1 || (event_count && !events)) return false;
  if (!event_count) {
    Process(performance_state, patch, in, out, aux, size);
    return true;
  }
  const StrumEvent& event = events[0];
  if (event.sample_offset >= size || event.source_mask == 0 ||
      (event.source_mask & ~0x03u) != 0) return false;
  if (event.sample_offset != 0 &&
      (model_ != RESONATOR_MODEL_MODAL || polyphony_ != 1)) {
    return false;
  }
  PerformanceState event_state = performance_state;
  event_state.strum = true;
  ProcessInternal(event_state, patch, in, out, aux, size,
                  event.sample_offset);
  return true;
}

"""
implementation = once(implementation, "void Part::ProcessInternal(\n", event_api + "void Part::ProcessInternal(\n", "event API insertion")

legacy_wrapper = """void Part::Process(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size) {
  ProcessInternal(performance_state, patch, in, out, aux, size, 0);
}

"""
implementation = once(implementation, "/* static */\nfloat Part::model_gains_[]", legacy_wrapper + "/* static */\nfloat Part::model_gains_[]", "legacy wrapper insertion")

PART_H.write_text(header)
PART_CC.write_text(implementation)
print("Applied Modal sample-offset impulse hook; legacy Process delegates at offset zero.")
