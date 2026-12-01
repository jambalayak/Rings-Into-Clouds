/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <string.h>
#include "song_chain_project_codec.h"
int main(void)
{
    ric_song_chain_state_t a={0},b,keep;
    uint8_t wire[RIC_SONG_CHAIN_MAX_SIZE],bad[RIC_SONG_CHAIN_MAX_SIZE];
    size_t n=0,i;
    a.count=16;
    for(i=0;i<16;i++){a.row[i].rings_slot=(uint8_t)(i%5);a.row[i].drums_slot=(uint8_t)((i+2)%5);a.row[i].repeat=(uint8_t)(i+1u);}
    assert(ric_song_chain_encode(wire,sizeof wire,&a,&n));
    assert(n==RIC_SONG_CHAIN_PROJECT_CODEC_SIZE);
    memset(&b,0xA5,sizeof b);
    assert(ric_song_chain_decode(wire,n,&b));
    assert(!memcmp(&a,&b,sizeof a));
    keep=b;
    assert(!ric_song_chain_decode(wire,n-1u,&b));
    assert(!memcmp(&keep,&b,sizeof b));
    memcpy(bad,wire,n);bad[0]=17;
    assert(!ric_song_chain_decode(bad,n,&b));
    memcpy(bad,wire,n);bad[1]=5;
    assert(!ric_song_chain_decode(bad,n,&b));
    memcpy(bad,wire,n);bad[2]=5;
    assert(!ric_song_chain_decode(bad,n,&b));
    memcpy(bad,wire,n);bad[3]=0;
    assert(!ric_song_chain_decode(bad,n,&b));
    memcpy(bad,wire,n);bad[3]=17;
    assert(!ric_song_chain_decode(bad,n,&b));
    assert(!ric_song_chain_encode(wire,1u,&a,&n));
    a.count=0;assert(ric_song_chain_encode(wire,sizeof wire,&a,&n)&&n==RIC_SONG_CHAIN_PROJECT_CODEC_SIZE);
    assert(ric_song_chain_decode(wire,n,&b)&&b.count==0);
    wire[48]=1u;assert(!ric_song_chain_decode(wire,n,&b));
    return 0;
}
