// SPDX-License-Identifier: GPL-3.0-only
// Host tests for the validated transaction -> rate conversion -> owner DSP path.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "rings_owner_stream_bridge.h"
#include "rings_cpu1_dispatch.h"
#include "rings_effect_tail.h"


static uint32_t tail_drained[4] = {};
static int32_t tail_status[4] = {};
static uint32_t tail_query_count[4] = {};
extern "C" int32_t ric_rings_voice_tail_drained(uint32_t voice,
                                                  uint32_t* drained) {
  if (voice >= 4u || !drained || tail_status[voice]) return -1;
  ++tail_query_count[voice];
  *drained = tail_drained[voice];
  return 0;
}

struct Probe {
  uint64_t frames;
  uint32_t strummer_calls;
  uint32_t process_calls;
  uint32_t command_count;
  uint64_t command_frame[128];
  uint8_t command_kind[128];
  uint8_t command_voice[128];
  uint8_t command_trigger_mask[128];
  uint16_t command_owner_id[128];
  uint8_t command_batch_index[128];
  uint8_t command_batch_count[128];
};
static Probe probe = {};

static int32_t validate(const ric_rings_performance_t*,
                        const ric_rings_patch_t*) { return 0; }
static int32_t strummer(const float*, uint32_t,
                        ric_rings_performance_t* performance) {
  ++probe.strummer_calls;
  performance->strum = 1u;  // owner consumer must clear this before DSP dispatch.
  return 0;
}
static int32_t process_owner(
    const ric_rings_performance_t* performance, const ric_rings_patch_t*,
    const float* input, float* out, float* aux, uint32_t frames,
    const ric_rings_voice_command_t* commands, uint32_t command_count) {
  assert(performance && performance->strum == 0u);
  assert(input && out && aux && frames && frames <= 24u);
  ++probe.process_calls;
  for (uint32_t i = 0; i < command_count; ++i) {
    assert(commands && commands[i].sample_offset < frames);
    assert(commands[i].kind == RIC_RINGS_ABI_NOTE_ON ||
           commands[i].kind == RIC_RINGS_ABI_NOTE_OFF ||
           commands[i].kind == RIC_RINGS_ABI_RETRIGGER ||
           commands[i].kind == ric::rings_event::kVoiceCommandStrum);
    assert(probe.command_count < 128u);
    if (commands[i].kind == ric::rings_event::kVoiceCommandStrum) {
      assert(commands[i].voice == ric::rings_event::kGlobalCommandVoice);
      assert(commands[i].owner_id == 0u && commands[i].source == 0u);
      assert(commands[i].trigger_mask != 0u &&
             (commands[i].trigger_mask & ~0x03u) == 0u);
    } else {
      assert(commands[i].voice < 4u && commands[i].owner_id != 0u);
      assert(commands[i].trigger_mask == 0u);
    }
    const uint32_t at = probe.command_count++;
    probe.command_frame[at] = probe.frames + commands[i].sample_offset;
    probe.command_kind[at] = commands[i].kind;
    probe.command_voice[at] = commands[i].voice;
    probe.command_trigger_mask[at] = commands[i].trigger_mask;
    probe.command_owner_id[at] = commands[i].owner_id;
    probe.command_batch_index[at] = commands[i].batch_index;
    probe.command_batch_count[at] = commands[i].batch_count;
  }
  for (uint32_t i = 0; i < frames; ++i) {
    out[i] = input[i] * 2.0f;
    aux[i] = input[i] * 3.0f;
  }
  probe.frames += frames;
  return 0;
}

static void make_transaction(ric_rings_event_transaction_t* tx,
                             uint32_t block_samples,
                             uint16_t offset, uint8_t kind,
                             bool add_group) {
  ric_rings_event_transaction_init(tx, block_samples);
  if (add_group) {
    const uint8_t notes[3] = {60u, 64u, 67u};
    ric_rings_note_group_t group = {};
    group.sample_offset = offset;
    group.owner_id = 100u;
    group.kind = kind;
    group.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
    group.note_count = 3u;
    group.velocity = kind == RIC_RINGS_NOTE_ON ? 96u : 0u;
    for (uint32_t i = 0; i < 3u; ++i) group.notes[i] = notes[i];
    assert(ric_rings_note_group_valid(&group, block_samples));
    assert(ric_rings_event_push_sequencer(tx, &group));
  }
  assert(ric_rings_event_transaction_validate(tx));
}

static void test_mono_exciter_converter_matches_duplicate_stereo(void) {
  ric_rate_converter_t stereo = {};
  ric_rate_mono_converter_t mono = {};
  ric_rate_converter_init(&stereo, 0u);
  ric_rate_mono_converter_init(&mono, 0u);
  for (uint32_t i = 0u; i < 128u; ++i) {
    const float input = (static_cast<int32_t>(i) - 64) * 0.0031f;
    float left[2], right[2], mono_out[2];
    const uint32_t stereo_count =
        ric_rate_converter_push(&stereo, input, input, left, right);
    const uint32_t mono_count =
        ric_rate_mono_converter_push(&mono, input, mono_out);
    assert(stereo_count == mono_count);
    for (uint32_t j = 0u; j < mono_count; ++j) {
      assert(fabsf(left[j] - mono_out[j]) < 1.0e-7f);
      assert(fabsf(right[j] - mono_out[j]) < 1.0e-7f);
    }
  }
  assert(stereo.phase == mono.phase);
  assert(stereo.write == mono.write);
}

static void test_transaction_storage_workspace_lifetime(void) {
  ric_rings_event_storage_t storage = {};
  ric_rings_event_transaction_init(&storage.transaction, 32u);
  assert(storage.transaction.midi.block_samples == 32u);
  assert(sizeof(storage) == sizeof(ric_rings_event_transaction_t));
  ric_rings_event_workspace_t* workspace =
      ric::rings_event::OwnerStreamBeginWorkspace(&storage);
  assert(workspace == &storage.workspace);
  workspace->exciter[0] = 0.25f;
  workspace->rings_out[0] = -0.5f;
  workspace->rings_aux[0] = 0.75f;
  workspace->abi_command_scratch[0].owner_id = 0x1234u;
  workspace->abi_command_scratch[0].kind = RIC_RINGS_ABI_NOTE_ON;
  assert(workspace->exciter[0] == 0.25f);
  assert(workspace->rings_out[0] == -0.5f);
  assert(workspace->rings_aux[0] == 0.75f);
  assert(workspace->abi_command_scratch[0].owner_id == 0x1234u);
  assert(workspace->abi_command_scratch[0].kind == RIC_RINGS_ABI_NOTE_ON);
}

static void test_owner_stream_active_output_predicate(void) {
  using namespace ric::rings_event;
  OwnerStream stream = {};
  PendingVoiceCommand overflow[
      RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY] = {};
  assert(OwnerStreamInit(&stream, 4u, overflow));
  assert(!OwnerStreamHasActiveOutput(&stream));

  /* A future delayed event alone is not current resonator output. */
  stream.pending_count = 1u;
  assert(!OwnerStreamHasActiveOutput(&stream));
  stream.pending_count = 0u;

  uint8_t effect_tail = 0u;
  assert(!ric_rings_effect_tail_continue(
      &effect_tail, OwnerStreamHasActiveOutput(&stream), 1, 0));

  stream.allocator.voices[0].owned = 1u;
  assert(OwnerStreamHasActiveOutput(&stream));
  assert(ric_rings_effect_tail_continue(
      &effect_tail, OwnerStreamHasActiveOutput(&stream), 1, 0));
  assert(effect_tail == 16u);

  stream.allocator.voices[0].owned = 0u;
  stream.allocator.voices[0].tail_active = 1u;
  assert(OwnerStreamHasActiveOutput(&stream));
  assert(ric_rings_effect_tail_continue(
      &effect_tail, OwnerStreamHasActiveOutput(&stream), 1, 0));
  assert(effect_tail == 16u);

  stream.allocator.voices[0].tail_active = 0u;
  assert(!OwnerStreamHasActiveOutput(&stream));
  for (uint32_t i = 0u; i < 15u; ++i)
    assert(ric_rings_effect_tail_continue(
        &effect_tail, OwnerStreamHasActiveOutput(&stream), 1, 0));
  assert(effect_tail == 1u);
  assert(!ric_rings_effect_tail_continue(
      &effect_tail, OwnerStreamHasActiveOutput(&stream), 1, 0));
  assert(effect_tail == 0u);

  stream.allocator.voices[0].owned = 1u;
  stream.faulted = 1u;
  assert(!OwnerStreamHasActiveOutput(&stream));
}

static void test_null_input_means_silence() {
  using namespace ric::rings_event;
  OwnerStream stream = {};
  PendingVoiceCommand overflow[
      RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY] = {};
  assert(OwnerStreamInit(&stream, 4u, overflow));
  OwnerStreamOps ops = {validate, strummer, process_owner};
  ric_rings_performance_t performance = {};
  ric_rings_patch_t patch = {};
  ric_rings_event_storage_t storage = {};
  ric_rings_event_transaction_t* transaction =
      OwnerStreamBeginTransaction(&storage);
  make_transaction(transaction, 32u, 0u, RIC_RINGS_NOTE_ON, false);
  probe = {};

  const int32_t returned = OwnerStreamProcess(
      &stream, &ops, &performance, &patch, 0, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT);
  assert(returned == 32);
  assert(probe.strummer_calls == 1u);
  assert(probe.process_calls == 0u);  // empty, drained stream skips Rings DSP.
  assert(!OwnerStreamHasActiveOutput(&stream));
  for (int32_t i = 0; i < returned; ++i) {
    assert(storage.workspace.rings_out[i] == 0.0f);
    assert(storage.workspace.rings_aux[i] == 0.0f);
  }
}


static void test_idle_skip_keeps_active_tail_processing() {
  using namespace ric::rings_event;
  OwnerStream stream = {};
  PendingVoiceCommand overflow[
      RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY] = {};
  assert(OwnerStreamInit(&stream, 4u, overflow));
  stream.allocator.voices[0].tail_active = 1u;
  stream.allocator.voices[0].age = 1u;
  tail_drained[0] = 0u;
  tail_status[0] = 0;
  tail_query_count[0] = 0u;

  OwnerStreamOps ops = {validate, strummer, process_owner};
  ric_rings_performance_t performance = {};
  ric_rings_patch_t patch = {};
  ric_rings_event_storage_t storage = {};
  make_transaction(OwnerStreamBeginTransaction(&storage), 32u, 0u,
                   RIC_RINGS_NOTE_ON, false);
  probe = {};

  const int32_t returned = OwnerStreamProcess(
      &stream, &ops, &performance, &patch, 0, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT);
  assert(returned == 32);
  assert(probe.strummer_calls == 1u);
  assert(probe.process_calls > 0u);  // an undrained resonator tail must render.
  assert(tail_query_count[0] == 1u);
  assert(stream.allocator.voices[0].tail_active == 1u);
}


static void test_note_on_activates_remaining_chunks() {
  using namespace ric::rings_event;
  OwnerStream stream = {};
  PendingVoiceCommand overflow[
      RIC_RINGS_OWNER_PENDING_MAX - RIC_RINGS_OWNER_PENDING_RAM_CAPACITY] = {};
  assert(OwnerStreamInit(&stream, 4u, overflow));
  OwnerStreamOps ops = {validate, strummer, process_owner};
  ric_rings_performance_t performance = {};
  ric_rings_patch_t patch = {};
  ric_rings_event_storage_t storage = {};
  make_transaction(OwnerStreamBeginTransaction(&storage), 64u, 0u,
                   RIC_RINGS_NOTE_ON, true);
  probe = {};

  const uint32_t expected_rings =
      (64u * RIC_RATE_UP_L + RIC_RATE_UP_M - 1u) / RIC_RATE_UP_M;
  const uint32_t first_active_chunk =
      static_cast<uint32_t>(ric_rate_event_frame(0u, 0u) / RIC_RATE_PART_MAX_FRAMES);
  const uint32_t total_chunks =
      (expected_rings + RIC_RATE_PART_MAX_FRAMES - 1u) / RIC_RATE_PART_MAX_FRAMES;
  assert(first_active_chunk + 1u < total_chunks);

  const int32_t returned = OwnerStreamProcess(
      &stream, &ops, &performance, &patch, 0, 64u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT);
  assert(returned == 64);
  assert(probe.command_count == 3u);
  const uint32_t expected_rendered_frames =
      expected_rings - first_active_chunk * RIC_RATE_PART_MAX_FRAMES;
  const uint32_t expected_process_calls =
      (expected_rendered_frames + RIC_RATE_PART_MAX_FRAMES - 1u) /
      RIC_RATE_PART_MAX_FRAMES;
  assert(probe.frames == expected_rendered_frames);
  assert(probe.process_calls == expected_process_calls);
  for (uint32_t voice = 0u; voice < 3u; ++voice)
    assert(stream.allocator.voices[voice].owned);
}

static void test_split_pending_queue_crosses_pool_boundary(void) {
  ric::rings_event::OwnerStream stream = {};
  ric::rings_event::PendingVoiceCommand overflow[64] = {};
  assert(ric::rings_event::OwnerStreamInit(&stream, 4u, overflow));
  /* Voice 3 is an unrelated released tail. The delayed chord below owns
   * voices 0..2 and remains pending beyond this block. */
  stream.allocator.voices[3].tail_active = 1u;
  stream.allocator.voices[3].age = 1u;  // valid released-tail allocator state
  tail_drained[3] = 1u;
  for (uint32_t i = 0u; i < 4u; ++i) tail_query_count[i] = 0u;
  for (uint32_t i = 0u; i < 64u; ++i) {
    ric_rings_voice_command_t raw = {};
    raw.owner_id = static_cast<uint16_t>(i + 1u);
    raw.kind = RIC_RINGS_ABI_NOTE_OFF;
    raw.source = RIC_RINGS_ABI_SOURCE_SEQUENCER;
    raw.voice = static_cast<uint8_t>(i % 4u);
    raw.note = 60u;
    raw.batch_count = 1u;
    raw.batch_kind = RIC_RINGS_ABI_BATCH_NOTE_GROUP;
    const auto command = ric::rings_event::OwnerStreamPackPending(
        raw, static_cast<uint8_t>(i % 24u));
    assert(ric::rings_event::OwnerStreamInsertCompact(&stream, command));
  }
  assert(stream.pending_count == 64u);
  for (uint32_t i = 1u; i < 64u; ++i) {
    const ric::rings_event::PendingVoiceCommand* previous =
        ric::rings_event::OwnerStreamPendingAt(&stream, i - 1u);
    const ric::rings_event::PendingVoiceCommand* current =
        ric::rings_event::OwnerStreamPendingAt(&stream, i);
    assert(previous->sample_offset <= current->sample_offset);
    if (previous->sample_offset == current->sample_offset)
      assert(previous->owner_id < current->owner_id);
  }

  float input[32] = {};
  ric_rings_performance_t performance = {};
  ric_rings_patch_t patch = {};
  ric_rings_event_storage_t storage = {};
  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage),
                   32u, 30u, RIC_RINGS_NOTE_ON, true);
  ric::rings_event::OwnerStreamOps ops = {validate, strummer, process_owner};
  probe = {};
  assert(ric::rings_event::OwnerStreamProcess(
      &stream, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) > 0);
  /* The three new notes map beyond this block after FIR group delay.
   * The 64 pre-existing commands drain now; the chord must remain queued. */
  assert(probe.command_count == 64u);
  assert(stream.pending_count == 3u);
  /* Drain feedback still runs with future commands queued, but it queries
   * only the unrelated released lane, never the three logically owned lanes. */
  assert(tail_query_count[0] == 0u);
  assert(tail_query_count[1] == 0u);
  assert(tail_query_count[2] == 0u);
  assert(tail_query_count[3] == 1u);
  assert(stream.allocator.voices[3].tail_active == 0u);
  for (uint32_t i = 0u; i < 3u; ++i) {
    const auto* pending = ric::rings_event::OwnerStreamPendingAt(
        &stream, static_cast<uint16_t>(i));
    assert(pending->owner_id == 100u);
    assert(ric::rings_event::OwnerStreamPendingKind(*pending) ==
           RIC_RINGS_ABI_NOTE_ON);
    assert(pending->batch_count == 3u);
    assert(pending->batch_index == i);
  }

  /* The following empty producer block dispatches the delayed chord. */
  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage),
                   32u, 0u, RIC_RINGS_NOTE_ON, false);
  assert(ric::rings_event::OwnerStreamProcess(
      &stream, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) > 0);
  assert(probe.command_count == 67u);
  assert(probe.command_kind[64] == RIC_RINGS_ABI_NOTE_ON);
  assert(probe.command_batch_count[64] == 3u);
  assert(stream.pending_count == 0u);
}

static void test_pending_merge_preserves_stable_equal_offset_order(void) {
  ric::rings_event::OwnerStream stream = {};
  ric::rings_event::PendingVoiceCommand overflow[64] = {};
  assert(ric::rings_event::OwnerStreamInit(&stream, 4u, overflow));
  const uint8_t old_offsets[3] = {5u, 10u, 10u};
  const uint16_t old_ids[3] = {1u, 2u, 3u};
  const uint8_t new_offsets[3] = {4u, 10u, 12u};
  const uint16_t new_ids[3] = {4u, 5u, 6u};
  for (uint32_t i = 0u; i < 3u; ++i) {
    stream.pending[i].sample_offset = old_offsets[i];
    stream.pending[i].owner_id = old_ids[i];
    ric::rings_event::PendingVoiceCommand command = {};
    command.sample_offset = new_offsets[i];
    command.owner_id = new_ids[i];
    *ric::rings_event::OwnerStreamPendingAt(
        &stream, static_cast<uint16_t>(3u + i)) = command;
  }
  stream.pending_count = 3u;
  assert(ric::rings_event::OwnerStreamMergePendingTail(&stream, 3u, 3u));
  const uint8_t expected_offsets[6] = {4u, 5u, 10u, 10u, 10u, 12u};
  const uint16_t expected_ids[6] = {4u, 1u, 2u, 3u, 5u, 6u};
  assert(stream.pending_count == 6u);
  for (uint32_t i = 0u; i < 6u; ++i) {
    const auto* command = ric::rings_event::OwnerStreamPendingAt(
        &stream, static_cast<uint16_t>(i));
    assert(command->sample_offset == expected_offsets[i]);
    assert(command->owner_id == expected_ids[i]);
  }
}

static void test_compact_pending_command_round_trip(void) {
  ric_rings_voice_command_t source = {};
  source.sample_offset = 0x1234u;
  source.owner_id = 0x4567u;
  source.kind = RIC_RINGS_ABI_NOTE_ON;
  source.source = RIC_RINGS_ABI_SOURCE_SEQUENCER;
  source.voice = 3u;
  source.note = 91u;
  source.velocity = 117u;
  source.trigger_mask = 0u;
  source.batch_index = 2u;
  source.batch_count = 4u;
  source.batch_kind = RIC_RINGS_ABI_BATCH_NOTE_GROUP;
  source.reset_before_note_on = 1u;
  const ric::rings_event::PendingVoiceCommand packed =
      ric::rings_event::OwnerStreamPackPending(source, 0xe2u);
  assert(sizeof(packed) == 10u);
  const ric_rings_voice_command_t expanded =
      ric::rings_event::OwnerStreamExpandPending(packed);
  assert(expanded.sample_offset == 0xe2u);
  assert(expanded.owner_id == source.owner_id);
  assert(expanded.kind == source.kind && expanded.source == source.source);
  assert(expanded.voice == source.voice && expanded.note == source.note);
  assert(expanded.velocity == source.velocity);
  assert(expanded.batch_index == source.batch_index);
  assert(expanded.batch_count == source.batch_count);
  assert(expanded.batch_kind == source.batch_kind);
  assert(expanded.reset_before_note_on == source.reset_before_note_on);
  assert(expanded.trigger_mask == 0u);
  assert(expanded.reserved[0] == 0u && expanded.reserved[1] == 0u);

  ric_rings_voice_command_t strum = {};
  strum.sample_offset = 0x34u;
  strum.kind = ric::rings_event::kVoiceCommandStrum;
  strum.voice = ric::rings_event::kGlobalCommandVoice;
  strum.trigger_mask = RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3;
  strum.batch_count = 1u;
  strum.batch_kind = RIC_RINGS_ABI_BATCH_STRUM;
  const auto packed_strum =
      ric::rings_event::OwnerStreamPackPending(strum, 0x45u);
  const ric_rings_voice_command_t expanded_strum =
      ric::rings_event::OwnerStreamExpandPending(packed_strum);
  assert(expanded_strum.sample_offset == 0x45u);
  assert(expanded_strum.kind == ric::rings_event::kVoiceCommandStrum);
  assert(expanded_strum.voice == ric::rings_event::kGlobalCommandVoice);
  assert(expanded_strum.owner_id == 0u && expanded_strum.source == 0u);
  assert(expanded_strum.trigger_mask ==
         (RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3));
  assert(expanded_strum.velocity == 0u);
  assert(expanded_strum.batch_count == 1u &&
         expanded_strum.batch_kind == RIC_RINGS_ABI_BATCH_STRUM);
}


struct Cpu1DispatchProbe {
  uint32_t begin_calls;
  uint32_t error_close_calls;
  uint32_t consume_calls;
  uint32_t success_close_calls;
  uint32_t frames;
  bool active;
};

static void cpu1_begin(void* opaque) {
  ++static_cast<Cpu1DispatchProbe*>(opaque)->begin_calls;
}
static void cpu1_close_error(void* opaque) {
  ++static_cast<Cpu1DispatchProbe*>(opaque)->error_close_calls;
}
static void cpu1_consume(void* opaque, const float* out, const float* aux,
                         uint32_t frames, bool active) {
  Cpu1DispatchProbe* p = static_cast<Cpu1DispatchProbe*>(opaque);
  assert(out && aux && frames > 0u);
  ++p->consume_calls;
  p->frames = frames;
  p->active = active;
  ++p->success_close_calls;  // models mix_rings_stereo_effects() closing mod_end().
}
static int32_t fail_after_partial_render(
    const ric_rings_performance_t*, const ric_rings_patch_t*, const float* input,
    float* out, float* aux, uint32_t frames,
    const ric_rings_voice_command_t*, uint32_t) {
  assert(input && out && aux && frames > 0u);
  out[0] = 0.75f;
  aux[0] = -0.5f;
  return -1;  // DSP has advanced; the caller must discard the partial workspace.
}

static void test_cpu1_dispatch_discards_partial_output_and_closes_modulation() {
  using namespace ric::rings_event;
  PendingVoiceCommand overflow[64] = {};
  OwnerStream stream = {};
  assert(OwnerStreamInit(&stream, 4u, overflow));
  OwnerStreamOps failing_ops = {validate, strummer, fail_after_partial_render};
  Cpu1DispatchOps dispatch_ops = {
      cpu1_begin, cpu1_close_error, cpu1_consume};
  Cpu1DispatchProbe dispatch = {};
  ric_rings_performance_t performance = {};
  ric_rings_patch_t patch = {};
  ric_rings_event_storage_t storage = {};
  make_transaction(OwnerStreamBeginTransaction(&storage), 32u, 0u,
                   RIC_RINGS_NOTE_ON, true);

  assert(OwnerStreamDispatchCpu1Prototype(
      &stream, &failing_ops, &performance, &patch, 0, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT, &dispatch_ops, &dispatch) == -1);
  assert(stream.faulted == 1u);
  assert(dispatch.begin_calls == 1u);
  assert(dispatch.error_close_calls == 1u);
  assert(dispatch.consume_calls == 0u);  // partial OUT/AUX never reach the mixer.
  assert(dispatch.success_close_calls == 0u);
  assert(storage.workspace.rings_out[0] == 0.75f);
  assert(storage.workspace.rings_aux[0] == -0.5f);

  /* A fresh, coordinated stream demonstrates the success-only consume path. */
  PendingVoiceCommand success_overflow[64] = {};
  OwnerStream success_stream = {};
  assert(OwnerStreamInit(&success_stream, 4u, success_overflow));
  OwnerStreamOps success_ops = {validate, strummer, process_owner};
  Cpu1DispatchProbe success_dispatch = {};
  ric_rings_event_storage_t success_storage = {};
  make_transaction(OwnerStreamBeginTransaction(&success_storage), 32u, 0u,
                   RIC_RINGS_NOTE_ON, false);
  probe = {};
  assert(OwnerStreamDispatchCpu1Prototype(
      &success_stream, &success_ops, &performance, &patch, 0, 32u,
      &success_storage, RIC_RINGS_OWNER_STREAM_MAX_OUTPUT,
      &dispatch_ops, &success_dispatch) == 32);
  assert(success_dispatch.begin_calls == 1u);
  assert(success_dispatch.consume_calls == 1u);
  assert(success_dispatch.frames == 32u);
  assert(!success_dispatch.active);
  assert(success_dispatch.success_close_calls == 1u);
  assert(success_dispatch.error_close_calls == 0u);
}

int main() {
  test_cpu1_dispatch_discards_partial_output_and_closes_modulation();
  ric::rings_event::PendingVoiceCommand stream_overflow[64] = {};
  ric::rings_event::PendingVoiceCommand duplicate_overflow[64] = {};
  ric::rings_event::PendingVoiceCommand edge_overflow[64] = {};
  test_mono_exciter_converter_matches_duplicate_stereo();
  test_compact_pending_command_round_trip();
  test_owner_stream_active_output_predicate();
  test_null_input_means_silence();
  test_idle_skip_keeps_active_tail_processing();
  test_note_on_activates_remaining_chunks();
  test_split_pending_queue_crosses_pool_boundary();
  test_pending_merge_preserves_stable_equal_offset_order();
  test_transaction_storage_workspace_lifetime();
  probe = {};  // Isolate the end-to-end streaming assertions below.
  std::printf("OWNERSTREAM_BYTES=%zu\\n", sizeof(ric::rings_event::OwnerStream));
  ric::rings_event::OwnerStream stream = {};
  ric::rings_event::OwnerStreamOps ops = {validate, strummer, process_owner};
  ric_rings_performance_t performance = {0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4};
  const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[32];
  for (uint32_t i = 0; i < 32u; ++i) input[i] = 0.1f + i * 0.001f;
  assert(ric::rings_event::OwnerStreamInit(&stream, 4u, stream_overflow));

  ric_rings_event_storage_t storage = {};
  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage), 32u, 10u, RIC_RINGS_NOTE_ON, true);
  const uint64_t expected_on = ric_rate_event_frame(10u, 0u);
  /* The idle fast path may skip whole chunks before this first note event.
   * Seed the probe's absolute frame cursor at the first active chunk. */
  probe.frames = (expected_on / RIC_RATE_PART_MAX_FRAMES) *
                 RIC_RATE_PART_MAX_FRAMES;
  assert(ric::rings_event::OwnerStreamProcess(
      &stream, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 32);
  assert(probe.strummer_calls == 1u);
  assert(stream.pending_count <= 3u);

  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage), 32u, 0u, RIC_RINGS_NOTE_ON, false);
  assert(ric::rings_event::OwnerStreamProcess(
      &stream, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 32);
  assert(probe.command_count == 3u);
  for (uint32_t i = 0; i < 3u; ++i) {
    assert(probe.command_frame[i] == expected_on);
    assert(probe.command_kind[i] == RIC_RINGS_ABI_NOTE_ON);
    assert(probe.command_batch_index[i] == i);
    assert(probe.command_batch_count[i] == 3u);
  }

  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage), 32u, 0u, RIC_RINGS_NOTE_OFF, true);
  const uint64_t expected_off = ric_rate_event_frame(64u, 0u);
  assert(ric::rings_event::OwnerStreamProcess(
      &stream, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 32);
  assert(probe.command_count == 6u);
  for (uint32_t i = 3u; i < 6u; ++i) {
    assert(probe.command_frame[i] == expected_off);
    assert(probe.command_kind[i] == RIC_RINGS_ABI_NOTE_OFF);
    assert(probe.command_batch_index[i] == i - 3u);
    assert(probe.command_batch_count[i] == 3u);
  }
  for (uint32_t voice = 0; voice < 3u; ++voice)
    assert(stream.allocator.voices[voice].tail_active);

  for (uint32_t voice = 0; voice < 3u; ++voice) tail_drained[voice] = 1u;
  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage), 32u, 0u, RIC_RINGS_NOTE_ON, false);
  assert(ric::rings_event::OwnerStreamProcess(
      &stream, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 32);
  for (uint32_t voice = 0; voice < 3u; ++voice)
    assert(!stream.allocator.voices[voice].tail_active);

  assert(stream.input_frames == 128u);
  assert(stream.rings_frames == probe.frames);
  assert(probe.strummer_calls == 4u);
  assert(probe.process_calls > 4u);
  for (uint32_t i = 0; i < 32u; ++i) {
    assert(std::isfinite(storage.workspace.rings_out[i]) &&
           std::isfinite(storage.workspace.rings_aux[i]));
    assert(std::fabs(storage.workspace.rings_aux[i] -
                     storage.workspace.rings_out[i] * 1.5f) < 1.0e-5f);
  }

  // Global T1/T3 STRUM survives compact storage and is dispatched as a
  // global action (the real Part renderer fans it out to active voice lanes).
  ric_rings_event_transaction_t* transaction =
      ric::rings_event::OwnerStreamBeginTransaction(&storage);
  ric_rings_event_transaction_init(transaction, 32u);
  assert(ric_rings_event_push_strum(transaction, 0u, RIC_RINGS_STRUM_T1));
  assert(ric_rings_event_transaction_validate(transaction));
  const uint64_t before = stream.input_frames;
  const uint32_t commands_before = probe.command_count;
  assert(ric::rings_event::OwnerStreamProcess(
      &stream, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 32);
  if (probe.command_count == commands_before) {
    make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage),
                     32u, 0u, RIC_RINGS_NOTE_ON, false);
    assert(ric::rings_event::OwnerStreamProcess(
        &stream, &ops, &performance, &patch, input, 32u, &storage,
        RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 32);
  }
  assert(probe.command_count == commands_before + 1u);
  assert(probe.command_kind[commands_before] ==
         ric::rings_event::kVoiceCommandStrum);
  assert(probe.command_voice[commands_before] ==
         ric::rings_event::kGlobalCommandVoice);
  assert(probe.command_owner_id[commands_before] == 0u);
  assert(probe.command_trigger_mask[commands_before] == RIC_RINGS_STRUM_T1);
  assert(stream.input_frames >= before + 32u && !stream.faulted);

  // Two reset markers for one lane in the same fixed 24-frame chunk are
  // rejected before converter, pending queue, or DSP state is mutated.
  ric::rings_event::OwnerStream duplicate = {};
  assert(ric::rings_event::OwnerStreamInit(&duplicate, 4u, duplicate_overflow));
  duplicate.pending_count = 2u;
  for (uint32_t i = 0; i < 2u; ++i) {
    ric_rings_voice_command_t raw = {};
    raw.kind = RIC_RINGS_ABI_NOTE_ON;
    raw.voice = 0u;
    raw.owner_id = 200u;
    raw.reset_before_note_on = 1u;
    duplicate.pending[i] = ric::rings_event::OwnerStreamPackPending(
        raw, static_cast<uint8_t>(4u + i * 5u));
  }
  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage), 32u, 0u, RIC_RINGS_NOTE_ON, false);
  const uint64_t duplicate_before = duplicate.input_frames;
  assert(ric::rings_event::OwnerStreamProcess(
      &duplicate, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == -1);
  assert(duplicate.input_frames == duplicate_before);
  assert(duplicate.pending_count == 2u && !duplicate.faulted);

  // A maximum-size FM-1 block can map its last event beyond the current
  // Rings-rate block by the FIR group delay. The compact uint8_t offset must
  // retain that event and dispatch it at the exact absolute frame next block.
  probe = {};
  ric::rings_event::OwnerStream edge = {};
  assert(ric::rings_event::OwnerStreamInit(&edge, 4u, edge_overflow));
  float max_input[RIC_RATE_MAX_INPUT_BLOCK] = {};
  for (uint32_t i = 0; i < RIC_RATE_MAX_INPUT_BLOCK; ++i)
    max_input[i] = 0.05f + i * 0.0005f;
  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage), RIC_RATE_MAX_INPUT_BLOCK,
                   RIC_RATE_MAX_INPUT_BLOCK - 1u,
                   RIC_RINGS_NOTE_ON, true);
  const uint64_t last_event_frame =
      ric_rate_event_frame(RIC_RATE_MAX_INPUT_BLOCK - 1u, 0u);
  assert(ric::rings_event::OwnerStreamProcess(
      &edge, &ops, &performance, &patch, max_input,
      RIC_RATE_MAX_INPUT_BLOCK, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 128);
  assert(edge.pending_count == 3u);
  assert(last_event_frame > edge.rings_frames);
  assert(edge.pending[0].sample_offset ==
         last_event_frame - edge.rings_frames);
  assert(edge.pending[0].sample_offset <= UINT8_MAX);

  make_transaction(ric::rings_event::OwnerStreamBeginTransaction(&storage), 32u, 0u, RIC_RINGS_NOTE_ON, false);
  /* The first chunk(s) can be idle while the delayed last-sample event is
   * still pending; seed the absolute frame cursor at its dispatch chunk. */
  probe.frames = edge.rings_frames +
      (edge.pending[0].sample_offset / RIC_RATE_PART_MAX_FRAMES) *
      RIC_RATE_PART_MAX_FRAMES;
  assert(ric::rings_event::OwnerStreamProcess(
      &edge, &ops, &performance, &patch, input, 32u, &storage,
      RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) > 0);
  assert(edge.pending_count == 0u);
  assert(probe.command_count == 3u);
  for (uint32_t i = 0; i < 3u; ++i) {
    assert(probe.command_frame[i] == last_event_frame);
    assert(probe.command_kind[i] == RIC_RINGS_ABI_NOTE_ON);
  }

  std::puts("Owner stream bridge: transaction order, sample mapping, chord batches, delayed events and DSP-confirmed tails passed.");
  return 0;
}
