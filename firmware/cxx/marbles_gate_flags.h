/* SPDX-License-Identifier: GPL-3.0-only
 * FM-1 sample-offset MIDI-clock to upstream Marbles GateFlags adapter.
 *
 * MIDI Clock has edge timestamps but no gate duration. Represent each accepted
 * F8 edge as a one-sample pulse; preserve the HIGH state across a block edge
 * when the pulse lands on the final sample.
 */
#ifndef RIC_MARBLES_GATE_FLAGS_H
#define RIC_MARBLES_GATE_FLAGS_H

#include <stdint.h>
#include "stmlib/utils/gate_flags.h"

#define RIC_MARBLES_GATE_FLAGS_MAX_BLOCK 256u

typedef struct {
    uint8_t high;
} ric_marbles_gate_flags_state_t;

static inline void ric_marbles_gate_flags_init(
    ric_marbles_gate_flags_state_t *state)
{
    if (state) state->high = 0u;
}

/* pulse_offsets must be ordered, unique, and within sample_count.
 * On malformed input the function returns 0 without changing state or output.
 * A pulse is HIGH for its edge sample and FALLING on the following sample. */
static inline uint8_t ric_marbles_gate_flags_render(
    ric_marbles_gate_flags_state_t *state,
    const uint32_t *pulse_offsets,
    uint32_t pulse_count,
    uint32_t sample_count,
    stmlib::GateFlags *out)
{
    uint32_t i, p = 0u;
    uint8_t high;
    if (!state || !out || !sample_count ||
        sample_count > RIC_MARBLES_GATE_FLAGS_MAX_BLOCK ||
        (pulse_count && !pulse_offsets))
        return 0u;
    for (i = 0u; i < pulse_count; ++i) {
        if (pulse_offsets[i] >= sample_count ||
            (i && pulse_offsets[i] <= pulse_offsets[i - 1u]))
            return 0u;
    }
    high = state->high;
    for (i = 0u; i < sample_count; ++i) {
        uint8_t next_high = (uint8_t)(p < pulse_count && pulse_offsets[p] == i);
        if (next_high) {
            out[i] = high ? stmlib::GATE_FLAG_HIGH
                          : static_cast<stmlib::GateFlags>(
                                stmlib::GATE_FLAG_RISING | stmlib::GATE_FLAG_HIGH);
            high = 1u;
            ++p;
        } else if (high) {
            out[i] = stmlib::GATE_FLAG_FALLING;
            high = 0u;
        } else {
            out[i] = stmlib::GATE_FLAG_LOW;
        }
    }
    state->high = high;
    return 1u;
}

#endif
