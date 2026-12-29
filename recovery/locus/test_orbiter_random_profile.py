#!/usr/bin/env python3
"""Bounded native-control sampler regression, using actual final overlay code."""
import os, subprocess, tempfile
from pathlib import Path
from orbiter_output_profile import PACK
from orbiter_random_profile import CORE
C=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
enum { OP_STRUM, OP_PITCH, OP_DRUM, OP_RATE, OP_JITTER, OP_DEJA, OP_DENSITY, OP_LENGTH, OP_STEPS, OP_SPREAD, OP_BIAS, OP_MOD, OP_COUNT };
volatile int16_t orb_param[OP_COUNT];
enum { MARBLES_CLOCK_RATE,MARBLES_CLOCK_JITTER,MARBLES_CLOCK_LENGTH,MARBLES_CLOCK_STEPS,MARBLES_RANDOM_DEJA_VU,MARBLES_RANDOM_SPREAD,MARBLES_RANDOM_BIAS,MARBLES_RANDOM_T,MARBLES_PARAM_COUNT };
typedef struct {uint16_t value[MARBLES_PARAM_COUNT];uint8_t bank,enabled;} marbles_control_t;
'''+PACK+CORE+r'''
static void dist(void){
    unsigned hist[5][12]={0},sum[3]={0};
    const unsigned spread[5]={0,16384,32768,49152,65535};
    for(unsigned i=0;i<65536;i++){
        for(unsigned s=0;s<5;s++){
            unsigned v=rs_orb_dist(spread[s],32768,i);
            assert(v<=127);hist[s][v*12/128]++;
            if(s==0)assert(v==64);
            if(s==4)assert(v==0||v==127);
        }
        for(unsigned b=0;b<3;b++)sum[b]+=rs_orb_dist(32768,b*32767u,i);
        assert(rs_orb_dist(49151,32767,i)==i/512u);
        assert(rs_orb_dist(49152,32768,i)==i/512u);
        assert(rs_orb_dist(65535,0,i)==0);
        assert(rs_orb_dist(65535,65535,i)==127);
    }
    assert(hist[4][0]>32000&&hist[4][11]>32000);
    assert(hist[1][5]+hist[1][6]>hist[2][5]+hist[2][6]);
    assert(hist[2][5]>hist[2][0]*2&&hist[2][6]>hist[2][11]*2);
    for(unsigned b=0;b<12;b++)assert(hist[3][b]>3500&&hist[3][b]<7500);
    assert(sum[0]<sum[1]&&sum[1]<sum[2]);
    for(unsigned n=1;n<=16;n++){
        unsigned v=rs_orb_length_step(0,n-1);
        assert(rs_orb_length(v)==n);
        assert(rs_orb_length(rs_orb_length_step(v,100))==16);
        assert(rs_orb_length(rs_orb_length_step(v,-100))==1);
    }
    puts("PASS actual distribution: constant, narrow, bell, uniform, binary; probability bias and all 16 lengths");
}
static void loop(void){
    marbles_engine_t e;marbles_engine_init(&e,12345);
    assert(sizeof(e)==72);
    for(unsigned n=1;n<=16;n++){
        uint32_t first[16];
        for(unsigned i=0;i<n;i++)first[i]=rs_orb_choice(&e,n,32768);
        for(unsigned i=0;i<4*n;i++)assert(rs_orb_choice(&e,n,32768)==first[i%n]);
        for(unsigned i=0;i<4*n;i++){
            uint32_t r=rs_orb_choice(&e,n,65535);
            unsigned found=0;for(unsigned j=0;j<n;j++)found|=r==first[j];
            assert(found);
        }
        unsigned changed=0;
        for(unsigned i=0;i<4*n;i++){
            uint32_t r=rs_orb_choice(&e,n,0);
            unsigned found=0;for(unsigned j=0;j<n;j++)found|=r==first[j];
            changed+=!found;
        }
        assert(changed);
    }
    puts("PASS raw DEJA VU memory: fresh, exact loop lock, shuffle without new values, lengths 1..16");
}
static void timing(void){
    marbles_engine_t e;marbles_engine_init(&e,98765);
    marbles_control_t c={{0},0,1};
    c.value[MARBLES_CLOCK_LENGTH]=65535;
    c.value[MARBLES_RANDOM_BIAS]=32768;c.value[MARBLES_RANDOM_SPREAD]=32768;
    const unsigned jitter[]={0,32768,65535};
    uint64_t movement[3]={0};
    for(unsigned j=0;j<3;j++){
        c.value[MARBLES_CLOCK_JITTER]=jitter[j];e.phase=0;
        int64_t error=0;
        for(unsigned i=0;i<10000;i++){
            c.value[MARBLES_RANDOM_T]=i<100?0:i<200?65535:32768;
            marbles_event_t out=marbles_engine_next(&e,&c,12000);
            assert(out.pulse&&out.interval_samples>0);
            if(i<100)assert(out.gate);
            else if(i<200)assert(!out.gate);
            int delta=(int)out.interval_samples-12000;
            error+=delta;movement[j]+=delta<0?-delta:delta;
        }
        assert(error>=-20000&&error<=20000);
    }
    assert(movement[0]==0&&movement[1]>0&&movement[2]>movement[1]*4);
    puts("PASS stable clock, progressive expressive jitter, bounded accumulated phase and T bias endpoints");
}
int main(void){dist();loop();timing();}
'''
if __name__=='__main__':
    with tempfile.TemporaryDirectory() as d:
        p=Path(d);(p/'t.c').write_text(C)
        subprocess.run([os.environ.get('CC','clang'),'-std=c11','-O2','-fsanitize=undefined','-fno-sanitize-recover=all',str(p/'t.c'),'-o',str(p/'t')],check=True)
        subprocess.run([str(p/'t')],check=True)
