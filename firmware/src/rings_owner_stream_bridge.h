/* SPDX-License-Identifier: GPL-3.0-only
 * Bounded owner-command audio consumer. This is host-tested and is not wired
 * into boot or the production mixer.
 */
#ifndef RIC_RINGS_OWNER_STREAM_BRIDGE_H
#define RIC_RINGS_OWNER_STREAM_BRIDGE_H
#include <stddef.h>
#include <stdint.h>
#include "rings_clouds_abi.h"
#include "rings_event_transaction_storage.h"
#include "rings_event_abi_adapter.h"
#include "rings_rate_adapter.h"
#include "rings_buffer_ranges.h"
extern "C" {
#include "marbles_runtime_outputs.h"
#include "marbles_routing.h"
#include "marbles_rings_pitch_config.h"
}

/* Optional target instrumentation; host and production defaults are no-ops. */
#ifndef RIC_OWNER_PROFILE_BEGIN
#define RIC_OWNER_PROFILE_BEGIN(stage) ((void)0)
#define RIC_OWNER_PROFILE_END(stage) ((void)0)
#endif

#define RIC_RINGS_OWNER_PENDING_MAX 128u
#define RIC_RINGS_OWNER_PENDING_RAM_CAPACITY 64u
#define RIC_RINGS_OWNER_STREAM_MAX_OUTPUT 130u

namespace ric {
namespace rings_event {

struct OwnerStreamOps {
  int32_t (*validate)(const ric_rings_performance_t*, const ric_rings_patch_t*);
  int32_t (*strummer)(const float*, uint32_t, ric_rings_performance_t*);
  int32_t (*process)(const ric_rings_performance_t*, const ric_rings_patch_t*,
                     const float*, float*, float*, uint32_t,
                     const ric_rings_voice_command_t*, uint32_t,
                     const ric_rings_strum_event_t*, uint32_t);
};

/* Internal delayed commands need no 16-bit sample offset, trigger mask,
 * or reserved bytes. Keep the public ABI unchanged and expand on dispatch. */
struct PendingVoiceCommand {
  uint16_t owner_id;
  uint8_t sample_offset;
  /* kind: bits 0..1 (0 = native PITCH 5), source: bits 2..4, voice: bits 5..6,
   * reset_before_note_on: bit 7. */
  uint8_t flags;
  uint8_t note;
  uint8_t velocity;
  uint8_t batch_index;
  uint8_t batch_count;
  uint8_t batch_kind;
};
typedef char pending_voice_command_size_check[
    sizeof(PendingVoiceCommand) == 10u ? 1 : -1];

#define RIC_RINGS_OWNER_PENDING_STRUM_MAX 8u
struct PendingStrumEvent { uint8_t sample_offset; uint8_t source_mask; };
typedef char pending_strum_event_size_check[
    sizeof(PendingStrumEvent) == 2u ? 1 : -1];

inline uint8_t OwnerStreamPendingKind(const PendingVoiceCommand& pending) {
  const uint8_t compact = static_cast<uint8_t>(pending.flags & 0x03u);
  return compact ? compact : static_cast<uint8_t>(RIC_RINGS_ABI_PITCH);
}
inline uint8_t OwnerStreamPendingSource(const PendingVoiceCommand& pending) {
  return static_cast<uint8_t>((pending.flags >> 2u) & 0x07u);
}
inline uint8_t OwnerStreamPendingVoice(const PendingVoiceCommand& pending) {
  return static_cast<uint8_t>((pending.flags >> 5u) & 0x03u);
}
inline uint8_t OwnerStreamPendingReset(const PendingVoiceCommand& pending) {
  return static_cast<uint8_t>((pending.flags >> 7u) & 0x01u);
}
inline PendingVoiceCommand OwnerStreamPackPending(
    const ric_rings_voice_command_t& command, uint8_t offset) {
  PendingVoiceCommand pending = {};
  pending.owner_id = command.owner_id;
  pending.sample_offset = offset;
  pending.flags = static_cast<uint8_t>(
      (command.kind == RIC_RINGS_ABI_PITCH ? 0u : (command.kind & 0x03u)) |
      ((command.source & 0x07u) << 2u) |
      ((command.voice & 0x03u) << 5u) |
      ((command.reset_before_note_on & 0x01u) << 7u));
  pending.note = command.note;
  pending.velocity = command.velocity;
  pending.batch_index = command.batch_index;
  pending.batch_count = command.batch_count;
  pending.batch_kind = command.batch_kind;
  return pending;
}
inline int16_t OwnerStreamUnitToQ15(float value) {
  if (!(value > 0.0f)) return 0;
  if (value >= 1.0f) return 32767;
  return static_cast<int16_t>(value * 32767.0f + 0.5f);
}
inline float OwnerStreamQ15ToUnit(int32_t value) {
  if (value < 0) value = 0;
  if (value > 32767) value = 32767;
  return static_cast<float>(value) / 32767.0f;
}
inline void OwnerStreamApplyMarbles(
    const ric_rings_performance_t* base_performance,
    const ric_rings_patch_t* base_patch,
    const marbles_routing_t* routing,
    const marbles_runtime_output_t* output,
    uint8_t pitch_span,
    ric_rings_performance_t* modulated_performance,
    ric_rings_patch_t* modulated_patch) {
  if (!base_performance || !base_patch || !routing || !output ||
      !modulated_performance || !modulated_patch) return;
  *modulated_performance = *base_performance;
  *modulated_patch = *base_patch;
  const int16_t sources[MARBLES_LANE_COUNT] = {
      output->x1, output->x2, output->x3, output->y};
  int32_t modulation[MARBLES_ROUTE_DEST_COUNT] = {};
  for (uint32_t lane = 0u; lane < MARBLES_LANE_COUNT; ++lane) {
    const uint8_t destination = routing->lane[lane].destination;
    if (destination > MARBLES_ROUTE_PITCH &&
        destination < MARBLES_ROUTE_DEST_COUNT)
      modulation[destination] += marbles_routing_modulation(
          &routing->lane[lane], sources[lane]);
  }
  modulated_patch->structure = OwnerStreamQ15ToUnit(
      static_cast<int32_t>(OwnerStreamUnitToQ15(base_patch->structure)) +
      modulation[MARBLES_ROUTE_STRUCTURE]);
  modulated_patch->brightness = OwnerStreamQ15ToUnit(
      static_cast<int32_t>(OwnerStreamUnitToQ15(base_patch->brightness)) +
      modulation[MARBLES_ROUTE_BRIGHTNESS]);
  modulated_patch->damping = OwnerStreamQ15ToUnit(
      static_cast<int32_t>(OwnerStreamUnitToQ15(base_patch->damping)) +
      modulation[MARBLES_ROUTE_DAMPING]);
  modulated_patch->position = OwnerStreamQ15ToUnit(
      static_cast<int32_t>(OwnerStreamUnitToQ15(base_patch->position)) +
      modulation[MARBLES_ROUTE_POSITION]);
  // Pitch belongs to the producer's selected V/oct source and is carried
  // by owner-addressed NOTE_ON/PITCH records. Applying CV again to global
  // tonic would double Marbles pitch and retune manual owners/release tails.
  // Keep the argument for the existing caller ABI; only patch CVs apply here.
  (void)pitch_span;
}

inline ric_rings_voice_command_t OwnerStreamExpandPending(
    const PendingVoiceCommand& pending) {
  ric_rings_voice_command_t command = {};
  command.sample_offset = pending.sample_offset;
  command.owner_id = pending.owner_id;
  command.kind = OwnerStreamPendingKind(pending);
  command.source = OwnerStreamPendingSource(pending);
  command.voice = OwnerStreamPendingVoice(pending);
  command.note = pending.note;
  command.velocity = pending.velocity;
  command.trigger_mask = 0u;
  command.batch_index = pending.batch_index;
  command.batch_count = pending.batch_count;
  command.batch_kind = pending.batch_kind;
  command.reset_before_note_on = OwnerStreamPendingReset(pending);
  return command;
}

inline bool OwnerStreamBuildPendingCommands(
    const ric_rings_event_transaction_t& transaction,
    GroupAllocatorState* allocator,
    PendingVoiceCommand* output_a, size_t output_a_capacity,
    PendingVoiceCommand* output_b, size_t output_b_capacity,
    size_t* output_count) {
  if (!allocator || !output_count ||
      (output_a_capacity && !output_a) ||
      (output_b_capacity && !output_b) ||
      !GroupAllocatorValid(*allocator)) return false;
  ric_rings_event_cursor_t check_cursor = {};
  GroupAllocatorState check_allocator = *allocator;
  size_t required = 0u;
  VoiceCommandPitchOrder order = {};
  for (;;) {
    VoiceCommand action_commands[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
    size_t action_count = 0u;
    const int result = ConsumeNextAction(
        transaction, &check_cursor, &check_allocator,
        action_commands, RIC_RINGS_NOTE_GROUP_MAX_NOTES, &action_count);
    if (result < 0) return false;
    if (result == 0) break;
    for (size_t i = 0u; i < action_count; ++i) {
      const VoiceCommand& command = action_commands[i];
      if (command.kind == kVoiceCommandStrum) continue;
      if (command.kind < kVoiceCommandNoteOn ||
          (command.kind > kVoiceCommandRetrigger && command.kind != kVoiceCommandPitch) ||
          command.sample_offset > UINT8_MAX ||
          !AcceptVoiceCommandPitchOrder(&order, command.sample_offset,
                                        command.kind, command.voice) ||
          command.reset_before_note_on > 1u ||
          (command.reset_before_note_on &&
           (command.kind != kVoiceCommandNoteOn ||
            command.voice >= check_allocator.polyphony)) ||
          required >= kLaneDispatchMaxCommands)
        return false;
      ++required;
    }
    // Strum actions are dispatched through the parallel event lane.
  }
  if (required > output_a_capacity + output_b_capacity ||
      required > kLaneDispatchMaxCommands)
    return false;

  ric_rings_event_cursor_t next_cursor = {};
  GroupAllocatorState next_allocator = *allocator;
  size_t written = 0u;
  for (;;) {
    VoiceCommand action_commands[RIC_RINGS_NOTE_GROUP_MAX_NOTES] = {};
    size_t action_count = 0u;
    const int result = ConsumeNextAction(
        transaction, &next_cursor, &next_allocator,
        action_commands, RIC_RINGS_NOTE_GROUP_MAX_NOTES, &action_count);
    if (result < 0) return false;
    if (result == 0) break;
    for (size_t i = 0u; i < action_count; ++i) {
      const VoiceCommand& source = action_commands[i];
      if (source.kind == kVoiceCommandStrum) continue;
      if (source.sample_offset > UINT8_MAX || written >= required) return false;
      ric_rings_voice_command_t command = {};
      command.sample_offset = source.sample_offset;
      command.owner_id = source.owner_id;
      command.kind = source.kind;
      command.source = source.source;
      command.voice = source.voice;
      command.note = source.note;
      command.velocity = source.velocity;
      command.batch_index = source.batch_index;
      command.batch_count = source.batch_count;
      command.batch_kind = source.batch_kind;
      command.reset_before_note_on = source.reset_before_note_on;
      const PendingVoiceCommand pending = OwnerStreamPackPending(
          command, static_cast<uint8_t>(source.sample_offset));
      if (written < output_a_capacity)
        output_a[written] = pending;
      else
        output_b[written - output_a_capacity] = pending;
      ++written;
    }
  }
  if (written != required) return false;
  *allocator = next_allocator;
  *output_count = written;
  return true;
}

/* Begin the post-transaction workspace lifetime only after the consumer
 * has finished reading/expanding the complete transaction and no cursor or
 * transaction pointer will be used again in this block. */
inline ric_rings_event_workspace_t* OwnerStreamBeginWorkspace(
    ric_rings_event_storage_t* storage) {
  if (!storage) return 0;
  /* Trivial union-member assignment begins the workspace member lifetime
   * without requiring the target C++ standard library's <new> header. */
  storage->workspace = ric_rings_event_workspace_t();
  return &storage->workspace;
}

/* Host/C++ callers can explicitly begin a new producer transaction after a
 * previous block used the workspace member. Production C producers begin the
 * transaction by writing its first member through the C accessor. */
inline ric_rings_event_transaction_t* OwnerStreamBeginTransaction(
    ric_rings_event_storage_t* storage) {
  if (!storage) return 0;
  storage->transaction = ric_rings_event_transaction_t();
  return &storage->transaction;
}

typedef char workspace_frame_bound_check[
    RIC_RINGS_EVENT_WORKSPACE_FRAMES == RIC_RATE_MAX_OUTPUT_BLOCK ? 1 : -1];
typedef char workspace_abi_scratch_bound_check[
    sizeof(((ric_rings_event_workspace_t*)0)->abi_command_scratch) ==
        sizeof(ric_rings_voice_command_t) * kLaneDispatchMaxCommands ? 1 : -1];

enum OwnerStreamFaultStage {
  kOwnerFaultNone = 0, kOwnerFaultMerge = 1, kOwnerFaultInputRate = 2,
  kOwnerFaultStrummer = 3, kOwnerFaultDispatch = 4, kOwnerFaultRender = 5,
  kOwnerFaultDrain = 6, kOwnerFaultOutputRate = 7
};

struct OwnerStream {
  ric_rate_mono_up_converter_t to_rings;
  ric_rate_converter_t to_fm;
  GroupAllocatorState allocator;
  PendingVoiceCommand pending[RIC_RINGS_OWNER_PENDING_RAM_CAPACITY];
  PendingVoiceCommand* pending_overflow;
  uint64_t input_frames;
  uint64_t rings_frames;
  uint16_t pending_count;
  PendingStrumEvent pending_strum[RIC_RINGS_OWNER_PENDING_STRUM_MAX];
  uint8_t pending_strum_count;
  marbles_runtime_output_t marbles_output;
  uint8_t marbles_output_valid;
  uint8_t exciter_silence_remaining;
  uint8_t output_silence_remaining;
  uint8_t faulted;
};

inline PendingVoiceCommand* OwnerStreamPendingAt(OwnerStream* s,
                                                  uint16_t index) {
  return index < RIC_RINGS_OWNER_PENDING_RAM_CAPACITY
      ? &s->pending[index]
      : &s->pending_overflow[index - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY];
}
inline const PendingVoiceCommand* OwnerStreamPendingAt(
    const OwnerStream* s, uint16_t index) {
  return index < RIC_RINGS_OWNER_PENDING_RAM_CAPACITY
      ? &s->pending[index]
      : &s->pending_overflow[index - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY];
}


inline bool OwnerStreamStageStrumEvents(
    const OwnerStream* s, const ric_rings_event_transaction_t& transaction,
    PendingStrumEvent* staged, uint8_t* staged_count) {
  if (!s || !staged || !staged_count ||
      s->pending_strum_count > RIC_RINGS_OWNER_PENDING_STRUM_MAX ||
      transaction.strum.count > RIC_RINGS_STRUM_CAPACITY) return false;
  uint8_t count = s->pending_strum_count;
  for (uint8_t i = 0u; i < count; ++i) staged[i] = s->pending_strum[i];
  for (uint8_t i = 0u; i < transaction.strum.count; ++i) {
    const ric_rings_trigger_event_t& event = transaction.strum.events[i];
    const uint64_t absolute = ric_rate_event_frame(
        s->input_frames + event.sample_offset, 0u);
    if (absolute < s->rings_frames ||
        absolute - s->rings_frames > UINT8_MAX ||
        !event.trigger_mask ||
        (event.trigger_mask & static_cast<uint8_t>(
            ~(RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3)))) return false;
    const uint8_t frame = static_cast<uint8_t>(absolute - s->rings_frames);
    uint8_t at = 0u;
    while (at < count && staged[at].sample_offset < frame) ++at;
    if (at < count && staged[at].sample_offset == frame) {
      staged[at].source_mask = static_cast<uint8_t>(
          staged[at].source_mask | event.trigger_mask);
      continue;
    }
    if (count >= RIC_RINGS_OWNER_PENDING_STRUM_MAX) return false;
    for (uint8_t move = count; move > at; --move)
      staged[move] = staged[move - 1u];
    staged[at].sample_offset = frame;
    staged[at].source_mask = event.trigger_mask;
    ++count;
  }
  *staged_count = count;
  return true;
}
struct OwnerStreamMergeCursor {
  uint16_t old_index;
  uint16_t new_index;
};
inline const PendingVoiceCommand* OwnerStreamNextMergedPending(
    const OwnerStream* s, uint16_t old_count, uint16_t new_count,
    OwnerStreamMergeCursor* cursor) {
  if (!s || !cursor ||
      (cursor->old_index >= old_count && cursor->new_index >= new_count))
    return 0;
  if (cursor->old_index >= old_count)
    return OwnerStreamPendingAt(s, static_cast<uint16_t>(
        old_count + cursor->new_index++));
  if (cursor->new_index >= new_count)
    return OwnerStreamPendingAt(s, cursor->old_index++);
  const PendingVoiceCommand* old_command =
      OwnerStreamPendingAt(s, cursor->old_index);
  const PendingVoiceCommand* new_command =
      OwnerStreamPendingAt(s, static_cast<uint16_t>(
          old_count + cursor->new_index));
  if (old_command->sample_offset <= new_command->sample_offset) {
    ++cursor->old_index;
    return old_command;
  }
  ++cursor->new_index;
  return new_command;
}
inline bool OwnerStreamHasStrumAt(
    const PendingStrumEvent* events, uint8_t count, uint8_t frame) {
  for (uint8_t i = 0u; i < count; ++i)
    if (events[i].sample_offset == frame) return true;
  return false;
}
inline bool OwnerStreamValidateStrumPairs(
    const OwnerStream* s, uint16_t old_count, uint16_t new_count,
    const PendingStrumEvent* events, uint8_t event_count) {
  if (!s || (event_count && !events)) return false;
  for (uint8_t e = 0u; e < event_count; ++e) {
    bool matched = false;
    OwnerStreamMergeCursor cursor = {};
    const PendingVoiceCommand* on = 0;
    while ((on = OwnerStreamNextMergedPending(
                s, old_count, new_count, &cursor)) != 0) {
      if (on->sample_offset > events[e].sample_offset) break;
      if (OwnerStreamPendingKind(*on) != RIC_RINGS_ABI_NOTE_ON ||
          on->sample_offset != events[e].sample_offset) continue;
      OwnerStreamMergeCursor tail = cursor;
      const PendingVoiceCommand* off = 0;
      while ((off = OwnerStreamNextMergedPending(
                  s, old_count, new_count, &tail)) != 0) {
        if (off->sample_offset > on->sample_offset) break;
        if (OwnerStreamPendingKind(*off) == RIC_RINGS_ABI_NOTE_OFF &&
            off->sample_offset == on->sample_offset &&
            off->owner_id == on->owner_id &&
            OwnerStreamPendingSource(*off) == OwnerStreamPendingSource(*on) &&
            OwnerStreamPendingVoice(*off) == OwnerStreamPendingVoice(*on)) {
          matched = true;
          break;
        }
      }
      if (matched) break;
    }
    if (!matched) return false;
  }
  OwnerStreamMergeCursor cursor = {};
  const PendingVoiceCommand* on = 0;
  while ((on = OwnerStreamNextMergedPending(
              s, old_count, new_count, &cursor)) != 0) {
    if (OwnerStreamPendingKind(*on) != RIC_RINGS_ABI_NOTE_ON) continue;
    OwnerStreamMergeCursor tail = cursor;
    const PendingVoiceCommand* off = 0;
    while ((off = OwnerStreamNextMergedPending(
                s, old_count, new_count, &tail)) != 0) {
      if (off->sample_offset > on->sample_offset) break;
      if (OwnerStreamPendingKind(*off) == RIC_RINGS_ABI_NOTE_OFF &&
          off->sample_offset == on->sample_offset &&
          off->owner_id == on->owner_id &&
          OwnerStreamPendingSource(*off) == OwnerStreamPendingSource(*on) &&
          OwnerStreamPendingVoice(*off) == OwnerStreamPendingVoice(*on)) {
        if (OwnerStreamPendingSource(*on) != RIC_RINGS_NOTE_SOURCE_SEQUENCER ||
            !OwnerStreamHasStrumAt(events, event_count, on->sample_offset))
          return false;
        break;
      }
    }
  }
  return true;
}

inline int32_t OwnerStreamAbiValidate(
    const ric_rings_performance_t* p, const ric_rings_patch_t* patch) {
  return ric_rings_validate_stream_inputs(p, patch);
}
inline int32_t OwnerStreamAbiStrummer(
    const float* input, uint32_t frames, ric_rings_performance_t* p) {
  return ric_rings_strummer_process(input, frames, p);
}
inline int32_t OwnerStreamAbiProcess(
    const ric_rings_performance_t* p, const ric_rings_patch_t* patch,
    const float* input, float* out, float* aux, uint32_t frames,
    const ric_rings_voice_command_t* commands, uint32_t count,
    const ric_rings_strum_event_t* strum_events, uint32_t strum_count) {
  return ric_rings_process_voice_commands_and_strum_events(
      p, patch, input, out, aux, frames, commands, count,
      strum_events, strum_count);
}
inline void OwnerStreamBindAbi(OwnerStreamOps* ops) {
  if (!ops) return;
  ops->validate = OwnerStreamAbiValidate;
  ops->strummer = OwnerStreamAbiStrummer;
  ops->process = OwnerStreamAbiProcess;
}

/* True only while a resonator lane is owned or its DSP tail has not
 * drained. Future delayed commands alone do not make this block audible. */
/* Diagnostic snapshot: owned and released-undrained lanes are disjoint. */
inline uint32_t OwnerStreamLaneCounts(const OwnerStream* s) {
  if (!s || s->faulted || s->allocator.polyphony > kGroupAllocatorVoices)
    return 0u;
  uint32_t owned = 0u, tails = 0u;
  for (size_t i = 0u; i < s->allocator.polyphony; ++i) {
    const GroupVoice& voice = s->allocator.voices[i];
    if (voice.owned) ++owned;
    else if (voice.tail_active) ++tails;
  }
  return owned | (tails << 8);
}

inline bool OwnerStreamHasActiveOutput(const OwnerStream* s) {
  if (!s || s->faulted || s->allocator.polyphony > kGroupAllocatorVoices)
    return false;
  for (size_t i = 0u; i < s->allocator.polyphony; ++i) {
    const GroupVoice& voice = s->allocator.voices[i];
    if (voice.owned || voice.tail_active) return true;
  }
  return false;
}

inline bool OwnerStreamInit(OwnerStream* s, uint8_t polyphony,
                             PendingVoiceCommand* pending_overflow) {
  if (!s || !pending_overflow ||
      ric_rings_buffer_ranges_overlap(
          s, sizeof(*s), pending_overflow,
          sizeof(PendingVoiceCommand) *
              (RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY)))
    return false;
  GroupAllocatorState allocator = {};
  if (!GroupAllocatorInit(&allocator, polyphony)) return false;
  /* Never place the multi-kilobyte stream object on the audio stack. */
  uint8_t* storage = reinterpret_cast<uint8_t*>(s);
  for (size_t i = 0u; i < sizeof(*s); ++i) storage[i] = 0u;
  uint8_t* overflow = reinterpret_cast<uint8_t*>(pending_overflow);
  for (size_t i = 0u;
       i < sizeof(PendingVoiceCommand) *
               (RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY);
       ++i) overflow[i] = 0u;
  s->pending_overflow = pending_overflow;
  ric_rate_mono_up_converter_init(&s->to_rings);
  ric_rate_converter_init(&s->to_fm, 1u);
  s->to_fm.phase = RIC_RATE_DOWN_M - 1u;
  s->allocator = allocator;
  return true;
}

inline bool OwnerStreamInsertCompact(OwnerStream* s,
                                     const PendingVoiceCommand& command) {
  if (!s || !s->pending_overflow ||
      s->pending_count >= RIC_RINGS_OWNER_PENDING_MAX) return false;
  size_t at = s->pending_count;
  while (at && OwnerStreamPendingAt(s, static_cast<uint16_t>(at - 1u))->sample_offset >
                   command.sample_offset) {
    *OwnerStreamPendingAt(s, static_cast<uint16_t>(at)) =
        *OwnerStreamPendingAt(s, static_cast<uint16_t>(at - 1u));
    --at;
  }
  *OwnerStreamPendingAt(s, static_cast<uint16_t>(at)) = command;
  ++s->pending_count;
  return true;
}

/* Merge the sorted transaction tail with the sorted delayed-command prefix.
 * Work backwards so the append region remains readable until consumed. Equal
 * offsets retain stable order: older pending commands precede new commands. */
inline bool OwnerStreamMergePendingTail(OwnerStream* s,
                                        uint16_t old_count,
                                        uint16_t new_count) {
  if (!s || old_count > RIC_RINGS_OWNER_PENDING_MAX ||
      new_count > RIC_RINGS_OWNER_PENDING_MAX - old_count ||
      s->pending_count != old_count) return false;
  /* Consume the appended tail in order. Each insertion can shift only the
   * existing prefix and overwrite its own source slot; later tail records
   * remain untouched. The insertion's strict '>' comparison preserves stable
   * order for equal offsets (old records first, then new records). */
  for (uint16_t i = 0u; i < new_count; ++i) {
    const PendingVoiceCommand command =
        *OwnerStreamPendingAt(s, static_cast<uint16_t>(old_count + i));
    if (!OwnerStreamInsertCompact(s, command)) return false;
  }
  return true;
}

inline void OwnerStreamRemove(OwnerStream* s, uint16_t count) {
  if (!count) return;
  for (uint16_t i = count; i < s->pending_count; ++i) {
    *OwnerStreamPendingAt(s, static_cast<uint16_t>(i - count)) =
        *OwnerStreamPendingAt(s, i);
  }
  s->pending_count = static_cast<uint16_t>(s->pending_count - count);
}

/* Consume one validated transaction. Owner commands and T1/T3 StrumEvents
 * share the same causal FM-1 -> Rings sample mapping and are dispatched
 * together through one Part pass at chunk-local offsets. */
inline int32_t OwnerStreamProcess(
    OwnerStream* s, const OwnerStreamOps* ops,
    ric_rings_performance_t* performance, const ric_rings_patch_t* patch,
    const float* input, uint32_t input_frames,
    ric_rings_event_storage_t* storage, uint32_t output_capacity,
    volatile marbles_runtime_event_queue_t* marbles_queue = 0,
    const marbles_routing_t* marbles_routing = 0,
    uint8_t marbles_pitch_span = MARBLES_RINGS_PITCH_SPAN_DEFAULT) {
  if (!s || !s->pending_overflow || s->faulted || !ops || !ops->validate || !ops->strummer ||
      !ops->process || !performance || !patch || !storage || !input_frames ||
      input_frames > RIC_RATE_MAX_INPUT_BLOCK ||
      storage->transaction.midi.block_samples != input_frames ||
      storage->transaction.validated != 1u || storage->transaction.failed_closed ||
      output_capacity > RIC_RINGS_OWNER_STREAM_MAX_OUTPUT)
    return -1;
  const ric_rings_event_transaction_t* transaction = &storage->transaction;
  if ((input && ric_rings_buffer_ranges_overlap(input, input_frames * sizeof(float), s, sizeof(*s))) ||
      ric_rings_buffer_ranges_overlap(storage, sizeof(*storage), s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(
          s->pending_overflow,
          sizeof(PendingVoiceCommand) *
              (RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY),
          s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(
          s->pending_overflow,
          sizeof(PendingVoiceCommand) *
              (RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY),
          storage, sizeof(*storage)) ||
      (input && ric_rings_buffer_ranges_overlap(
          s->pending_overflow,
          sizeof(PendingVoiceCommand) *
              (RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY),
          input, input_frames * sizeof(float))) ||
      ric_rings_buffer_ranges_overlap(
          s->pending_overflow,
          sizeof(PendingVoiceCommand) *
              (RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY),
          performance, sizeof(*performance)) ||
      ric_rings_buffer_ranges_overlap(
          s->pending_overflow,
          sizeof(PendingVoiceCommand) *
              (RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY),
          patch, sizeof(*patch)) ||
      (input && ric_rings_buffer_ranges_overlap(input, input_frames * sizeof(float), storage, sizeof(*storage))) ||
      (input && ric_rings_buffer_ranges_overlap(input, input_frames * sizeof(float),
                                                performance, sizeof(*performance))) ||
      (input && ric_rings_buffer_ranges_overlap(input, input_frames * sizeof(float),
                                                patch, sizeof(*patch))) ||
      ric_rings_buffer_ranges_overlap(performance, sizeof(*performance), storage, sizeof(*storage)) ||
      ric_rings_buffer_ranges_overlap(patch, sizeof(*patch), storage, sizeof(*storage)) ||
      ric_rings_buffer_ranges_overlap(performance, sizeof(*performance), s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(patch, sizeof(*patch), s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(performance, sizeof(*performance), patch, sizeof(*patch)))
    return -1;
  if (ops->validate(performance, patch) != 0 ||
      UINT64_MAX - s->input_frames < input_frames)
    return -1;

  const uint32_t expected_rings =
      (input_frames * RIC_RATE_UP_L - s->to_rings.phase +
       RIC_RATE_UP_M - 1u) / RIC_RATE_UP_M;
  const uint32_t expected_fm =
      (expected_rings * RIC_RATE_DOWN_L - s->to_fm.phase +
       RIC_RATE_DOWN_M - 1u) / RIC_RATE_DOWN_M;
  if (!expected_rings || expected_rings > RIC_RATE_MAX_OUTPUT_BLOCK ||
      expected_fm > output_capacity || expected_fm > RIC_RINGS_OWNER_STREAM_MAX_OUTPUT)
    return -1;

  const uint16_t old_pending_count = s->pending_count;
  GroupAllocatorState next_allocator = s->allocator;
  size_t new_count = 0u;
  const size_t ram_tail_capacity =
      old_pending_count < RIC_RINGS_OWNER_PENDING_RAM_CAPACITY
          ? RIC_RINGS_OWNER_PENDING_RAM_CAPACITY - old_pending_count : 0u;
  const size_t pool_start =
      old_pending_count > RIC_RINGS_OWNER_PENDING_RAM_CAPACITY
          ? old_pending_count - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY : 0u;
  const size_t pool_tail_capacity =
      RIC_RINGS_OWNER_PENDING_MAX - old_pending_count - ram_tail_capacity;
  PendingVoiceCommand* ram_tail = ram_tail_capacity
      ? &s->pending[old_pending_count] : 0;
  PendingVoiceCommand* pool_tail = pool_tail_capacity
      ? s->pending_overflow + pool_start : 0;
  if (!OwnerStreamBuildPendingCommands(
          *transaction, &next_allocator, ram_tail, ram_tail_capacity,
          pool_tail, pool_tail_capacity, &new_count) ||
      new_count > kLaneDispatchMaxCommands ||
      static_cast<size_t>(old_pending_count) + new_count >
          RIC_RINGS_OWNER_PENDING_MAX)
    return -1;

  if (UINT64_MAX - s->rings_frames < expected_rings) return -1;
  for (size_t i = 0; i < new_count; ++i) {
    const uint16_t offset = OwnerStreamPendingAt(s, static_cast<uint16_t>(old_pending_count + i))->sample_offset;
    if (offset >= input_frames ||
        UINT64_MAX - s->input_frames < offset) return -1;
    const uint64_t absolute_frame =
        ric_rate_event_frame(s->input_frames + offset, 0u);
    if (absolute_frame < s->rings_frames ||
        absolute_frame - s->rings_frames > UINT8_MAX) return -1;
    OwnerStreamPendingAt(s, static_cast<uint16_t>(old_pending_count + i))->sample_offset =
        static_cast<uint8_t>(absolute_frame - s->rings_frames);
  }
  /* Preflight the merged queue by fixed 24-frame DSP chunk. This keeps
   * every event in one renderer call with its original local sample offset,
   * so duplicate same-lane reset markers are rejected atomically by the Part
   * renderer even when their offsets differ within the chunk. */
  const uint32_t block_end = expected_rings;
  size_t old_i = 0u, new_i = 0u;
  uint64_t active_chunk = UINT64_MAX;
  uint16_t chunk_commands = 0u;
  bool reset_seen[kGroupAllocatorVoices] = {};
  VoiceCommandPitchOrder mapped_order = {};
  while (old_i < old_pending_count || new_i < new_count) {
    uint16_t frame;
    uint8_t reset_before_note_on, kind, voice;
    if (new_i == new_count ||
        (old_i < old_pending_count &&
         OwnerStreamPendingAt(s, old_i)->sample_offset <=
             OwnerStreamPendingAt(s, static_cast<uint16_t>(old_pending_count + new_i))->sample_offset)) {
      const PendingVoiceCommand& command = *OwnerStreamPendingAt(s, old_i++);
      frame = command.sample_offset;
      reset_before_note_on = OwnerStreamPendingReset(command);
      kind = OwnerStreamPendingKind(command);
      voice = OwnerStreamPendingVoice(command);
    } else {
      const PendingVoiceCommand& command =
          *OwnerStreamPendingAt(s, static_cast<uint16_t>(old_pending_count + new_i++));
      frame = command.sample_offset;
      reset_before_note_on = OwnerStreamPendingReset(command);
      kind = OwnerStreamPendingKind(command);
      voice = OwnerStreamPendingVoice(command);
    }
    if (frame >= block_end) break;
    const uint32_t chunk_index = frame / RIC_RATE_PART_MAX_FRAMES;
    if (chunk_index != active_chunk) {
      active_chunk = chunk_index;
      chunk_commands = 0u;
      for (size_t voice = 0; voice < kGroupAllocatorVoices; ++voice)
        reset_seen[voice] = false;
    }
    if (++chunk_commands > kLaneDispatchMaxCommands ||
        reset_before_note_on > 1u ||
        !AcceptVoiceCommandPitchOrder(&mapped_order, frame, kind, voice))
      return -1;
    if (reset_before_note_on) {
      if (kind != RIC_RINGS_ABI_NOTE_ON ||
          voice >= next_allocator.polyphony ||
          reset_seen[voice]) return -1;
      reset_seen[voice] = true;
    }
  }

  PendingStrumEvent staged_strums[RIC_RINGS_OWNER_PENDING_STRUM_MAX] = {};
  uint8_t staged_strum_count = 0u;
  if (!OwnerStreamStageStrumEvents(s, *transaction, staged_strums,
                                   &staged_strum_count)) return -1;
  uint8_t chunk_strum_counts[
      (RIC_RATE_MAX_OUTPUT_BLOCK + RIC_RATE_PART_MAX_FRAMES - 1u) /
      RIC_RATE_PART_MAX_FRAMES] = {};
  for (uint8_t i = 0u; i < staged_strum_count; ++i) {
    const uint32_t ci = staged_strums[i].sample_offset / RIC_RATE_PART_MAX_FRAMES;
    if (ci >= sizeof(chunk_strum_counts) || ++chunk_strum_counts[ci] > 2u)
      return -1;
  }
  if (!OwnerStreamValidateStrumPairs(s, old_pending_count,
          static_cast<uint16_t>(new_count), staged_strums, staged_strum_count))
    return -1;

  /* Snapshot before setting the fault guard
   * has no owned lanes or undrained DSP tails, so empty chunks need not call
   * the expensive Rings renderer. Pending commands are still dispatched at
   * their exact chunk; an active lane/tail keeps every chunk running. */
  bool render_active = OwnerStreamHasActiveOutput(s);

  s->faulted = kOwnerFaultMerge;
  s->pending_strum_count = staged_strum_count;
  for (uint8_t i = 0u; i < staged_strum_count; ++i)
    s->pending_strum[i] = staged_strums[i];

  /* New commands were built directly into the unused tail of the persistent
   * queue. Merge both sorted ranges in place without untyped scratch storage. */
  if (!OwnerStreamMergePendingTail(s, old_pending_count,
                                   static_cast<uint16_t>(new_count)))
    return -1;

  /* The producer transaction is now fully expanded and no longer read.
   * Switch the shared backing to its typed transient audio workspace. */
  ric_rings_event_workspace_t* workspace = OwnerStreamBeginWorkspace(storage);
  transaction = 0;
  ric_rings_voice_command_t* abi_scratch = workspace->abi_command_scratch;
  s->faulted = kOwnerFaultInputRate;
  uint32_t converted = 0u, returned = 0u;
  float mono[2], left[2], right[2];
  RIC_OWNER_PROFILE_BEGIN(0);
  const bool strummer_input_present =
      input != 0 || s->exciter_silence_remaining != 0u;
  if (!strummer_input_present) {
    /* The input FIR history is already all zero. Advance the rational
     * clock by exactly the preflight count, as repeated push_zero would. */
    s->to_rings.phase += expected_rings * RIC_RATE_UP_M;
    s->to_rings.phase -= input_frames * RIC_RATE_UP_L;
    converted = expected_rings;
    for (uint32_t i = 0u; i < converted; ++i)
      workspace->exciter[i] = 0.0f;
  } else {
    for (uint32_t i = 0; i < input_frames; ++i) {
      const float sample = input ? input[i] : 0.0f;
      uint32_t count;
      if (sample != 0.0f) {
        count = ric_rate_mono_up_converter_push(&s->to_rings, sample, mono);
        s->exciter_silence_remaining = RIC_RATE_UP_TAPS;
      } else if (s->exciter_silence_remaining) {
        count = ric_rate_mono_up_converter_push(&s->to_rings, 0.0f, mono);
        --s->exciter_silence_remaining;
      } else {
        count = ric_rate_mono_up_converter_push_zero(&s->to_rings, mono);
      }
      for (uint32_t j = 0; j < count; ++j) {
        if (converted >= RIC_RATE_MAX_OUTPUT_BLOCK) return -1;
        workspace->exciter[converted++] = mono[j];
      }
    }
  }
  if (converted != expected_rings) return -1;
  RIC_OWNER_PROFILE_END(0);
  RIC_OWNER_PROFILE_BEGIN(1);
  s->faulted = kOwnerFaultStrummer;
  if (ops->strummer(strummer_input_present ? workspace->exciter : 0,
                    converted, performance) != 0)
    return -1;

  RIC_OWNER_PROFILE_END(1);
  uint32_t offset = 0u;
  bool all_chunks_silent = true;
  while (offset < converted) {
    s->faulted = kOwnerFaultDispatch;
    const uint32_t chunk_start = offset;
    const uint32_t chunk = ric_rate_part_chunk(converted - offset);
    const uint32_t chunk_end = chunk_start + chunk;
    /* Marbles CV is control-rate: preserve each event's block-relative
     * offset and apply it at the next bounded 24-frame Part chunk. */
    if (marbles_queue) {
      for (;;) {
        marbles_runtime_event_t next_event = {};
        const uint8_t peeked = marbles_runtime_event_queue_peek(
            marbles_queue, &next_event);
        if (peeked == 0u) break;
        if (peeked == 2u) {
          marbles_runtime_event_t discarded = {};
          const uint8_t popped = marbles_runtime_event_queue_pop(
              marbles_queue, &discarded);
          if (popped == 2u) {
            s->marbles_output = marbles_runtime_output_t();
            s->marbles_output_valid = 1u;
            continue;
          }
          if (popped == 0u) break;
          next_event = discarded;
        } else {
          if (next_event.sample_offset >= input_frames) {
            (void)marbles_runtime_event_queue_pop(marbles_queue, &next_event);
            s->marbles_output = marbles_runtime_output_t();
            s->marbles_output_valid = 1u;
            continue;
          }
          const uint64_t absolute_event_frame = ric_rate_event_frame(
              s->input_frames + next_event.sample_offset, 0u);
          const uint64_t relative_event_frame =
              absolute_event_frame >= s->rings_frames
                  ? absolute_event_frame - s->rings_frames : 0u;
          if (relative_event_frame > chunk_start) break;
          const uint8_t popped = marbles_runtime_event_queue_pop(
              marbles_queue, &next_event);
          if (popped == 2u) {
            s->marbles_output = marbles_runtime_output_t();
            s->marbles_output_valid = 1u;
            continue;
          }
          if (popped == 0u) break;
        }
        if (next_event.sample_offset >= input_frames) {
          s->marbles_output = marbles_runtime_output_t();
          s->marbles_output_valid = 1u;
          continue;
        }
        s->marbles_output.sample_offset = next_event.sample_offset;
        s->marbles_output.x1 = next_event.x1;
        s->marbles_output.x2 = next_event.x2;
        s->marbles_output.x3 = next_event.x3;
        s->marbles_output.y = next_event.y;
        s->marbles_output.t1 = next_event.t1;
        s->marbles_output.t2 = next_event.t2;
        s->marbles_output.t3 = next_event.t3;
        s->marbles_output_valid = 1u;
      }
    }
    uint8_t strum_count = 0u;
    ric_rings_strum_event_t chunk_strums[2] = {};
    while (strum_count < s->pending_strum_count &&
           s->pending_strum[strum_count].sample_offset < chunk_end) {
      if (s->pending_strum[strum_count].sample_offset < chunk_start ||
          strum_count >= 2u) return -1;
      chunk_strums[strum_count].sample_offset = static_cast<uint16_t>(
          s->pending_strum[strum_count].sample_offset - chunk_start);
      chunk_strums[strum_count].source_mask =
          s->pending_strum[strum_count].source_mask;
      ++strum_count;
    }
    uint16_t command_count = 0u;
    while (command_count < s->pending_count &&
           OwnerStreamPendingAt(s, command_count)->sample_offset < chunk_end) {
      if (OwnerStreamPendingAt(s, command_count)->sample_offset < chunk_start) return -1;
      OwnerStreamPendingAt(s, command_count)->sample_offset = static_cast<uint8_t>(
          OwnerStreamPendingAt(s, command_count)->sample_offset - chunk_start);
      ++command_count;
    }
    if (command_count > kLaneDispatchMaxCommands) return -1;
    for (uint16_t i = 0u; i < command_count; ++i)
      abi_scratch[i] = OwnerStreamExpandPending(*OwnerStreamPendingAt(s, i));
    if (!command_count && !strum_count && !render_active) {
      /* No current owner, no tail, and no command in this chunk: write exact
       * silence while still advancing both rate converters and the block
       * timeline. A later pending command will enter the normal DSP path. */
      for (uint32_t i = 0u; i < chunk; ++i) {
        workspace->rings_out[offset + i] = 0.0f;
        workspace->rings_aux[offset + i] = 0.0f;
      }
    } else {
      all_chunks_silent = false;
      ric_rings_performance_t chunk_performance = *performance;
      ric_rings_patch_t chunk_patch = *patch;
      if (s->marbles_output_valid && marbles_routing)
        OwnerStreamApplyMarbles(performance, patch, marbles_routing,
            &s->marbles_output, marbles_pitch_span,
            &chunk_performance, &chunk_patch);
      chunk_performance.strum = 0u;  // never forward a global STRUM to the owner renderer
      s->faulted = kOwnerFaultRender;
      RIC_OWNER_PROFILE_BEGIN(2);
      if (ops->process(&chunk_performance, &chunk_patch, workspace->exciter + offset,
                        workspace->rings_out + offset, workspace->rings_aux + offset, chunk,
                        command_count ? abi_scratch : 0, command_count,
                        strum_count ? chunk_strums : 0, strum_count) != 0)
        return -1;
      RIC_OWNER_PROFILE_END(2);
      /* A note-on in this block makes later chunks active even though the
       * allocator snapshot is committed only after the complete block. */
      if (command_count) render_active = true;
    }
    if (command_count) OwnerStreamRemove(s, command_count);
    if (strum_count) {
      for (uint8_t i = strum_count; i < s->pending_strum_count; ++i)
        s->pending_strum[i - strum_count] = s->pending_strum[i];
      s->pending_strum_count = static_cast<uint8_t>(
          s->pending_strum_count - strum_count);
    }
    offset += chunk;
  }

  s->faulted = kOwnerFaultDrain;
  /* Drain the rest of this producer block so no relative offsets leak
   * into the next block. Events in the final chunk become the held CV state
   * for the next block; overflow/reset boundaries return to neutral CV. */
  if (marbles_queue) {
    for (;;) {
      marbles_runtime_event_t event = {};
      const uint8_t status = marbles_runtime_event_queue_pop(marbles_queue, &event);
      if (status == 0u) break;
      if (status == 2u || event.sample_offset >= input_frames) {
        s->marbles_output = marbles_runtime_output_t();
        s->marbles_output_valid = 1u;
        continue;
      }
      s->marbles_output.sample_offset = event.sample_offset;
      s->marbles_output.x1 = event.x1;
      s->marbles_output.x2 = event.x2;
      s->marbles_output.x3 = event.x3;
      s->marbles_output.y = event.y;
      s->marbles_output.t1 = event.t1;
      s->marbles_output.t2 = event.t2;
      s->marbles_output.t3 = event.t3;
      s->marbles_output_valid = 1u;
    }
  }

  for (uint16_t i = 0; i < s->pending_count; ++i) {
    if (OwnerStreamPendingAt(s, i)->sample_offset < converted) return -1;
    OwnerStreamPendingAt(s, i)->sample_offset = static_cast<uint8_t>(
        OwnerStreamPendingAt(s, i)->sample_offset - converted);
  }
  for (uint8_t i = 0u; i < s->pending_strum_count; ++i) {
    if (s->pending_strum[i].sample_offset < converted) return -1;
    s->pending_strum[i].sample_offset = static_cast<uint8_t>(
        s->pending_strum[i].sample_offset - converted);
  }
  s->rings_frames += converted;
  /* Pending future commands do not suppress drain feedback for unrelated
   * released lanes. The allocator helper skips logically owned lanes. */
  RIC_OWNER_PROFILE_BEGIN(4);
  const bool drained_ok = GroupAllocatorMarkDspDrainedLanes(&next_allocator);
  RIC_OWNER_PROFILE_END(4);
  if (!drained_ok) return -1;
  RIC_OWNER_PROFILE_BEGIN(3);
  s->faulted = kOwnerFaultOutputRate;
  if (all_chunks_silent && !s->output_silence_remaining) {
    /* Every chunk explicitly wrote +0 and the output FIR was already
     * drained. Its output prefix is therefore already exact silence. */
    s->to_fm.phase += expected_fm * RIC_RATE_DOWN_M;
    s->to_fm.phase -= converted * RIC_RATE_DOWN_L;
    s->to_fm.input_frames += converted;
    s->to_fm.output_frames += expected_fm;
    returned = expected_fm;
  } else {
    for (uint32_t i = 0; i < converted; ++i) {
      const float rings_left = workspace->rings_out[i];
      const float rings_right = workspace->rings_aux[i];
      const bool nonzero = rings_left != 0.0f || rings_right != 0.0f;
      uint32_t count;
      if (nonzero) {
        s->output_silence_remaining = RIC_RATE_DOWN_TAPS;
        count = ric_rate_converter_push(
            &s->to_fm, rings_left, rings_right, left, right);
      } else if (s->output_silence_remaining) {
        count = ric_rate_converter_push(
            &s->to_fm, 0.0f, 0.0f, left, right);
        --s->output_silence_remaining;
      } else {
        count = ric_rate_converter_push_zero(&s->to_fm, left, right);
      }
      for (uint32_t j = 0; j < count; ++j) {
        if (returned >= output_capacity || returned >= RIC_RINGS_OWNER_STREAM_MAX_OUTPUT ||
            returned > i)
          return -1;
        /* 48 kHz -> FM-1 is a downsample. Each emitted frame is written behind
         * the input cursor, so the Rings-rate buffers safely double as the
         * return-rate staging arrays. Caller output remains untouched until the
         * complete conversion count has been validated. */
        workspace->rings_out[returned] = left[j];
        workspace->rings_aux[returned] = right[j];
        ++returned;
      }
    }
  }
  RIC_OWNER_PROFILE_END(3);
  if (returned != expected_fm) return -1;
  /* Final FM-rate stereo output remains in workspace->rings_out/aux. The
   * caller consumes it before beginning the next producer transaction. */
  s->allocator = next_allocator;
  s->input_frames += input_frames;
  s->faulted = 0u;
  return static_cast<int32_t>(returned);
}

}  // namespace rings_event
}  // namespace ric
#endif
