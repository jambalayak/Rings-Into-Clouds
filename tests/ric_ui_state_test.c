/* SPDX-License-Identifier: GPL-3.0-only
 * Focused host tests for the Rings Into Clouds UI state/conversion layer.
 */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#include "ric_ui_state.h"

/* Stand-in for the producer's validated getter/setter. Test the actual UI
 * adapter and verify that boundary detents do not republish unchanged state. */
static uint8_t source = RIC_RINGS_SEQUENCER_STANDARD;
static unsigned writes;
static int reject;
uint8_t ric_rings_sequencer_source_get(void) { return source; }
int ric_rings_sequencer_source_set(uint8_t next)
{
    ++writes;
    if (reject) return 0;
    source = next;
    return 1;
}

static void test_sequencer_source(void)
{
    assert(strcmp(ric_ui_sequencer_source_name(), "STANDARD") == 0);
    assert(!ric_ui_sequencer_source_step(0) && writes == 0);
    assert(!ric_ui_sequencer_source_step(-1) && writes == 0);
    assert(ric_ui_sequencer_source_step(1) && writes == 1);
    assert(strcmp(ric_ui_sequencer_source_name(), "MARBLES") == 0);
    assert(!ric_ui_sequencer_source_step(INT32_MAX) && writes == 1);
    reject = 1;
    assert(!ric_ui_sequencer_source_step(-1) && writes == 2);
    assert(strcmp(ric_ui_sequencer_source_name(), "MARBLES") == 0);
    reject = 0;
    assert(ric_ui_sequencer_source_step(INT32_MIN) && writes == 3);
    assert(strcmp(ric_ui_sequencer_source_name(), "STANDARD") == 0);
    source = RIC_RINGS_SEQUENCER_MARBLES; /* external producer readback */
    assert(strcmp(ric_ui_sequencer_source_name(), "MARBLES") == 0);
}

static uint32_t send_pair;
static unsigned send_writes;
static int send_reject;
uint32_t ric_reverb_get_sends(void) { return send_pair; }
int32_t ric_reverb_set_sends(uint32_t rings, uint32_t drums)
{
    ++send_writes;
    assert(rings <= 32767u && drums <= 32767u);
    if (send_reject) return -1;
    send_pair = rings | (drums << 16);
    return 0;
}

static void test_reverb_sends(void)
{
    assert(!ric_ui_reverb_send_step(0, -1) && send_writes == 0);
    assert(!ric_ui_reverb_send_step(1, 0) && send_writes == 0);
    assert(!ric_ui_reverb_send_step(2, 1) && send_writes == 0);
    assert(ric_ui_reverb_send_step(0, INT32_MAX) && send_writes == 1);
    assert(send_pair == 32767u);
    assert(!ric_ui_reverb_send_step(0, 1) && send_writes == 1);
    assert(ric_ui_reverb_send_step(1, 2) && send_writes == 2);
    assert(send_pair == (32767u | (1024u << 16)));
    assert(ric_ui_reverb_send_step(0, INT32_MIN) && send_writes == 3);
    assert(send_pair == (1024u << 16));
    send_pair = 1000u | (30000u << 16); /* external audio-facing readback */
    assert(ric_ui_reverb_send_step(1, INT32_MAX) && send_writes == 4);
    assert(send_pair == (1000u | (32767u << 16)));
    send_reject = 1;
    assert(!ric_ui_reverb_send_step(1, -1) && send_writes == 5);
    assert(send_pair == (1000u | (32767u << 16)));
    send_reject = 0;
    assert(ric_ui_reverb_send_step(1, INT32_MIN) && send_writes == 6);
    assert(send_pair == 1000u);
}

int main(void)
{
    test_sequencer_source();
    test_reverb_sends();
    assert(ric_ui_two_bank_step(0, -1) == 1);
    assert(ric_ui_two_bank_step(1, 1) == 0);
    assert(ric_ui_two_bank_step(1, 2) == 1);
    assert(ric_ui_two_bank_step(0, INT32_MIN) == 0);
    assert(ric_ui_two_bank_step(0, INT32_MAX) == 1);
    for (uint8_t bank = 0; bank < 2; ++bank)
        for (uint8_t knob = 0; knob < 4; ++knob)
            assert(ric_ui_drum_lane(bank, knob) == bank * 4 + knob);
    assert(ric_ui_drum_lane(2, 0) == 8);
    assert(ric_ui_drum_lane(0, 4) == 8);
    assert(strcmp(ric_ui_chord_name(0), "OCT") == 0);
    assert(strcmp(ric_ui_chord_name(6), "MIN11") == 0);
    assert(strcmp(ric_ui_chord_name(10), "MAJ") == 0);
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
