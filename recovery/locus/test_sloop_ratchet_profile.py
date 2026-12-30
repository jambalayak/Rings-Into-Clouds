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
static uint32_t held[4];
int ls_arp_collect(uint32_t mask[4]){for(unsigned i=0;i<4;i++)mask[i]=held[i];return 1;}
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
static void routed(void){
    ls_param[LS_PLAY]=0;tick();
    ls_param[LS_PATTERN]=0;ls_param[LS_TRANSPOSE]=0;ls_param[LS_BPM]=120;
    ls_pat[0].length=1;ls_pat[0].step[0].flags=0;ls_drums[0][0]=0;
    orb_param[OP_RATE]=500;
    for(unsigned i=0;i<7;i++)rs_orb_set_dest(i,ORB_OFF);
    rs_orb_set_source(OP_STRUM,1);rs_orb_set_source(OP_PITCH,0);rs_orb_set_source(OP_DRUM,2);
    ls_param[LS_PLAY]=1;
    for(unsigned i=0;i<3000;i++){uint32_t f=tick();assert(!(f&(LE_EV_STRUM|LE_EV_GRAIN))&&!drum);}
    ls_param[LS_PLAY]=0;tick();
    rs_orb_set_dest(1,ORB_KICK+7);
    ls_param[LS_PLAY]=1;unsigned n=0;
    for(unsigned i=0;i<3000;i++){uint32_t f=tick();assert(!(f&LE_EV_STRUM));if(drum){assert(drum==128);++n;}}
    assert(n);
    ls_param[LS_PLAY]=0;tick();rs_orb_set_dest(1,ORB_SKY);
    rs_orb_set_source(OP_STRUM,0);rs_orb_set_source(OP_DRUM,0);
    ls_param[LS_PLAY]=1;n=0;
    for(unsigned i=0;i<3000;i++){uint32_t f=tick();assert(!(f&LE_EV_STRUM)&&!drum);if(f&LE_EV_GRAIN)++n;}
    assert(n); /* Direct Sky gate must clock even with Standard selected. */
    ls_param[LS_PLAY]=0;tick();rs_orb_set_dest(1,ORB_STRUM);rs_orb_set_dest(6,2);
    rs_orb_set_source(OP_STRUM,1);rs_orb_set_source(OP_PITCH,1);
    ls_param[LS_PLAY]=1;n=0;
    for(unsigned i=0;i<3000;i++){uint32_t f=tick();assert(!drum);if(f&LE_EV_STRUM){assert(note==60+((int)orb_view.x[3]-64)*12/64);++n;}}
    assert(n);
    ls_param[LS_PLAY]=0;tick();
    for(unsigned i=0;i<7;i++)rs_orb_set_dest(i,rs_orb_default_dest(i));
    puts("PASS production transport: T2 individual drum, direct Sky trigger, T2 strum and Y pitch");
}
/* Real lseq_tick / T2 event timing, not only the menu conversion. */
static void subdivisions(void){
    const unsigned anchors[]={0,33,67,133,200,333,467,733,1000};
    const unsigned units[]={48,32,24,16,12,8,6,4,3};
    assert(rs_orb_rate_index(200)==4);
    for(unsigned i=0;i<9;i++){
        assert(rs_orb_rate_index(anchors[i])==i);
        assert(rs_orb_rate_interval(anchors[i],120,0)==500u*units[i]);
        assert(rs_orb_rate_interval(anchors[i],120,1)==500u*units[i]);
        for(int d=-12;d<=12;d++){
            int target=(int)i+d;if(target<0)target=0;if(target>8)target=8;
            assert(rs_orb_rate_step(anchors[i],d)==anchors[target]);
        }
    }
    for(unsigned tempo=90;tempo<=150;tempo+=60)for(unsigned i=0;i<9;i++){
        ls_param[LS_PLAY]=0;tick();
        rs_orb_set_source(OP_STRUM,1);rs_orb_set_source(OP_DRUM,0);
        rs_orb_set_control(OP_RATE,anchors[i]);rs_orb_set_control(OP_JITTER,0);
        ls_param[LS_BPM]=tempo;ls_param[LS_PLAY]=1;
        unsigned prev=orb_view.t2,count=0,first=0,last=0;
        for(unsigned n=0;n<12000&&count<9;n++){
            tick();
            if(orb_view.t2!=prev){
                prev=orb_view.t2;
                if(!count)first=n;
                last=n;++count;
            }
        }
        assert(count==9);
        unsigned samples=(last-first)*48u,expect=8*(60000u*units[i]/tempo);
        assert(samples+96>=expect&&samples<=expect+96);
    }
    ls_param[LS_PLAY]=0;tick();
    ls_clock_mode=1;ls_transport_reset++;tick();
    for(unsigned i=0;i<9;i++){
        rs_orb_set_control(OP_RATE,anchors[i]);ls_midi_realtime(0xfa);tick();
        unsigned prev=orb_view.t2,count=0,first=0,last=0;
        for(unsigned pulse=0;pulse<300&&count<9;pulse++){
            ls_midi_realtime(0xf8);tick();
            if(orb_view.t2!=prev){
                prev=orb_view.t2;if(!count)first=pulse;last=pulse;++count;
            }
            for(unsigned j=0;j<3;j++){tick();assert(orb_view.t2==prev);}
        }
        assert(count==9);
        unsigned pulses=last-first,expect=4*units[i];
        assert(pulses+1>=expect&&pulses<=expect+1);
        ls_midi_realtime(0xfc);tick();
    }
    ls_clock_mode=0;ls_transport_reset++;tick();
    rs_orb_set_control(OP_RATE,200);
    puts("PASS nine Orbiter subdivisions: native T2 event timing at two BPMs and 24PPQN external pulse quantization");
}
static void scale_transport(void){
    ls_param[LS_PLAY]=0;tick();
    for(unsigned i=0;i<7;i++)rs_orb_set_dest(i,ORB_OFF);
    rs_orb_set_dest(3,2);rs_orb_set_source(OP_PITCH,1);rs_orb_set_source(OP_DRUM,0);rs_orb_set_source(OP_STRUM,0);
    ls_param[LS_TRANSPOSE]=0;ls_param[LS_BPM]=120;rs_orb_set_control(OP_RATE,1000);
    rs_orb_set_control(OP_JITTER,0);
    for(unsigned s=0;s<6;s++){
        rs_orb_set_scale(s);rs_orb_set_control(OP_STEPS,1000);
        ls_param[LS_PLAY]=1;unsigned n=0;
        for(unsigned i=0;i<700;i++)if(tick()&LE_EV_PITCH){assert(note%12==0);++n;}
        assert(n>8);ls_param[LS_PLAY]=0;tick();
    }
    for(unsigned s=0;s<6;s++){
        rs_orb_set_scale(s);rs_orb_set_control(OP_STEPS,800);
        unsigned mask=rs_orb_scale_mask(s,rs_orb_steps_level(800)),classes=0,seen=0;
        for(unsigned j=0;j<rs_orb_scale_count[s];j++)if(mask&(1u<<j))classes|=1u<<((rs_orb_scale_cents[s][j]+50u)/100u);
        ls_param[LS_PLAY]=1;
        for(unsigned i=0;i<4000;i++)if(tick()&LE_EV_PITCH){unsigned bit=1u<<(note%12);assert(classes&bit);seen|=bit;}
        assert(seen&&(seen&(seen-1)));ls_param[LS_PLAY]=0;tick();
    }
    rs_orb_set_scale(0);rs_orb_set_control(OP_STEPS,0);rs_orb_set_control(OP_RATE,0);
    ls_param[LS_PLAY]=1;unsigned changes=0;unsigned prev=orb_view.x[0],clock=orb_view.t2;
    for(unsigned i=0;i<2000;i++){
        tick();
        if(clock==orb_view.t2&&prev!=orb_view.x[0])++changes;
        prev=orb_view.x[0];clock=orb_view.t2;
    }
    assert(changes>4);ls_param[LS_PLAY]=0;tick();
    rs_orb_set_control(OP_STEPS,500);
    puts("PASS six factory scales root-only production pitch and between-clock X slew");
}
static void random_transport(void){
    ls_param[LS_PLAY]=0;tick();
    for(unsigned i=0;i<7;i++)rs_orb_set_dest(i,ORB_OFF);
    rs_orb_set_source(OP_STRUM,1);rs_orb_set_source(OP_PITCH,1);
    rs_orb_set_control(OP_RATE,1000);rs_orb_set_control(OP_JITTER,0);
    rs_orb_set_control(OP_STEPS,500);rs_orb_set_control(OP_DEJA,0);
    for(unsigned bias=0;bias<=1000;bias+=500){
        rs_orb_set_control(OP_DENSITY,bias);
        unsigned before1=orb_view.t1,before2=orb_view.t2,before3=orb_view.t3;
        ls_param[LS_PLAY]=1;
        for(unsigned i=0;i<10000;i++)tick();
        ls_param[LS_PLAY]=0;tick();
        unsigned t1=orb_view.t1-before1,t2=orb_view.t2-before2,t3=orb_view.t3-before3;
        assert(t1+t3==t2&&t2>100);
        if(!bias)assert(!t3);
        if(bias==1000)assert(!t1);
        if(bias==500)assert(t1>t2/4&&t3>t2/4);
    }
    rs_orb_set_control(OP_LENGTH,0);rs_orb_set_control(OP_DEJA,500);
    ls_param[LS_PLAY]=1;unsigned t=orb_view.t2;uint8_t value=0;unsigned count=0;
    for(unsigned i=0;i<3000;i++){tick();if(orb_view.t2!=t){
        t=orb_view.t2;if(!count)value=orb_view.x[0];else assert(value==orb_view.x[0]);++count;}}
    assert(count>10);ls_param[LS_PLAY]=0;tick();
    puts("PASS production Orbiter complementary T1/T3, T2 master and one-step locked X loop");
}
static void arp_reset(unsigned mode,unsigned rate,unsigned oct,unsigned gate){
    ls_param[LS_CHANCE]=0;ls_param[LS_PLAY]=0;tick();
    ls_clock_mode=0;ls_transport_reset++;tick();
    ls_param[LS_BPM]=120;ls_param[LS_RATE]=rate;
    ls_param[LS_TARGET]=oct;ls_param[LS_SHAPE]=1000+gate;
    for(unsigned i=0;i<4;i++)held[i]=0;
    held[60>>5]|=1u<<(60&31);held[64>>5]|=1u<<(64&31);held[67>>5]|=1u<<(67&31);
    ls_param[LS_CHANCE]=mode;
}
static void arp_tests(void){
    static const unsigned want[3][6]={{60,64,67,60,64,67},{67,64,60,67,64,60},{60,64,67,64,60,64}};
    for(unsigned mode=1;mode<=3;mode++){
        arp_reset(mode,3,1,50);
        unsigned count=0,last=0;
        for(unsigned n=0;n<1000&&count<6;n++){
            uint32_t f=tick();
            if(f&LE_EV_STRUM){
                assert(note==(int)want[mode-1][count]);
                assert(!count||n-last==125);assert(ls_arp_key_snapshot(0)&1u);
                last=n;++count;
            }else if(count&&n-last==63)assert(!(ls_arp_key_snapshot(0)&1u));
        }
        assert(count==6);
    }
    arp_reset(1,4,2,25);
    const int pitches[]={60,64,67,72,76,79,60};
    unsigned n=0;
    for(unsigned j=0;j<1000&&n<7;j++)if(tick()&LE_EV_STRUM){assert(note==pitches[n]);n++;}
    assert(n==7);
    for(unsigned i=0;i<4;i++)held[i]=0;
    for(unsigned j=0;j<300;j++)assert(!(tick()&LE_EV_STRUM)&&!(ls_arp_key_snapshot(0)&1u));
    arp_reset(4,4,1,100);unsigned seen=0;
    for(unsigned i=0;i<2500;i++)if(tick()&LE_EV_STRUM){
        assert(note==60||note==64||note==67);seen|=1u<<(note-60);
    }
    assert(seen==((1u<<0)|(1u<<4)|(1u<<7)));
    // External transport: no free-running events when MIDI clock is absent.
    arp_reset(1,3,1,50);ls_clock_mode=1;ls_transport_reset++;tick();
    // Silence the standard sequencer independently so ARP timing is observable.
    rs_orb_set_source(OP_STRUM,0);rs_orb_set_source(OP_PITCH,0);rs_orb_set_source(OP_DRUM,0);
    ls_pat[0].length=1;ls_pat[0].step[0].flags=0;
    ls_midi_realtime(0xfa);assert(!(tick()&LE_EV_STRUM));n=0;unsigned last=0;
    for(unsigned pulse=0;pulse<36;pulse++){
        ls_midi_realtime(0xf8);
        if(tick()&LE_EV_STRUM){assert(!n||pulse-last==6);last=pulse;n++;}
        for(unsigned i=0;i<9;i++)assert(!(tick()&LE_EV_STRUM));
    }
    assert(n==6);ls_midi_realtime(0xfc);assert(!(tick()&LE_EV_STRUM));assert(!(ls_arp_key_snapshot(0)&1u));
    puts("PASS ARP actual audio-tick order, octave expansion, random, gate length, release and 24 PPQN transport");
}
int main(void){
    ls_init();
    const unsigned defaults[]={2,5,1,2,1,1,1};
    for(unsigned i=0;i<7;i++){
        assert(rs_orb_dest(i)==defaults[i]);
        assert(((unsigned)orb_param[rs_orb_word(i)]>>rs_orb_shift(i)&15u)==defaults[i]);
    }
    for(accented=0;accented<2;accented++)for(unsigned m=1;m<=4;m++)for(unsigned d=1;d<=4;d++){
        internal(m,d,0);internal(m,d,700);
    }
    ls_clock_mode=1;ls_transport_reset++;tick();
    for(accented=0;accented<2;accented++)for(unsigned m=1;m<=4;m++)for(unsigned d=1;d<=4;d++)external(m,d);
    puts("PASS 96 independent ratchet/accent combinations: internal straight/swing and external 24 PPQN; stop and no free-run");
    ls_clock_mode=0;ls_transport_reset++;tick();routed();subdivisions();scale_transport();random_transport();arp_tests();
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
