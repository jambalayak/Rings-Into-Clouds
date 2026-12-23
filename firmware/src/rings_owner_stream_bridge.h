/* SPDX-License-Identifier: GPL-3.0-only
 * Bounded owner-command audio consumer. This is host-tested and is not wired
 * into boot or the production mixer.
 */
#ifndef RIC_RINGS_OWNER_STREAM_BRIDGE_H
#define RIC_RINGS_OWNER_STREAM_BRIDGE_H
#include <stddef.h>
#include <stdint.h>
#include "rings_clouds_abi.h"
#include "rings_event_abi_adapter.h"
#include "rings_rate_adapter.h"
#include "rings_buffer_ranges.h"

#define RIC_RINGS_OWNER_PENDING_MAX 128u
#define RIC_RINGS_OWNER_STREAM_MAX_OUTPUT 130u

namespace ric {
namespace rings_event {

struct OwnerStreamOps {
  int32_t (*validate)(const ric_rings_performance_t*, const ric_rings_patch_t*);
  int32_t (*strummer)(const float*, uint32_t, ric_rings_performance_t*);
  int32_t (*process)(const ric_rings_performance_t*, const ric_rings_patch_t*,
                     const float*, float*, float*, uint32_t,
                     const ric_rings_voice_command_t*, uint32_t);
};

struct OwnerStream {
  ric_rate_mono_converter_t to_rings;
  ric_rate_converter_t to_fm;
  /* ABI expansion scratch is consumed into pending[] before the Strummer
   * input block is generated, so these two buffers never need to coexist. */
  union {
    TransactionAbiScratch abi_scratch;
    float exciter[RIC_RATE_MAX_OUTPUT_BLOCK];
  };
  GroupAllocatorState allocator;
  ric_rings_voice_command_t pending[RIC_RINGS_OWNER_PENDING_MAX];
  /* Relative Rings-frame offsets from rings_frames; FIR-delayed events stay
   * within one input block plus the bounded 24-tap upsampler group delay. */
  uint8_t pending_offset[RIC_RINGS_OWNER_PENDING_MAX];
  float rings_out[RIC_RATE_MAX_OUTPUT_BLOCK];
  float rings_aux[RIC_RATE_MAX_OUTPUT_BLOCK];
  uint64_t input_frames;
  uint64_t rings_frames;
  uint16_t pending_count;
  uint8_t faulted;
};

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
    const ric_rings_voice_command_t* commands, uint32_t count) {
  return ric_rings_process_voice_commands(p, patch, input, out, aux,
                                          frames, commands, count);
}
inline void OwnerStreamBindAbi(OwnerStreamOps* ops) {
  if (!ops) return;
  ops->validate = OwnerStreamAbiValidate;
  ops->strummer = OwnerStreamAbiStrummer;
  ops->process = OwnerStreamAbiProcess;
}

inline bool OwnerStreamInit(OwnerStream* s, uint8_t polyphony) {
  if (!s) return false;
  OwnerStream pending = {};
  ric_rate_mono_converter_init(&pending.to_rings, 0u);
  ric_rate_converter_init(&pending.to_fm, 1u);
  pending.to_fm.phase = RIC_RATE_DOWN_M - 1u;
  if (!GroupAllocatorInit(&pending.allocator, polyphony)) return false;
  *s = pending;
  return true;
}

inline bool OwnerStreamInsert(OwnerStream* s,
                              const ric_rings_voice_command_t& command,
                              uint8_t offset) {
  if (!s || s->pending_count >= RIC_RINGS_OWNER_PENDING_MAX) return false;
  size_t at = s->pending_count;
  while (at && s->pending_offset[at - 1u] > offset) {
    s->pending[at] = s->pending[at - 1u];
    s->pending_offset[at] = s->pending_offset[at - 1u];
    --at;
  }
  s->pending[at] = command;
  s->pending_offset[at] = offset;
  ++s->pending_count;
  return true;
}

inline void OwnerStreamRemove(OwnerStream* s, uint16_t count) {
  if (!count) return;
  for (uint16_t i = count; i < s->pending_count; ++i) {
    s->pending[i - count] = s->pending[i];
    s->pending_offset[i - count] = s->pending_offset[i];
  }
  s->pending_count = static_cast<uint16_t>(s->pending_count - count);
}

/* Consume one validated transaction. Command offsets are in FM-1 input-block
 * frames; each is mapped once to the absolute Rings-rate frame, retained if
 * FIR group delay places it in a later block, then dispatched at chunk offset
 * zero. Global STRUM actions fail in BuildAbiCommandsFromTransaction. */
inline int32_t OwnerStreamProcess(
    OwnerStream* s, const OwnerStreamOps* ops,
    ric_rings_performance_t* performance, const ric_rings_patch_t* patch,
    const float* input, uint32_t input_frames,
    const ric_rings_event_transaction_t* transaction,
    float* out, float* aux, uint32_t output_capacity) {
  if (!s || s->faulted || !ops || !ops->validate || !ops->strummer ||
      !ops->process || !performance || !patch || !input || !transaction ||
      !out || !aux || out == aux || !input_frames ||
      input_frames > RIC_RATE_MAX_INPUT_BLOCK ||
      transaction->midi.block_samples != input_frames ||
      transaction->validated != 1u || transaction->failed_closed ||
      output_capacity > RIC_RINGS_OWNER_STREAM_MAX_OUTPUT)
    return -1;
  if (ric_rings_buffer_ranges_overlap(input, input_frames * sizeof(float), s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(transaction, sizeof(*transaction), s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(performance, sizeof(*performance), s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(patch, sizeof(*patch), s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(input, input_frames * sizeof(float), out,
                                      output_capacity * sizeof(float)) ||
      ric_rings_buffer_ranges_overlap(input, input_frames * sizeof(float), aux,
                                      output_capacity * sizeof(float)) ||
      ric_rings_buffer_ranges_overlap(out, output_capacity * sizeof(float),
                                      performance, sizeof(*performance)) ||
      ric_rings_buffer_ranges_overlap(aux, output_capacity * sizeof(float),
                                      performance, sizeof(*performance)) ||
      ric_rings_buffer_ranges_overlap(out, output_capacity * sizeof(float),
                                      patch, sizeof(*patch)) ||
      ric_rings_buffer_ranges_overlap(aux, output_capacity * sizeof(float),
                                      patch, sizeof(*patch)) ||
      ric_rings_buffer_ranges_overlap(out, output_capacity * sizeof(float),
                                      transaction, sizeof(*transaction)) ||
      ric_rings_buffer_ranges_overlap(aux, output_capacity * sizeof(float),
                                      transaction, sizeof(*transaction)) ||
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
      expected_fm > output_capacity || expected_fm > RIC_RINGS_OWNER_STREAM_MAX_OUTPUT ||
      ric_rings_buffer_ranges_overlap(out, expected_fm * sizeof(float),
                                      aux, expected_fm * sizeof(float)) ||
      ric_rings_buffer_ranges_overlap(out, expected_fm * sizeof(float), s, sizeof(*s)) ||
      ric_rings_buffer_ranges_overlap(aux, expected_fm * sizeof(float), s, sizeof(*s)))
    return -1;

  ric_rings_event_cursor_t cursor = {};
  GroupAllocatorState next_allocator = s->allocator;
  size_t new_count = 0u;
  if (!BuildAbiCommandsFromTransaction(*transaction, &cursor, &next_allocator,
                                       &s->abi_scratch, &new_count) ||
      new_count > kLaneDispatchMaxCommands ||
      static_cast<size_t>(s->pending_count) + new_count >
          RIC_RINGS_OWNER_PENDING_MAX)
    return -1;

  if (UINT64_MAX - s->rings_frames < expected_rings) return -1;
  uint8_t mapped[kLaneDispatchMaxCommands] = {};
  for (size_t i = 0; i < new_count; ++i) {
    const uint16_t offset = s->abi_scratch.abi[i].sample_offset;
    if (offset >= input_frames ||
        UINT64_MAX - s->input_frames < offset) return -1;
    const uint64_t absolute_frame =
        ric_rate_event_frame(s->input_frames + offset, 0u);
    if (absolute_frame < s->rings_frames ||
        absolute_frame - s->rings_frames > UINT8_MAX) return -1;
    mapped[i] = static_cast<uint8_t>(absolute_frame - s->rings_frames);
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
  while (old_i < s->pending_count || new_i < new_count) {
    uint16_t frame;
    const ric_rings_voice_command_t* command;
    if (new_i == new_count ||
        (old_i < s->pending_count &&
         s->pending_offset[old_i] <= mapped[new_i])) {
      frame = s->pending_offset[old_i];
      command = &s->pending[old_i++];
    } else {
      frame = mapped[new_i];
      command = &s->abi_scratch.abi[new_i++];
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
        command->reset_before_note_on > 1u)
      return -1;
    if (command->reset_before_note_on) {
      if (command->kind != RIC_RINGS_ABI_NOTE_ON ||
          command->voice >= next_allocator.polyphony ||
          reset_seen[command->voice]) return -1;
      reset_seen[command->voice] = true;
    }
  }

  s->faulted = 1u;
  for (size_t i = 0; i < new_count; ++i)
    if (!OwnerStreamInsert(s, s->abi_scratch.abi[i], mapped[i])) return -1;

  uint32_t converted = 0u, returned = 0u;
  float mono[2], left[2], right[2];
  for (uint32_t i = 0; i < input_frames; ++i) {
    const uint32_t count =
        ric_rate_mono_converter_push(&s->to_rings, input[i], mono);
    for (uint32_t j = 0; j < count; ++j) {
      if (converted >= RIC_RATE_MAX_OUTPUT_BLOCK) return -1;
      s->exciter[converted++] = mono[j];
    }
  }
  if (converted != expected_rings ||
      ops->strummer(s->exciter, converted, performance) != 0)
    return -1;

  uint32_t offset = 0u;
  while (offset < converted) {
    const uint32_t chunk_start = offset;
    const uint32_t chunk = ric_rate_part_chunk(converted - offset);
    const uint32_t chunk_end = chunk_start + chunk;
    uint16_t command_count = 0u;
    while (command_count < s->pending_count &&
           s->pending_offset[command_count] < chunk_end) {
      if (s->pending_offset[command_count] < chunk_start) return -1;
      s->pending[command_count].sample_offset =
          static_cast<uint16_t>(s->pending_offset[command_count] - chunk_start);
      ++command_count;
    }
    if (command_count > kLaneDispatchMaxCommands) return -1;
    ric_rings_performance_t chunk_performance = *performance;
    chunk_performance.strum = 0u;  // never forward a global STRUM to the owner renderer
    if (ops->process(&chunk_performance, patch, s->exciter + offset,
                     s->rings_out + offset, s->rings_aux + offset, chunk,
                     command_count ? s->pending : 0, command_count) != 0)
      return -1;
    if (command_count) OwnerStreamRemove(s, command_count);
    offset += chunk;
  }

  for (uint16_t i = 0; i < s->pending_count; ++i) {
    if (s->pending_offset[i] < converted) return -1;
    s->pending_offset[i] = static_cast<uint8_t>(s->pending_offset[i] - converted);
  }
  s->rings_frames += converted;
  if (!s->pending_count && !GroupAllocatorMarkDspDrainedLanes(&next_allocator))
    return -1;
  for (uint32_t i = 0; i < converted; ++i) {
    const float rings_left = s->rings_out[i];
    const float rings_right = s->rings_aux[i];
    const uint32_t count = ric_rate_converter_push(
        &s->to_fm, rings_left, rings_right, left, right);
    for (uint32_t j = 0; j < count; ++j) {
      if (returned >= output_capacity || returned >= RIC_RINGS_OWNER_STREAM_MAX_OUTPUT ||
          returned > i)
        return -1;
      /* 48 kHz -> FM-1 is a downsample. Each emitted frame is written behind
       * the input cursor, so the Rings-rate buffers safely double as the
       * return-rate staging arrays. Caller output remains untouched until the
       * complete conversion count has been validated. */
      s->rings_out[returned] = left[j];
      s->rings_aux[returned] = right[j];
      ++returned;
    }
  }
  if (returned != expected_fm) return -1;
  for (uint32_t i = 0; i < returned; ++i) {
    out[i] = s->rings_out[i];
    aux[i] = s->rings_aux[i];
  }
  s->allocator = next_allocator;
  s->input_frames += input_frames;
  s->faulted = 0u;
  return static_cast<int32_t>(returned);
}

}  // namespace rings_event
}  // namespace ric
#endif
