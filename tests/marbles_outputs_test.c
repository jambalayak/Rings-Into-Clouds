/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include "../firmware/src/marbles_outputs.h"
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
static void test_determinism(void) {
 marbles_outputs_t a,b; uint32_t i; marbles_outputs_init(&a,1234u); marbles_outputs_init(&b,1234u);
 for(i=0;i<64u;i++){marbles_outputs_tick(&a);marbles_outputs_tick(&b);
 CHECK(a.x[0]==b.x[0]&&a.x[1]==b.x[1]&&a.x[2]==b.x[2]); CHECK(a.y==b.y);
 CHECK(a.t[0]==b.t[0]&&a.t[1]==b.t[1]&&a.t[2]==1u);}
 CHECK(a.rng[0]!=a.rng[1]&&a.rng[1]!=a.rng[2]); CHECK(a.rng[3]!=a.rng[4]&&a.rng[4]!=a.rng[5]);
}
static void test_trigger_extremes(void) {
 marbles_outputs_t m; uint32_t i; marbles_outputs_init(&m,9u); m.t_probability[0]=0u; m.t_probability[1]=65535u;
 for(i=0;i<100u;i++){marbles_outputs_tick(&m);CHECK(m.t[0]==0u);CHECK(m.t[1]==1u);CHECK(m.t[2]==1u);}
}
static void test_ranges_and_slew(void) {
 marbles_outputs_t m; uint32_t i; marbles_outputs_init(&m,42u); m.spread=65535u;m.bias=32768u;m.y_slew=4096u;
 for(i=0;i<1000u;i++){marbles_outputs_tick(&m);CHECK(m.t[0]<=1u&&m.t[1]<=1u&&m.t[2]==1u);
 CHECK(m.x[0]>=-32768&&m.x[1]>=-32768&&m.x[2]>=-32768);CHECK(m.y>=-32768);}
}
static void test_null(void){marbles_outputs_init(NULL,1u);marbles_outputs_tick(NULL);}
int main(void){test_determinism();test_trigger_extremes();test_ranges_and_slew();test_null();if(fails)return 1;puts("Marbles independent outputs: all tests passed");return 0;}
