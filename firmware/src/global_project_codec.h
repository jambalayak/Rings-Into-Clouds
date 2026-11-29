/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise global metadata and clock configuration for native RIC projects. */
#ifndef RIC_GLOBAL_PROJECT_CODEC_H
#define RIC_GLOBAL_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#define RIC_GLOBAL_PROJECT_CODEC_VERSION 1u
#define RIC_GLOBAL_PROJECT_NAME_SIZE 12u
#define RIC_GLOBAL_PROJECT_CODEC_SIZE 20u
typedef struct {
    uint8_t name[RIC_GLOBAL_PROJECT_NAME_SIZE]; /* uppercase printable ASCII, zero padded */
    uint16_t bpm;       /* 40..240 */
    uint8_t swing;      /* 0..100 */
    uint8_t clock;      /* 0 internal, 1 USB, 2 TRS */
    int16_t tune;       /* -50..50 cents */
    uint8_t midi_input; /* 0 USB, 1 TRS */
    uint8_t midi_route; /* 0 CH1-4, 1 selected, 2..4 channel blocks, 5 per-part */
} ric_global_project_state_t;
static inline void ric_global_put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline uint16_t ric_global_get16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static inline int ric_global_project_valid(const ric_global_project_state_t *s)
{
    unsigned i; int ended=0;
    if(!s||s->bpm<40u||s->bpm>240u||s->swing>100u||s->clock>2u||
       s->tune < -50||s->tune > 50||s->midi_input>1u||s->midi_route>5u)return 0;
    for(i=0;i<RIC_GLOBAL_PROJECT_NAME_SIZE;i++){
        uint8_t c=s->name[i];
        if(!c){ended=1;continue;}
        if(ended||c<32u||c>126u||(c>='a'&&c<='z'))return 0;
    }
    return 1;
}
static inline int ric_global_project_encode(uint8_t *out,size_t cap,const ric_global_project_state_t *s)
{
    if(!out||cap<RIC_GLOBAL_PROJECT_CODEC_SIZE||!ric_global_project_valid(s))return 0;
    {unsigned i;for(i=0;i<RIC_GLOBAL_PROJECT_NAME_SIZE;i++)out[i]=s->name[i];}
    ric_global_put16(out+12,s->bpm);out[14]=s->swing;out[15]=s->clock;
    ric_global_put16(out+16,(uint16_t)s->tune);out[18]=s->midi_input;out[19]=s->midi_route;
    return 1;
}
static inline int ric_global_project_decode(const uint8_t *in,size_t n,ric_global_project_state_t *s)
{
    ric_global_project_state_t staged;
    if(!in||!s||n!=RIC_GLOBAL_PROJECT_CODEC_SIZE)return 0;
    {unsigned i;for(i=0;i<RIC_GLOBAL_PROJECT_NAME_SIZE;i++)staged.name[i]=in[i];}
    staged.bpm=ric_global_get16(in+12);staged.swing=in[14];staged.clock=in[15];
    staged.tune=(int16_t)ric_global_get16(in+16);staged.midi_input=in[18];staged.midi_route=in[19];
    if(!ric_global_project_valid(&staged))return 0;
    *s=staged;return 1;
}
#endif
