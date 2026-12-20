/* SPDX-License-Identifier: GPL-3.0-only
 * Convert upstream Marbles gate edges into the absolute-frame Rings scheduler.
 * Host-tested bridge only; it does not call the live audio renderer.
 */
#ifndef RIC_MARBLES_GATE_SCHEDULER_BRIDGE_H
#define RIC_MARBLES_GATE_SCHEDULER_BRIDGE_H

#include <stdint.h>
#include <limits.h>
#include "marbles_gate_events.h"
#include "../src/marbles_routing.h"
#include "../src/rings_event_scheduler.h"
#include "../src/rings_event_transaction.h"

namespace ric {

/* Append every routed T1/T2 rising edge atomically. The scheduler coalesces
 * coincident T1/T2 edges into one physical strum while retaining both bits.
 * Queue overflow or invalid frame arithmetic leaves the original queue intact. */
static inline bool ScheduleMarblesGateEvents(
    const MarblesGateEvents& events,
    const marbles_routing_t* routing,
    uint64_t block_first_frame,
    ric_rings_event_scheduler_t* scheduler) {
  if (!routing || !scheduler ||
      events.t1_count > kMarblesGateEventsMax ||
      events.t2_count > kMarblesGateEventsMax ||
      !ric_rings_event_scheduler_valid(scheduler) ||
      block_first_frame < scheduler->cursor) {
    return false;
  }

  ric_rings_event_scheduler_t pending = *scheduler;
  for (uint32_t stream = 0; stream < 2; ++stream) {
    const uint8_t count = stream == 0 ? events.t1_count : events.t2_count;
    const uint16_t* offsets = stream == 0 ? events.t1 : events.t2;
    const uint8_t destination = routing->trigger_destination[stream];
    if (destination != MARBLES_ROUTE_OFF &&
        destination != MARBLES_ROUTE_STRUM) return false;
    if (destination == MARBLES_ROUTE_OFF) continue;

    uint16_t previous = 0;
    for (uint32_t i = 0; i < count; ++i) {
      if ((i && offsets[i] <= previous) ||
          UINT64_MAX - block_first_frame < offsets[i]) return false;
      previous = offsets[i];
      const uint8_t mask = stream == 0
          ? MARBLES_TRIGGER_MASK_T1 : MARBLES_TRIGGER_MASK_T2;
      if (!ric_rings_event_schedule(
              &pending, block_first_frame + offsets[i], mask)) {
        return false;
      }
    }
  }
  *scheduler = pending;
  return true;
}


/* Consume one bounded Rings Part block from the absolute scheduler into the
 * existing event transaction. The current Part transaction supports two
 * strums per block; excess due events reject the whole transfer unchanged. */
static inline bool ConsumeMarblesGateEventsForRingsBlock(
    ric_rings_event_scheduler_t* scheduler,
    ric_rings_event_transaction_t* transaction,
    uint32_t block_samples) {
  if (!scheduler || !transaction || !block_samples ||
      block_samples > RIC_RINGS_PART_MAX_CHUNK ||
      transaction->midi.block_samples != block_samples ||
      !ric_rings_event_scheduler_valid(scheduler)) {
    return false;
  }

  ric_rings_event_scheduler_t pending_scheduler = *scheduler;
  ric_rings_event_transaction_t pending_transaction = *transaction;
  if (!ric_rings_event_transaction_validate(&pending_transaction)) {
    return false;
  }

  for (uint32_t offset = 0; offset < block_samples; ++offset) {
    const uint8_t mask = ric_rings_event_take_due(&pending_scheduler);
    if (mask) {
      uint8_t trigger = 0u;
      if (mask & MARBLES_TRIGGER_MASK_T1) trigger |= RIC_RINGS_STRUM_T1;
      if (mask & MARBLES_TRIGGER_MASK_T2) trigger |= RIC_RINGS_STRUM_T2;
      if (!ric_rings_event_push_strum(&pending_transaction, offset, trigger)) {
        return false;
      }
    }
    if (!ric_rings_event_advance(&pending_scheduler, 1u)) {
      return false;
    }
  }

  if (!ric_rings_event_scheduler_valid(&pending_scheduler) ||
      !ric_rings_event_transaction_validate(&pending_transaction)) {
    return false;
  }
  *scheduler = pending_scheduler;
  *transaction = pending_transaction;
  return true;
}

}  // namespace ric

#endif  // RIC_MARBLES_GATE_SCHEDULER_BRIDGE_H
