#include <assert.h>
#include <stdio.h>
#include "locus.h"
extern uint32_t lseq_tick(int32_t*,uint8_t*);
int main(void){
    int32_t note=0; uint8_t drum=0;
    ls_init();
    assert(!lseq_tick(&note,&drum)&&!drum);
    ls_param[LS_PLAY]=1;
    assert((lseq_tick(&note,&drum)&LE_EV_STRUM)&&note==48&&!drum);
    ls_param[LS_PLAY]=0;lseq_tick(&note,&drum);
    orb_param[OP_STRUM]=1;orb_param[OP_PITCH]=1;orb_param[OP_DENSITY]=0;
    orb_param[OP_DRUM]=1;ls_param[LS_PLAY]=1;
    unsigned hits=0,clock=0;
    for(int i=0;i<3000;i++){uint32_t f=lseq_tick(&note,&drum);assert(!(f&LE_EV_STRUM));if(drum)hits++;if(f&LE_EV_PITCH)clock++;}
    assert(hits>0&&clock>0&&orb_view.t1==0&&orb_view.t3==0);
    orb_param[OP_DRUM]=2;
    for(int i=0;i<3000;i++){assert(!(lseq_tick(&note,&drum)&LE_EV_STRUM));assert(!drum);}
    ls_param[LS_PLAY]=0;lseq_tick(&note,&drum);
    orb_param[OP_DENSITY]=1000;orb_param[OP_PITCH]=0;ls_param[LS_PLAY]=1;
    unsigned strums=0;hits=0;
    for(int i=0;i<3000;i++){uint32_t f=lseq_tick(&note,&drum);if(f&LE_EV_STRUM)strums++;if(drum)hits++;}
    assert(strums>hits&&hits>0);
    ls_param[LS_PLAY]=0;
    assert(!lseq_tick(&note,&drum)&&!drum);
    for(int i=0;i<100;i++)assert(!lseq_tick(&note,&drum)&&!drum);
    printf("PASS production sequencer: Standard note, independent pitch/strum, clock-only T2, exclusive drum sources, %u Orbiter strums, %u drum events, stop\n",strums,hits);
}
