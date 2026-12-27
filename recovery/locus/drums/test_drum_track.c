#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "drum_track.h"
int main(void) {
    static rs_drums_t d;
    int32_t out[48], first[48], second[48];
    assert(sizeof(d)<=2400);
    /* A4 is 440 Hz at 48 kHz, independent of the 44.1 kHz source. */
    assert(pitch_inc(69*16)==(uint32_t)(440.0/48000.0*4294967296.0));
    assert(rs_drums_init(&d,0));
    rs_drums_render(&d,out);
    for(unsigned i=0;i<48;i++) assert(out[i]==0);
    assert(!rs_drums_init(&d,DV_NKIT+1));
    assert(rs_drums_hit(&d,0,127));
    rs_drums_render(&d,first);
    assert(rs_drums_hit(&d,0,64));
    rs_drums_render(&d,second);
    for(unsigned i=0;i<48;i++) assert(second[i]==first[i]*64/127);

    for (unsigned kit=0;kit<=DV_NKIT;kit++) {
        for (unsigned lane=0;lane<DV_NLANE;lane++) {
            assert(rs_drums_init(&d,kit));
            assert(rs_drums_hit(&d,lane,127));
            int peak=0;
            for (unsigned t=0;t<12000;t++) {
                rs_drums_render(&d,out);
                if (!t) memcpy(first,out,sizeof(out));
                for (unsigned i=0;i<48;i++) {
                    int a=abs(out[i]); assert(a<32768); if(a>peak) peak=a;
                }
            }
            assert(peak>100);
            assert(!d.voice[lane].live && !d.voice[lane].trig);
            for (unsigned i=0;i<48;i++) assert(out[i]==0);
            assert(rs_drums_hit(&d,lane,127));
            rs_drums_render(&d,second);
            assert(!memcmp(first,second,sizeof(first)));
            printf("kit %u lane %u peak %d\n",kit,lane,peak);
        }
    }
    assert(rs_drums_init(&d,0));
    assert(!rs_drums_hit(&d,8,127)); assert(!rs_drums_hit(&d,0,128));
    assert(rs_drums_hit(&d,DV_HATO,127));
    for (unsigned t=0;t<50;t++) rs_drums_render(&d,out);
    assert(rs_drums_hit(&d,DV_HATC,127));
    for (unsigned t=0;t<20;t++) rs_drums_render(&d,out);
    assert(!d.voice[DV_HATO].live);
    for (unsigned i=0;i<DV_NLANE;i++) assert(rs_drums_hit(&d,i,127));
    for (unsigned t=0;t<1000;t++) {
        rs_drums_render(&d,out);
        for(unsigned i=0;i<48;i++) assert(abs(out[i])<8*32768);
    }
    for(unsigned kit=0;kit<=DV_NKIT;kit++) {
        assert(rs_drums_init(&d,kit));
        for(unsigned lane=0;lane<DV_NLANE;lane++) assert(rs_drums_hit(&d,lane,127));
        for(unsigned t=0;t<12000;t++) {
            rs_drums_render(&d,out);
            for(unsigned i=0;i<48;i++) assert(abs(out[i])<8*32768);
        }
        for(unsigned i=0;i<48;i++) assert(out[i]==0);
    }
    printf("state %zu bytes; all 72 defaults, retriggers, choke and sum passed\n",sizeof(d));
}
