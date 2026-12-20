/* SPDX-License-Identifier: GPL-3.0-only
 * Extract sample-offset rising edges from upstream Marbles T gate outputs.
 *
 * Upstream T buffers are sample-major/interleaved: [T1,T2] per sample.
 * Caller-owned edge state preserves gates spanning audio-block boundaries.
 */
#ifndef RIC_MARBLES_GATE_EVENTS_H
#define RIC_MARBLES_GATE_EVENTS_H

#include <stddef.h>
#include <stdint.h>

namespace ric {

static const size_t kMarblesGateEventsMax = 64;

struct MarblesGateEventState {
  bool t1_high;
  bool t2_high;
};

struct MarblesGateEvents {
  uint16_t t1[kMarblesGateEventsMax];
  uint16_t t2[kMarblesGateEventsMax];
  uint8_t t1_count;
  uint8_t t2_count;
};

/* Return false without modifying state or out if invalid or over capacity.
 * Only LOW->HIGH transitions are events; sustained gates do not retrigger. */
static inline bool ExtractMarblesGateEvents(const bool* interleaved_gates,
                                            size_t sample_count,
                                            MarblesGateEventState* state,
                                            MarblesGateEvents* out) {
  if (!interleaved_gates || !state || !out || !sample_count ||
      sample_count > 256) {
    return false;
  }

  MarblesGateEvents pending = {};
  MarblesGateEventState next = *state;
  for (size_t sample = 0; sample < sample_count; ++sample) {
    const bool t1 = interleaved_gates[2 * sample];
    const bool t2 = interleaved_gates[2 * sample + 1];
    if (t1 && !next.t1_high) {
      if (pending.t1_count == kMarblesGateEventsMax) return false;
      pending.t1[pending.t1_count++] = static_cast<uint16_t>(sample);
    }
    if (t2 && !next.t2_high) {
      if (pending.t2_count == kMarblesGateEventsMax) return false;
      pending.t2[pending.t2_count++] = static_cast<uint16_t>(sample);
    }
    next.t1_high = t1;
    next.t2_high = t2;
  }
  *state = next;
  *out = pending;
  return true;
}

}  // namespace ric

#endif  // RIC_MARBLES_GATE_EVENTS_H
