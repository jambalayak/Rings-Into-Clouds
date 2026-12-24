#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Route reset_before_note_on to exact-sample lane-local DSP reset events."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
PART = DSP / "part.cc"
source = PART.read_text()

def once(text, old, new, label):
    count = text.count(old)
    if count != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, 1)

def repeated(text, old, new, expected, label):
    count = text.count(old)
    if count != expected:
        raise SystemExit("unexpected " + label + " anchor count: " + str(count))
    return text.replace(old, new, expected)

if "reset_offset[kMaxPolyphony]" in source:
    print("Part sample-positioned lane reset integration already applied")
    raise SystemExit(0)

source = once(
    source,
    "  uint8_t reset_lane[kMaxPolyphony] = {};",
    """  uint16_t reset_offset[kMaxPolyphony];
  for (int32_t voice = 0; voice < kMaxPolyphony; ++voice) {
    reset_offset[voice] = 0xffffu;
  }""",
    "per-lane reset offset storage")

source = once(
    source,
    """    if (command.owner_id == 0u || command.note > 127u ||
        command.source < RIC_RINGS_NOTE_SOURCE_MIDI ||
        command.source > RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR) {""",
    """    if (command.owner_id == 0u || command.note > 127u ||
        command.reset_before_note_on > 1u ||
        command.source < RIC_RINGS_NOTE_SOURCE_MIDI ||
        command.source > RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR ||
        (command.reset_before_note_on &&
         command.kind != kVoiceCommandNoteOn)) {""",
    "reset marker validation")

source = once(
    source,
    """      if (command.reset_before_note_on) {
        if (reset_lane[voice]) return false;
        reset_lane[voice] = 1u;
      }""",
    """      if (command.reset_before_note_on) {
        if (command.kind != kVoiceCommandNoteOn ||
            reset_offset[voice] != 0xffffu) return false;
        reset_offset[voice] = command.sample_offset;
      }""",
    "unique reset marker assignment")

source = once(
    source,
    """  ConfigureResonators();
  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    if (reset_lane[voice]) {
      if (!ResetVoice(voice)) return false;
#ifdef TEST
      ++host_owner_reset_count_[voice];
#endif
    }
  }

  fill(&out[0], &out[size], 0.0f);""",
    """  ConfigureResonators();

  fill(&out[0], &out[size], 0.0f);""",
    "remove block-start lane reset")

source = once(
    source,
    """    // Build this lane's external-input gate timeline in one pass. A stolen
    // lane is silent until its new NOTE_ON even though its old tail was reset
    // before this block; ordinary NOTE_OFF never clears DSP tail state.
    bool gate = owner_active_[voice] && !reset_lane[voice];
    size_t command_index = 0;
    for (size_t sample = 0; sample < size; ++sample) {
      while (command_index < lane_count &&""",
    """    // Preserve the old owner's input through the reset boundary. At the
    // reset sample close the old gate first; the same-sample NOTE_ON then
    // opens it for the new owner. Earlier samples remain bit-identical.
    bool gate = owner_active_[voice] != 0u;
    size_t command_index = 0;
    for (size_t sample = 0; sample < size; ++sample) {
      if (reset_offset[voice] == sample) gate = false;
      while (command_index < lane_count &&""",
    "sample-positioned external input gate")

# Carry the reset bit alongside each model's existing sample-positioned event.
source = once(
    source,
    """          scratch.modal[event_count - 1].frequency = event_frequency;
        } else {
          if (event_count >= kMaxBlockSize) return false;
          scratch.modal[event_count].sample_offset = command.sample_offset;
          scratch.modal[event_count].frequency = event_frequency;
          scratch.modal[event_count].reset = 0u;""",
    """          scratch.modal[event_count - 1].frequency = event_frequency;
          scratch.modal[event_count - 1].reset |=
              command.reset_before_note_on ? 1u : 0u;
        } else {
          scratch.modal[event_count].sample_offset = command.sample_offset;
          scratch.modal[event_count].frequency = event_frequency;
          scratch.modal[event_count].reset =
              command.reset_before_note_on ? 1u : 0u;""",
    "Modal reset event construction")

source = repeated(
    source,
    """          scratch.fm[event_count - 1].normalized_frequency = event_frequency;
          scratch.fm[event_count - 1].trigger |= trigger;
          scratch.fm[event_count - 1].reset |=
              command.reset_before_note_on ? 1u : 0u;
        } else {
          if (event_count >= kMaxBlockSize) return false;
          scratch.fm[event_count].sample_offset = command.sample_offset;
          scratch.fm[event_count].normalized_frequency = event_frequency;
          scratch.fm[event_count].trigger = trigger;
          scratch.fm[event_count].reset =
              command.reset_before_note_on ? 1u : 0u;""",
    """          scratch.fm[event_count - 1].normalized_frequency = event_frequency;
          scratch.fm[event_count - 1].trigger |= trigger;
          scratch.fm[event_count - 1].reset |=
              command.reset_before_note_on ? 1u : 0u;
        } else {
          scratch.fm[event_count].sample_offset = command.sample_offset;
          scratch.fm[event_count].normalized_frequency = event_frequency;
          scratch.fm[event_count].trigger = trigger;
          scratch.fm[event_count].reset =
              command.reset_before_note_on ? 1u : 0u;""",
    2, "FM Voice reset event construction")

source = repeated(
    source,
    """            scratch.plucker[trigger_count - 1].position = patch.position;
            scratch.plucker[trigger_count - 1].reset |=
                command.reset_before_note_on ? 1u : 0u;
          } else {
            if (trigger_count >= kMaxBlockSize) return false;
            scratch.plucker[trigger_count].sample_offset =
                command.sample_offset;
            scratch.plucker[trigger_count].frequency = event_frequency;
            scratch.plucker[trigger_count].cutoff =
                event_filter_cutoff * 8.0f;
            scratch.plucker[trigger_count].position = patch.position;
            scratch.plucker[trigger_count].reset =
                command.reset_before_note_on ? 1u : 0u;""",
    """            scratch.plucker[trigger_count - 1].position = patch.position;
            scratch.plucker[trigger_count - 1].reset |=
                command.reset_before_note_on ? 1u : 0u;
          } else {
            scratch.plucker[trigger_count].sample_offset =
                command.sample_offset;
            scratch.plucker[trigger_count].frequency = event_frequency;
            scratch.plucker[trigger_count].cutoff =
                event_filter_cutoff * 8.0f;
            scratch.plucker[trigger_count].position = patch.position;
            scratch.plucker[trigger_count].reset =
                command.reset_before_note_on ? 1u : 0u;""",
    2, "Plucker reset event construction")

source = once(
    source,
    """            scratch.string[event_count - 1].frequency = event_frequency;
          } else {
            scratch.string[event_count].sample_offset =
                command.sample_offset;
            scratch.string[event_count].frequency = event_frequency;
            scratch.string[event_count].reset = 0u;""",
    """            scratch.string[event_count - 1].frequency = event_frequency;
            scratch.string[event_count - 1].reset |=
                command.reset_before_note_on ? 1u : 0u;
          } else {
            scratch.string[event_count].sample_offset =
                command.sample_offset;
            scratch.string[event_count].frequency = event_frequency;
            scratch.string[event_count].reset =
                command.reset_before_note_on ? 1u : 0u;""",
    "String reset event construction")

# Reset the excitation filter at the exact sample, retaining its coefficients.
filter_block = """      excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
          resonator_input_, resonator_input_, size);"""
filter_reset = """      if (reset_offset[voice] != 0xffffu) {
        const size_t reset_sample = reset_offset[voice];
        excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
            resonator_input_, resonator_input_, reset_sample);
        excitation_filter_[voice].Reset();
        excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
            resonator_input_ + reset_sample, resonator_input_ + reset_sample,
            size - reset_sample);
      } else {
        excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
            resonator_input_, resonator_input_, size);
      }"""
if source.count(filter_block) != 2:
    raise SystemExit("expected exactly two owner-renderer excitation-filter blocks")
source = source.replace(filter_block, filter_reset, 2)

# The Plucker is not rendered when the internal exciter is disabled. Its state
# is inaudible in that mode, but still clear it for correct drain/reuse queries.
source = once(
    source,
    """      if (performance_state.internal_exciter) {
        size_t trigger_count = 0u;""",
    """      if (!performance_state.internal_exciter &&
          reset_offset[voice] != 0xffffu) {
        plucker_[voice].ResetState();
      }
      if (performance_state.internal_exciter) {
        size_t trigger_count = 0;""",
    "silent Plucker state reset")

# DCBlocker is only in the String-family branch. Reinitialize its fixed pole at
# the event boundary, without changing samples before that boundary.
source = once(
    source,
    """      dc_blocker_[voice].Process(resonator_input_, size);""",
    """      if (reset_offset[voice] != 0xffffu) {
        const size_t reset_sample = reset_offset[voice];
        dc_blocker_[voice].Process(resonator_input_, reset_sample);
        dc_blocker_[voice].Init(1.0f - 10.0f / kSampleRate);
        dc_blocker_[voice].Process(
            resonator_input_ + reset_sample, size - reset_sample);
      } else {
        dc_blocker_[voice].Process(resonator_input_, size);
      }""",
    "sample-positioned String DC blocker reset")

# Count only successfully rendered reset events; never mutate the counter on
# a rejected schedule or failed preflight.
source = once(
    source,
    """  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    owner_id_[voice] = next_owner_id[voice];""",
    """#ifdef TEST
  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    if (reset_offset[voice] != 0xffffu) ++host_owner_reset_count_[voice];
  }
#endif
  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    owner_id_[voice] = next_owner_id[voice];""",
    "sample-positioned reset diagnostics")

PART.write_text(source)
print("Integrated sample-positioned reset events into the production owner-addressed Part renderer.");
