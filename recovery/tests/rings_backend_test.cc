/* SPDX-License-Identifier: MPL-2.0 */
#include "../rings/rings_backend.h"
#include "rings/dsp/part.h"
#include "stmlib/utils/random.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    static rings::Part reference;
    static uint16_t reverb[32768];
    const rings::Patch patch = {0.3f, 0.6f, 0.65f, 0.3f};
    rings::PerformanceState perf = {};
    perf.internal_exciter = true; perf.note = 60.0f;
    reference.Init(reverb); reference.set_polyphony(1);
    reference.set_model(rings::RESONATOR_MODEL_STRING);
    static float in[24], out[24], aux[24], golden_l[48024], golden_r[48024];
    stmlib::Random::Seed(123);
    for (unsigned i=0;i<48024;i+=24){
        perf.strum = i==0;
        reference.Process(perf,patch,in,out,aux,24);
        for(unsigned j=0;j<24;j++){golden_l[i+j]=out[j];golden_r[i+j]=aux[j];}
    }
    sky_rings_init();
    float l,r;sky_rings_sample(&l,&r);assert(l==0 && r==0);
    stmlib::Random::Seed(123);sky_rings_note(60);
    double energy=0,tail=0,stereo=0; unsigned pos=0,phase=0;
    for(unsigned i=0;i<44100;i++){
        sky_rings_sample(&l,&r);
        assert(std::isfinite(l)&&std::isfinite(r));
        const float a=(float)phase*(1.0f/147.0f);
        assert(l==golden_l[pos]+(golden_l[pos+1]-golden_l[pos])*a);
        assert(r==golden_r[pos]+(golden_r[pos+1]-golden_r[pos])*a);
        energy+=l*l+r*r;stereo+=(l-r)*(l-r);
        if(i>22050)tail+=l*l+r*r;
        phase+=160;while(phase>=147){phase-=147;++pos;}
    }
    assert(pos==48000 && phase==0 && energy>0.001 && tail>0.000001 && stereo>0.000001);
    printf("Rings STRING original Part + temporary linear SRC: 44100 stereo frames exact to native reference, energy %.6f tail %.6f stereo %.6f\n",energy,tail,stereo);
}
