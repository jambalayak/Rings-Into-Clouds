/* SPDX-License-Identifier: GPL-3.0-only
 * Independent LFO sync: Q32 phase, rational carried remainder per oscillator.
 * One tick = 1 ms at the native 48-frame control rate. External clock
 * advances only on accepted 24-PPQN pulses. No floating point or per-tick divide.
 */
#ifndef RS_LFO_SYNC_H
#define RS_LFO_SYNC_H
#include "lfo.h"
enum { RS_LFO_CLK_PLAY=1,RS_LFO_CLK_EXT=2,RS_LFO_CLK_PULSE=4,RS_LFO_CLK_RESET=8 };
/* Persisted flags: polarity bit 0; rate division bits 1..4; trigger bits 5..6.
 * Division 0 = free; 1..8 = 1/32, 1/16, 1/8, 1/4, 1/2, 1, 2, 4 bars (4/4).
 * Trigger 0=none, 1=keyboard, 2=Standard sequencer, 3=Orbiter T1/T3. */
#define RS_LFO_DIV(flags) (((flags)>>1)&15u)
#define RS_LFO_TRIG(flags) (((flags)>>5)&3u)
static inline int rs_lfo_flags_valid(unsigned flags){return flags<128u&&RS_LFO_DIV(flags)<=8u;}
typedef struct {
    uint32_t increment,remainder,error,denominator,seen;
    uint16_t key;
    uint8_t source;
} rs_lfo_sync_t;
static inline unsigned rs_lfo_sync_trigger(rs_lfo_sync_t *s,unsigned flags,const uint32_t snapshots[3]){
    unsigned source=RS_LFO_TRIG(flags);
    uint32_t now=source?snapshots[source-1u]>>1:0;
    if(source!=s->source){s->source=(uint8_t)source;s->seen=now;return 0;}
    unsigned hit=source&&now!=s->seen;
    s->seen=now;return hit;
}
static inline uint32_t rs_lfo_sync_increment(rs_lfo_sync_t *s,unsigned div,unsigned bpm,unsigned clock,unsigned reset){
    if(!div||div>8u){s->key=0;s->error=0;return 0;}
    if(bpm<30u)bpm=30u;
    if(bpm>300u)bpm=300u;
    const unsigned external=!!(clock&RS_LFO_CLK_EXT);
    const uint16_t key=(uint16_t)(div|((external?0u:bpm)<<4));
    if(s->key!=key){
        const unsigned pulses=3u<<(div-1u);
        /* Recalculate only on tempo/division/clock-domain change. */
        uint64_t numerator=(uint64_t)(external?1u:bpm*24u)<<32;
        s->denominator=external?pulses:pulses*60000u;
        s->increment=(uint32_t)(numerator/s->denominator);
        s->remainder=(uint32_t)(numerator%s->denominator);
        s->error=0;s->key=key;
    }
    if(reset)s->error=0;
    if(!(clock&RS_LFO_CLK_PLAY)||(external&&!(clock&RS_LFO_CLK_PULSE)))return 0;
    uint32_t inc=s->increment;
    s->error+=s->remainder;
    if(s->error>=s->denominator){s->error-=s->denominator;inc++;}
    return inc;
}
static inline int16_t rs_lfo_sync_tick(rs_lfo_t *l,rs_lfo_sync_t *s,const rs_lfo_config_t *c,
                                      unsigned flags,unsigned bpm,unsigned clock,unsigned trigger){
    const unsigned div=RS_LFO_DIV(flags);
    if(!div){s->key=0;s->error=0;return rs_lfo_tick(l,c,trigger);}
    const unsigned reset=trigger||!!(clock&RS_LFO_CLK_RESET);
    rs_lfo_config_t timed=*c;
    timed.increment=rs_lfo_sync_increment(s,div,bpm,clock,reset);
    return rs_lfo_tick(l,&timed,reset);
}
#endif
