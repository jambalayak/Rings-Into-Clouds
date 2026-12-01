/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <string.h>
#include "motion_project_codec.h"
int main(void){
    uint8_t wire[RIC_MOTION_PROJECT_CODEC_SIZE];
    ric_motion_project_state_t a,b,sentinel;
    unsigned i;memset(&a,0,sizeof a);a.count=128u;a.on=3u;
    for(i=0;i<128u;i++){a.event[i].place=(uint8_t)(((i&1u)<<6)|(i>>1));a.event[i].param=(uint8_t)(i&0x7fu);a.event[i].value=(int8_t)((int)(i%100u)-50);}
    assert(ric_motion_project_valid(&a));
    assert(ric_motion_project_encode(wire,sizeof wire,&a));
    assert(ric_motion_project_decode(wire,sizeof wire,&b));
    assert(!memcmp(&a,&b,sizeof a));
    sentinel=b;assert(!ric_motion_project_decode(wire,sizeof wire-1u,&b));assert(!memcmp(&sentinel,&b,sizeof b));
    a.event[0].place=128u;assert(!ric_motion_project_valid(&a));a.event[0].place=0u;
    a.event[1].place=a.event[0].place;a.event[1].param=a.event[0].param;assert(!ric_motion_project_valid(&a));
    a.event[1].place=1u;a.event[1].param=1u;
    a.event[0].value=-65;assert(!ric_motion_project_valid(&a));
    return 0;
}