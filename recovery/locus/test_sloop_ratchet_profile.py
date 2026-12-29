#!/usr/bin/env python3
"""Sanitized production transport tests for independent Stage 10N ratchets."""
import os,sys,subprocess,tempfile
from pathlib import Path
import sloop_ratchet_profile as rat

C=r'''
#include <assert.h>
#include <stdio.h>
#include "locus.h"
extern uint32_t lseq_tick(int32_t*,uint8_t*);
/* DSP publishes this flag; the transport-only harness starts with modulation off. */
volatile uint8_t le_mod_orbiter_active;
static int32_t note;
static unsigned accented;
static uint8_t drum;
static uint32_t tick(void){drum=0;return lseq_tick(&note,&drum);}
static void config(unsigned mn,unsigned dn){
    ls_param[LS_PLAY]=0;tick();
    ls_param[LS_BPM]=120;ls_param[LS_PATTERN]=0;
    ls_pat[0].length=2;
    ls_pat[0].step[0].note=60;
    ls_pat[0].step[0].flags=LS_ON|LS_ACCENT|((mn-1)<<LS_MELODY_RAT_SHIFT)|((dn-1)<<LS_DRUM_RAT_SHIFT);
    if(accented)ls_pat[0].step[0].flags|=LS_DRUM_ACCENT;
    ls_pat[0].step[1].flags=0;ls_drums[0][0]=5;ls_drums[0][1]=0;
    orb_param[OP_STRUM]=0;orb_param[OP_PITCH]=0;orb_param[OP_DRUM]=1;
}
static void count(uint32_t f,unsigned* m,unsigned* d){
    if(f&LE_EV_STRUM){assert(note==60);assert(f&LE_EV_ACCENT);++*m;}
    if(drum){assert(drum==5);assert(!!(f&LE_EV_DRUM_ACCENT)==accented);++*d;}
    else assert(!(f&LE_EV_DRUM_ACCENT));
}
static void internal(unsigned mn,unsigned dn,int swing){
    config(mn,dn);ls_param[LS_SWING]=swing;ls_param[LS_PLAY]=1;
    unsigned m=0,d=0;
    unsigned steps=ls_view.steps;
    for(unsigned i=0;i<2000;i++){
        uint32_t f=tick();
        if(ls_view.steps==steps+2)break;
        count(f,&m,&d);
    }
    assert(ls_view.steps==steps+2);
    assert(m==mn&&d==dn);
    ls_param[LS_PLAY]=0;
    for(int i=0;i<200;i++)assert(!tick()&&!drum);
}
static void external(unsigned mn,unsigned dn){
    config(mn,dn);ls_midi_realtime(0xfa);assert(!tick());
    unsigned m=0,d=0,steps=ls_view.steps;
    for(unsigned i=0;i<6;i++){
        ls_midi_realtime(0xf8);count(tick(),&m,&d);
        for(unsigned j=0;j<20;j++)assert(!tick()&&!drum);
    }
    assert(ls_view.steps==steps+1&&m==mn&&d==dn);
    ls_midi_realtime(0xfc);assert(!tick()&&!drum);
    for(unsigned i=0;i<12;i++){ls_midi_realtime(0xf8);assert(!tick()&&!drum);}
}
int main(void){
    ls_init();
    for(accented=0;accented<2;accented++)for(unsigned m=1;m<=4;m++)for(unsigned d=1;d<=4;d++){
        internal(m,d,0);internal(m,d,700);
    }
    ls_clock_mode=1;ls_transport_reset++;tick();
    for(accented=0;accented<2;accented++)for(unsigned m=1;m<=4;m++)for(unsigned d=1;d<=4;d++)external(m,d);
    puts("PASS 96 independent ratchet/accent combinations: internal straight/swing and external 24 PPQN; stop and no free-run");
}
'''
if __name__=="__main__":
    root=Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp)
        (p/"fw.h").write_text('#define FW_FS_HZ 48000\n#define FW_POOL\n#define RING_PUBLISH() __asm__ volatile("" ::: "memory")\n')
        (p/"test.c").write_text(C)
        subprocess.run([os.environ.get("CC","cc"),"-O2","-g","-fsanitize=address,undefined","-fno-sanitize-recover=all","-I"+tmp,"-I"+str((root/rat.SEQ).parent),str(root/rat.SEQ),str(p/"test.c"),"-o",str(p/"test")],check=True)
        subprocess.run([str(p/"test")],check=True)
