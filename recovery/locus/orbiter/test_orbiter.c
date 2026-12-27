#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "orbiter.h"
int main(void){
    rs_orbiter_t a,b; marbles_control_t c; rs_orbiter_reset(&a);rs_orbiter_reset(&b);
    marbles_control_init(&c); c.value[MARBLES_CLOCK_RATE]=13107;
    c.value[MARBLES_RANDOM_T]=65535;
    unsigned ticks=0, gates=0;
    for(unsigned i=0;i<10000;i++){
        rs_orbiter_event_t x=rs_orbiter_tick(&a,&c,6000,1);
        rs_orbiter_event_t y=rs_orbiter_tick(&b,&c,6000,1);
        assert(!memcmp(&x,&y,sizeof(x)));
        if(x.t2){ticks++;assert(x.t1&&x.t3);assert(rs_orbiter_pitch(&x)>=48&&rs_orbiter_pitch(&x)<=72);gates++;}
        else assert(!x.t1&&!x.t3);
        assert(rs_drum_source(RS_DRUM_STANDARD,0x55,&x)==0x55);
        assert(rs_drum_source(RS_DRUM_ORBITER,0x55,&x)==rs_orbiter_drum_mask(&x));
        assert(rs_drum_source(RS_DRUM_OFF,0xff,&x)==0);
    }
    assert(ticks==80&&gates==80);
    rs_orbiter_event_t clock={{60,60,60,60},0,1,0};
    assert(!rs_orbiter_drum_mask(&clock));
    for(unsigned i=0;i<1000;i++)assert(!rs_orbiter_tick(&a,&c,6000,0).t2);
    c.value[MARBLES_RANDOM_T]=0;
    assert(rs_orbiter_tick(&a,&c,6000,1).t2);
    for(unsigned i=0;i<10000;i++){rs_orbiter_event_t x=rs_orbiter_tick(&a,&c,6000,1);assert(!x.t1&&!x.t3);}
    printf("PASS 80 exact quarter-subdivision pulses, deterministic X/T, exclusive drums, T2 clock only, stop/restart\n");
}
