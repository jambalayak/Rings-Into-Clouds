/* SPDX-License-Identifier: GPL-3.0-only
 * Explicit project codec for the four stock Clouds modes and full-quality
 * stereo configuration. Runtime audio buffers are deliberately not copied.
 * The project-state type is firmware-owned: the public DSP ABI intentionally
 * keeps Mutable Instruments C++ parameter types private. */
#ifndef RIC_CLOUDS_PROJECT_CODEC_H
#define RIC_CLOUDS_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#define RIC_CLOUDS_PROJECT_CODEC_VERSION 1u
typedef char ric_clouds_float_must_be_32_bits[(sizeof(float)==4u)?1:-1];
#define RIC_CLOUDS_PROJECT_CODEC_SIZE 40u
#define RIC_CLOUDS_MODE_COUNT 4u
typedef struct {
    float position, size, pitch, density, texture;
    float dry_wet, stereo_spread, feedback, reverb;
    uint8_t freeze;
} ric_clouds_project_params_t;
typedef struct {
    ric_clouds_project_params_t params;
    uint8_t mode;       /* 0 granular, 1 stretch, 2 looping delay, 3 spectral */
    uint8_t bypass;     /* 0 active, 1 bypassed */
    uint8_t quality;    /* 0 is mandatory: stereo, normal 16-bit recording */
} ric_clouds_project_state_t;
static inline void ric_clouds_put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static inline uint32_t ric_clouds_get32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static inline int ric_clouds_float_valid(float v){return v==v&&v<=1000000.0f&&v>=-1000000.0f;}
static inline uint32_t ric_clouds_float_bits(float v){union{float f;uint32_t u;}x;x.f=v;return x.u;}
static inline float ric_clouds_bits_float(uint32_t v){union{float f;uint32_t u;}x;x.u=v;return x.f;}
static inline int ric_clouds_project_valid(const ric_clouds_project_state_t *s)
{
    const float *v;
    uint32_t i;
    if(!s||s->params.freeze>1u||s->mode>=RIC_CLOUDS_MODE_COUNT||s->bypass>1u||s->quality!=0u)return 0;
    v=&s->params.position;
    for(i=0;i<9u;i++)if(!ric_clouds_float_valid(v[i]))return 0;
    return 1;
}
static inline int ric_clouds_project_encode(uint8_t *out,size_t cap,const ric_clouds_project_state_t *s)
{
    const float *v;uint32_t i;
    if(!out||cap<RIC_CLOUDS_PROJECT_CODEC_SIZE||!ric_clouds_project_valid(s))return 0;
    v=&s->params.position;
    for(i=0;i<9u;i++)ric_clouds_put32(out+4u*i,ric_clouds_float_bits(v[i]));
    out[36]=(uint8_t)s->params.freeze;out[37]=s->mode;out[38]=s->bypass;out[39]=s->quality;
    return 1;
}
static inline int ric_clouds_project_decode(const uint8_t *in,size_t n,ric_clouds_project_state_t *s)
{
    ric_clouds_project_state_t staged;float *v;uint32_t i;
    if(!in||!s||n!=RIC_CLOUDS_PROJECT_CODEC_SIZE)return 0;
    v=&staged.params.position;
    for(i=0;i<9u;i++)v[i]=ric_clouds_bits_float(ric_clouds_get32(in+4u*i));
    staged.params.freeze=in[36];staged.mode=in[37];staged.bypass=in[38];staged.quality=in[39];
    if(!ric_clouds_project_valid(&staged))return 0;
    *s=staged;return 1;
}
#endif
