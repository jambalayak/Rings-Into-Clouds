/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise native project metadata and active global timing/routing settings.
 * Retired G_MIDI/G_SYNC placeholders are deliberately excluded. */
#ifndef RIC_GLOBAL_PROJECT_CODEC_H
#define RIC_GLOBAL_PROJECT_CODEC_H
#include <stdint.h>
#include <stddef.h>
#define RIC_GLOBAL_PROJECT_CODEC_VERSION 1u
#define RIC_GLOBAL_PROJECT_NAME_SIZE 12u
#define RIC_GLOBAL_PROJECT_CODEC_SIZE 22u
typedef struct {
 uint8_t name[RIC_GLOBAL_PROJECT_NAME_SIZE];
 uint16_t bpm;
 uint8_t swing, clock;
 int16_t tune;
 uint8_t midi_route, track_channel[2], reserved;
} ric_global_project_state_t;
static inline void ric_global_put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline uint16_t ric_global_get16(const uint8_t *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static inline int ric_global_project_valid(const ric_global_project_state_t *s)
{
 unsigned i;int ended=0;
 if(!s||s->bpm<40u||s->bpm>240u||s->swing>100u||s->clock>2u||s->tune < -50||s->tune > 50||s->midi_route>5u||s->track_channel[0]>17u||s->track_channel[1]>17u||s->reserved!=0u)return 0;
 for(i=0;i<RIC_GLOBAL_PROJECT_NAME_SIZE;i++){uint8_t c=s->name[i];if(!c){ended=1;continue;}if(ended||c<32u||c>126u||(c>='a'&&c<='z'))return 0;}
 return 1;
}
static inline int ric_global_project_encode(uint8_t *out,size_t cap,const ric_global_project_state_t *s)
{
 unsigned i;if(!out||cap<RIC_GLOBAL_PROJECT_CODEC_SIZE||!ric_global_project_valid(s))return 0;
 for(i=0;i<RIC_GLOBAL_PROJECT_NAME_SIZE;i++)out[i]=s->name[i];
 ric_global_put16(out+12,s->bpm);out[14]=s->swing;out[15]=s->clock;ric_global_put16(out+16,(uint16_t)s->tune);out[18]=s->midi_route;out[19]=s->track_channel[0];out[20]=s->track_channel[1];out[21]=s->reserved;return 1;
}
static inline int ric_global_project_decode(const uint8_t *in,size_t n,ric_global_project_state_t *s)
{
 ric_global_project_state_t staged;unsigned i;if(!in||!s||n!=RIC_GLOBAL_PROJECT_CODEC_SIZE)return 0;
 for(i=0;i<RIC_GLOBAL_PROJECT_NAME_SIZE;i++)staged.name[i]=in[i];
 staged.bpm=ric_global_get16(in+12);staged.swing=in[14];staged.clock=in[15];staged.tune=(int16_t)ric_global_get16(in+16);staged.midi_route=in[18];staged.track_channel[0]=in[19];staged.track_channel[1]=in[20];staged.reserved=in[21];
 if(!ric_global_project_valid(&staged)) return 0;
 *s=staged;
 return 1;
}
#endif
