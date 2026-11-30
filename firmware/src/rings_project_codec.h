/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise native project codec for the five approved Mutable Instruments
 * Rings resonator models. Runtime voice/strummer history is intentionally reset. */
#ifndef RIC_RINGS_PROJECT_CODEC_H
#define RIC_RINGS_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#define RIC_RINGS_PROJECT_CODEC_VERSION 1u
#define RIC_RINGS_PROJECT_CODEC_SIZE 19u
#define RIC_RINGS_MODEL_COUNT 5u
#define RIC_RINGS_MAX_POLYPHONY 4u
typedef struct {
    float structure;
    float brightness;
    float damping;
    float position;
    uint8_t model;      /* 0 Modal, 1 Sympathetic, 2 String, 3 FM Voice, 4 Quantized */
    uint8_t polyphony;  /* 1..4 */
    uint8_t bypass;     /* 0 active, 1 bypassed */
} ric_rings_project_state_t;
typedef char ric_rings_float_must_be_32_bits[(sizeof(float)==4u)?1:-1];
static inline void ric_rings_put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static inline uint32_t ric_rings_get32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline uint32_t ric_rings_float_bits(float v){union{float f;uint32_t u;}x;x.f=v;return x.u;}
static inline float ric_rings_bits_float(uint32_t v){union{float f;uint32_t u;}x;x.u=v;return x.f;}
static inline int ric_rings_float_valid(float v){union{float f;uint32_t u;}x;x.f=v;uint32_t magnitude=x.u&0x7fffffffu;return (x.u&0x7f800000u)!=0x7f800000u&&((x.u&0x80000000u)==0u?magnitude<=0x3f800000u:magnitude==0u);}
static inline int ric_rings_project_valid(const ric_rings_project_state_t *s)
{
    return s&&ric_rings_float_valid(s->structure)&&ric_rings_float_valid(s->brightness)&&
        ric_rings_float_valid(s->damping)&&ric_rings_float_valid(s->position)&&
        s->model<RIC_RINGS_MODEL_COUNT&&s->polyphony>=1u&&
        s->polyphony<=RIC_RINGS_MAX_POLYPHONY&&s->bypass<=1u;
}
static inline int ric_rings_project_encode(uint8_t *out,size_t cap,const ric_rings_project_state_t *s)
{
    if(!out||cap<RIC_RINGS_PROJECT_CODEC_SIZE||!ric_rings_project_valid(s))return 0;
    ric_rings_put32(out,ric_rings_float_bits(s->structure));
    ric_rings_put32(out+4,ric_rings_float_bits(s->brightness));
    ric_rings_put32(out+8,ric_rings_float_bits(s->damping));
    ric_rings_put32(out+12,ric_rings_float_bits(s->position));
    out[16]=s->model;out[17]=s->polyphony;out[18]=s->bypass;
    return 1;
}
static inline int ric_rings_project_decode(const uint8_t *in,size_t n,ric_rings_project_state_t *s)
{
    ric_rings_project_state_t staged;
    if(!in||!s||n!=RIC_RINGS_PROJECT_CODEC_SIZE)return 0;
    staged.structure=ric_rings_bits_float(ric_rings_get32(in));
    staged.brightness=ric_rings_bits_float(ric_rings_get32(in+4));
    staged.damping=ric_rings_bits_float(ric_rings_get32(in+8));
    staged.position=ric_rings_bits_float(ric_rings_get32(in+12));
    staged.model=in[16];staged.polyphony=in[17];staged.bypass=in[18];
    if(!ric_rings_project_valid(&staged))return 0;
    *s=staged;return 1;
}
#endif
