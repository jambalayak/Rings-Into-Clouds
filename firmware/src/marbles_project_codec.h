/* SPDX-License-Identifier: GPL-3.0-only
 * Explicit little-endian persistence codec for the current Marbles control
 * model and generator memory. Never serializes native structs or padding. */
#ifndef RIC_MARBLES_PROJECT_CODEC_H
#define RIC_MARBLES_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#include "marbles_control.h"
#include "marbles_engine.h"
#define RIC_MARBLES_PROJECT_CODEC_VERSION 1u
#define RIC_MARBLES_PROJECT_CODEC_SIZE 88u
static inline void ric_marbles_put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline void ric_marbles_put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static inline uint16_t ric_marbles_get16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static inline uint32_t ric_marbles_get32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline int ric_marbles_project_encode(uint8_t *out,size_t cap,const marbles_control_t *c,const marbles_engine_t *e)
{
    uint32_t i; size_t o=0;
    if(!out||!c||!e||cap<RIC_MARBLES_PROJECT_CODEC_SIZE||
       c->bank>=MARBLES_BANK_COUNT||c->enabled>1u||
       e->step>=MARBLES_SEQUENCE_MAX||e->memory_count>MARBLES_SEQUENCE_MAX)return 0;
    for(i=0;i<MARBLES_SEQUENCE_MAX;i++)if(e->memory_note[i]>127u||e->memory_gate[i]>1u)return 0;
    for(i=0;i<MARBLES_PARAM_COUNT;i++){ric_marbles_put16(out+o,c->value[i]);o+=2u;}
    out[o++]=c->bank;out[o++]=c->enabled;
    ric_marbles_put32(out+o,e->rng);o+=4u;
    out[o++]=e->step;out[o++]=e->memory_count;
    for(i=0;i<MARBLES_SEQUENCE_MAX;i++)out[o++]=e->memory_note[i];
    for(i=0;i<MARBLES_SEQUENCE_MAX;i++)out[o++]=e->memory_gate[i];
    return o==RIC_MARBLES_PROJECT_CODEC_SIZE;
}
static inline int ric_marbles_project_decode(const uint8_t *in,size_t n,marbles_control_t *c,marbles_engine_t *e)
{
    marbles_control_t cs; marbles_engine_t es; uint32_t i; size_t o=0;
    if(!in||!c||!e||n!=RIC_MARBLES_PROJECT_CODEC_SIZE)return 0;
    for(i=0;i<MARBLES_PARAM_COUNT;i++){cs.value[i]=ric_marbles_get16(in+o);o+=2u;}
    cs.bank=in[o++];cs.enabled=in[o++];
    es.rng=ric_marbles_get32(in+o);o+=4u;es.step=in[o++];es.memory_count=in[o++];
    if(cs.bank>=MARBLES_BANK_COUNT||cs.enabled>1u||es.step>=MARBLES_SEQUENCE_MAX||
       es.memory_count>MARBLES_SEQUENCE_MAX)return 0;
    for(i=0;i<MARBLES_SEQUENCE_MAX;i++){es.memory_note[i]=in[o++];if(es.memory_note[i]>127u)return 0;}
    for(i=0;i<MARBLES_SEQUENCE_MAX;i++){es.memory_gate[i]=in[o++];if(es.memory_gate[i]>1u)return 0;}
    *c=cs;*e=es;return o==n;
}
#endif
