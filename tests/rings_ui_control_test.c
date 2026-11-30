/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include "rings_ui_control.h"

static ric_rings_project_state_t live_state;
static void refresh(void) { (void)ric_rings_control_state_get(&live_state); }

int main(void)
{
    uint8_t value = 0xffu;
    ric_rings_project_state_t initial = {0.0f, 0.25f, 0.5f, 1.0f, 0u, 4u, 0u};
    ric_rings_project_state_t before;
    if (!ric_rings_control_state_set(&initial)) return 1;
    refresh();
    before = live_state;

    if (!ric_rings_ui_control_get(RIC_RINGS_UI_STRUCTURE, &value) || value != 0u) return 2;
    if (!ric_rings_ui_control_get(RIC_RINGS_UI_BRIGHTNESS, &value) || value != 32u) return 3;
    if (!ric_rings_ui_control_get(RIC_RINGS_UI_DAMPING, &value) || value != 64u) return 4;
    if (!ric_rings_ui_control_get(RIC_RINGS_UI_POSITION, &value) || value != 127u) return 5;
    if (!ric_rings_ui_control_get(RIC_RINGS_UI_MODEL, &value) || value != 0u) return 6;
    if (!ric_rings_ui_control_get(RIC_RINGS_UI_POLYPHONY, &value) || value != 3u) return 7;
    if (!ric_rings_ui_control_get(RIC_RINGS_UI_BYPASS, &value) || value != 0u) return 8;

    if (!ric_rings_ui_control_set(RIC_RINGS_UI_STRUCTURE, 127u)) return 9;
    if (!ric_rings_ui_control_set(RIC_RINGS_UI_BRIGHTNESS, 96u)) return 10;
    if (!ric_rings_ui_control_set(RIC_RINGS_UI_DAMPING, 32u)) return 11;
    if (!ric_rings_ui_control_set(RIC_RINGS_UI_POSITION, 0u)) return 12;
    refresh();
    if (live_state.structure != 1.0f || live_state.brightness != 96.0f / 127.0f ||
        live_state.damping != 32.0f / 127.0f || live_state.position != 0.0f ||
        live_state.model != before.model || live_state.polyphony != before.polyphony ||
        live_state.bypass != before.bypass) return 13;

    if (!ric_rings_ui_control_set(RIC_RINGS_UI_MODEL, 4u)) return 14;
    if (!ric_rings_ui_control_set(RIC_RINGS_UI_POLYPHONY, 0u)) return 15;
    if (!ric_rings_ui_control_set(RIC_RINGS_UI_BYPASS, 127u)) return 16;
    refresh();
    if (live_state.model != 4u || live_state.polyphony != 1u || live_state.bypass != 1u) return 17;
    if (ric_rings_ui_control_set(RIC_RINGS_UI_MODEL, 5u)) return 18;
    if (ric_rings_ui_control_set(RIC_RINGS_UI_POLYPHONY, 4u)) return 19;
    if (ric_rings_ui_control_set(RIC_RINGS_UI_BYPASS, 64u)) return 20;
    if (ric_rings_ui_control_set(RIC_RINGS_UI_STRUCTURE, 128u)) return 21;
    if (ric_rings_ui_control_set(RIC_RINGS_UI_CONTROL_COUNT, 0u)) return 22;
    if (ric_rings_ui_control_get(RIC_RINGS_UI_CONTROL_COUNT, &value)) return 23;
    if (ric_rings_ui_control_get(RIC_RINGS_UI_STRUCTURE, 0)) return 24;
    return 0;
}
