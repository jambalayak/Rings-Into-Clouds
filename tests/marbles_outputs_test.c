/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdlib.h>
#include "../firmware/src/marbles_outputs.h"
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\\n", __LINE__, #x); ++fails; } } while (0)
static void test_determinism(void) {
 marbles_outputs_t a,b; uint32_t i; marbles_outputs_init(&a,1234u); marbles_outputs_init(&b,1234u);
 for(i=0;i<64u;i++){marbles_outputs_tick(&a);marbles_outputs_tick(&b);
 CHECK(a.x[0]==b.x[0]&&a.x[1]==b.x[1]&&a.x[2]==b.x[2]); CHECK(a.y==b.y);
 CHECK(a.t[0]==b.t[0]&&a.t[1]==b.t[1]&&a.t[2]==1u);}
 CHECK(a.rng[0]!=a.rng[1]&&a.rng[1]!=a.rng[2]); CHECK(a.rng[3]!=a.rng[4]&&a.rng[4]!=a.rng[5]);
}
static void test_trigger_extremes(void) {
 marbles_outputs_t m; uint32_t i; marbles_outputs_init(&m,9u); m.t_probability[0]=0u; m.t_probability[1]=65535u;
 for(i=0;i<1000u;i++){marbles_outputs_tick(&m);CHECK(m.t[0]==0u);CHECK(m.t[1]==1u);CHECK(m.t[2]==1u);}
 CHECK(marbles_outputs_coin(0xFFFF0000u, 0u)==0u);
 CHECK(marbles_outputs_coin(0xFFFF0000u, 65535u)==1u);
}
static void test_spread_bias_and_y_slew(void) {
 marbles_outputs_t m; uint32_t i; int32_t before, delta, limit;
 marbles_outputs_init(&m,42u); m.spread=0u; m.bias=49152u; m.y_slew=4096u;
 for(i=0;i<1000u;i++){
   before=m.y; marbles_outputs_tick(&m);
   CHECK(m.x[0]==16384&&m.x[1]==16384&&m.x[2]==16384);
   delta=(int32_t)m.y_target-before;
   limit=(int32_t)(((uint32_t)(delta<0?-delta:delta)*4096u)/65535u);
   if(delta<0) limit=-limit;
   if(!limit&&delta) limit=delta>0?1:-1;
   CHECK((int32_t)m.y-before==limit);
   CHECK(abs((int)m.y-(int)before)<=abs((int)m.y_target-(int)before));
   CHECK(m.t[0]<=1u&&m.t[1]<=1u&&m.t[2]==1u);
 }
}
static void test_full_range_slew(void) {
 marbles_outputs_t m; uint32_t seed;
 for(seed=1u;seed<=512u;seed++){
   marbles_outputs_init(&m,seed);
   m.y=(int16_t)-32768;
   m.y_slew=65535u;
   marbles_outputs_tick(&m);
   CHECK(m.y==m.y_target);
 }
}
static void test_null(void){marbles_outputs_init(NULL,1u);marbles_outputs_tick(NULL);}
int main(void){test_determinism();test_trigger_extremes();test_spread_bias_and_y_slew();test_full_range_slew();test_null();if(fails)return 1;puts("Marbles independent outputs: all tests passed");return 0;}
