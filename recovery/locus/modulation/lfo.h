/* SPDX-License-Identifier: GPL-3.0-only
 * Four shared control-rate oscillators; no production audio integration yet.
 * Phase increment is supplied by the caller in unsigned Q32 turns/quantum.
 */
#ifndef RS_LFO_H
#define RS_LFO_H
#include <stdint.h>
#define RS_LFO_COUNT 4
enum { RS_LFO_SINE, RS_LFO_TRI, RS_LFO_SAW, RS_LFO_SQUARE, RS_LFO_HOLD };
typedef struct {
    uint32_t phase, rng;
    int16_t held;
} rs_lfo_t;
typedef struct {
    uint32_t increment, offset;
    uint16_t depth;
    uint8_t waveform, unipolar;
} rs_lfo_config_t;
static const int16_t rs_lfo_quarter[65]={
    0,804,1608,2410,3212,4011,4808,5602,
    6393,7179,7962,8739,9512,10278,11039,11793,
    12539,13279,14010,14732,15446,16151,16846,17530,
    18204,18868,19519,20159,20787,21403,22005,22594,
    23170,23731,24279,24811,25329,25832,26319,26790,
    27245,27683,28105,28510,28898,29268,29621,29956,
    30273,30571,30852,31113,31356,31580,31785,31971,
    32137,32285,32412,32521,32609,32678,32728,32757,
    32767
};
static inline int16_t rs_lfo_random(rs_lfo_t *s) {
    uint32_t x=s->rng;
    x^=x<<13;x^=x>>17;x^=x<<5;
    s->rng=x;
    int32_t n=(int32_t)(x>>16)-32768;
    return (int16_t)(n<-32767?-32767:n);
}
static inline void rs_lfo_init(rs_lfo_t *s,uint32_t seed) {
    s->phase=0;s->rng=seed?seed:1u;
    s->held=rs_lfo_random(s);
}
static inline int16_t rs_lfo_wave(uint32_t phase,uint8_t shape,int16_t held) {
    uint32_t quadrant=phase>>30;
    uint32_t p=phase&0x3fffffffu;
    if (shape==RS_LFO_HOLD)return held;
    if (shape==RS_LFO_SAW) {
        int32_t n=(int32_t)(phase>>16)-32768;
        return (int16_t)(n<-32767?-32767:n);
    }
    if (shape==RS_LFO_SQUARE)return phase<0x80000000u?32767:-32767;
    if(quadrant&1u)p=0x40000000u-p;
    int32_t v;
    if(shape==RS_LFO_TRI) {
        v=(int32_t)(p>>15);
        if(v>32767)v=32767;
    } else {
        uint32_t i=p>>24;
        v=rs_lfo_quarter[i];
        if(i<64) {
            uint32_t f=(p>>12)&4095u;
            v+=((rs_lfo_quarter[i+1]-v)*(int32_t)f+2048)/4096;
        }
    }
    return (int16_t)(quadrant>=2?-v:v);
}
/* Reads current phase, then advances. Reset restarts phase; S&H draws a
 * fresh value on reset and each oscillator wrap. Explicit phase offset
 * affects periodic waveforms only, not S&H randomness. */
static inline int16_t rs_lfo_tick(rs_lfo_t *s,const rs_lfo_config_t *c,unsigned reset) {
    if(reset){s->phase=0;s->held=rs_lfo_random(s);}
    int32_t v=rs_lfo_wave(s->phase+c->offset,c->waveform,s->held);
    if(c->unipolar)v=(v+32767)/2;
    uint32_t depth=c->depth>32767u?32767u:c->depth;
    v=(v*(int32_t)depth)/32767;
    uint32_t prev=s->phase;s->phase+=c->increment;
    if(s->phase<prev)s->held=rs_lfo_random(s);
    return (int16_t)v;
}
static inline void rs_lfo_bank_init(rs_lfo_t bank[RS_LFO_COUNT],uint32_t seed) {
    for(unsigned i=0;i<RS_LFO_COUNT;i++)rs_lfo_init(&bank[i],seed^(0x9e3779b9u*(i+1u)));
}
static inline void rs_lfo_bank_tick(rs_lfo_t bank[RS_LFO_COUNT],const rs_lfo_config_t cfg[RS_LFO_COUNT],
                                    unsigned reset_mask,int16_t out[RS_LFO_COUNT]) {
    for(unsigned i=0;i<RS_LFO_COUNT;i++)out[i]=rs_lfo_tick(&bank[i],&cfg[i],(reset_mask>>i)&1u);
}
#endif
