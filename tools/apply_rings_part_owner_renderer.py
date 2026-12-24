#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Add the validated, lane-addressed production Rings Part renderer."""
from pathlib import Path
import os

ROOT = Path(__file__).resolve().parents[1]
DSP = Path(os.environ.get("RINGS_DSP_ROOT", ROOT / "third_party/eurorack/rings/dsp"))
PART_H = DSP / "part.h"
PART_CC = DSP / "part.cc"
header = PART_H.read_text()
source = PART_CC.read_text()

if "ProcessWithVoiceCommands(" in header or "Part::ProcessWithVoiceCommands(" in source:
    if "ProcessWithVoiceCommands(" in header and "Part::ProcessWithVoiceCommands(" in source:
        print("Owner-addressed Rings Part renderer already present")
        raise SystemExit(0)
    raise SystemExit("owner renderer declaration/implementation mismatch")

def once(text, old, new, label):
    if text.count(old) != 1:
        raise SystemExit("unexpected " + label + " anchor count: " + str(text.count(old)))
    return text.replace(old, new, 1)

header = once(header, "namespace rings {",
"""namespace ric {
namespace rings_event {
struct LaneCommandSchedule;
}
}

namespace rings {""", "owner schedule forward declaration")
header = once(header, "  inline bool bypass() const { return bypass_; }",
"""  // Render a prevalidated, stable lane-command schedule without consulting
  // the legacy active_voice_ selector or splitting any model's full block.
  bool ProcessWithVoiceCommands(
      const PerformanceState& performance_state, const Patch& patch,
      const float* in, float* out, float* aux, size_t size,
      const ric::rings_event::LaneCommandSchedule& schedule);
#ifdef TEST
  void HostCopyOwnerVoiceOutput(int32_t voice, float* out, float* aux,
                                size_t size) const {
    for (size_t i = 0; i < size; ++i) {
      out[i] = host_owner_voice_out_[voice][i];
      aux[i] = host_owner_voice_aux_[voice][i];
    }
  }
  uint16_t HostOwnerId(int32_t voice) const { return owner_id_[voice]; }
  uint8_t HostOwnerSource(int32_t voice) const { return owner_source_[voice]; }
  uint8_t HostOwnerRendererError() const { return host_owner_renderer_error_; }
  uint8_t HostOwnerResetCount(int32_t voice) const {
    return host_owner_reset_count_[voice];
  }
  bool HostOwnerActive(int32_t voice) const { return owner_active_[voice] != 0; }
  float HostOwnerNote(int32_t voice) const { return note_[voice]; }
#endif
  inline bool bypass() const { return bypass_; }""", "owner renderer public API")
header = once(header, "  float note_[kMaxPolyphony];",
"""  float note_[kMaxPolyphony];
  uint32_t owner_random_state_[kMaxPolyphony];
  uint8_t owner_random_initialized_;
  uint16_t owner_id_[kMaxPolyphony];
  uint8_t owner_source_[kMaxPolyphony];
  uint8_t owner_active_[kMaxPolyphony];
#ifdef TEST
  uint8_t host_owner_renderer_error_;
  uint8_t host_owner_reset_count_[kMaxPolyphony];
  float host_owner_voice_out_[kMaxPolyphony][kMaxBlockSize];
  float host_owner_voice_aux_[kMaxPolyphony][kMaxBlockSize];
#endif""", "owner state storage")
header = once(header, """    dirty_ = true;
  }
  
  inline ResonatorModel model() const""", """    for (int32_t i = polyphony_; i < kMaxPolyphony; ++i) {
      owner_id_[i] = 0u;
      owner_source_[i] = 0u;
      owner_active_[i] = 0u;
    }
    dirty_ = true;
  }

  inline ResonatorModel model() const""", "clear inactive owner lanes")

source = once(source, '#include "stmlib/dsp/units.h"\n',
"""#include "stmlib/dsp/units.h"
#include "stmlib/utils/random.h"
""", "owner-local random include")

source = once(source, '#include "rings/resources.h"\n',
"""#include "rings/resources.h"
#include """ + '"' + os.environ.get(
    "RINGS_LANE_COMMAND_HEADER",
    "../../../../firmware/src/rings_lane_command_cursor.h") + '"' + """
""", "lane command cursor include")

source = once(source, """  fill(&note_[0], &note_[kMaxPolyphony], 0.0f);""", """  fill(&note_[0], &note_[kMaxPolyphony], 0.0f);
  fill(&owner_id_[0], &owner_id_[kMaxPolyphony], 0u);
  fill(&owner_source_[0], &owner_source_[kMaxPolyphony], 0u);
  fill(&owner_active_[0], &owner_active_[kMaxPolyphony], 0u);
  fill(&owner_random_state_[0], &owner_random_state_[kMaxPolyphony], 0u);
  owner_random_initialized_ = 0u;
#ifdef TEST
  host_owner_renderer_error_ = 0u;
  fill(&host_owner_reset_count_[0],
       &host_owner_reset_count_[kMaxPolyphony], 0u);
  for (int32_t voice = 0; voice < kMaxPolyphony; ++voice) {
    fill(&host_owner_voice_out_[voice][0],
         &host_owner_voice_out_[voice][kMaxBlockSize], 0.0f);
    fill(&host_owner_voice_aux_[voice][0],
         &host_owner_voice_aux_[voice][kMaxBlockSize], 0.0f);
  }
#endif""", "initialise owner state")

method = r"""
namespace {
class OwnerRandomStateGuard {
 public:
  OwnerRandomStateGuard() : state_(Random::state()) { }
  ~OwnerRandomStateGuard() { Random::Seed(state_); }
  void Restore() const { Random::Seed(state_); }
 private:
  uint32_t state_;
};
}

bool Part::ProcessWithVoiceCommands(
    const PerformanceState& performance_state,
    const Patch& patch,
    const float* in,
    float* out,
    float* aux,
    size_t size,
    const ric::rings_event::LaneCommandSchedule& schedule) {
  using namespace ric::rings_event;
#ifdef TEST
  host_owner_renderer_error_ = 0u;
#endif
  if (!in || !out || !aux || !size || size > kMaxBlockSize ||
      size > 0xffffu || bypass_ || schedule.polyphony != polyphony_ ||
      schedule.polyphony == 0u ||
      schedule.polyphony > kMaxPolyphony ||
      !(performance_state.tonic == performance_state.tonic) ||
      performance_state.tonic < -1000000.0f ||
      performance_state.tonic > 1000000.0f ||
      !(performance_state.fm == performance_state.fm) ||
      performance_state.fm < -1000000.0f ||
      performance_state.fm > 1000000.0f ||
      !(patch.structure == patch.structure) ||
      patch.structure < 0.0f || patch.structure > 1.0f ||
      !(patch.brightness == patch.brightness) ||
      patch.brightness < 0.0f || patch.brightness > 1.0f ||
      !(patch.damping == patch.damping) ||
      patch.damping < 0.0f || patch.damping > 1.0f ||
      !(patch.position == patch.position) ||
      patch.position < 0.0f || patch.position > 1.0f) {
#ifdef TEST
    host_owner_renderer_error_ = 1u;
#endif
    return false;
  }
  switch (model_) {
    case RESONATOR_MODEL_MODAL:
    case RESONATOR_MODEL_SYMPATHETIC_STRING:
    case RESONATOR_MODEL_STRING:
    case RESONATOR_MODEL_FM_VOICE:
    case RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED:
      break;
    default:
#ifdef TEST
      host_owner_renderer_error_ = 2u;
#endif
      return false;
  }

  // Preflight the complete merged stream before touching allocator mirrors,
  // resonators, filters, outputs or reset state.
  LaneCommandCursor cursor = {};
  if (!InitLaneCommandCursor(&schedule, static_cast<uint16_t>(size), &cursor)) {
#ifdef TEST
    host_owner_renderer_error_ = 3u;
#endif
    return false;
  }
  for (uint16_t sample = 0; sample < size; ++sample) {
    for (;;) {
      VoiceCommand batch[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
      uint8_t batch_count = 0u;
      const LaneCommandCursorResult result =
          ConsumeLaneCommandBatchAtSample(
              &cursor, sample, batch, RIC_RINGS_NOTE_GROUP_MAX_NOTES,
              &batch_count);
      if (result == kLaneCursorInvalid) {
#ifdef TEST
        host_owner_renderer_error_ = 4u;
#endif
        return false;
      }
      if (result == kLaneCursorNoCommandAtSample) break;
    }
  }
  if (!LaneCommandCursorComplete(&cursor)) {
#ifdef TEST
    host_owner_renderer_error_ = 5u;
#endif
    return false;
  }

  // The ordered stream and its lane indexes must describe exactly the same
  // commands. The renderer reads the lane indexes only after this check.
  uint8_t lane_index[kMaxPolyphony] = {};
  uint8_t global_index = 0u;
  for (uint8_t i = 0; i < schedule.ordered_count; ++i) {
    const VoiceCommand& ordered = schedule.ordered[i];
    if (ordered.kind == kVoiceCommandStrum) {
      if (ordered.voice != kGlobalCommandVoice || ordered.owner_id != 0u ||
          ordered.source != 0u || !ordered.trigger_mask ||
          (ordered.trigger_mask & ~0x03u) ||
          ordered.batch_kind != kVoiceBatchStrum ||
          ordered.batch_index != 0u || ordered.batch_count != 1u ||
          ordered.reset_before_note_on != 0u ||
          global_index >= schedule.global_count)
        return false;
      const VoiceCommand& global = schedule.global[global_index++];
      if (global.sample_offset != ordered.sample_offset ||
          global.owner_id != ordered.owner_id || global.kind != ordered.kind ||
          global.source != ordered.source || global.voice != ordered.voice ||
          global.note != ordered.note || global.velocity != ordered.velocity ||
          global.trigger_mask != ordered.trigger_mask ||
          global.batch_index != ordered.batch_index ||
          global.batch_count != ordered.batch_count ||
          global.batch_kind != ordered.batch_kind ||
          global.reset_before_note_on != ordered.reset_before_note_on)
        return false;
      continue;
    }
    if (ordered.voice >= polyphony_ ||
        lane_index[ordered.voice] >= schedule.lane_counts[ordered.voice])
      return false;
    const VoiceCommand& lane =
        schedule.lanes[ordered.voice][lane_index[ordered.voice]++];
    if (lane.sample_offset != ordered.sample_offset ||
        lane.owner_id != ordered.owner_id || lane.kind != ordered.kind ||
        lane.source != ordered.source || lane.voice != ordered.voice ||
        lane.note != ordered.note || lane.velocity != ordered.velocity ||
        lane.trigger_mask != ordered.trigger_mask ||
        lane.batch_index != ordered.batch_index ||
        lane.batch_count != ordered.batch_count ||
        lane.batch_kind != ordered.batch_kind ||
        lane.reset_before_note_on != ordered.reset_before_note_on)
      return false;
  }
  if (global_index != schedule.global_count) return false;
  for (int32_t voice = 0; voice < kMaxPolyphony; ++voice) {
    if (schedule.lane_counts[voice] != lane_index[voice] ||
        (voice >= polyphony_ && schedule.lane_counts[voice] != 0u)) {
      return false;
    }
  }

  uint16_t next_owner_id[kMaxPolyphony] = {};
  uint8_t next_owner_source[kMaxPolyphony] = {};
  uint8_t next_owner_active[kMaxPolyphony] = {};
  uint8_t reset_lane[kMaxPolyphony] = {};
  float next_note[kMaxPolyphony] = {};
  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    next_owner_id[voice] = owner_id_[voice];
    next_owner_source[voice] = owner_source_[voice];
    next_owner_active[voice] = owner_active_[voice];
    next_note[voice] = note_[voice];
  }

  for (uint8_t i = 0; i < schedule.ordered_count; ++i) {
    const VoiceCommand& command = schedule.ordered[i];
    if (command.kind == kVoiceCommandStrum) continue;
    const uint8_t voice = command.voice;
    if (command.owner_id == 0u || command.note > 127u ||
        command.source < RIC_RINGS_NOTE_SOURCE_MIDI ||
        command.source > RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR) {
      return false;
    }
    if (command.kind == kVoiceCommandNoteOn) {
      if (command.velocity == 0u ||
          (next_owner_active[voice] &&
           next_owner_id[voice] == command.owner_id &&
           next_owner_source[voice] == command.source) ||
          (next_owner_active[voice] && !command.reset_before_note_on)) {
        return false;
      }
      if (command.reset_before_note_on) {
        if (reset_lane[voice]) return false;
        reset_lane[voice] = 1u;
      }
      next_owner_id[voice] = command.owner_id;
      next_owner_source[voice] = command.source;
      next_owner_active[voice] = 1u;
      next_note[voice] = static_cast<float>(command.note);
    } else if (command.kind == kVoiceCommandNoteOff) {
      if (!next_owner_active[voice] ||
          next_owner_id[voice] != command.owner_id ||
          next_owner_source[voice] != command.source) return false;
      next_owner_id[voice] = 0u;
      next_owner_source[voice] = 0u;
      next_owner_active[voice] = 0u;
    } else if (command.kind == kVoiceCommandRetrigger) {
      if (!next_owner_active[voice] ||
          next_owner_id[voice] != command.owner_id ||
          next_owner_source[voice] != command.source) return false;
      next_note[voice] = static_cast<float>(command.note);
    } else {
      return false;
    }
    const float event_frequency = SemitonesToRatio(
        static_cast<float>(command.note) + performance_state.tonic +
        performance_state.fm - 69.0f) * a3;
    if (!(event_frequency > 0.0f && event_frequency < 0.49f)) return false;
    if (model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
        model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
      const int32_t strings = 2 * kMaxPolyphony / polyphony_;
      const float parameter =
          model_ == RESONATOR_MODEL_SYMPATHETIC_STRING
              ? patch.structure : 2.0f + performance_state.chord;
      float event_string_notes[kNumStrings] = {};
      ComputeSympatheticStringsNotes(
          performance_state.tonic + performance_state.fm,
          static_cast<float>(command.note) + performance_state.tonic +
              performance_state.fm,
          parameter, event_string_notes, strings);
      for (int32_t string = 0; string < strings; ++string) {
        const float string_frequency =
            SemitonesToRatio(event_string_notes[string] - 69.0f) * a3;
        if (!(string_frequency > 0.0f && string_frequency < 0.49f))
          return false;
      }
    }
  }
  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    const float initial_semitones =
        note_[voice] + performance_state.tonic + performance_state.fm;
    const float initial_frequency =
        SemitonesToRatio(initial_semitones - 69.0f) * a3;
    if (!(initial_frequency > 0.0f && initial_frequency < 0.49f))
      return false;
    if (model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
        model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
      const int32_t strings = 2 * kMaxPolyphony / polyphony_;
      const float parameter =
          model_ == RESONATOR_MODEL_SYMPATHETIC_STRING
              ? patch.structure : 2.0f + performance_state.chord;
      float initial_string_notes[kNumStrings] = {};
      ComputeSympatheticStringsNotes(
          performance_state.tonic + performance_state.fm,
          initial_semitones, parameter, initial_string_notes, strings);
      for (int32_t string = 0; string < strings; ++string) {
        const float string_frequency =
            SemitonesToRatio(initial_string_notes[string] - 69.0f) * a3;
        if (!(string_frequency > 0.0f && string_frequency < 0.49f))
          return false;
      }
    }
  }

  if (!owner_random_initialized_) {
    const uint32_t base_seed = Random::state();
    for (int32_t voice = 0; voice < kMaxPolyphony; ++voice) {
      owner_random_state_[voice] =
          base_seed + (0x9e3779b9u * static_cast<uint32_t>(voice));
    }
    owner_random_initialized_ = 1u;
  }
  OwnerRandomStateGuard random_guard;

  ConfigureResonators();
  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    if (reset_lane[voice]) {
      if (!ResetVoice(voice)) return false;
#ifdef TEST
      ++host_owner_reset_count_[voice];
#endif
    }
  }

  fill(&out[0], &out[size], 0.0f);
  fill(&aux[0], &aux[size], 0.0f);

  // Reuse one bounded event workspace across models and lanes. The largest
  // event representation is at most 16 bytes, keeping stack use near 1 KiB.
  union EventScratch {
    Resonator::FrequencyEvent modal[kMaxBlockSize];
    FMVoicePitchEvent fm[kMaxBlockSize];
    String::FrequencyEvent string[kMaxBlockSize];
    PluckerTriggerEvent plucker[kMaxBlockSize];
  } scratch;

  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    Random::Seed(owner_random_state_[voice]);
    const VoiceCommand* lane_commands = schedule.lanes[voice];
    const size_t lane_count = schedule.lane_counts[voice];
    const float initial_note = note_[voice];
    const float cutoff = patch.brightness * (2.0f - patch.brightness);
    const float initial_semitones =
        initial_note + performance_state.tonic + performance_state.fm;
    const float initial_frequency =
        SemitonesToRatio(initial_semitones - 69.0f) * a3;
    const float filter_cutoff_range = performance_state.internal_exciter
        ? initial_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f)
        : 0.4f * SemitonesToRatio((cutoff - 1.0f) * 108.0f);
    const float filter_cutoff = min(filter_cutoff_range, 0.499f);
    const float filter_q = performance_state.internal_exciter ? 1.5f : 0.8f;

    // Build this lane's external-input gate timeline in one pass. A stolen
    // lane is silent until its new NOTE_ON even though its old tail was reset
    // before this block; ordinary NOTE_OFF never clears DSP tail state.
    bool gate = owner_active_[voice] && !reset_lane[voice];
    size_t command_index = 0;
    for (size_t sample = 0; sample < size; ++sample) {
      while (command_index < lane_count &&
             lane_commands[command_index].sample_offset == sample) {
        const VoiceCommand& command = lane_commands[command_index++];
        if (command.kind == kVoiceCommandNoteOn ||
            command.kind == kVoiceCommandRetrigger) {
          gate = true;
        } else if (command.kind == kVoiceCommandNoteOff) {
          gate = false;
        }
      }
      resonator_input_[sample] = gate ? in[sample] : 0.0f;
    }

    fill(&out_buffer_[0], &out_buffer_[size], 0.0f);
    fill(&aux_buffer_[0], &aux_buffer_[size], 0.0f);

    if (model_ == RESONATOR_MODEL_MODAL) {
      size_t event_count = 0u;
      bool event_active = owner_active_[voice] && !reset_lane[voice];
      float event_note = note_[voice];
      for (uint8_t i = 0; i < schedule.ordered_count; ++i) {
        const VoiceCommand& command = schedule.ordered[i];
        if (command.kind == kVoiceCommandStrum) {
          if (performance_state.internal_strum &&
              performance_state.internal_exciter && event_active) {
            const float strum_note = event_note +
                performance_state.tonic + performance_state.fm;
            const float strum_frequency =
                SemitonesToRatio(strum_note - 69.0f) * a3;
            const float strum_cutoff = min(
                strum_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f),
                0.499f);
            resonator_input_[command.sample_offset] +=
                0.25f * SemitonesToRatio(strum_cutoff * strum_cutoff * 24.0f) /
                strum_cutoff;
          }
          continue;
        }
        if (command.voice != voice) continue;
        if (command.kind == kVoiceCommandNoteOff) {
          event_active = false;
          continue;
        }
        event_active = true;
        event_note = static_cast<float>(command.note);
        const float event_semitones = event_note +
            performance_state.tonic + performance_state.fm;
        const float event_frequency =
            SemitonesToRatio(event_semitones - 69.0f) * a3;
        if (event_count &&
            scratch.modal[event_count - 1].sample_offset ==
                command.sample_offset) {
          scratch.modal[event_count - 1].frequency = event_frequency;
        } else {
          if (event_count >= kMaxBlockSize) return false;
          scratch.modal[event_count].sample_offset = command.sample_offset;
          scratch.modal[event_count].frequency = event_frequency;
          scratch.modal[event_count].reset = 0u;
          ++event_count;
        }
        if (performance_state.internal_exciter) {
          const float event_cutoff = min(
              event_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f),
              0.499f);
          resonator_input_[command.sample_offset] +=
              0.25f * SemitonesToRatio(event_cutoff * event_cutoff * 24.0f) /
              event_cutoff;
        }
      }
      excitation_filter_[voice].set_f_q<FREQUENCY_DIRTY>(
          filter_cutoff, filter_q);
      excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
          resonator_input_, resonator_input_, size);
      Resonator& resonator = resonator_[voice];
      resonator.set_frequency(initial_frequency);
      resonator.set_structure(patch.structure);
      resonator.set_brightness(patch.brightness * patch.brightness);
      resonator.set_position(patch.position);
      resonator.set_damping(patch.damping);
      if (event_count) {
        if (!resonator.ProcessWithFrequencyEvents(
                resonator_input_, out_buffer_, aux_buffer_, size,
                scratch.modal, event_count)) return false;
      } else {
        resonator.Process(resonator_input_, out_buffer_, aux_buffer_, size);
      }
    } else if (model_ == RESONATOR_MODEL_FM_VOICE) {
      size_t event_count = 0u;
      bool event_active = owner_active_[voice] && !reset_lane[voice];
      float event_note = note_[voice];
      for (uint8_t i = 0; i < schedule.ordered_count; ++i) {
        const VoiceCommand& command = schedule.ordered[i];
        if (command.kind == kVoiceCommandStrum) {
          if (performance_state.internal_strum && event_active) {
            const float strum_semitones = event_note +
                performance_state.tonic + performance_state.fm;
            const float event_frequency =
                SemitonesToRatio(strum_semitones - 69.0f) * a3;
            const uint8_t trigger = performance_state.internal_exciter ? 1u : 0u;
            if (event_count && scratch.fm[event_count - 1].sample_offset ==
                                   command.sample_offset) {
              scratch.fm[event_count - 1].normalized_frequency = event_frequency;
              scratch.fm[event_count - 1].trigger |= trigger;
            } else {
              if (event_count >= kMaxBlockSize) return false;
              scratch.fm[event_count].sample_offset = command.sample_offset;
              scratch.fm[event_count].normalized_frequency = event_frequency;
              scratch.fm[event_count].trigger = trigger;
              scratch.fm[event_count].reset = 0u;
              ++event_count;
            }
          }
          continue;
        }
        if (command.voice != voice) continue;
        if (command.kind == kVoiceCommandNoteOff) {
          event_active = false;
          continue;
        }
        event_active = true;
        event_note = static_cast<float>(command.note);
        const float event_semitones = event_note +
            performance_state.tonic + performance_state.fm;
        const float event_frequency =
            SemitonesToRatio(event_semitones - 69.0f) * a3;
        const uint8_t trigger = performance_state.internal_exciter ? 1u : 0u;
        if (event_count && scratch.fm[event_count - 1].sample_offset ==
                               command.sample_offset) {
          scratch.fm[event_count - 1].normalized_frequency = event_frequency;
          scratch.fm[event_count - 1].trigger |= trigger;
        } else {
          if (event_count >= kMaxBlockSize) return false;
          scratch.fm[event_count].sample_offset = command.sample_offset;
          scratch.fm[event_count].normalized_frequency = event_frequency;
          scratch.fm[event_count].trigger = trigger;
          scratch.fm[event_count].reset = 0u;
          ++event_count;
        }
      }
      FMVoice& fm = fm_voice_[voice];
      fm.set_frequency(initial_frequency);
      fm.set_ratio(patch.structure);
      fm.set_brightness(patch.brightness);
      fm.set_feedback_amount(patch.position);
      fm.set_position(0.0f);
      fm.set_damping(patch.damping);
      if (event_count) {
        if (!fm.ProcessWithPitchEvents(
                resonator_input_, out_buffer_, aux_buffer_, size,
                scratch.fm, event_count)) return false;
      } else {
        fm.Process(resonator_input_, out_buffer_, aux_buffer_, size);
      }
    } else {
      const int32_t num_strings =
          model_ == RESONATOR_MODEL_STRING ? 1 : 2 * kMaxPolyphony / polyphony_;
      float initial_string_notes[kNumStrings] = {};
      if (model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
          model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
        const float parameter = model_ == RESONATOR_MODEL_SYMPATHETIC_STRING
            ? patch.structure : 2.0f + performance_state.chord;
        ComputeSympatheticStringsNotes(
            performance_state.tonic + performance_state.fm,
            initial_semitones, parameter, initial_string_notes, num_strings);
      } else {
        initial_string_notes[0] = initial_semitones;
      }

      const float gain = 1.0f /
          Sqrt(static_cast<float>(num_strings) * 2.0f);
      for (size_t sample = 0; sample < size; ++sample)
        resonator_input_[sample] *= gain;
      excitation_filter_[voice].set_f_q<FREQUENCY_DIRTY>(
          filter_cutoff, filter_q);
      excitation_filter_[voice].Process<FILTER_MODE_LOW_PASS>(
          resonator_input_, resonator_input_, size);

      if (performance_state.internal_exciter) {
        size_t trigger_count = 0u;
        bool event_active = owner_active_[voice] && !reset_lane[voice];
        float event_note = note_[voice];
        for (uint8_t i = 0; i < schedule.ordered_count; ++i) {
          const VoiceCommand& command = schedule.ordered[i];
          if (command.kind == kVoiceCommandStrum) {
            if (performance_state.internal_strum && event_active) {
              const float strum_semitones = event_note +
                  performance_state.tonic + performance_state.fm;
              const float event_frequency =
                  SemitonesToRatio(strum_semitones - 69.0f) * a3;
              const float event_filter_cutoff = min(
                  event_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f),
                  0.499f);
              if (trigger_count &&
                  scratch.plucker[trigger_count - 1].sample_offset ==
                      command.sample_offset) {
                scratch.plucker[trigger_count - 1].frequency = event_frequency;
                scratch.plucker[trigger_count - 1].cutoff =
                    event_filter_cutoff * 8.0f;
                scratch.plucker[trigger_count - 1].position = patch.position;
              } else {
                if (trigger_count >= kMaxBlockSize) return false;
                scratch.plucker[trigger_count].sample_offset = command.sample_offset;
                scratch.plucker[trigger_count].frequency = event_frequency;
                scratch.plucker[trigger_count].cutoff = event_filter_cutoff * 8.0f;
                scratch.plucker[trigger_count].position = patch.position;
                scratch.plucker[trigger_count].reset = 0u;
                ++trigger_count;
              }
            }
            continue;
          }
          if (command.voice != voice) continue;
          if (command.kind == kVoiceCommandNoteOff) {
            event_active = false;
            continue;
          }
          event_active = true;
          event_note = static_cast<float>(command.note);
          const float event_semitones = event_note +
              performance_state.tonic + performance_state.fm;
          const float event_frequency =
              SemitonesToRatio(event_semitones - 69.0f) * a3;
          const float event_filter_cutoff = min(
              event_frequency * SemitonesToRatio((cutoff - 0.5f) * 96.0f),
              0.499f);
          if (trigger_count &&
              scratch.plucker[trigger_count - 1].sample_offset ==
                  command.sample_offset) {
            scratch.plucker[trigger_count - 1].frequency = event_frequency;
            scratch.plucker[trigger_count - 1].cutoff =
                event_filter_cutoff * 8.0f;
            scratch.plucker[trigger_count - 1].position = patch.position;
          } else {
            if (trigger_count >= kMaxBlockSize) return false;
            scratch.plucker[trigger_count].sample_offset = command.sample_offset;
            scratch.plucker[trigger_count].frequency = event_frequency;
            scratch.plucker[trigger_count].cutoff = event_filter_cutoff * 8.0f;
            scratch.plucker[trigger_count].position = patch.position;
            scratch.plucker[trigger_count].reset = 0u;
            ++trigger_count;
          }
        }
        if (!plucker_[voice].ProcessWithTriggerEvents(
                noise_burst_buffer_, size, scratch.plucker, trigger_count))
          return false;
        for (size_t sample = 0; sample < size; ++sample)
          resonator_input_[sample] += noise_burst_buffer_[sample];
      }
      dc_blocker_[voice].Process(resonator_input_, size);

      float structure = patch.structure;
      const float dispersion = structure < 0.24f
          ? (structure - 0.24f) * 4.166f
          : (structure > 0.26f ? (structure - 0.26f) * 1.35135f : 0.0f);
      for (int32_t string = 0; string < num_strings; ++string) {
        const int32_t index = voice + string * polyphony_;
        String& string_voice = string_[index];
        const float lfo_value = lfo_[index].Next();
        float brightness = patch.brightness;
        float damping = patch.damping;
        float position = patch.position;
        float glide = 1.0f;
        const float string_index =
            static_cast<float>(string) / static_cast<float>(num_strings);
        const float* string_input = resonator_input_;
        if (string > 0 && performance_state.internal_exciter) {
          brightness *= (2.0f - brightness);
          brightness *= (2.0f - brightness);
          damping = 0.7f + patch.damping * 0.27f;
          const float amount =
              (0.5f - fabs(0.5f - patch.position)) * 0.9f;
          position = patch.position + lfo_value * amount;
          glide = SemitonesToRatio((brightness - 1.0f) * 36.0f);
          string_input = sympathetic_resonator_input_[voice];
        }
        string_voice.set_dispersion(dispersion);
        string_voice.set_frequency(
            SemitonesToRatio(initial_string_notes[string] - 69.0f) * a3,
            glide);
        string_voice.set_brightness(brightness);
        string_voice.set_position(position);
        string_voice.set_damping(
            damping + string_index * (0.95f - damping));

        size_t event_count = 0;
        for (size_t i = 0; i < lane_count; ++i) {
          const VoiceCommand& command = lane_commands[i];
          if (command.kind == kVoiceCommandNoteOff) continue;
          float event_string_notes[kNumStrings] = {};
          const float event_note = static_cast<float>(command.note) +
              performance_state.tonic + performance_state.fm;
          if (model_ == RESONATOR_MODEL_SYMPATHETIC_STRING ||
              model_ == RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED) {
            const float parameter =
                model_ == RESONATOR_MODEL_SYMPATHETIC_STRING
                    ? patch.structure : 2.0f + performance_state.chord;
            ComputeSympatheticStringsNotes(
                performance_state.tonic + performance_state.fm,
                event_note, parameter, event_string_notes, num_strings);
          } else {
            event_string_notes[0] = event_note;
          }
          const float event_frequency =
              SemitonesToRatio(event_string_notes[string] - 69.0f) * a3;
          if (event_count &&
              scratch.string[event_count - 1].sample_offset ==
                  command.sample_offset) {
            scratch.string[event_count - 1].frequency = event_frequency;
          } else {
            scratch.string[event_count].sample_offset =
                command.sample_offset;
            scratch.string[event_count].frequency = event_frequency;
            scratch.string[event_count].reset = 0u;
            ++event_count;
          }
        }
        if (!string_voice.ProcessWithFrequencyEvents(
                string_input, out_buffer_, aux_buffer_, size,
                event_count ? scratch.string : NULL, event_count)) return false;
        if (string == 0) {
          const float feedback_gain = 0.2f / static_cast<float>(num_strings);
          for (size_t sample = 0; sample < size; ++sample) {
            sympathetic_resonator_input_[voice][sample] =
                feedback_gain * (out_buffer_[sample] - aux_buffer_[sample]);
          }
        }
      }
    }

#ifdef TEST
    for (size_t sample = 0; sample < size; ++sample) {
      host_owner_voice_out_[voice][sample] = out_buffer_[sample];
      host_owner_voice_aux_[voice][sample] = aux_buffer_[sample];
    }
#endif
    if (polyphony_ == 1) {
      for (size_t sample = 0; sample < size; ++sample) {
        out[sample] += out_buffer_[sample];
        aux[sample] += aux_buffer_[sample];
      }
    } else {
      float* destination = voice & 1 ? aux : out;
      for (size_t sample = 0; sample < size; ++sample) {
        destination[sample] += out_buffer_[sample] - aux_buffer_[sample];
      }
    }
    owner_random_state_[voice] = Random::state();
    random_guard.Restore();
    note_[voice] = next_note[voice];
  }

  for (int32_t voice = 0; voice < polyphony_; ++voice) {
    owner_id_[voice] = next_owner_id[voice];
    owner_source_[voice] = next_owner_source[voice];
    owner_active_[voice] = next_owner_active[voice];
  }
  limiter_.Process(out, aux, size, model_gains_[model_]);
  return true;
}

"""
source = once(source, "/* static */\nfloat Part::model_gains_[] = {",
              method + "/* static */\nfloat Part::model_gains_[] = {",
              "owner renderer implementation insertion")

PART_H.write_text(header)
PART_CC.write_text(source)
print("Added validated owner/lane-addressed rendering for Modal, FM Voice and all three String models.")
