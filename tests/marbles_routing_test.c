/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdint.h>
#include "../firmware/src/marbles_routing.h"
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\\n",__LINE__,#x); ++fails; } } while (0)
static void test_defaults_and_validation(void) {
 marbles_routing_t r; marbles_routing_init(&r);
 CHECK(r.lane[MARBLES_LANE_X1].destination==MARBLES_ROUTE_FREQUENCY);
 CHECK(r.lane[MARBLES_LANE_X2].destination==MARBLES_ROUTE_PITCH_OFFSET);
 CHECK(r.lane[MARBLES_LANE_X3].destination==MARBLES_ROUTE_STRUCTURE);
 CHECK(r.lane[MARBLES_LANE_Y].destination==MARBLES_ROUTE_BRIGHTNESS);
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T1)==MARBLES_ROUTE_STRUM);
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T2)==MARBLES_ROUTE_STRUM);
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T3)==MARBLES_ROUTE_CLOCK);
 CHECK(!marbles_routing_set_lane(&r,4, MARBLES_ROUTE_OFF,0,0));
 CHECK(!marbles_routing_set_lane(&r,0, MARBLES_ROUTE_DEST_COUNT,0,0));
 CHECK(!marbles_routing_set_lane(&r,0, MARBLES_ROUTE_OFF,0,MARBLES_POLARITY_COUNT));
 CHECK(!marbles_routing_set_trigger(&r,2,MARBLES_ROUTE_STRUM));
 CHECK(!marbles_routing_set_trigger(&r,0,MARBLES_ROUTE_BRIGHTNESS));
}
static void test_polarities_and_amount(void) {
 marbles_routing_t r; int16_t v; marbles_routing_init(&r);
 CHECK(marbles_routing_set_lane(&r,0,MARBLES_ROUTE_FREQUENCY,32767,MARBLES_POLARITY_BIPOLAR));
 v=marbles_routing_modulation(&r.lane[0],12000); CHECK(v==12000);
 v=marbles_routing_modulation(&r.lane[0],-12000); CHECK(v==-12000);
 CHECK(marbles_routing_set_lane(&r,0,MARBLES_ROUTE_FREQUENCY,32767,MARBLES_POLARITY_POSITIVE));
 CHECK(marbles_routing_modulation(&r.lane[0],-12000)==0);
 CHECK(marbles_routing_modulation(&r.lane[0],12000)==12000);
 CHECK(marbles_routing_set_lane(&r,0,MARBLES_ROUTE_FREQUENCY,32767,MARBLES_POLARITY_NEGATIVE));
 CHECK(marbles_routing_modulation(&r.lane[0],12000)==0);
 CHECK(marbles_routing_modulation(&r.lane[0],-12000)==-12000);
 CHECK(marbles_routing_set_lane(&r,0,MARBLES_ROUTE_OFF,32767,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_routing_modulation(&r.lane[0],32767)==0);
 CHECK(marbles_routing_set_lane(&r,0,MARBLES_ROUTE_FREQUENCY,65535,MARBLES_POLARITY_BIPOLAR));
 CHECK(r.lane[0].amount==32767);
}
static void test_base_preservation_and_clamping(void) {
 marbles_routing_t r; marbles_routing_init(&r);
 CHECK(marbles_routing_set_lane(&r,0,MARBLES_ROUTE_FREQUENCY,16384,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_routing_apply(&r.lane[0],0,12000)==12000);
 CHECK(marbles_routing_apply(&r.lane[0],32767,12000)>12000);
 CHECK(marbles_routing_apply(&r.lane[0],32767,32767)==32767);
 CHECK(marbles_routing_apply(&r.lane[0],-32768,-32768)==-32768);
 CHECK(marbles_routing_set_lane(&r,0,MARBLES_ROUTE_OFF,32767,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_routing_apply(&r.lane[0],32767,2345)==2345);
}
static void test_trigger_routing(void) {
 marbles_routing_t r; marbles_routing_init(&r);
 CHECK(marbles_routing_set_trigger(&r,0,MARBLES_ROUTE_OFF));
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T1)==MARBLES_ROUTE_OFF);
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T3)==MARBLES_ROUTE_CLOCK);
 CHECK(marbles_routing_set_trigger(&r,1,MARBLES_ROUTE_STRUM));
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T2)==MARBLES_ROUTE_STRUM);
}
int main(void){test_defaults_and_validation();test_polarities_and_amount();test_base_preservation_and_clamping();test_trigger_routing();if(fails)return 1;puts("Marbles routing: all tests passed");return 0;}
