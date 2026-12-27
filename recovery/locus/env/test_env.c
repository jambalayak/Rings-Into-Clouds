#include "env.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    rs_env_t e;
    rs_env_config_t c={4,2,32768,4,RS_ENV_GATED};
    rs_env_reset(&e);
    assert(rs_env_tick(&e,&c,0,0)==0);
    uint16_t prev=0;
    for(int i=0;i<4;i++){uint16_t v=rs_env_tick(&e,&c,1,0);assert(v>prev);prev=v;}
    assert(prev==65535);
    assert(rs_env_tick(&e,&c,1,0)<65535);
    assert(rs_env_tick(&e,&c,1,0)==32768);
    for(int i=0;i<40;i++)assert(rs_env_tick(&e,&c,1,0)==32768);
    assert(rs_env_tick(&e,&c,0,0)==24576);
    assert(rs_env_tick(&e,&c,0,0)==16384);
    /* Retrigger from current, not zero: remaining attack rises smoothly. */
    assert(rs_env_tick(&e,&c,1,1)>16384);
    for(int i=0;i<3;i++)rs_env_tick(&e,&c,1,0);
    assert(e.value==65535);
    for(int i=0;i<4;i++)rs_env_tick(&e,&c,0,0);
    assert(e.value==0);
    assert(rs_env_tick(&e,&c,0,0)==0);
    c.mode=RS_ENV_ONE_SHOT;
    rs_env_reset(&e);
    for(int i=0;i<10;i++)rs_env_tick(&e,&c,0,i==0);
    assert(e.value==0);
    assert(rs_env_tick(&e,&c,0,0)==0&&e.stage==RS_ENV_IDLE);
    c.mode=RS_ENV_LOOP;rs_env_reset(&e);
    for(int j=0;j<100;j++){
        for(int i=0;i<4;i++)rs_env_tick(&e,&c,0,j==0&&i==0);
        assert(e.value==65535);
        for(int i=0;i<2;i++)rs_env_tick(&e,&c,0,0);
        assert(e.value==32768);
        for(int i=0;i<4;i++)rs_env_tick(&e,&c,0,0);
        assert(e.value==0);
    }
    /* No busy loop with all zero times; no over/underflow for max duration. */
    c.attack=c.decay=c.release=0;
    rs_env_reset(&e);
    for(int i=0;i<1000;i++)assert(rs_env_tick(&e,&c,0,i==0)==0);
    assert(e.stage==RS_ENV_IDLE);
    c.attack=65535;c.decay=0;c.release=65535;c.sustain=65535;c.mode=RS_ENV_ONE_SHOT;
    rs_env_reset(&e);
    for(unsigned i=0;i<65535;i++)assert(rs_env_tick(&e,&c,0,i==0)==i+1);
    for(unsigned i=0;i<65535;i++)assert(rs_env_tick(&e,&c,0,0)==65534-i);
    assert(rs_env_tick(&e,&c,0,0)==0);
    printf("PASS deterministic shared ENV gated, release, current-level retrigger, one-shot, 100 loops, zero times and max duration; state %zu bytes\n",sizeof(e));
}
