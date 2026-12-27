#include "lfo.h"
#include "cv.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    rs_lfo_t bank[4],ref[4];rs_lfo_bank_init(bank,123);rs_lfo_bank_init(ref,123);
    rs_lfo_config_t c[4]={{0x40000000u,0,32767,RS_LFO_SINE,0},
                        {0x20000000u,0,32767,RS_LFO_TRI,0},
                        {0x10000000u,0,32767,RS_LFO_HOLD,0},
                        {0x80000000u,0,32767,RS_LFO_SQUARE,1}};
    int16_t a[4],b[4];
    const int16_t sine[4]={0,32767,0,-32767};
    for(unsigned i=0;i<256;i++){
        rs_lfo_bank_tick(bank,c,i==77?2u:0,a);
        rs_lfo_bank_tick(ref,c,0,b);
        assert(a[0]==sine[i%4]&&a[0]==b[0]&&a[2]==b[2]&&a[3]==b[3]);
        assert(a[3]==(i%2?0:32767));
        if(i==77)assert(a[1]==0);
    }
    assert(bank[0].rng!=bank[2].rng);
    rs_lfo_config_t z={0,0x40000000u,0,RS_LFO_SINE,0};
    assert(rs_lfo_tick(&bank[0],&z,1)==0);
    assert(rs_lfo_wave(0,RS_LFO_SAW,0)==-32767);
    assert(rs_lfo_wave(0xffffffffu,RS_LFO_SAW,0)==32767);
    assert(rs_lfo_wave(0x40000000u,RS_LFO_TRI,0)==32767);
    rs_cv_t m,copy;rs_cv_init(&m);
    int16_t src[RS_CV_SOURCES]={0};int32_t sum[RS_CV_DESTINATIONS];
    rs_cv_sum(&m,src,3,sum);
    for(int i=0;i<RS_CV_DESTINATIONS;i++)assert(!sum[i]&&rs_cv_effective(i,123,sum[i])==123);
    assert(rs_cv_set(&m,RS_CV_ENV,RS_CV_RES_BRIGHT,50));
    assert(rs_cv_set(&m,RS_CV_ENV,RS_CV_SKY_POS,100));
    assert(rs_cv_set(&m,RS_CV_LFO1,RS_CV_RES_BRIGHT,-25));
    assert(rs_cv_set(&m,RS_CV_LFO1,RS_CV_RES_FREQ,100));
    src[RS_CV_ENV]=src[RS_CV_LFO1]=32767;
    for(unsigned model=0;model<5;model++){
        rs_cv_sum(&m,src,model,sum);
        assert(rs_cv_effective(RS_CV_RES_BRIGHT,400,sum[RS_CV_RES_BRIGHT])==(model==3?650:150));
        assert(rs_cv_effective(RS_CV_SKY_POS,0,sum[RS_CV_SKY_POS])==1000);
        assert(rs_cv_effective(RS_CV_RES_FREQ,0,sum[RS_CV_RES_FREQ])==12);
    }
    assert(rs_cv_set(&m,RS_CV_LFO1,RS_CV_RES_BRIGHT,-50)&&m.count==4);
    rs_cv_sum(&m,src,3,sum);assert(sum[RS_CV_RES_BRIGHT]==0);
    assert(rs_cv_set(&m,RS_CV_LFO1,RS_CV_RES_BRIGHT,0)&&m.count==3);
    assert(rs_cv_validate(&m));
    copy=m;assert(!rs_cv_set(&m,RS_CV_SOURCES,0,100)&&!rs_cv_set(&m,0,RS_CV_DESTINATIONS,100)&&!rs_cv_set(&m,0,0,101));
    assert(!memcmp(&m,&copy,sizeof(m)));
    for(unsigned i=0;i<RS_CV_SOURCES&&m.count<RS_CV_CAPACITY;i++)
        for(unsigned j=0;j<RS_CV_DESTINATIONS&&m.count<RS_CV_CAPACITY;j++)if(i!=RS_CV_ENV&&j!=RS_CV_RES_BRIGHT)assert(rs_cv_set(&m,i,j,100));
    assert(m.count==RS_CV_CAPACITY&&rs_cv_validate(&m));
    copy=m;assert(!rs_cv_set(&m,RS_CV_ENV,RS_CV_SKY_FB,100));assert(!memcmp(&copy,&m,sizeof(m)));
    assert(rs_cv_effective(RS_CV_RES_FREQ,23,3276700)==24);
    assert(rs_cv_effective(RS_CV_SKY_PITCH,-23,-3276700)==-24);
    assert(rs_cv_effective(RS_CV_RES_POS,1,-3276700)==0);
    assert(rs_cv_effective(RS_CV_RES_POS,999,3276700)==1000);
    /* Verify target-friendly arithmetic against independent 64-bit reference. */
    for(int d=0;d<RS_CV_DESTINATIONS;d++)for(int32_t n=-78640800;n<78640800;n+=101111){
        int pitch=d==RS_CV_RES_FREQ||d==RS_CV_SKY_PITCH;
        int base=pitch?3:400,lo=pitch?-24:0,hi=pitch?24:1000;
        int64_t x=(int64_t)n*(pitch?12:1000);
        int32_t expect=base+(int32_t)((x+(x<0?-1638350:1638350))/3276700);
        if(expect<lo)expect=lo;
        if(expect>hi)expect=hi;
        assert(rs_cv_effective(d,base,n)==expect);
    }
    m.route[1]=m.route[0];assert(!rs_cv_validate(&m));
    printf("PASS four independent LFOs, reset/phase/depth/polarity, signed CV fan-in/out, FM-only ENV guard, clamps and capacity; LFO bank %zu bytes, route bank %zu bytes\n",sizeof(bank),sizeof(m));
}
