/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdint.h>
#include "../firmware/src/marbles_routing.h"
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\\n",__LINE__,#x); ++fails; } } while (0)

static void test_defaults_and_validation(void)
{
    marbles_routing_t r;
    marbles_routing_init(&r);
    CHECK(r.lane[MARBLES_LANE_X1].destination == MARBLES_ROUTE_PITCH);
    CHECK(r.lane[MARBLES_LANE_X2].destination == MARBLES_ROUTE_PITCH);
    CHECK(r.lane[MARBLES_LANE_X3].destination == MARBLES_ROUTE_STRUCTURE);
    CHECK(r.lane[MARBLES_LANE_Y].destination == MARBLES_ROUTE_BRIGHTNESS);
    CHECK(marbles_routing_trigger_destination(&r, MARBLES_TRIGGER_T1) == MARBLES_ROUTE_STRUM);
    CHECK(marbles_routing_trigger_destination(&r, MARBLES_TRIGGER_T2) == MARBLES_ROUTE_CLOCK);
    CHECK(marbles_routing_trigger_destination(&r, MARBLES_TRIGGER_T3) == MARBLES_ROUTE_STRUM);
    CHECK(!marbles_routing_set_lane(&r, 4u, MARBLES_ROUTE_OFF, 0u, 0u));
    CHECK(!marbles_routing_set_lane(&r, 0u, MARBLES_ROUTE_DEST_COUNT, 0u, 0u));
    CHECK(!marbles_routing_set_lane(&r, 0u, MARBLES_ROUTE_OFF, 0u, MARBLES_POLARITY_COUNT));
    CHECK(!marbles_routing_set_trigger(&r, MARBLES_TRIGGER_T2, MARBLES_ROUTE_STRUM));
    CHECK(!marbles_routing_set_trigger(&r, MARBLES_TRIGGER_T1, MARBLES_ROUTE_BRIGHTNESS));
}

static void test_polarities_and_amount(void)
{
    marbles_routing_t r;
    marbles_routing_init(&r);
    CHECK(marbles_routing_set_lane(&r, 0u, MARBLES_ROUTE_PITCH, 32767u, MARBLES_POLARITY_BIPOLAR));
    CHECK(marbles_routing_modulation(&r.lane[0], 12000) == 12000);
    CHECK(marbles_routing_modulation(&r.lane[0], -12000) == -12000);
    CHECK(marbles_routing_set_lane(&r, 0u, MARBLES_ROUTE_PITCH, 32767u, MARBLES_POLARITY_POSITIVE));
    CHECK(marbles_routing_modulation(&r.lane[0], -12000) == 0);
    CHECK(marbles_routing_modulation(&r.lane[0], 12000) == 12000);
    CHECK(marbles_routing_set_lane(&r, 0u, MARBLES_ROUTE_PITCH, 32767u, MARBLES_POLARITY_NEGATIVE));
    CHECK(marbles_routing_modulation(&r.lane[0], 12000) == 0);
    CHECK(marbles_routing_modulation(&r.lane[0], -12000) == -12000);
    CHECK(marbles_routing_set_lane(&r, 0u, MARBLES_ROUTE_OFF, 32767u, MARBLES_POLARITY_BIPOLAR));
    CHECK(marbles_routing_modulation(&r.lane[0], 32767) == 0);
    CHECK(marbles_routing_set_lane(&r, 0u, MARBLES_ROUTE_PITCH, 65535u, MARBLES_POLARITY_BIPOLAR));
    CHECK(r.lane[0].amount == 32767u);
}

static void test_pitch_sum_and_base(void)
{
    marbles_routing_t r;
    marbles_routing_init(&r);
    CHECK(marbles_routing_pitch_modulation(&r, 12000, 12000) == 9000);
    CHECK(marbles_routing_pitch_modulation(&r, 32767, 32767) == 24576);
    CHECK(marbles_routing_clamp_q15(32767 + 1000) == 32767);
    CHECK(marbles_routing_clamp_q15(-32768 - 1000) == -32768);
    CHECK(marbles_routing_pitch_offset_q8(&r, 32767, 32767, 24u) == 4608);
    CHECK(marbles_routing_pitch_offset_q8(&r, -32768, -32768, 24u) == -4608);
    CHECK(marbles_routing_pitch_offset_q8(&r, 32767, 32767, 99u) == 9216);
    CHECK(marbles_routing_set_lane(&r, 1u, MARBLES_ROUTE_OFF, 8192u, MARBLES_POLARITY_BIPOLAR));
    CHECK(marbles_routing_pitch_modulation(&r, 12000, 12000) == 6000);
    CHECK(marbles_routing_apply(&r.lane[0], 0, 12000) == 12000);
}

static void test_quantisation(void)
{
    const uint16_t major = (1u<<0)|(1u<<2)|(1u<<4)|(1u<<5)|(1u<<7)|(1u<<9)|(1u<<11);
    CHECK(marbles_routing_quantize_pitch_q8(3*256+100, 0u, major) == 4*256);
    CHECK(marbles_routing_quantize_pitch_q8(4*256+200, 0u, major) == 5*256);
    CHECK(marbles_routing_quantize_pitch_q8(0, 2u, major) == -1*256);
    CHECK(marbles_routing_quantize_pitch_q8(1234, 0u, 0u) == 1234);
}

static void test_overlapping_strum_events(void)
{
    marbles_routing_t r;
    marbles_strum_event_t e[2];
    uint8_t n;
    marbles_routing_init(&r);
    n = marbles_routing_collect_strums(&r, 1u, 12u, 1u, 12u, 64u, e, 2u);
    CHECK(n == 2u);
    CHECK(e[0].sample_offset == 12u && e[0].source_mask == MARBLES_TRIGGER_MASK_T1);
    CHECK(e[1].sample_offset == 12u && e[1].source_mask == MARBLES_TRIGGER_MASK_T3);
    n = marbles_routing_collect_strums(&r, 1u, 30u, 1u, 8u, 64u, e, 2u);
    CHECK(n == 2u);
    CHECK(e[0].sample_offset == 8u && e[0].source_mask == MARBLES_TRIGGER_MASK_T3);
    CHECK(e[1].sample_offset == 30u && e[1].source_mask == MARBLES_TRIGGER_MASK_T1);
    CHECK(marbles_routing_set_trigger(&r, MARBLES_TRIGGER_T1, MARBLES_ROUTE_OFF));
    n = marbles_routing_collect_strums(&r, 1u, 4u, 1u, 5u, 64u, e, 2u);
    CHECK(n == 1u && e[0].source_mask == MARBLES_TRIGGER_MASK_T3);
}

static void test_trigger_routing(void)
{
    marbles_routing_t r;
    marbles_routing_init(&r);
    CHECK(marbles_routing_set_trigger(&r, MARBLES_TRIGGER_T1, MARBLES_ROUTE_OFF));
    CHECK(marbles_routing_trigger_destination(&r, MARBLES_TRIGGER_T1) == MARBLES_ROUTE_OFF);
    CHECK(marbles_routing_trigger_destination(&r, MARBLES_TRIGGER_T2) == MARBLES_ROUTE_CLOCK);
    CHECK(marbles_routing_trigger_destination(&r, MARBLES_TRIGGER_T3) == MARBLES_ROUTE_STRUM);
    CHECK(marbles_routing_set_trigger(&r, MARBLES_TRIGGER_T3, MARBLES_ROUTE_OFF));
    CHECK(marbles_routing_trigger_destination(&r, MARBLES_TRIGGER_T3) == MARBLES_ROUTE_OFF);
    CHECK(!marbles_routing_set_trigger(&r, MARBLES_TRIGGER_T2, MARBLES_ROUTE_STRUM));
    CHECK(marbles_routing_trigger_destination(&r, MARBLES_TRIGGER_T2) == MARBLES_ROUTE_CLOCK);
}

int main(void)
{
    test_defaults_and_validation();
    test_polarities_and_amount();
    test_pitch_sum_and_base();
    test_quantisation();
    test_overlapping_strum_events();
    test_trigger_routing();
    if (fails) return 1;
    puts("Marbles routing contract: all tests passed");
    return 0;
}
