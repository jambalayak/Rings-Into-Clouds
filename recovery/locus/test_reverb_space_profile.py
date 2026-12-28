#!/usr/bin/env python3
"""Compare exact 9J and 9K FDN response, then run production mixer regressions."""
import os,subprocess,sys
from pathlib import Path
import reverb_space_profile as s
import test_fx_panel_profile as fx

PROBE=r'''
#include "reference.h"
#include "tuned.h"
#include <cmath>
#include <cstdio>
#include <cassert>
#include <algorithm>
static_assert(sizeof(MasterReverb)==sizeof(ReferenceReverb),"FDN storage grew");
struct Measurements { double rms[18]={}; double side=0,mid=0,peak=0; };
template<class R> Measurements measure(float decay) {
    R r;r.Reset();Measurements m;unsigned rng=1;float l,h;
    for(int i=0;i<48000*18;i++) {
        rng=rng*1664525u+1013904223u;
        // Deterministic instrument-like low tone plus broadband excitation.
        const float in=i<48000?0.15f*std::sin(6.28318530718*110*i/48000)+
            0.12f*(static_cast<int>(rng>>16)-32768)/32768.f:0.f;
        r.Process(in,in,i<48000?1.f:0.f,decay,&l,&h);
        assert(std::isfinite(l)&&std::isfinite(h));
        m.peak=std::max(m.peak,(double)std::max(std::abs(l),std::abs(h)));
        if(i>=24000&&i<48000){m.mid+=(l+h)*(l+h);m.side+=(l-h)*(l-h);}
        m.rms[i/48000]+=l*l+h*h;
        if(i%48==47)r.MaybeSleep();
    }
    for(auto& x:m.rms)x=std::sqrt(x/96000);
    return m;
}
int main(){
    const auto a=measure<ReferenceReverb>(1),b=measure<MasterReverb>(1),c=measure<MasterReverb>(0.5f);
    printf("reference/new wet RMS second 1: %.8f %.8f; second 5: %.8f %.8f; second 8: %.8f %.8f\n",
           a.rms[1],b.rms[1],a.rms[5],b.rms[5],a.rms[8],b.rms[8]);
    printf("reference/new stereo S/M ratio: %.4f %.4f\n",std::sqrt(a.side/a.mid),std::sqrt(b.side/b.mid));
    assert(b.rms[5]>a.rms[5]*4 && b.rms[8]>0.001 && b.rms[8]>c.rms[8]);
    assert(b.rms[0]>a.rms[0]*1.2 && std::sqrt(b.side/b.mid)>std::sqrt(a.side/a.mid)*1.05);
    assert(b.mid>0 && b.peak<1.f);
    // Sustained full input, max decay, then close send. Stay finite/bounded
    // and eventually go completely cold; no permanent self-oscillation.
    MasterReverb loud;loud.Reset();float l,h;unsigned rng=19;
    for(int i=0;i<48000*90;++i){
        rng=rng*1664525u+1013904223u;
        const float x=i<48000*5?((int)(rng>>16)-32768)/32768.f:0.f;
        loud.Process(x,x,i<48000*5?1.f:0.f,1.f,&l,&h);
        assert(std::isfinite(l)&&std::isfinite(h)&&std::abs(l)<4.5f&&std::abs(h)<4.5f);
        if(i%48==47)loud.MaybeSleep();
    }
    assert(loud.cold&&l==0.f&&h==0.f);
    puts("PASS longer tail, increased stereo side, intact mono return, bounded feedback and exact zero-state sleep");
}
'''

def main(root):
    s.verify(root)
    work=root/"build/rs-reverb-space";work.mkdir(parents=True,exist_ok=True)
    source=(Path(__file__).parent/"master_reverb.h").read_bytes()
    (work/"reference.h").write_bytes(source.replace(b"struct MasterReverb",b"struct ReferenceReverb"))
    (work/"tuned.h").write_bytes(s.tune_fdn(source))
    (work/"probe.cc").write_text(PROBE)
    subprocess.run([os.environ.get("CXX","c++"),"-std=c++17","-O2","-Wall","-Wextra","-Werror","-fsanitize=undefined","-fno-sanitize-recover=all",str(work/"probe.cc"),"-o",str(work/"probe")],check=True)
    subprocess.run([str(work/"probe")],check=True)
    # Original Stage 9J harness against the 9J baseline and tuned variant.
    # Same controls, preset and traces; no change to the older test/source.
    fx.s=s
    fx.main(root)
    print("PASS Stage 9K production mixer against Stage 9J exact dry reference")
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
