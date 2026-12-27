/* SPDX-License-Identifier: GPL-3.0-only */
#include "lfo_sync.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    rs_lfo_config_t cfg={1234567,0,32767,RS_LFO_SINE,0};
    for(unsigned div=1;div<=8;div++){
        rs_lfo_t l;rs_lfo_init(&l,1);rs_lfo_sync_t s={0};
        unsigned pulses=3u<<(div-1u);
        unsigned ticks=pulses*60000u/(120u*24u);
        /* 1/32 and 1/16 lengths can be fractional milliseconds; run
         * four cycles (exact integral duration) for all divisions. */
        ticks=pulses*60000u*4u/(120u*24u);
        for(unsigned i=0;i<ticks;i++)rs_lfo_sync_tick(&l,&s,&cfg,div<<1,120,RS_LFO_CLK_PLAY,0);
        assert(l.phase==0&&s.error==0);
        for(unsigned i=0;i<100;i++)rs_lfo_sync_tick(&l,&s,&cfg,div<<1,120,0,0);
        assert(l.phase==0);
        rs_lfo_init(&l,1);s=(rs_lfo_sync_t){0};
        for(unsigned i=0;i<pulses;i++){
            rs_lfo_sync_tick(&l,&s,&cfg,div<<1,120,RS_LFO_CLK_PLAY|RS_LFO_CLK_EXT|RS_LFO_CLK_PULSE,0);
            uint32_t p=l.phase;
            for(unsigned j=0;j<13;j++)rs_lfo_sync_tick(&l,&s,&cfg,div<<1,120,RS_LFO_CLK_PLAY|RS_LFO_CLK_EXT,0);
            assert(l.phase==p);
        }
        assert(l.phase==0&&s.error==0);
    }
    rs_lfo_t free,reference;rs_lfo_init(&free,17);reference=free;rs_lfo_sync_t s={0};
    for(unsigned i=0;i<10000;i++){
        assert(rs_lfo_sync_tick(&free,&s,&cfg,0,123,RS_LFO_CLK_RESET,0)==rs_lfo_tick(&reference,&cfg,0));
        assert(free.phase==reference.phase&&free.rng==reference.rng);
    }
    rs_lfo_t l;rs_lfo_init(&l,9);s=(rs_lfo_sync_t){0};
    const unsigned sync=4u<<1;
    rs_lfo_sync_tick(&l,&s,&cfg,sync,120,RS_LFO_CLK_PLAY,0);
    uint32_t before=l.phase;
    rs_lfo_sync_tick(&l,&s,&cfg,sync,240,RS_LFO_CLK_PLAY,0);
    assert(l.phase>before);
    assert(rs_lfo_sync_tick(&l,&s,&cfg,sync,240,RS_LFO_CLK_RESET,0)==0&&l.phase==0);
    uint32_t snaps[3]={3,3,3};
    assert(!rs_lfo_sync_trigger(&s,1u<<5,snaps)); /* stale key not retrigger */
    snaps[1]+=2;assert(!rs_lfo_sync_trigger(&s,1u<<5,snaps));
    snaps[0]+=2;assert(rs_lfo_sync_trigger(&s,1u<<5,snaps));
    assert(!rs_lfo_sync_trigger(&s,1u<<5,snaps));
    assert(!rs_lfo_sync_trigger(&s,2u<<5,snaps));
    snaps[1]+=2;assert(rs_lfo_sync_trigger(&s,2u<<5,snaps));
    assert(!rs_lfo_sync_trigger(&s,3u<<5,snaps));
    snaps[2]+=2;assert(rs_lfo_sync_trigger(&s,3u<<5,snaps));
    assert(rs_lfo_sync_tick(&l,&s,&cfg,sync,120,0,1)==0&&l.phase==0);
    assert(rs_lfo_flags_valid(127)==0&&rs_lfo_flags_valid(128)==0&&rs_lfo_flags_valid(0x71));
    cfg.waveform=RS_LFO_HOLD;rs_lfo_init(&l,9);s=(rs_lfo_sync_t){0};
    int16_t held=l.held;uint32_t rng=l.rng;
    for(unsigned i=0;i<2;i++){
        assert(rs_lfo_sync_tick(&l,&s,&cfg,2,120,7,0)==held);
        assert(l.rng==rng);
    }
    assert(rs_lfo_sync_tick(&l,&s,&cfg,2,120,7,0)==held);
    assert(l.phase==0&&l.rng!=rng);
    puts("PASS all eight divisions, exact 24-PPQN and internal phase, stop/continue, change tempo, trigger isolation, S&H wrap and free-run identity");
}
