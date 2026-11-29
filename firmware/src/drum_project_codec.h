/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise native project codec for the dedicated eight-lane DRUM part.
 * Live drum voices, lane owners, metal sources and choke/envelope history reset on load. */
#ifndef RIC_DRUM_PROJECT_CODEC_H
#define RIC_DRUM_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#define RIC_DRUM_PROJECT_CODEC_VERSION 1u
#define RIC_DRUM_LANE_COUNT 8u
#define RIC_DRUM_STEP_COUNT 64u
#define RIC_DRUM_STEP_BYTES 11u
#define RIC_DRUM_PARAMS_BYTES 16u
#define RIC_DRUM_PROJECT_CODEC_SIZE (RIC_DRUM_PARAMS_BYTES + RIC_DRUM_STEP_COUNT * RIC_DRUM_STEP_BYTES)
#define RIC_DRUM_KIT_COUNT 12u
#define RIC_DRUM_CONDITION_LAST 112u
typedef struct {
    uint8_t engine_params[8];
    uint8_t lane_level[RIC_DRUM_LANE_COUNT];
    struct {
        uint8_t note[4], n, time, flags, velocity, hit, accent, probability;
    } step[RIC_DRUM_STEP_COUNT];
} ric_drum_project_state_t;
static inline int ric_drum_project_valid(const ric_drum_project_state_t *s)
{
    unsigned i,j;
    if(!s||s->engine_params[0]>=RIC_DRUM_KIT_COUNT||
       s->engine_params[1]>127u||s->engine_params[2]>127u||
       s->engine_params[3]>127u||s->engine_params[4]>127u||
       s->engine_params[5]>127u||s->engine_params[6]>1u||
       s->engine_params[7]>127u)return 0;
    for(i=0;i<RIC_DRUM_LANE_COUNT;i++)if(s->lane_level[i]>127u)return 0;
    for(i=0;i<RIC_DRUM_STEP_COUNT;i++){
        if(s->step[i].n>4u||s->step[i].time>2u||
           s->step[i].velocity>127u||s->step[i].probability>RIC_DRUM_CONDITION_LAST||
           (s->step[i].accent&(uint8_t)~s->step[i].hit))return 0;
        for(j=0;j<4u;j++)if(s->step[i].note[j]>127u)return 0;
    }
    return 1;
}
static inline int ric_drum_project_encode(uint8_t *out,size_t cap,const ric_drum_project_state_t *s)
{
    unsigned i;size_t o=0;
    if(!out||cap<RIC_DRUM_PROJECT_CODEC_SIZE||!ric_drum_project_valid(s))return 0;
    for(i=0;i<8u;i++)out[o++]=s->engine_params[i];
    for(i=0;i<RIC_DRUM_LANE_COUNT;i++)out[o++]=s->lane_level[i];
    for(i=0;i<RIC_DRUM_STEP_COUNT;i++){
        unsigned j;
        for(j=0;j<4u;j++)out[o++]=s->step[i].note[j];
        out[o++]=s->step[i].n;out[o++]=s->step[i].time;out[o++]=s->step[i].flags;
        out[o++]=s->step[i].velocity;out[o++]=s->step[i].hit;out[o++]=s->step[i].accent;
        out[o++]=s->step[i].probability;
    }
    return o==RIC_DRUM_PROJECT_CODEC_SIZE;
}
static inline int ric_drum_project_decode(const uint8_t *in,size_t n,ric_drum_project_state_t *s)
{
    ric_drum_project_state_t staged;unsigned i;size_t o=0;
    if(!in||!s||n!=RIC_DRUM_PROJECT_CODEC_SIZE)return 0;
    for(i=0;i<8u;i++)staged.engine_params[i]=in[o++];
    for(i=0;i<RIC_DRUM_LANE_COUNT;i++)staged.lane_level[i]=in[o++];
    for(i=0;i<RIC_DRUM_STEP_COUNT;i++){
        unsigned j;
        for(j=0;j<4u;j++)staged.step[i].note[j]=in[o++];
        staged.step[i].n=in[o++];staged.step[i].time=in[o++];staged.step[i].flags=in[o++];
        staged.step[i].velocity=in[o++];staged.step[i].hit=in[o++];staged.step[i].accent=in[o++];
        staged.step[i].probability=in[o++];
    }
    if(o!=n||!ric_drum_project_valid(&staged))return 0;
    *s=staged;return 1;
}
#endif
