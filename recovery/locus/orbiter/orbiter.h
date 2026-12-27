/* SPDX-License-Identifier: GPL-3.0-only
 * RESONANT SKY Orbiter: original RIC control-rate Marbles-style generator.
 * Native clock resolution is one 48-frame Locus tick (1 ms at 48 kHz).
 * No audio generation, no heap, no musical material stored in firmware.
 */
#ifndef RS_ORBITER_H
#define RS_ORBITER_H
#include "marbles_engine.h"
enum { RS_SRC_STANDARD, RS_SRC_ORBITER };
enum { RS_DRUM_OFF, RS_DRUM_STANDARD, RS_DRUM_ORBITER };
typedef struct {
    marbles_engine_t lane[4];
    uint32_t remaining;
    uint8_t running;
} rs_orbiter_t;
typedef struct {
    uint8_t x[4], t1, t2, t3;
} rs_orbiter_event_t;
static inline void rs_orbiter_reset(rs_orbiter_t *s) {
    s->remaining=0; s->running=0;
    for(unsigned i=0;i<4;i++) marbles_engine_init(&s->lane[i],0x2545F491u+i*0x9e3779b9u);
}
static inline rs_orbiter_event_t rs_orbiter_tick(rs_orbiter_t *s,const marbles_control_t *c,
    uint32_t base_samples, unsigned play) {
    rs_orbiter_event_t o={{60,60,60,60},0,0,0};
    if(!play || !c->enabled || !base_samples) {s->running=0;s->remaining=0;return o;}
    if(!s->running) {s->running=1;s->remaining=0;}
    if(s->remaining>=48){s->remaining-=48;return o;}
    const uint32_t late=48u-s->remaining;
    for(unsigned i=0;i<4;i++){
        marbles_event_t e=marbles_engine_next(&s->lane[i],c,base_samples);
        o.x[i]=e.note;
        if(i==0){o.t1=e.gate;o.t2=e.pulse;s->remaining=e.interval_samples>late?e.interval_samples-late:0;}
        if(i==1)o.t3=e.gate;
    }
    return o;
}
/* Pitch span is +/-12 semitones around middle C; X1 and X2 equally bias it. */
static inline uint8_t rs_orbiter_pitch(const rs_orbiter_event_t *o) {
    int p=60+((int)o->x[0]+o->x[1]-128)*12/128;
    return (uint8_t)p;
}
/* T2 is clock-only. Two independent gates can emit different drum lanes. */
static inline uint8_t rs_orbiter_drum_mask(const rs_orbiter_event_t *o) {
    uint8_t m=0;
    if(o->t1)m|=(uint8_t)(1u<<(o->x[0]&7u));
    if(o->t3)m|=(uint8_t)(1u<<(o->x[1]&7u));
    return m;
}
static inline uint8_t rs_drum_source(unsigned source,uint8_t standard,const rs_orbiter_event_t *o) {
    if(source==RS_DRUM_STANDARD)return standard;
    if(source==RS_DRUM_ORBITER)return rs_orbiter_drum_mask(o);
    return 0;
}
#endif
