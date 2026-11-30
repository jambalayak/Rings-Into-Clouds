/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include "clouds_ui_control.h"

static ric_clouds_state_t live_state = {
    {0.0f, 0.25f, 0.0f, 0.5f, 0.75f, 1.0f, 0.2f, 0.3f, 0.4f, 0u},
    {RIC_CLOUDS_MODE_GRANULAR, 0u}
};

int32_t ric_clouds_get_state(ric_clouds_state_t *state)
{
    if (!state) return -1;
    *state = live_state;
    return 0;
}

int32_t ric_clouds_set_state(const ric_clouds_state_t *state)
{
    if (!state || state->options.mode >= RIC_CLOUDS_MODE_COUNT ||
        state->options.bypass > 1u || state->params.freeze > 1u)
        return -1;
    live_state = *state;
    return 0;
}

int main(void)
{
    uint8_t value = 0xffu;
    ric_clouds_state_t before = live_state;

    if (!ric_clouds_ui_control_get(RIC_CLOUDS_UI_POSITION, &value) || value != 0u) return 1;
    if (!ric_clouds_ui_control_get(RIC_CLOUDS_UI_SIZE, &value) || value != 32u) return 2;
    if (!ric_clouds_ui_control_get(RIC_CLOUDS_UI_PITCH, &value) || value != 64u) return 3;
    if (!ric_clouds_ui_control_get(RIC_CLOUDS_UI_DENSITY, &value) || value != 64u) return 4;
    if (!ric_clouds_ui_control_get(RIC_CLOUDS_UI_TEXTURE, &value) || value != 95u) return 5;
    if (!ric_clouds_ui_control_get(RIC_CLOUDS_UI_BLEND, &value) || value != 127u) return 6;
    if (!ric_clouds_ui_control_get(RIC_CLOUDS_UI_MODE, &value) || value != 0u) return 7;

    if (!ric_clouds_ui_control_set(RIC_CLOUDS_UI_POSITION, 127u)) return 8;
    if (!ric_clouds_ui_control_set(RIC_CLOUDS_UI_PITCH, 0u)) return 9;
    if (!ric_clouds_ui_control_set(RIC_CLOUDS_UI_FEEDBACK, 64u)) return 10;
    if (!ric_clouds_ui_control_set(RIC_CLOUDS_UI_FREEZE, 127u)) return 11;
    if (!ric_clouds_ui_control_set(RIC_CLOUDS_UI_MODE, 127u)) return 12;
    if (!ric_clouds_ui_control_set(RIC_CLOUDS_UI_BYPASS, 127u)) return 13;
    if (live_state.params.position != 1.0f || live_state.params.pitch != -48.0f ||
        live_state.params.feedback != 64.0f / 127.0f ||
        live_state.params.freeze != 1u || live_state.options.mode != RIC_CLOUDS_MODE_SPECTRAL ||
        live_state.options.bypass != 1u) return 14;
    if (live_state.params.size != before.params.size ||
        live_state.params.density != before.params.density ||
        live_state.params.texture != before.params.texture ||
        live_state.params.dry_wet != before.params.dry_wet ||
        live_state.params.stereo_spread != before.params.stereo_spread ||
        live_state.params.reverb != before.params.reverb) return 15;

    if (!ric_clouds_ui_control_set(RIC_CLOUDS_UI_MODE, 0u) ||
        live_state.options.mode != RIC_CLOUDS_MODE_GRANULAR) return 16;
    if (ric_clouds_ui_control_set(RIC_CLOUDS_UI_CONTROL_COUNT, 0u)) return 17;
    if (ric_clouds_ui_control_get(RIC_CLOUDS_UI_CONTROL_COUNT, &value)) return 18;
    if (ric_clouds_ui_control_get(RIC_CLOUDS_UI_POSITION, 0)) return 19;
    return 0;
}
