/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: bounded front-panel control access for Rings.
 *
 * This is a UI-facing view of the authoritative Rings ABI mailbox. It does
 * not own a second copy of the sound state and does not construct or process
 * DSP. Call only from the UI/main loop, never from an audio interrupt.
 */
#ifndef RIC_RINGS_UI_CONTROL_H
#define RIC_RINGS_UI_CONTROL_H

#include <stdint.h>
#include "rings_project_adapter.h"

enum {
    RIC_RINGS_UI_STRUCTURE = 0u,
    RIC_RINGS_UI_BRIGHTNESS,
    RIC_RINGS_UI_DAMPING,
    RIC_RINGS_UI_POSITION,
    RIC_RINGS_UI_MODEL,
    RIC_RINGS_UI_POLYPHONY,
    RIC_RINGS_UI_BYPASS,
    RIC_RINGS_UI_CONTROL_COUNT
};

#define RIC_RINGS_UI_KNOB_MAX 127u

/* Read one control in the FM-1's 0..127 knob domain. Continuous resonator
 * controls are normalized 0..1; model is 0..4, polyphony 1..4, bypass 0..1. */
static inline int ric_rings_ui_control_get(uint32_t control, uint8_t *value)
{
    ric_rings_project_state_t state;
    float v;
    if (!value || control >= RIC_RINGS_UI_CONTROL_COUNT ||
        !ric_rings_project_capture(&state))
        return 0;
    switch (control) {
    case RIC_RINGS_UI_STRUCTURE:  v = state.structure; break;
    case RIC_RINGS_UI_BRIGHTNESS: v = state.brightness; break;
    case RIC_RINGS_UI_DAMPING:    v = state.damping; break;
    case RIC_RINGS_UI_POSITION:   v = state.position; break;
    case RIC_RINGS_UI_MODEL:      *value = state.model; return 1;
    case RIC_RINGS_UI_POLYPHONY:  *value = (uint8_t)(state.polyphony - 1u); return 1;
    case RIC_RINGS_UI_BYPASS:     *value = (uint8_t)(state.bypass * RIC_RINGS_UI_KNOB_MAX / 1u); return 1;
    default: return 0;
    }
    *value = (uint8_t)(v * (float)RIC_RINGS_UI_KNOB_MAX + 0.5f);
    return 1;
}

/* Set one control from a 0..127 encoder value. The complete snapshot is
 * staged and validated before it is submitted, preserving all other fields. */
static inline int ric_rings_ui_control_set(uint32_t control, uint8_t value)
{
    ric_rings_project_state_t state;
    float v;
    if (value > RIC_RINGS_UI_KNOB_MAX ||
        control >= RIC_RINGS_UI_CONTROL_COUNT ||
        !ric_rings_project_capture(&state))
        return 0;
    switch (control) {
    case RIC_RINGS_UI_STRUCTURE:  state.structure = (float)value / 127.0f; break;
    case RIC_RINGS_UI_BRIGHTNESS: state.brightness = (float)value / 127.0f; break;
    case RIC_RINGS_UI_DAMPING:    state.damping = (float)value / 127.0f; break;
    case RIC_RINGS_UI_POSITION:   state.position = (float)value / 127.0f; break;
    case RIC_RINGS_UI_MODEL:
        if (value >= RIC_RINGS_MODEL_COUNT) return 0;
        state.model = value;
        break;
    case RIC_RINGS_UI_POLYPHONY:
        if (value >= RIC_RINGS_MAX_POLYPHONY) return 0;
        state.polyphony = (uint8_t)(value + 1u);
        break;
    case RIC_RINGS_UI_BYPASS:
        if (value != 0u && value != RIC_RINGS_UI_KNOB_MAX) return 0;
        state.bypass = (uint8_t)(value != 0u);
        break;
    default: return 0;
    }
    (void)v;
    return ric_rings_project_apply(&state);
}

#endif
