/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise native codec for automation and parameter locks on the two live
 * parts only. place: bit 6 is live part (0 Rings, 1 Drums), bits 0..5 step.
 */
#ifndef RIC_MOTION_PROJECT_CODEC_H
#define RIC_MOTION_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#define RIC_MOTION_PROJECT_CODEC_VERSION 1u
#define RIC_MOTION_EVENT_MAX 128u
#define RIC_MOTION_EVENT_BYTES 3u
#define RIC_MOTION_PROJECT_CODEC_SIZE (4u + RIC_MOTION_EVENT_MAX * RIC_MOTION_EVENT_BYTES)
#define RIC_MOTION_LOCK 0x80u
#define RIC_MOTION_ID_MASK 0x7fu
typedef struct { uint8_t place, param; int8_t value; } ric_motion_event_t;
typedef struct {
    uint8_t count, on;
    ric_motion_event_t event[RIC_MOTION_EVENT_MAX];
} ric_motion_project_state_t;
static inline int ric_motion_project_valid(const ric_motion_project_state_t *s)
{
    unsigned i,j;
    if(!s||s->count>RIC_MOTION_EVENT_MAX||(s->on&0xfcu))return 0;
    for(i=0;i<s->count;i++){
        const ric_motion_event_t *e=&s->event[i];
        if((e->place>>6)>1u||e->value < -64 || e->value > 127)return 0;
        for(j=0;j<i;j++)
            if(s->event[j].place==e->place&&
               (s->event[j].param&RIC_MOTION_ID_MASK)==(e->param&RIC_MOTION_ID_MASK))return 0;
    }
    for(i=s->count;i<RIC_MOTION_EVENT_MAX;i++)
        if(s->event[i].place||s->event[i].param||s->event[i].value)return 0;
    return 1;
}
static inline int ric_motion_project_encode(uint8_t *out,size_t cap,const ric_motion_project_state_t *s)
{
    unsigned i;size_t o=0;
    if(!out||cap<RIC_MOTION_PROJECT_CODEC_SIZE||!ric_motion_project_valid(s))return 0;
    out[o++]=s->count;out[o++]=s->on;out[o++]=0;out[o++]=0;
    for(i=0;i<RIC_MOTION_EVENT_MAX;i++){
        out[o++]=s->event[i].place;out[o++]=s->event[i].param;out[o++]=(uint8_t)s->event[i].value;
    }
    return o==RIC_MOTION_PROJECT_CODEC_SIZE;
}
static inline int ric_motion_project_decode(const uint8_t *in,size_t n,ric_motion_project_state_t *out)
{
    ric_motion_project_state_t v;unsigned i;size_t o=0;
    if(!in||!out||n!=RIC_MOTION_PROJECT_CODEC_SIZE||in[2]||in[3])return 0;
    v.count=in[o++];v.on=in[o++];o+=2u;
    for(i=0;i<RIC_MOTION_EVENT_MAX;i++){
        v.event[i].place=in[o++];v.event[i].param=in[o++];
        { uint8_t raw=in[o++];v.event[i].value=(int8_t)(raw<=127u?(int)raw:(int)raw-256); }
    }
    if(o!=n||!ric_motion_project_valid(&v))return 0;
    *out=v;return 1;
}
#endif
