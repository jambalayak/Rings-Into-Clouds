#include <assert.h>
#include <stdio.h>
#include "locus.h"
extern uint32_t lseq_tick(int32_t*,uint8_t*);
static int32_t note;static uint8_t drum;
static uint32_t tick(void){return lseq_tick(&note,&drum);}
int main(void){
    ls_init();ls_clock_mode=1;tick();orb_param[OP_DRUM]=1;
    ls_midi_realtime(0xfa);assert(!tick());assert(ls_param[LS_PLAY]);
    unsigned steps=ls_view.steps;
    for(int i=0;i<24;i++){
        ls_midi_realtime(0xf8);uint32_t f=tick();
        if(i==0){assert(f&LE_EV_STRUM);assert(note==48);assert(drum);}
        if(i%6!=0)assert(!(f&LE_EV_STRUM)&&!drum);
        for(int j=0;j<19;j++)assert(!tick()&&!drum);
    }
    assert(ls_view.steps==steps+4);
    ls_midi_realtime(0xfc);assert(!tick());assert(!ls_param[LS_PLAY]);
    for(int i=0;i<24;i++){ls_midi_realtime(0xf8);assert(!tick());}
    assert(ls_view.steps==steps+4);
    ls_midi_realtime(0xfb);assert(!tick());ls_midi_realtime(0xf8);tick();
    assert(ls_view.step==4&&ls_view.steps==steps+5);
    ls_midi_realtime(0xfa);assert(!tick());ls_midi_realtime(0xf8);assert(tick()&LE_EV_STRUM);assert(ls_view.step==0);
    orb_param[OP_STRUM]=1;orb_param[OP_PITCH]=1;orb_param[OP_DRUM]=2;orb_param[OP_DENSITY]=1000;
    ls_midi_realtime(0xfa);tick();unsigned clock=orb_view.t2;
    for(int i=0;i<60;i++){ls_midi_realtime(0xf8);tick();tick();}
    assert(orb_view.t2>clock);
    clock=orb_view.t2;for(int i=0;i<1000;i++)assert(!tick()&&!drum);assert(orb_view.t2==clock);
    assert(!ls_clock_dropped);
    printf("PASS MIDI 24 PPQN, 6 pulses/step, start/stop/continue, external Orbiter and no free-run\n");
}
