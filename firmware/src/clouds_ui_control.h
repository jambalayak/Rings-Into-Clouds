/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: bounded FM-1 front-panel access to Clouds state.
 *
 * The adapter is UI/main-loop only. It uses the coherent project snapshot,
 * never writes upstream processor memory directly, and does not process audio.
 */
#ifndef RIC_CLOUDS_UI_CONTROL_H
#define RIC_CLOUDS_UI_CONTROL_H

#include <stdint.h>
#include "clouds_project_adapter.h"

enum {
    RIC_CLOUDS_UI_POSITION = 0u,
    RIC_CLOUDS_UI_SIZE,
    RIC_CLOUDS_UI_PITCH,
    RIC_CLOUDS_UI_DENSITY,
    RIC_CLOUDS_UI_TEXTURE,
    RIC_CLOUDS_UI_BLEND,
    RIC_CLOUDS_UI_SPREAD,
    RIC_CLOUDS_UI_FEEDBACK,
    RIC_CLOUDS_UI_REVERB,
    RIC_CLOUDS_UI_FREEZE,
    RIC_CLOUDS_UI_MODE,
    RIC_CLOUDS_UI_BYPASS,
    RIC_CLOUDS_UI_CONTROL_COUNT
};

#define RIC_CLOUDS_UI_KNOB_MAX 127u
#define RIC_CLOUDS_UI_PITCH_MIN (-48.0f)
#define RIC_CLOUDS_UI_PITCH_MAX (48.0f)

static inline float ric_clouds_ui_norm(uint8_t value)
{
    return (float)value / (float)RIC_CLOUDS_UI_KNOB_MAX;
}

static inline uint8_t ric_clouds_ui_quantize(float value)
{
    if (value <= 0.0f) return 0u;
    if (value >= 1.0f) return RIC_CLOUDS_UI_KNOB_MAX;
    return (uint8_t)(value * (float)RIC_CLOUDS_UI_KNOB_MAX + 0.5f);
}

/* Continuous controls other than PITCH are normalized 0..1. PITCH is
 * explicitly mapped to -48..+48 semitones, matching Clouds' native units.
 * FREEZE/BYPASS are 0 or 127; MODE is 0..3, displayed as four positions. */
static inline int ric_clouds_ui_control_get(uint32_t control, uint8_t *value)
{
    ric_clouds_project_state_t state;
    const ric_clouds_params_t *p;
    float v;
    if (!value || control >= RIC_CLOUDS_UI_CONTROL_COUNT ||
        !ric_clouds_project_capture(&state))
        return 0;
    p = &state.params;
    switch (control) {
    case RIC_CLOUDS_UI_POSITION:  v = p->position; break;
    case RIC_CLOUDS_UI_SIZE:      v = p->size; break;
    case RIC_CLOUDS_UI_PITCH:
        v = (p->pitch - RIC_CLOUDS_UI_PITCH_MIN) /
            (RIC_CLOUDS_UI_PITCH_MAX - RIC_CLOUDS_UI_PITCH_MIN);
        break;
    case RIC_CLOUDS_UI_DENSITY:   v = p->density; break;
    case RIC_CLOUDS_UI_TEXTURE:   v = p->texture; break;
    case RIC_CLOUDS_UI_BLEND:     v = p->dry_wet; break;
    case RIC_CLOUDS_UI_SPREAD:    v = p->stereo_spread; break;
    case RIC_CLOUDS_UI_FEEDBACK:  v = p->feedback; break;
    case RIC_CLOUDS_UI_REVERB:    v = p->reverb; break;
    case RIC_CLOUDS_UI_FREEZE:    *value = p->freeze ? 127u : 0u; return 1;
    case RIC_CLOUDS_UI_MODE:      *value = (uint8_t)(state.mode * 127u / 3u); return 1;
    case RIC_CLOUDS_UI_BYPASS:    *value = state.bypass ? 127u : 0u; return 1;
    default: return 0;
    }
    if (v < 0.0f || v > 1.0f) return 0;
    *value = ric_clouds_ui_quantize(v);
    return 1;
}

static inline int ric_clouds_ui_control_set(uint32_t control, uint8_t value)
{
    ric_clouds_project_state_t state;
    ric_clouds_params_t *p;
    float v;
    if (value > RIC_CLOUDS_UI_KNOB_MAX ||
        control >= RIC_CLOUDS_UI_CONTROL_COUNT ||
        !ric_clouds_project_capture(&state))
        return 0;
    p = &state.params;
    v = ric_clouds_ui_norm(value);
    switch (control) {
    case RIC_CLOUDS_UI_POSITION: p->position = v; break;
    case RIC_CLOUDS_UI_SIZE: p->size = v; break;
    case RIC_CLOUDS_UI_PITCH:
        p->pitch = RIC_CLOUDS_UI_PITCH_MIN +
            v * (RIC_CLOUDS_UI_PITCH_MAX - RIC_CLOUDS_UI_PITCH_MIN);
        break;
    case RIC_CLOUDS_UI_DENSITY: p->density = v; break;
    case RIC_CLOUDS_UI_TEXTURE: p->texture = v; break;
    case RIC_CLOUDS_UI_BLEND: p->dry_wet = v; break;
    case RIC_CLOUDS_UI_SPREAD: p->stereo_spread = v; break;
    case RIC_CLOUDS_UI_FEEDBACK: p->feedback = v; break;
    case RIC_CLOUDS_UI_REVERB: p->reverb = v; break;
    case RIC_CLOUDS_UI_FREEZE: p->freeze = value >= 64u ? 1u : 0u; break;
    case RIC_CLOUDS_UI_MODE: state.mode = (uint8_t)((value * 3u + 63u) / 127u); break;
    case RIC_CLOUDS_UI_BYPASS: state.bypass = value >= 64u ? 1u : 0u; break;
    default: return 0;
    }
    return ric_clouds_project_apply(&state);
}

#endif
