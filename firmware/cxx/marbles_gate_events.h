/* SPDX-License-Identifier: GPL-3.0-only
 * Extract sample-offset rising edges from upstream Marbles T gate outputs.
 *
 * Upstream T buffers are sample-major/interleaved: [T1,T2] per sample.
 * This adapter preserves channel identity and bounds each lane independently.
 */
#ifndef RIC_MARBLES_GATE_EVENTS_H
#define RIC_MARBLES_GATE_EVENTS_H

#include <stddef.h>
#include <stdint.h>

namespace ric {

static const size_t kMarblesGateEventsMax = 64;

struct MarblesGateEvents {
  uint16_t t1[kMarblesGateEventsMax];
  uint16_t t2[kMarblesGateEventsMax];
  uint8_t t1_count;
  uint8_t t2_count;
};

/* Return false without modifying out if the input is invalid or either
 * channel exceeds the fixed event capacity. Only LOW->HIGH transitions are
 * events; a sustained gate does not retrigger on each sample. */
static inline bool ExtractMarblesGateEvents(const bool* interleaved_gates,
                                            size_t sample_count,
                                            MarblesGateEvents* out) {
  if (!interleaved_gates || !out || !sample_count ||
      sample_count > 256) {
    return false;
  }

  MarblesGateEvents pending = {};
  bool previous_t1 = false;
  bool previous_t2 = false;
  for (size_t sample = 0; sample < sample_count; ++sample) {
    const bool t1 = interleaved_gates[2 * sample];
    const bool t2 = interleaved_gates[2 * sample + 1];
    if (t1 && !previous_t1) {
      if (pending.t1_count == kMarblesGateEventsMax) return false;
      pending.t1[pending.t1_count++] = static_cast<uint16_t>(sample);
    }
    if (t2 && !previous_t2) {
      if (pending.t2_count == kMarblesGateEventsMax) return false;
      pending.t2[pending.t2_count++] = static_cast<uint16_t>(sample);
    }
    previous_t1 = t1;
    previous_t2 = t2;
  }
  *out = pending;
  return true;
}

}  // namespace ric

#endif  // RIC_MARBLES_GATE_EVENTS_H
