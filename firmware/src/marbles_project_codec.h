/* SPDX-License-Identifier: GPL-3.0-only
 * Explicit little-endian persistence schema for Marbles project state.
 * This codec is independent of the not-yet-integrated live Marbles runtime. */
#ifndef RIC_MARBLES_PROJECT_CODEC_H
#define RIC_MARBLES_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#define RIC_MARBLES_PROJECT_CODEC_VERSION 1u
#define RIC_MARBLES_PARAM_COUNT 8u
#define RIC_MARBLES_SEQUENCE_MAX 32u
#define RIC_MARBLES_BANK_CLOCK 0u
#define RIC_MARBLES_BANK_RANDOM 1u
#define RIC_MARBLES_PROJECT_CODEC_SIZE 88u

typedef struct {
    uint16_t control[RIC_MARBLES_PARAM_COUNT];
    uint8_t bank;
    uint8_t enabled;
    uint32_t rng;
    uint8_t step;
    uint8_t memory_count;
    uint8_t memory_note[RIC_MARBLES_SEQUENCE_MAX];
    uint8_t memory_gate[RIC_MARBLES_SEQUENCE_MAX];
} ric_marbles_project_state_t;

static inline void ric_marbles_put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline void ric_marbles_put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static inline uint16_t ric_marbles_get16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static inline uint32_t ric_marbles_get32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline int ric_marbles_project_valid(const ric_marbles_project_state_t *s)
{
    uint32_t i;
    if(!s||s->bank>RIC_MARBLES_BANK_RANDOM||s->enabled>1u||
       s->step>=RIC_MARBLES_SEQUENCE_MAX||s->memory_count>RIC_MARBLES_SEQUENCE_MAX)return 0;
    for(i=0;i<RIC_MARBLES_SEQUENCE_MAX;i++)
        if(s->memory_note[i]>127u||s->memory_gate[i]>1u)return 0;
    return 1;
}
static inline int ric_marbles_project_encode(uint8_t *out,size_t cap,const ric_marbles_project_state_t *s)
{
    uint32_t i;size_t o=0;
    if(!out||cap<RIC_MARBLES_PROJECT_CODEC_SIZE||!ric_marbles_project_valid(s))return 0;
    for(i=0;i<RIC_MARBLES_PARAM_COUNT;i++){ric_marbles_put16(out+o,s->control[i]);o+=2u;}
    out[o++]=s->bank;out[o++]=s->enabled;
    ric_marbles_put32(out+o,s->rng);o+=4u;
    out[o++]=s->step;out[o++]=s->memory_count;
    for(i=0;i<RIC_MARBLES_SEQUENCE_MAX;i++)out[o++]=s->memory_note[i];
    for(i=0;i<RIC_MARBLES_SEQUENCE_MAX;i++)out[o++]=s->memory_gate[i];
    return o==RIC_MARBLES_PROJECT_CODEC_SIZE;
}
static inline int ric_marbles_project_decode(const uint8_t *in,size_t n,ric_marbles_project_state_t *s)
{
    ric_marbles_project_state_t staged;uint32_t i;size_t o=0;
    if(!in||!s||n!=RIC_MARBLES_PROJECT_CODEC_SIZE)return 0;
    for(i=0;i<RIC_MARBLES_PARAM_COUNT;i++){staged.control[i]=ric_marbles_get16(in+o);o+=2u;}
    staged.bank=in[o++];staged.enabled=in[o++];
    staged.rng=ric_marbles_get32(in+o);o+=4u;
    staged.step=in[o++];staged.memory_count=in[o++];
    for(i=0;i<RIC_MARBLES_SEQUENCE_MAX;i++)staged.memory_note[i]=in[o++];
    for(i=0;i<RIC_MARBLES_SEQUENCE_MAX;i++)staged.memory_gate[i]=in[o++];
    if(o!=n||!ric_marbles_project_valid(&staged))return 0;
    *s=staged;return 1;
}
#endif
