/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdint.h>
#include "../firmware/src/marbles_rings_adapter.h"
static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); ++failures; } } while (0)
static void test_defaults_and_base_preservation(void) {
 marbles_routing_t r; marbles_rings_params_t base, out;
 marbles_routing_init(&r);
 base.performance.note=60.0f; base.performance.tonic=0.0f; base.performance.fm=0.0f;
 base.patch.structure=0.4f; base.patch.brightness=0.5f;
 base.patch.damping=0.6f; base.patch.position=0.7f;
 CHECK(marbles_rings_apply(&r,&base,0,0,0,0,24,0,0,&out));
 CHECK(out.performance.note==60.0f);
 CHECK(out.performance.tonic==base.performance.tonic);
 CHECK(out.performance.fm==base.performance.fm);
 CHECK(out.patch.structure==base.patch.structure);
 CHECK(out.patch.brightness==base.patch.brightness);
 CHECK(out.patch.damping==base.patch.damping);
 CHECK(out.patch.position==base.patch.position);
}
static void test_pitch_and_quantisation(void) {
 marbles_routing_t r; marbles_rings_params_t b,o;
 marbles_routing_init(&r);
 b.performance.note=60; b.performance.tonic=0; b.performance.fm=0;
 b.patch.structure=.5f; b.patch.brightness=.5f; b.patch.damping=.5f; b.patch.position=.5f;
 CHECK(marbles_rings_apply(&r,&b,32767,32767,0,0,24,0,0,&o));
 CHECK(o.performance.note>77.9f && o.performance.note<78.1f);
 CHECK(marbles_rings_apply(&r,&b,0,0,0,0,24,0,
   (1u<<0)|(1u<<2)|(1u<<4)|(1u<<5)|(1u<<7)|(1u<<9)|(1u<<11),&o));
 CHECK(o.performance.note==60.0f);
}
static void test_patch_destinations_and_clamps(void) {
 marbles_routing_t r; marbles_rings_params_t b,o;
 marbles_routing_init(&r);
 b.performance.note=60; b.performance.tonic=0; b.performance.fm=0;
 b.patch.structure=.5f; b.patch.brightness=.5f; b.patch.damping=.5f; b.patch.position=.5f;
 CHECK(marbles_rings_apply(&r,&b,0,0,32767,32767,24,0,0,&o));
 CHECK(o.patch.structure>.99f && o.patch.brightness>.99f);
 CHECK(o.patch.damping==.5f && o.patch.position==.5f);
 /* All four lanes may be assigned to pitch, not just the default X1/X2. */
 CHECK(marbles_routing_set_lane(&r,MARBLES_LANE_X3,MARBLES_ROUTE_PITCH,32767,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_routing_set_lane(&r,MARBLES_LANE_Y,MARBLES_ROUTE_PITCH,32767,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_rings_apply(&r,&b,0,0,32767,32767,12,0,0,&o));
 CHECK(o.performance.note>71.9f && o.performance.note<72.1f);
 /* A no-op route must preserve fractional base pitch exactly. */
 b.performance.note=60.12345f;
 marbles_routing_init(&r);
 CHECK(marbles_rings_apply(&r,&b,0,0,0,0,24,0,0,&o));
 CHECK(o.performance.note==b.performance.note);
 CHECK(marbles_routing_set_lane(&r,MARBLES_LANE_Y,MARBLES_ROUTE_DAMPING,32767,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_rings_apply(&r,&b,0,0,0,32767,24,0,0,&o));
 CHECK(o.patch.damping>.99f && o.patch.brightness==.5f);
 /* Two independent lanes assigned to one Patch field must sum. */
 CHECK(marbles_routing_set_lane(&r,MARBLES_LANE_X1,MARBLES_ROUTE_POSITION,32767,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_routing_set_lane(&r,MARBLES_LANE_X2,MARBLES_ROUTE_POSITION,32767,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_rings_apply(&r,&b,32767,32767,0,0,24,0,0,&o));
 CHECK(o.patch.position==1.0f);
 /* Disabling both routes restores the untouched base value immediately. */
 CHECK(marbles_routing_set_lane(&r,MARBLES_LANE_X1,MARBLES_ROUTE_OFF,0,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_routing_set_lane(&r,MARBLES_LANE_X2,MARBLES_ROUTE_OFF,0,MARBLES_POLARITY_BIPOLAR));
 CHECK(marbles_rings_apply(&r,&b,32767,32767,0,0,24,0,0,&o));
 CHECK(o.patch.position==b.patch.position);
}
static void test_trigger_sample_offsets(void) {
 marbles_routing_t r; marbles_strum_event_t e[2]; uint8_t n;
 marbles_routing_init(&r);
 n=marbles_rings_collect_strums(&r,1,11,1,29,64,e,2);
 CHECK(n==2); CHECK(e[0].sample_offset==11); CHECK(e[1].sample_offset==29);
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T1)==MARBLES_ROUTE_STRUM);
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T2)==MARBLES_ROUTE_CLOCK);
 CHECK(marbles_routing_trigger_destination(&r,MARBLES_TRIGGER_T3)==MARBLES_ROUTE_STRUM);
 CHECK(!marbles_routing_set_trigger(&r,MARBLES_TRIGGER_T2,MARBLES_ROUTE_STRUM));
 CHECK(e[0].source_mask==MARBLES_TRIGGER_MASK_T1);
 CHECK(e[1].source_mask==MARBLES_TRIGGER_MASK_T3);
}
int main(void) {
 test_defaults_and_base_preservation(); test_pitch_and_quantisation();
 test_patch_destinations_and_clamps(); test_trigger_sample_offsets();
 if(failures) return 1;
 puts("Marbles-Rings adapter tests: all passed"); return 0;
}
