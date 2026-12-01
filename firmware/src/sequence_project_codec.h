/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise native codec for Rings sequencing performance and both live-part
 * timing tuples. Drums' 64-step grid remains in drum_project_codec.h.
 */
#ifndef RIC_SEQUENCE_PROJECT_CODEC_H
#define RIC_SEQUENCE_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#define RIC_SEQUENCE_PROJECT_CODEC_VERSION 1u
#define RIC_SEQUENCE_STEP_COUNT 64u
#define RIC_SEQUENCE_STEP_BYTES 11u
#define RIC_SEQUENCE_TIMING_BYTES 9u
#define RIC_SEQUENCE_PROJECT_CODEC_SIZE (RIC_SEQUENCE_STEP_COUNT * RIC_SEQUENCE_STEP_BYTES + 2u * RIC_SEQUENCE_TIMING_BYTES)
typedef struct {
    uint8_t note[4], n, time, flags, velocity, hit, accent, probability;
} ric_sequence_step_t;
typedef struct {
    uint8_t length, division, swing, gate, quantize;
} ric_sequence_timing_t;
typedef struct {
    ric_sequence_step_t rings_step[RIC_SEQUENCE_STEP_COUNT];
    ric_sequence_timing_t rings, drums;
} ric_sequence_project_state_t;
static inline int ric_sequence_step_valid(const ric_sequence_step_t *s, int rings)
{
    unsigned j;
    if (!s || s->n > 4u || s->time > 2u || s->velocity > 127u ||
        s->probability > 112u || (s->accent & (uint8_t)~s->hit)) return 0;
    if (rings && (s->hit || s->accent)) return 0;
    for (j=0;j<4u;j++) if(s->note[j]>127u) return 0;
    return 1;
}
static inline int ric_sequence_timing_valid(const ric_sequence_timing_t *t)
{
    return t && t->length>=1u && t->length<=64u && t->division<=31u &&
           t->swing<=100u && t->gate>=1u && t->gate<=127u && t->quantize<=1u;
}
static inline int ric_sequence_project_valid(const ric_sequence_project_state_t *s)
{
    unsigned i;
    if(!s||!ric_sequence_timing_valid(&s->rings)||!ric_sequence_timing_valid(&s->drums))return 0;
    for(i=0;i<RIC_SEQUENCE_STEP_COUNT;i++)if(!ric_sequence_step_valid(&s->rings_step[i],1))return 0;
    return 1;
}
static inline int ric_sequence_project_encode(uint8_t *out,size_t cap,const ric_sequence_project_state_t *s)
{
    size_t o=0;unsigned i,j;
    if(!out||cap<RIC_SEQUENCE_PROJECT_CODEC_SIZE||!ric_sequence_project_valid(s))return 0;
    for(i=0;i<RIC_SEQUENCE_STEP_COUNT;i++){
        const ric_sequence_step_t *p=&s->rings_step[i];
        for(j=0;j<4u;j++)out[o++]=p->note[j];
        out[o++]=p->n;out[o++]=p->time;out[o++]=p->flags;out[o++]=p->velocity;
        out[o++]=p->hit;out[o++]=p->accent;out[o++]=p->probability;
    }
#define RIC_SEQ_TIMING(T) do { out[o++]=(T).length;out[o++]=(T).division;out[o++]=(T).swing;out[o++]=(T).gate;out[o++]=(T).quantize; } while(0)
    RIC_SEQ_TIMING(s->rings);RIC_SEQ_TIMING(s->drums);
#undef RIC_SEQ_TIMING
    return o==RIC_SEQUENCE_PROJECT_CODEC_SIZE;
}
static inline int ric_sequence_project_decode(const uint8_t *in,size_t n,ric_sequence_project_state_t *out)
{
    ric_sequence_project_state_t v;size_t o=0;unsigned i,j;
    if(!in||!out||n!=RIC_SEQUENCE_PROJECT_CODEC_SIZE)return 0;
    for(i=0;i<RIC_SEQUENCE_STEP_COUNT;i++){
        ric_sequence_step_t *p=&v.rings_step[i];
        for(j=0;j<4u;j++)p->note[j]=in[o++];
        p->n=in[o++];p->time=in[o++];p->flags=in[o++];p->velocity=in[o++];
        p->hit=in[o++];p->accent=in[o++];p->probability=in[o++];
    }
#define RIC_SEQ_READ(T) do { (T).length=in[o++];(T).division=in[o++];(T).swing=in[o++];(T).gate=in[o++];(T).quantize=in[o++]; } while(0)
    RIC_SEQ_READ(v.rings);RIC_SEQ_READ(v.drums);
#undef RIC_SEQ_READ
    if(o!=n||!ric_sequence_project_valid(&v))return 0;
    *out=v;return 1;
}
#endif
