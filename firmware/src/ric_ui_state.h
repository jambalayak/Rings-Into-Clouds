/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: small, host-testable UI state conversions.
 */
#ifndef RIC_UI_STATE_H
#define RIC_UI_STATE_H
#include <stdint.h>
#include "rings_sequencer_source.h"
#include "rings_clouds_abi.h"

enum {
    RIC_UI_PERFORMANCE = 0,
    RIC_UI_RINGS,
    RIC_UI_CLOUDS,
    RIC_UI_MARBLES,
    RIC_UI_SEQUENCER,
    RIC_UI_DRUMS,
    RIC_UI_EFFECTS,
    RIC_UI_GLOBAL,
    RIC_UI_PAGE_COUNT
};

static inline uint8_t ric_ui_page_step(uint8_t page, int32_t delta)
{
    int32_t next = (int32_t)(page < RIC_UI_PAGE_COUNT ? page : RIC_UI_PERFORMANCE) + delta;
    while (next < 0) next += RIC_UI_PAGE_COUNT;
    return (uint8_t)(next % RIC_UI_PAGE_COUNT);
}

/* Two four-knob banks: odd encoder deltas switch, even ones preserve. */
static inline uint8_t ric_ui_two_bank_step(uint8_t bank, int32_t detents)
{
    return (uint8_t)((bank ^ (uint32_t)detents) & 1u);
}

static inline uint8_t ric_ui_drum_lane(uint8_t bank, uint8_t knob)
{
    return bank < 2u && knob < 4u ? (uint8_t)(bank * 4u + knob) : 8u;
}

static inline const char *ric_ui_chord_name(int32_t chord)
{
    static const char *const names[11] = {
        "OCT", "5TH", "SUS4", "MIN", "MIN7", "MIN9", "MIN11",
        "6/9", "MAJ9", "MAJ7", "MAJ"
    };
    return names[chord >= 0 && chord <= 10 ? chord : 0];
}

static inline float ric_ui_unit_step(float value, int32_t detents)
{
    value += (float)detents * 0.01f;
    if (value < 0.0f) value = 0.0f;
    if (value > 1.0f) value = 1.0f;
    return value;
}

static inline int32_t ric_ui_int_step(int32_t value, int32_t detents,
                                      int32_t minimum, int32_t maximum)
{
    int64_t next = (int64_t)value + detents;
    if (next < minimum) return minimum;
    if (next > maximum) return maximum;
    return (int32_t)next;
}

/* The producer owns this setting. Read it back rather than caching a UI copy.
 * An Algorithm encoder change is bounded; no transport or Run state is touched. */
static inline int ric_ui_sequencer_source_step(int32_t detents)
{
    uint8_t current = ric_rings_sequencer_source_get();
    uint8_t next = (uint8_t)ric_ui_int_step(current, detents,
        RIC_RINGS_SEQUENCER_STANDARD, RIC_RINGS_SEQUENCER_MARBLES);
    return next != current && ric_rings_sequencer_source_set(next);
}

static inline const char *ric_ui_sequencer_source_name(void)
{
    return ric_rings_sequencer_source_get() == RIC_RINGS_SEQUENCER_MARBLES
        ? "MARBLES" : "STANDARD";
}

static inline int32_t ric_ui_chord_step(int32_t chord, int32_t detents)
{
    return ric_ui_int_step(chord, detents, 0, 10);
}

static inline uint16_t ric_ui_q15_step(uint16_t value, int32_t detents,
                                       uint16_t maximum)
{
    int64_t next = (int64_t)value + (int64_t)detents * 512;
    if (next < 0) next = 0;
    if (next > maximum) next = maximum;
    return (uint16_t)next;
}

/* Read the authoritative packed pair on every edit; update only the
 * selected send and avoid redundant publication at the boundaries. */
static inline int ric_ui_reverb_send_step(uint32_t knob, int32_t detents)
{
    if (knob > 1u || !detents) return 0;
    uint32_t sends = ric_reverb_get_sends();
    uint16_t rings = (uint16_t)sends;
    uint16_t drums = (uint16_t)(sends >> 16);
    if (knob == 0u)
        rings = ric_ui_q15_step(rings, detents, 32767u);
    else
        drums = ric_ui_q15_step(drums, detents, 32767u);
    if (sends == ((uint32_t)rings | ((uint32_t)drums << 16))) return 0;
    return ric_reverb_set_sends(rings, drums) == 0;
}

static inline uint32_t ric_ui_percent_u16(uint16_t value)
{
    return ((uint32_t)value * 100u + 32767u) / 65535u;
}

#endif
