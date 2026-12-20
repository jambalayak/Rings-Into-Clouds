/* SPDX-License-Identifier: GPL-3.0-only
 * Runtime host test for the actual pinned upstream Marbles generators.
 */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "firmware/cxx/marbles_upstream_adapter.h"
#include "firmware/cxx/marbles_gate_flags.h"
#include "firmware/cxx/marbles_gate_events.h"
#include "firmware/cxx/marbles_gate_scheduler_bridge.h"
#include "marbles/random/random_generator.h"

namespace {

const size_t kBlock = 128;
const float kSampleRate = 48000.0f;

void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\\n", message);
    std::exit(1);
  }
}

struct Fixture {
  marbles::RandomGenerator fallback;
  marbles::RandomStream stream;
  ric::MarblesUpstreamAdapter adapter;

  explicit Fixture(uint32_t seed) {
    fallback.Init(seed);
    stream.Init(&fallback);
    Require(adapter.Init(&stream, kSampleRate), "adapter initialization rejected");
  }
};

ric::MarblesUpstreamControls Controls() {
  ric::MarblesUpstreamControls c = {};
  c.t_model = marbles::T_GENERATOR_MODEL_COMPLEMENTARY_BERNOULLI;
  c.t_range = marbles::T_GENERATOR_RANGE_1X;
  c.t_rate = 0.0f;
  c.t_bias = 0.5f;
  c.t_jitter = 0.0f;
  c.t_deja_vu = 0.0f;
  c.t_length = 16;
  c.t_pulse_width_mean = 0.5f;
  c.t_pulse_width_std = 0.0f;
  c.t_use_external_clock = false;
  c.xy_clock_source = marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3;
  c.x_settings.control_mode = marbles::CONTROL_MODE_IDENTICAL;
  c.x_settings.voltage_range = marbles::VOLTAGE_RANGE_FULL;
  c.x_settings.register_mode = false;
  c.x_settings.register_value = 0.0f;
  c.x_settings.spread = 0.5f;
  c.x_settings.bias = 0.5f;
  c.x_settings.steps = 0.5f;
  c.x_settings.deja_vu = 0.0f;
  c.x_settings.scale_index = 0;
  c.x_settings.length = 16;
  c.x_settings.ratio.p = 1;
  c.x_settings.ratio.q = 1;
  c.y_settings = c.x_settings;
  return c;
}

void FillRamps(float* external, float* master, float* slave0,
               float* slave1, size_t count, size_t frame) {
  for (size_t i = 0; i < count; ++i) {
    const float phase = static_cast<float>((frame + i) % 64) / 64.0f;
    external[i] = phase;
    master[i] = phase;
    slave0[i] = phase;
    slave1[i] = phase;
  }
}

void TestActualGeneratorsRunAndStayFinite() {
  Fixture fixture(0x52494331u);
  ric::MarblesUpstreamControls controls = Controls();
  float external[kBlock], master[kBlock], slave0[kBlock], slave1[kBlock];
  bool gates[kBlock * 2] = {};
  float xy[kBlock * 4] = {};
  marbles::Ramps ramps = {external, master, {slave0, slave1}};
  ric::MarblesUpstreamOutputs outputs = {gates, xy};
  bool reset = true;
  for (size_t block = 0; block < 8; ++block) {
    FillRamps(external, master, slave0, slave1, kBlock, block * kBlock);
    Require(fixture.adapter.Process(controls, &reset, NULL, ramps, kBlock, outputs),
            "valid upstream generator block rejected");
    reset = false;
    for (size_t i = 0; i < kBlock * 4; ++i) {
      Require(std::isfinite(xy[i]), "XY generator emitted non-finite output");
      Require(xy[i] >= -1.001f && xy[i] <= 1.001f,
              "XY generator output outside normalized bounds");
    }
  }
}

void TestRejectedOversizeDoesNotAdvanceState() {
  Fixture tested(0x13572468u);
  Fixture reference(0x13572468u);
  ric::MarblesUpstreamControls controls = Controls();
  float external[kBlock], master[kBlock], slave0[kBlock], slave1[kBlock];
  bool tested_gates[kBlock * 2] = {};
  bool reference_gates[kBlock * 2] = {};
  float tested_xy[kBlock * 4] = {};
  float reference_xy[kBlock * 4] = {};
  marbles::Ramps ramps = {external, master, {slave0, slave1}};
  FillRamps(external, master, slave0, slave1, kBlock, 0);
  bool reset_a = true;
  bool reset_b = true;
  bool oversized_gates[ric::kMarblesUpstreamMaxBlockSamples * 2 + 2] = {};
  float oversized_xy[ric::kMarblesUpstreamMaxBlockSamples * 4 + 4] = {};
  ric::MarblesUpstreamOutputs oversized = {oversized_gates, oversized_xy};
  Require(!tested.adapter.Process(controls, &reset_a, NULL, ramps,
                                  ric::kMarblesUpstreamMaxBlockSamples + 1,
                                  oversized),
          "oversized block was not rejected");
  ric::MarblesUpstreamOutputs a = {tested_gates, tested_xy};
  ric::MarblesUpstreamOutputs b = {reference_gates, reference_xy};
  Require(tested.adapter.Process(controls, &reset_a, NULL, ramps, kBlock, a),
          "tested adapter rejected valid block after oversized request");
  Require(reference.adapter.Process(controls, &reset_b, NULL, ramps, kBlock, b),
          "reference adapter rejected valid block");
  Require(std::memcmp(tested_gates, reference_gates, sizeof(tested_gates)) == 0,
          "rejected oversized request advanced T generator state");
  Require(std::memcmp(tested_xy, reference_xy, sizeof(tested_xy)) == 0,
          "rejected oversized request advanced XY generator state");
}


void TestBlockSplitEquivalence() {
  Fixture whole(0x24681357u);
  Fixture split(0x24681357u);
  const size_t total = kBlock * 2;
  float ext[total], master[total], slave0[total], slave1[total];
  bool whole_gates[total * 2] = {};
  bool split_gates[total * 2] = {};
  float whole_xy[total * 4] = {};
  float split_xy[total * 4] = {};
  FillRamps(ext, master, slave0, slave1, total, 0);
  ric::MarblesUpstreamControls controls = Controls();
  bool whole_reset = true;
  marbles::Ramps whole_ramps = {ext, master, {slave0, slave1}};
  ric::MarblesUpstreamOutputs whole_outputs = {whole_gates, whole_xy};
  Require(whole.adapter.Process(controls, &whole_reset, NULL, whole_ramps,
                               total, whole_outputs),
          "whole-block adapter call rejected");

  bool split_reset = true;
  for (size_t block = 0; block < 2; ++block) {
    const size_t offset = block * kBlock;
    marbles::Ramps ramps = {ext + offset, master + offset,
                            {slave0 + offset, slave1 + offset}};
    ric::MarblesUpstreamOutputs outputs = {
        split_gates + offset * 2, split_xy + offset * 4};
    Require(split.adapter.Process(controls, &split_reset, NULL, ramps,
                                  kBlock, outputs),
            "split-block adapter call rejected");
    split_reset = false;
  }
  Require(std::memcmp(whole_gates, split_gates, sizeof(whole_gates)) == 0,
          "T output differs between whole and split blocks");
  Require(std::memcmp(whole_xy, split_xy, sizeof(whole_xy)) == 0,
          "XY output differs between whole and split blocks");
}


void TestExternalClockRequirementsAreIndependent() {
  Fixture fixture(0x10293847u);
  ric::MarblesUpstreamControls controls = Controls();
  float external[kBlock], master[kBlock], slave0[kBlock], slave1[kBlock];
  bool gates[kBlock * 2] = {};
  float xy[kBlock * 4] = {};
  FillRamps(external, master, slave0, slave1, kBlock, 0);
  marbles::Ramps ramps = {external, master, {slave0, slave1}};
  ric::MarblesUpstreamOutputs outputs = {gates, xy};
  bool reset = true;

  controls.t_use_external_clock = true;
  controls.xy_clock_source = marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3;
  Require(!fixture.adapter.Process(controls, &reset, NULL, ramps, kBlock, outputs),
          "T external clock accepted without external gate flags");

  controls.t_use_external_clock = false;
  controls.xy_clock_source = marbles::CLOCK_SOURCE_EXTERNAL;
  Require(!fixture.adapter.Process(controls, &reset, NULL, ramps, kBlock, outputs),
          "XY external clock accepted without external gate flags");

  controls.xy_clock_source = marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3;
  Require(fixture.adapter.Process(controls, &reset, NULL, ramps, kBlock, outputs),
          "internal T and XY clocks rejected after external validation checks");
}


void TestMidiClockGateFlagsPreserveSampleOffsets() {
  ric_marbles_gate_flags_state_t state = {};
  ric_marbles_gate_flags_init(&state);
  const uint32_t offsets[] = {2u, 7u};
  stmlib::GateFlags flags[8] = {};
  Require(ric_marbles_gate_flags_render(&state, offsets, 2u, 8u, flags),
          "valid MIDI clock offsets rejected");
  Require(flags[0] == stmlib::GATE_FLAG_LOW &&
          flags[1] == stmlib::GATE_FLAG_LOW &&
          flags[2] == (stmlib::GATE_FLAG_RISING | stmlib::GATE_FLAG_HIGH) &&
          flags[3] == stmlib::GATE_FLAG_FALLING &&
          flags[7] == (stmlib::GATE_FLAG_RISING | stmlib::GATE_FLAG_HIGH),
          "MIDI clock GateFlags did not retain exact sample offsets");
  Require(state.high, "last-sample pulse did not retain HIGH state across block");

  const uint32_t next_offsets[] = {3u};
  stmlib::GateFlags next[5] = {};
  Require(ric_marbles_gate_flags_render(&state, next_offsets, 1u, 5u, next),
          "next MIDI clock block rejected");
  Require(next[0] == stmlib::GATE_FLAG_FALLING &&
          next[1] == stmlib::GATE_FLAG_LOW &&
          next[2] == stmlib::GATE_FLAG_LOW &&
          next[3] == (stmlib::GATE_FLAG_RISING | stmlib::GATE_FLAG_HIGH) &&
          next[4] == stmlib::GATE_FLAG_FALLING,
          "MIDI clock pulse state did not cross block boundary correctly");
  Require(!state.high, "completed pulse left GateFlags HIGH");
}


void TestActualGeneratorsAcceptSampleOffsetExternalClock() {
  Fixture fixture(0x31415926u);
  ric::MarblesUpstreamControls controls = Controls();
  controls.t_use_external_clock = true;
  controls.xy_clock_source = marbles::CLOCK_SOURCE_EXTERNAL;

  float external[kBlock], master[kBlock], slave0[kBlock], slave1[kBlock];
  bool gates[kBlock * 2] = {};
  float xy[kBlock * 4] = {};
  stmlib::GateFlags flags[kBlock] = {};
  const uint32_t offsets[] = {7u, 31u, 63u, 95u, 119u};
  ric_marbles_gate_flags_state_t flag_state = {};
  ric_marbles_gate_flags_init(&flag_state);
  Require(ric_marbles_gate_flags_render(&flag_state, offsets,
                                        sizeof(offsets) / sizeof(offsets[0]),
                                        kBlock, flags),
          "external MIDI clock offsets could not be rendered");

  FillRamps(external, master, slave0, slave1, kBlock, 0);
  marbles::Ramps ramps = {external, master, {slave0, slave1}};
  ric::MarblesUpstreamOutputs outputs = {gates, xy};
  bool reset = true;
  Require(fixture.adapter.Process(controls, &reset, flags, ramps,
                                  kBlock, outputs),
          "upstream T/XY generators rejected sample-offset external clock flags");
  for (size_t i = 0; i < kBlock * 4; ++i) {
    Require(std::isfinite(xy[i]), "external-clock XY output was non-finite");
    Require(xy[i] >= -1.001f && xy[i] <= 1.001f,
            "external-clock XY output outside normalized bounds");
  }
}


void TestUpstreamGateOutputsBecomeSampleOffsetEvents() {
  ric::MarblesGateEventState state = {};
  ric::MarblesGateEvents events = {};
  const bool gates[] = {
      false, false,
      true,  false,
      true,  true,
      false, true,
      false, false,
      true,  true,
      false, false
  };
  Require(ric::ExtractMarblesGateEvents(gates, 7u, &state, &events),
          "valid upstream T gate buffer rejected");
  Require(events.t1_count == 2u && events.t1[0] == 1u &&
          events.t1[1] == 5u,
          "T1 rising edges lost sample offsets");
  Require(events.t2_count == 2u && events.t2[0] == 2u &&
          events.t2[1] == 5u,
          "T2 rising edges lost sample offsets");
  Require(!state.t1_high && !state.t2_high,
          "gate extractor did not retain final LOW state");

  const bool spanning[] = {true, false, true, false,
                           true, true, false, false};
  Require(ric::ExtractMarblesGateEvents(spanning, 2u, &state, &events),
          "first block gate extraction failed");
  Require(events.t1_count == 1u && events.t1[0] == 0u &&
          events.t2_count == 0u,
          "first block T1 edge missing or unexpected T2 edge");
  Require(ric::ExtractMarblesGateEvents(spanning + 2, 2u, &state, &events),
          "second block gate extraction failed");
  Require(events.t1_count == 0u && events.t2_count == 1u &&
          events.t2[0] == 1u,
          "cross-block held T1 gate retriggered or T2 edge was lost");
}

void TestUpstreamGateEventsScheduleAtomically() {
  ric::MarblesGateEvents events = {};
  events.t1_count = 2u;
  events.t1[0] = 3u;
  events.t1[1] = 19u;
  events.t2_count = 2u;
  events.t2[0] = 11u;
  events.t2[1] = 19u;
  marbles_routing_t routing = {};
  marbles_routing_init(&routing);
  ric_rings_event_scheduler_t scheduler = {};
  ric_rings_event_scheduler_init(&scheduler, 1000u);
  Require(ric::ScheduleMarblesGateEvents(events, &routing, 1000u, &scheduler),
          "valid upstream gate events could not enter absolute scheduler");
  Require(scheduler.count == 3u &&
          scheduler.events[0].frame == 1003u &&
          scheduler.events[0].source_mask == MARBLES_TRIGGER_MASK_T1 &&
          scheduler.events[1].frame == 1011u &&
          scheduler.events[1].source_mask == MARBLES_TRIGGER_MASK_T2 &&
          scheduler.events[2].frame == 1019u &&
          scheduler.events[2].source_mask ==
              (MARBLES_TRIGGER_MASK_T1 | MARBLES_TRIGGER_MASK_T2),
          "scheduler lost event offsets or coincident T1/T2 identity");

  ric_rings_event_scheduler_t full = {};
  ric_rings_event_scheduler_init(&full, 2000u);
  for (uint32_t i = 0; i < RIC_RINGS_EVENT_QUEUE_CAPACITY; ++i) {
    Require(ric_rings_event_schedule(&full, 2100u + i, MARBLES_TRIGGER_MASK_T1),
            "could not prepare full scheduler fixture");
  }
  const ric_rings_event_scheduler_t before = full;
  Require(!ric::ScheduleMarblesGateEvents(events, &routing, 2200u, &full),
          "scheduler overflow was accepted");
  Require(std::memcmp(&full, &before, sizeof(full)) == 0,
          "failed gate-event append partially modified scheduler");

  Require(marbles_routing_set_trigger(&routing, MARBLES_TRIGGER_T2,
                                      MARBLES_ROUTE_OFF),
          "could not disable T2 routing");
  ric_rings_event_scheduler_init(&scheduler, 3000u);
  Require(ric::ScheduleMarblesGateEvents(events, &routing, 3000u, &scheduler) &&
          scheduler.count == 2u &&
          scheduler.events[0].source_mask == MARBLES_TRIGGER_MASK_T1 &&
          scheduler.events[1].source_mask == MARBLES_TRIGGER_MASK_T1,
          "disabled T2 routing still scheduled events");
}


void TestScheduledMarblesEventsEnterRingsBlockTransaction() {
  ric_rings_event_scheduler_t scheduler = {};
  ric_rings_event_scheduler_init(&scheduler, 400u);
  Require(ric_rings_event_schedule(&scheduler, 402u, MARBLES_TRIGGER_MASK_T1),
          "could not schedule first block event");
  Require(ric_rings_event_schedule(&scheduler, 415u, MARBLES_TRIGGER_MASK_T2),
          "could not schedule second block event");
  ric_rings_event_transaction_t transaction = {};
  ric_rings_event_transaction_init(&transaction, 24u);
  Require(ric::ConsumeMarblesGateEventsForRingsBlock(
              &scheduler, &transaction, 24u),
          "scheduled Marbles events could not enter Rings block transaction");
  Require(transaction.strum.count == 2u &&
          transaction.strum.events[0].sample_offset == 2u &&
          transaction.strum.events[0].trigger_mask == RIC_RINGS_STRUM_T1 &&
          transaction.strum.events[1].sample_offset == 15u &&
          transaction.strum.events[1].trigger_mask == RIC_RINGS_STRUM_T2,
          "Rings transaction lost scheduled sample offsets or T1/T2 identity");
  Require(scheduler.cursor == 424u && scheduler.count == 0u,
          "scheduler did not advance exactly one Rings block");
  Require(ric_rings_event_transaction_validate(&transaction),
          "Rings transaction invalid after scheduled Marbles events were appended");
}

void TestScheduledMarblesTransactionOverflowIsAtomic() {
  ric_rings_event_scheduler_t scheduler = {};
  ric_rings_event_scheduler_init(&scheduler, 800u);
  Require(ric_rings_event_schedule(&scheduler, 801u, MARBLES_TRIGGER_MASK_T1) &&
          ric_rings_event_schedule(&scheduler, 802u, MARBLES_TRIGGER_MASK_T1) &&
          ric_rings_event_schedule(&scheduler, 803u, MARBLES_TRIGGER_MASK_T2),
          "could not prepare over-capacity block events");
  ric_rings_event_transaction_t transaction = {};
  ric_rings_event_transaction_init(&transaction, 8u);
  const ric_rings_event_scheduler_t before_scheduler = scheduler;
  const ric_rings_event_transaction_t before_transaction = transaction;
  Require(!ric::ConsumeMarblesGateEventsForRingsBlock(
              &scheduler, &transaction, 8u),
          "more than two strums entered the current Rings transaction");
  Require(std::memcmp(&scheduler, &before_scheduler, sizeof(scheduler)) == 0 &&
          std::memcmp(&transaction, &before_transaction, sizeof(transaction)) == 0,
          "failed scheduled-event transfer partially changed scheduler or transaction");
}

void TestUpstreamGateEventOverflowIsAtomic() {
  ric::MarblesGateEventState state = {};
  ric::MarblesGateEvents events = {};
  events.t1_count = 17u;
  bool gates[2 * 129] = {};
  for (size_t i = 0; i < 129; ++i) gates[2 * i] = (i % 2u) == 0u;
  const ric::MarblesGateEventState before_state = state;
  const ric::MarblesGateEvents before_events = events;
  Require(!ric::ExtractMarblesGateEvents(gates, 129u, &state, &events),
          "more than fixed T1 event capacity was accepted");
  Require(state.t1_high == before_state.t1_high &&
          state.t2_high == before_state.t2_high,
          "overflow changed gate edge state");
  Require(std::memcmp(&events, &before_events, sizeof(events)) == 0,
          "overflow partially modified extracted events");
}

void TestMidiClockGateFlagsRejectMalformedOffsetsAtomically() {
  ric_marbles_gate_flags_state_t state = {};
  ric_marbles_gate_flags_init(&state);
  const uint32_t invalid[] = {4u, 3u};
  stmlib::GateFlags flags[8];
  std::memset(flags, 0x5a, sizeof(flags));
  const stmlib::GateFlags before[8] = {
      flags[0], flags[1], flags[2], flags[3],
      flags[4], flags[5], flags[6], flags[7]};
  Require(!ric_marbles_gate_flags_render(&state, invalid, 2u, 8u, flags),
          "unordered MIDI clock offsets were accepted");
  Require(!state.high, "malformed MIDI clock offsets mutated gate state");
  Require(std::memcmp(flags, before, sizeof(flags)) == 0,
          "malformed MIDI clock offsets modified output buffer");
}

}  // namespace

int main() {
  TestActualGeneratorsRunAndStayFinite();
  TestRejectedOversizeDoesNotAdvanceState();
  TestBlockSplitEquivalence();
  TestExternalClockRequirementsAreIndependent();
  TestMidiClockGateFlagsPreserveSampleOffsets();
  TestUpstreamGateOutputsBecomeSampleOffsetEvents();
  TestUpstreamGateEventsScheduleAtomically();
  TestScheduledMarblesEventsEnterRingsBlockTransaction();
  TestScheduledMarblesTransactionOverflowIsAtomic();
  TestUpstreamGateEventOverflowIsAtomic();
  TestActualGeneratorsAcceptSampleOffsetExternalClock();
  TestMidiClockGateFlagsRejectMalformedOffsetsAtomically();
  std::puts("PASS: pinned upstream Marbles T/XY runtime adapter host tests");
  return 0;
}
