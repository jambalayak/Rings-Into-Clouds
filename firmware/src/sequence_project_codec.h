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
    int16_t length, division, swing, gate;
    uint8_t quantize, reserved;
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
    return t && t->length>=1 && t->length<=64 && t->division>=0 && t->division<=31 &&
           t->swing>=0 && t->swing<=100 && t->gate>=1 && t->gate<=127 && t->quantize<=1u && t->reserved==0u;
}
static inline int16_t ric_sequence_read_i16(const uint8_t *in,size_t *offset)
{
    uint16_t value=(uint16_t)in[*offset]|((uint16_t)in[*offset+1u]<<8);
    *offset+=2u;
    return value <= 32767u ? (int16_t)value : (int16_t)-32768;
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
#define RIC_SEQ_PUT16(V) do { uint16_t q=(uint16_t)(V);out[o++]=(uint8_t)q;out[o++]=(uint8_t)(q>>8); } while(0)
#define RIC_SEQ_TIMING(T) do { RIC_SEQ_PUT16((T).length);RIC_SEQ_PUT16((T).division);RIC_SEQ_PUT16((T).swing);RIC_SEQ_PUT16((T).gate);out[o++]=(T).quantize; } while(0)
    RIC_SEQ_TIMING(s->rings);RIC_SEQ_TIMING(s->drums);
#undef RIC_SEQ_TIMING
#undef RIC_SEQ_PUT16
    return o==RIC_SEQUENCE_PROJECT_CODEC_SIZE;
}
static inline int ric_sequence_project_decode(const uint8_t *in,size_t n,ric_sequence_project_state_t *out)
{
    ric_sequence_project_state_t v={0};size_t o=0;unsigned i,j;
    if(!in||!out||n!=RIC_SEQUENCE_PROJECT_CODEC_SIZE)return 0;
    for(i=0;i<RIC_SEQUENCE_STEP_COUNT;i++){
        ric_sequence_step_t *p=&v.rings_step[i];
        for(j=0;j<4u;j++)p->note[j]=in[o++];
        p->n=in[o++];p->time=in[o++];p->flags=in[o++];p->velocity=in[o++];
        p->hit=in[o++];p->accent=in[o++];p->probability=in[o++];
    }
#define RIC_SEQ_READ(T) do { (T).length=ric_sequence_read_i16(in,&o);(T).division=ric_sequence_read_i16(in,&o);(T).swing=ric_sequence_read_i16(in,&o);(T).gate=ric_sequence_read_i16(in,&o);(T).quantize=in[o++]; } while(0)
    RIC_SEQ_READ(v.rings);RIC_SEQ_READ(v.drums);
#undef RIC_SEQ_READ
    if(o!=n||!ric_sequence_project_valid(&v))return 0;
    *out=v;return 1;
}
#endif
