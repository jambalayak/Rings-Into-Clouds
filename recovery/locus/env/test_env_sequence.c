/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdio.h>
#include "locus.h"
extern uint32_t lseq_tick(int32_t*,uint8_t*);
volatile uint8_t le_mod_orbiter_active;
static int32_t note;static uint8_t drum;
static uint32_t tick(void){return lseq_tick(&note,&drum);}
static uint32_t standard(void){return le_env_transport_snapshot(1);}
static uint32_t orbiter(void){return le_env_transport_snapshot(2);}
int main(void){
    ls_init();
    ls_param[LS_BPM]=120;ls_param[LS_SWING]=0;
    orb_param[OP_DENSITY]=1000;orb_param[OP_RATE]=200;orb_param[OP_JITTER]=0;
    le_mod_orbiter_active=1; /* no sound route to Orbiter */
    ls_param[LS_PLAY]=1;
    assert(tick()&LE_EV_STRUM);
    assert(standard()==3&&orbiter()==3&&orb_view.t1&&orb_view.t3);
    unsigned elapsed=0;
    while(orbiter()&1){assert(++elapsed<1000);tick();}
    /* Rate setting ~1x, base 6000 samples -> about 125 ticks, half ~63. */
    assert(elapsed>=60&&elapsed<=65);
    while(ls_view.step==0){assert(standard()&1);tick();}
    assert(!(standard()&1)&&standard()==2);
    ls_param[LS_PLAY]=0;tick();assert(!(orbiter()&1)&&!(standard()&1));
    orb_param[OP_DENSITY]=0;
    ls_param[LS_PLAY]=1;unsigned clock=orb_view.t2,gen=orbiter()>>1;
    for(unsigned i=0;i<1000;i++){tick();assert(!(orbiter()&1)&&(orbiter()>>1)==gen);}
    assert(orb_view.t2>clock); /* T2 alone never raises ENV */
    ls_param[LS_PLAY]=0;tick();
    ls_clock_mode=1;tick();orb_param[OP_DENSITY]=1000;
    ls_midi_realtime(0xfa);tick();ls_midi_realtime(0xf8);tick();
    assert((standard()&1)&&(orbiter()&1));gen=orbiter()>>1;
    for(unsigned i=0;i<100;i++){tick();assert((orbiter()&1)&&(orbiter()>>1)==gen);}
    unsigned pulses=0;
    while(orbiter()&1){assert(++pulses<6);ls_midi_realtime(0xf8);tick();}
    assert(pulses==3||pulses==4);
    assert(standard()&1);
    ls_midi_realtime(0xfc);tick();assert(!(standard()&1)&&!(orbiter()&1));
    puts("PASS production Standard/Orbiter independent source gates, 50% clock interval, T2 isolation, MIDI stop");
}
