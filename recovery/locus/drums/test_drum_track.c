#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "drum_track.h"
/* Golden hashes from the approved nine-kit Stage 4 PCM (original IDs 0, 1, 8).
 * Entire 12-second output of each lane, including its natural release. */
static const uint64_t golden[3][8] = {
    {0xb7f0a0b89a04cbfeULL, 0x0971425962886839ULL, 0xdad8f967fd231017ULL, 0x10b8bef05230f05fULL, 0x217be5cbf3586fc6ULL, 0xc73a5db1d0206c14ULL, 0x9403972de7cbe2bcULL, 0xa383b5927b669150ULL},
    {0xd246125e932f7e2cULL, 0x336430e306012cedULL, 0xe3fd01c488bc1a4eULL, 0x17acdd8b9439e896ULL, 0xccf84134e8238ab9ULL, 0x689d78693798b1f4ULL, 0xf4b556f0a5fe08aaULL, 0xedb6ec4af8c11209ULL},
    {0xc3f73ac69b0a4a01ULL, 0x0931f84dbce5e9fdULL, 0x971e22ef3c17f827ULL, 0x60d9f2f214014fadULL, 0x8e81f57caf69dd2eULL, 0x9941ef550b06bb40ULL, 0xff867eba2564dad5ULL, 0xbaf40d8373278e27ULL},
};
int main(void) {
    assert(DV_NKIT==2);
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
            uint64_t hash=UINT64_C(14695981039346656037);
            for (unsigned t=0;t<12000;t++) {
                rs_drums_render(&d,out);
                if (!t) memcpy(first,out,sizeof(out));
                for (unsigned i=0;i<48;i++) {
                    hash=(hash^(uint32_t)out[i])*UINT64_C(1099511628211);
                    int a=abs(out[i]); assert(a<32768); if(a>peak) peak=a;
                }
            }
            assert(peak>100);
            assert(hash==golden[kit][lane]);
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
    printf("state %zu bytes; all 24 defaults bit-identical to approved Stage 4, retriggers, choke and sum passed\n",sizeof(d));
}

