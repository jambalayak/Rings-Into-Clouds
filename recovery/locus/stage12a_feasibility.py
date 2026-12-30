#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12A: pinned, isolated native size/host DSP feasibility probe.
No production overlay, audio route, UI, preset, or installer is modified.
"""
import argparse, importlib.util, json, os, re, subprocess, sys
from pathlib import Path
UPSTREAM="08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4"
BASE_SHA="a1fbafd473a3da456b94df57dbc14970d8dbeb5dfa9eabcdad36089f3511642d"
FILES=("string_synth_part.h","string_synth_part.cc","string_synth_voice.h",
       "string_synth_oscillator.h","string_synth_envelope.h","fx/chorus.h","fx/ensemble.h")
SIZE_SOURCE=r'''
#include "rings/dsp/part.h"
#include "rings/dsp/string_synth_part.h"
extern "C" {
unsigned char rs_probe_part[sizeof(rings::Part)];
unsigned char rs_probe_b[sizeof(rings::StringSynthPart)];
unsigned char rs_probe_modal[sizeof(rings::Resonator)*rings::kMaxPolyphony];
unsigned char rs_probe_fm[sizeof(rings::FMVoice)*rings::kMaxPolyphony];
unsigned char rs_probe_strings[sizeof(rings::String)*rings::kNumStrings];
unsigned char rs_probe_voice[sizeof(rings::StringSynthVoice<rings::kNumHarmonics>)];
unsigned char rs_probe_block[sizeof(float)*rings::kMaxBlockSize];
}
'''
HOST_SOURCE=r'''
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include "rings/dsp/part.h"
#include "rings/dsp/string_synth_part.h"
static rings::Part a;
static rings::StringSynthPart b;
static uint16_t fx_mem[32768];
static float in[rings::kMaxBlockSize],l[rings::kMaxBlockSize],r[rings::kMaxBlockSize];
static rings::PerformanceState state(unsigned i){
    rings::PerformanceState s={};
    s.strum=(i%128)==0; s.internal_exciter=true; s.internal_note=true;
    s.note=48.f+(i/128)%12; s.tonic=0; s.fm=0; s.chord=(i/128)%11;
    return s;
}
static rings::Patch patch(){
    rings::Patch p={};p.structure=.43f;p.brightness=.62f;p.damping=.78f;p.position=.55f;return p;
}
template<class Engine> static double test(Engine& x,unsigned blocks,bool check,double& energy){
    energy=0;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<blocks;i++){
        auto s=state(i);auto p=patch();
        x.Process(s,p,in,l,r,rings::kMaxBlockSize);
        for(unsigned k=0;k<rings::kMaxBlockSize;k++){
            if(check){assert(std::isfinite(l[k]));assert(std::isfinite(r[k]));}
            energy+=double(l[k])*l[k]+double(r[k])*r[k];
        }
    }
    auto elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    assert(energy>1e-8);
    return elapsed/blocks;
}
int main(){
    static const unsigned polys[]={1,2,4};
    for(unsigned m=0;m<5;m++)for(unsigned p:polys){
        a.Init(nullptr);a.set_model(static_cast<rings::ResonatorModel>(m));a.set_polyphony(p);a.Configure();
        double energy;double us=test(a,2048,true,energy);
        std::printf("A %u %u %.5f %.9g\n",m,p,us,energy);
    }
    // Full upstream string synth, zero external audio, original shared FX buffer.
    for(unsigned m=0;m<6;m++)for(unsigned p:polys){
        b.Init(fx_mem);b.set_polyphony(p);b.set_fx(static_cast<rings::FxType>(m));
        double energy;double us=test(b,2048,true,energy);
        std::printf("B %u %u %.5f %.9g\n",m,p,us,energy);
    }
    // Isolated formant-only candidate: no delay allocation or external audio.
    // In this probe only, Init(NULL) skips delay initialization and chooses formant.
    for(unsigned m: {0u,3u})for(unsigned p:polys){
        b.Init(nullptr);b.set_polyphony(p);b.set_fx(static_cast<rings::FxType>(m));
        double energy;double us=test(b,2048,true,energy);
        std::printf("F %u %u %.5f %.9g\n",m,p,us,energy);
    }
}
'''
def write(path,data):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(data)
def main(root,upstream):
    assert subprocess.check_output(["git","-C",str(upstream),"rev-parse","HEAD"],text=True).strip()==UPSTREAM
    base=json.loads((root/"build/resonant-sky-reference.json").read_text())
    assert base["app_sha256"]==BASE_SHA and base["ram_free"]==4108 and base["pool_free"]==8652
    work=root/"build/stage12a";work.mkdir(parents=True,exist_ok=True)
    include=work/"include";dsp=include/"rings/dsp"
    for name in FILES:
        content=(upstream/"rings/dsp"/name).read_text()
        assert "Permission is hereby granted" in content,name
        write(dsp/name,content)
    # In the private probe only, guard NULL FX buffer. Never touch upstream or reference.
    p=dsp/"string_synth_part.cc";src=p.read_text()
    init="  reverb_.Init(reverb_buffer);\n  chorus_.Init(reverb_buffer);\n  ensemble_.Init(reverb_buffer);"
    assert src.count(init)==1
    src=src.replace(init,"  clear_fx_ = false;\n  if (reverb_buffer) {\n"+init+"\n  } else {\n    fx_type_ = FX_FORMANT;\n  }")
    p.write_text(src)
    sizes=work/"sizes.cc";write(sizes,SIZE_SOURCE)
    host=work/"host.cc";write(host,HOST_SOURCE)
    vendor=root/"third_party/eurorack"
    spec=importlib.util.spec_from_file_location("build",root/"tools/build.py")
    build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app("locus");build.set_fs("48")
    inc=[f"-I{include}",f"-I{vendor}"]
    flags=[*build.CXXFLAGS,*build.rate_flags(),*inc]
    obj=work/"sizes.o";synth=work/"string_synth_part.o"
    build.tc("cxx",*flags,"-c",sizes,"-o",obj)
    build.tc("cxx",*flags,"-c",p,"-o",synth)
    syms=build.tc("common/bin/objdump","-t",obj)
    (work/"native-symbols.txt").write_text(syms)
    keys=("part","b","modal","fm","strings","voice","block")
    measured={}
    for k in keys:
        lines=[l.split() for l in syms.splitlines() if l.split() and l.split()[-1]=="rs_probe_"+k]
        assert len(lines)==1,(k,syms)
        measured[k]=int(lines[0][-2],16)
    assert measured["strings"]>=98304 and measured["block"]==96
    sections=build.tc("common/bin/objdump","-h",synth)
    (work/"native-engine-sections.txt").write_text(sections)
    # These are object sections, not a claimed final linked flash delta.
    obj_code=0
    for line in sections.splitlines():
        m=re.match(r"\s*\d+\s+(\.text\S*|\.rodata\S*)\s+([0-9a-fA-F]+)\s+",line)
        if m:obj_code+=int(m[2],16)
    sources=[p,*[vendor/"rings/dsp"/n for n in ("part.cc","fm_voice.cc","resonator.cc","string.cc")],
             vendor/"rings/resources.cc",vendor/"stmlib/dsp/units.cc",vendor/"stmlib/utils/random.cc",
             vendor/"stmlib/dsp/atan.cc"]
    cxx=os.environ.get("CXX","clang++")
    common=[cxx,"-O2","-std=c++11","-DTEST","-DFW_FS48=1",f"-I{root/'firmware/sys'}",*inc,str(host),*map(str,sources),"-lm"]
    # Sanitized run checks actual finite non-silent output in all cases; separate
    # optimized timing is host-relative only and never substituted for AC79 cycles.
    subprocess.run([*common,"-fsanitize=address,undefined","-fno-sanitize=shift-base","-fno-sanitize-recover=undefined","-o",str(work/"host-sanitized")],check=True)
    subprocess.run([str(work/"host-sanitized")],check=True)
    subprocess.run([*common,"-o",str(work/"host-bench")],check=True)
    raw=subprocess.check_output([str(work/"host-bench")],text=True)
    (work/"host-bench.txt").write_text(raw)
    rows=[]
    for line in raw.splitlines():
        engine,mode,poly,us,energy=line.split()
        rows.append(dict(engine=engine,model=int(mode),polyphony=int(poly),host_us_per_block=float(us),energy=float(energy)))
    assert len(rows)==39
    # Keep the exact accepted reserves, not only the absolute linker limits.
    pool_headroom=base["pool_free"]-8192
    union_bound=measured["modal"]+measured["fm"] # static arithmetic upper bound, not a verified optimization
    cases=[]
    for name,delay in (("formant pair",0),("chorus",4096),("ensemble",8192),("all six original FX",65536)):
        required=measured["b"]+delay
        cases.append(dict(candidate=name,delay_bytes=delay,state_plus_delay_bytes=required,
            additional_pool_bytes_needed=max(0,required-pool_headroom),
            fits_preserving_8192_pool_reserve=required<=pool_headroom,
            fits_raw_pool=required<=base["pool_free"]))
    report=dict(source=UPSTREAM,baseline=base,measured_native_sizes=measured,native_object_code_and_rodata_bytes=obj_code,
        pool_headroom_above_8192=pool_headroom,ram_headroom_above_4096=base["ram_free"]-4096,
        mutually_exclusive_model_arrays_theoretical_reclaim_upper_bound=union_bound,
        candidates=cases,host_benchmark=rows,
        limitations=["No production dual-engine integration or real-time hardware/Harbor benchmark.",
        "Native state+delay is a lower bound, excludes routing, new controls/presets, mixer buffers and alignment.",
        "Formant-only candidate tested with no delay memory. Chorus/ensemble rows are storage estimates; original full FX tested with shared 64 KiB.",
        "Model-array union reclaim is arithmetic only; lifetime and audio regression tests required."])
    (work/"feasibility.json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))
    print("PASS native isolated object/state sizes, all six original FX, formant-only NULL buffer, 39 sanitized host cases")
if __name__=="__main__":
    ap=argparse.ArgumentParser();ap.add_argument("reference",type=Path);ap.add_argument("upstream",type=Path);a=ap.parse_args()
    main(a.reference.resolve(),a.upstream.resolve())
