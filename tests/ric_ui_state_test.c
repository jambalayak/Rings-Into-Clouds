/* SPDX-License-Identifier: GPL-3.0-only
 * Focused host tests for the Rings Into Clouds UI state/conversion layer.
 */
#include <assert.h>
#include <stdint.h>
#include "ric_ui_state.h"

int main(void)
{
    assert(ric_ui_page_step(RIC_UI_PERFORMANCE, -1) == RIC_UI_GLOBAL);
    assert(ric_ui_page_step(RIC_UI_GLOBAL, 1) == RIC_UI_PERFORMANCE);
    assert(ric_ui_page_step(250u, 0) == RIC_UI_PERFORMANCE);
    assert(ric_ui_unit_step(0.50f, 10) > 0.599f);
    assert(ric_ui_unit_step(0.50f, -10) < 0.401f);
    assert(ric_ui_unit_step(0.99f, 10) == 1.0f);
    assert(ric_ui_unit_step(0.01f, -10) == 0.0f);
    assert(ric_ui_int_step(0, -1, -24, 24) == -1);
    assert(ric_ui_int_step(24, 1, -24, 24) == 24);
    assert(ric_ui_int_step(-24, -1, -24, 24) == -24);
    assert(ric_ui_chord_step(0, -1) == 0);
    assert(ric_ui_chord_step(10, 1) == 10);
    assert(ric_ui_chord_step(4, 3) == 7);
    assert(ric_ui_q15_step(24576u, 1, 32112u) == 25088u);
    assert(ric_ui_q15_step(32000u, 1, 32112u) == 32112u);
    assert(ric_ui_q15_step(100u, -1, 32112u) == 0u);
    assert(ric_ui_percent_u16(0u) == 0u);
    assert(ric_ui_percent_u16(65535u) == 100u);
    return 0;
}
