/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <string.h>
#include "sequence_project_codec.h"
int main(void){
    uint8_t wire[RIC_SEQUENCE_PROJECT_CODEC_SIZE];
    ric_sequence_project_state_t a,b,sentinel;
    size_t i;memset(&a,0,sizeof a);
    for(i=0;i<64u;i++){a.rings_step[i].note[0]=(uint8_t)(48u+i%24u);a.rings_step[i].n=1u;a.rings_step[i].velocity=100u;a.rings_step[i].probability=(uint8_t)(i%113u);}
    a.rings=(ric_sequence_timing_t){16,2,23,64,1,0};
    a.drums=(ric_sequence_timing_t){32,3,50,96,0,0};
    assert(ric_sequence_project_valid(&a));
    assert(ric_sequence_project_encode(wire,sizeof wire,&a));
    assert(ric_sequence_project_decode(wire,sizeof wire,&b));
    assert(!memcmp(&a,&b,sizeof a));
    sentinel=b;assert(!ric_sequence_project_decode(wire,sizeof wire-1u,&b));assert(!memcmp(&sentinel,&b,sizeof b));
    a.rings.length=0;assert(!ric_sequence_project_encode(wire,sizeof wire,&a));a.rings.length=16;
    a.rings.division=9;assert(ric_sequence_project_valid(&a));a.rings.division=10;assert(!ric_sequence_project_valid(&a));a.rings.division=31;assert(!ric_sequence_project_valid(&a));a.rings.division=2;
    a.drums.division=10;assert(!ric_sequence_project_valid(&a));a.drums.division=3;
    a.drums.quantize=2;assert(!ric_sequence_project_valid(&a));a.drums.quantize=0;
    a.rings.reserved=1;assert(!ric_sequence_project_valid(&a));a.rings.reserved=0;
    a.rings_step[0].hit=1;assert(!ric_sequence_project_valid(&a));
    return 0;
}