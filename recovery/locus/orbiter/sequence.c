/* SPDX-License-Identifier: GPL-3.0-only
 * RESONANT SKY Stage 5: 48-frame transport. Standard sequencer timing and
 * note pattern defaults retained from FM1_Locus by stevexfer.
 */
#include "fw.h"
#include "locus.h"
/* ORBITER_CORE embedded by the exact overlay here. */
#define TICK_S (48.0f / FW_FS_HZ)
ls_pattern_t ls_pat[LS_PATTERNS] FW_POOL;
volatile uint8_t ls_drums[LS_PATTERNS][LS_STEPS] FW_POOL;
volatile int16_t ls_param[LS_COUNT];
ls_view_t ls_view;
volatile int16_t orb_param[OP_COUNT];
volatile orb_view_t orb_view;
static rs_orbiter_t orb;
static int was_playing,step_i=-1,playing_pat;
static float step_phase;
static uint8_t pitch_standard=60,pitch_orbiter=60,pending_t3;
static int pattern_len(int p){
    const int n=ls_pat[p].length;
    return n<1?1:n>LS_STEPS?LS_STEPS:n;
}
static float clampf(float v,float lo,float hi){return v<lo?lo:v>hi?hi:v;}
static uint16_t q16(int32_t v){return (uint16_t)((uint32_t)(v<0?0:v>1000?1000:v)*65535u/1000u);}
void ls_init(void){
    static const uint8_t NOTES[16]={48,60,55,60,63,60,67,70,48,60,55,72,63,67,58,60};
    for(int p=0;p<LS_PATTERNS;p++){
        ls_pat[p].length=16;
        for(int i=0;i<LS_STEPS;i++){
            ls_pat[p].step[i].note=NOTES[i&15];ls_pat[p].step[i].flags=0;
            ls_drums[p][i]=0;
        }
    }
    for(int i=0;i<16;i+=4)ls_pat[0].step[i].flags=LS_ON;
    ls_pat[0].step[0].flags|=LS_ACCENT;
    ls_pat[0].step[6].flags=LS_ON;
    ls_pat[0].step[10].flags=LS_ON|LS_GRAIN;
    /* Editable Standard drum pattern, silent until explicitly selected. */
    for(int i=0;i<16;i+=2)ls_drums[0][i]=8u;
    ls_drums[0][0]|=1u;ls_drums[0][8]|=1u;
    ls_drums[0][4]|=2u;ls_drums[0][12]|=2u;
    ls_param[LS_BPM]=110;
    orb_param[OP_RATE]=200;orb_param[OP_DENSITY]=500;
    orb_param[OP_LENGTH]=1000;orb_param[OP_STEPS]=226;
    orb_param[OP_SPREAD]=500;orb_param[OP_BIAS]=500;
    rs_orbiter_reset(&orb);
    for(unsigned i=0;i<4;i++)orb_view.x[i]=60;
}
uint32_t lseq_tick(int32_t* note,uint8_t* drums){
    const int play=ls_param[LS_PLAY]!=0;
    const int bpm=(int)clampf(ls_param[LS_BPM],30,300);
    const float steps_per_s=bpm*(4.f/60.f);
    const unsigned strum_src=orb_param[OP_STRUM],pitch_src=orb_param[OP_PITCH],drum_src=orb_param[OP_DRUM];
    const unsigned orb_active=strum_src==RS_SRC_ORBITER || pitch_src==RS_SRC_ORBITER || drum_src==RS_DRUM_ORBITER;
    uint32_t standard=0,out=0;
    uint8_t standard_drums=0;
    if(play && !was_playing){
        step_i=-1;step_phase=1.f;playing_pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
        pitch_standard=pitch_orbiter=60;pending_t3=0;rs_orbiter_reset(&orb);
    }
    was_playing=play;
    if(play){
        const float swing=clampf(ls_param[LS_SWING]*0.001f,0.f,0.7f);
        const float dur=step_i&1?1.f-swing:1.f+swing;
        step_phase+=steps_per_s*TICK_S/dur;
        if(step_phase>=1.f){
            step_phase-=1.f;if(step_phase>1.f)step_phase=0.f;
            ++step_i;
            if(step_i>=pattern_len(playing_pat)){step_i=0;playing_pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);}
            const ls_step_t* s=&ls_pat[playing_pat].step[step_i];
            if(s->flags&LS_ON){
                standard=LE_EV_STRUM;
                pitch_standard=s->note;
                if(s->flags&LS_ACCENT)standard|=LE_EV_ACCENT;
                if(s->flags&LS_GRAIN)standard|=LE_EV_GRAIN;
            }
            standard_drums=ls_drums[playing_pat][step_i];
            ls_view.step=(uint8_t)step_i;ls_view.pattern=(uint8_t)playing_pat;ls_view.steps++;
        }
    }else {playing_pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);pending_t3=0;}
    rs_orbiter_event_t o={{60,60,60,60},0,0,0};
    if(orb_active&&play){
        marbles_control_t c;marbles_control_init(&c);
        c.value[MARBLES_CLOCK_RATE]=q16(orb_param[OP_RATE]);
        c.value[MARBLES_CLOCK_JITTER]=q16(orb_param[OP_JITTER]);
        c.value[MARBLES_CLOCK_LENGTH]=q16(orb_param[OP_LENGTH]);
        c.value[MARBLES_CLOCK_STEPS]=q16(orb_param[OP_STEPS]);
        c.value[MARBLES_RANDOM_DEJA_VU]=q16(orb_param[OP_DEJA]);
        c.value[MARBLES_RANDOM_SPREAD]=q16(orb_param[OP_SPREAD]);
        c.value[MARBLES_RANDOM_BIAS]=q16(orb_param[OP_BIAS]);
        c.value[MARBLES_RANDOM_T]=q16(orb_param[OP_DENSITY]);
        o=rs_orbiter_tick(&orb,&c,720000u/(unsigned)bpm,1);
        if(o.t2){
            for(unsigned i=0;i<4;i++)orb_view.x[i]=o.x[i];
            pitch_orbiter=rs_orbiter_pitch(&o);
            ++orb_view.t2;if(o.t1)++orb_view.t1;if(o.t3)++orb_view.t3;
        }
    }else {orb.running=0;orb.remaining=0;pending_t3=0;}
    *drums=play?rs_drum_source(drum_src,standard_drums,&o):0;
    if(strum_src==RS_SRC_STANDARD) {out=standard;pending_t3=0;}
    else if(play){
        /* Locus accepts one strum per tick: defer a coincident second gate
         * exactly one tick. T2 never produces a strum. */
        if(pending_t3){out=LE_EV_STRUM;pending_t3=0;}
        if(o.t1||o.t3){if(out|| (o.t1&&o.t3))pending_t3=1;out|=LE_EV_STRUM;}
    }
    if((pitch_src==RS_SRC_STANDARD&&(standard&LE_EV_STRUM))||
       (pitch_src==RS_SRC_ORBITER&&o.t2))out|=LE_EV_PITCH;
    if(out&(LE_EV_STRUM|LE_EV_PITCH)){
        int n=(pitch_src==RS_SRC_ORBITER?pitch_orbiter:pitch_standard)+ls_param[LS_TRANSPOSE];
        *note=n<12?12:n>120?120:n;
    }
    return out;
}
