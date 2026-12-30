#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12B2: candidate R2 string synth, independent explicit control/event API.
R2 is silent until explicitly triggered. UI, routing and project persistence follow separately.
"""
import argparse, hashlib, importlib.util, json, math, os, struct, subprocess, sys, wave
from pathlib import Path
from stage12a_feasibility import UPSTREAM, FILES
from stage12b_memory import replace

R2_ENGINE=r'''
// Independently addressed R2 controls; integer UI-facing fields, all in DSP POOL.
struct R2Tick {
  int16_t v[LE_R2_COUNT];
  uint8_t note, strum;
};
struct R2Control {
  volatile int16_t v[LE_R2_COUNT];
  uint16_t events[16];
  volatile uint32_t w, r;
  uint8_t note, sounding;
};
R2Control r2_control FW_POOL;
alignas(8) uint8_t r2_mem[sizeof(rings::StringSynthPart)] FW_POOL;
float r2_zero[kRingsBlock] FW_POOL;
float r2_left[kRingsBlock] FW_POOL;
float r2_right[kRingsBlock] FW_POOL;

rings::StringSynthPart* r2_part() {
  return reinterpret_cast<rings::StringSynthPart*>(r2_mem);
}
void r2_init() {
  memset(&r2_control,0,sizeof(r2_control));
  memset(r2_mem,0,sizeof(r2_mem));
  memset(r2_zero,0,sizeof(r2_zero));
  new (r2_mem) rings::StringSynthPart;
  r2_part()->Init(nullptr);
  r2_control.note=60;
  r2_control.v[LE_R2_VOLUME]=500;
  r2_control.v[LE_R2_STRUCTURE]=400;
  r2_control.v[LE_R2_BRIGHTNESS]=600;
  r2_control.v[LE_R2_DAMPING]=650;
  r2_control.v[LE_R2_POSITION]=500;
}
void r2_take_tick(R2Tick* t) {
  for(int i=0;i<LE_R2_COUNT;++i)t->v[i]=r2_control.v[i];
  t->strum=0;
  if(r2_control.r!=r2_control.w) {
    const uint16_t e=r2_control.events[r2_control.r%16u];
    RING_PUBLISH();
    r2_control.r=r2_control.r+1;
    r2_control.note=e&127u;
    t->strum=(e>>8)&1u;
  }
  t->note=r2_control.note;
}
void r2_mix(const R2Tick& t, int k, float* left, float* right) {
  if(k==0 && t.strum)r2_control.sounding=1;
  if(!r2_control.sounding)return;
  auto* b=r2_part();
  b->set_polyphony(1<<t.v[LE_R2_POLY]);
  // The zero-delay candidate has two legal modes only.
  b->set_fx(t.v[LE_R2_FX] ? rings::FX_FORMANT_2 : rings::FX_FORMANT);
  rings::PerformanceState s={};
  s.internal_exciter=true;s.internal_note=true;
  s.note=t.note;s.tonic=t.v[LE_R2_TUNE];s.strum=(k==0 && t.strum);
  rings::Patch p={};
  p.structure=t.v[LE_R2_STRUCTURE]*.001f;
  p.brightness=t.v[LE_R2_BRIGHTNESS]*.001f;
  p.damping=t.v[LE_R2_DAMPING]*.001f;
  p.position=t.v[LE_R2_POSITION]*.001f;
  s.chord=static_cast<int32_t>(p.structure*(rings::kNumChords-1)+.5f);
  b->Process(s,p,r2_zero,r2_left,r2_right,kRingsBlock);
  const float gain=t.v[LE_R2_VOLUME]*.001f;
  // Default / muted R2 must never perturb even a bit of the existing R1 bus.
  if(gain!=0.f)for(int i=0;i<kRingsBlock;++i) {
    left[i]+=gain*r2_left[i];right[i]+=gain*r2_right[i];
  }
}
'''
R2_API=r'''
void le_r2_set(int index, int value) {
  if(index<0 || index>=LE_R2_COUNT)return;
  int lo=0, hi=1000;
  if(index==LE_R2_POLY)hi=2;
  if(index==LE_R2_FX)hi=1;
  if(index==LE_R2_TUNE){lo=-24;hi=24;}
  r2_control.v[index]=static_cast<int16_t>(std::min(std::max(lo,value),hi));
}
int le_r2_event(int note, int strum) {
  if(note<0 || note>127 || r2_control.w-r2_control.r>=16)return 0;
  r2_control.events[r2_control.w%16u]=static_cast<uint16_t>(note|(strum?256:0));
  RING_PUBLISH();
  r2_control.w=r2_control.w+1;
  return 1;
}
'''
def apply(root, upstream):
    assert subprocess.check_output(["git","-C",str(upstream),"rev-parse","HEAD"],text=True).strip()==UPSTREAM
    dsp=root/"third_party/eurorack/rings/dsp"
    for name in FILES:
        data=(upstream/"rings/dsp"/name).read_text()
        assert "Permission is hereby granted" in data,name
        target=dsp/name
        if target.exists():
            assert target.read_text()==data, ("existing vendor source differs",name)
        else:
            target.write_text(data)
    replace(dsp/"string_synth_part.cc",
        "  reverb_.Init(reverb_buffer);\n  chorus_.Init(reverb_buffer);\n  ensemble_.Init(reverb_buffer);",
        """  clear_fx_ = false;
  if (reverb_buffer) {
    reverb_.Init(reverb_buffer);
    chorus_.Init(reverb_buffer);
    ensemble_.Init(reverb_buffer);
  } else {
    fx_type_ = FX_FORMANT;
  }""")
    e=root/"firmware/apps/locus/locus_engine.cc"
    h=root/"firmware/apps/locus/locus.h"
    replace(h,"extern volatile int16_t le_param[LP_COUNT];", """extern volatile int16_t le_param[LP_COUNT];
/* R2 prototype API. Main-loop single producer; per-tick audio snapshots.
   No implicit R1 keyboard/Orbiter/MIDI route; no saved project layout change. */
enum { LE_R2_VOLUME, LE_R2_STRUCTURE, LE_R2_BRIGHTNESS, LE_R2_DAMPING,
       LE_R2_POSITION, LE_R2_TUNE, LE_R2_POLY, LE_R2_FX, LE_R2_COUNT };
void le_r2_set(int index, int value);
int le_r2_event(int note, int strum);""")
    replace(e,'#include "rings/dsp/part.h"','#include "rings/dsp/part.h"\n#include "rings/dsp/string_synth_part.h"\n#include <string.h>')
    replace(e,"struct Batch {",R2_ENGINE+"\nstruct Batch {")
    replace(e,"  RingsTick rt[kMaxBatch];","  RingsTick rt[kMaxBatch];\n  R2Tick r2[kMaxBatch];")
    replace(e,"      part->Process(ps, p, &res_in[k], &b->res_out[t][k], &b->res_aux[t][k], kRingsBlock);",
        """      part->Process(ps, p, &res_in[k], &b->res_out[t][k], &b->res_aux[t][k], kRingsBlock);
      r2_mix(b->r2[t],k,&b->res_out[t][k],&b->res_aux[t][k]);""")
    replace(e,"  part->Init(NULL);","  part->Init(NULL);\n  r2_init();")
    replace(e,"void le_event(uint32_t flags, int32_t note) {", R2_API+"\nvoid le_event(uint32_t flags, int32_t note) {")
    replace(e,"    take_tick(&b->rt[b->n], &b->lt[b->n]);","    take_tick(&b->rt[b->n], &b->lt[b->n]);\n    r2_take_tick(&b->r2[b->n]);")
    # Development simulator only: explicit R2 actions, no production UI or routing side effects.
    sh=root/"host/sim.c"
    replace(sh,"static int host_command(char *line)","extern void le_r2_set(int index,int value);\nextern int le_r2_event(int note,int strum);\nstatic int host_command(char *line)")
    replace(sh,'    if (str_eq(cmd, "frames"))','''    if (str_eq(cmd, "r2set")) le_r2_set(atoi(a),atoi(b));
    if (str_eq(cmd, "r2note") && !le_r2_event(atoi(a),atoi(b))) abort();
    if (str_eq(cmd, "frames"))''')

def main(root,upstream):
    work=root/"build/stage12b";base=json.loads((work/"memory.json").read_text())
    assert base["pool_reclaimed"]>=5000
    script=work/"probe.sim";script.write_text("frames 1\n")
    def build_host():
        subprocess.run([sys.executable,"tools/sim.py",str(script)],cwd=root,check=True)
    def render(name,lines):
        wav=work/(name+".wav")
        subprocess.run([str(root/"build/host/sim")],cwd=root,check=True,
            input="\n".join(lines+[f"wav {wav}","quit"])+"\n",text=True,stdout=subprocess.DEVNULL)
        with wave.open(str(wav),"rb") as w:
            assert w.getsampwidth()==2 and w.getnchannels()==2
            return w.readframes(w.getnframes())
    def scenario(r1=False,r2=False,mode=0,volume=500):
        lines=["master 800","frames 20"]
        if r2:lines += [f"r2set 0 {volume}",f"r2set 7 {mode}","r2set 6 2","r2note 48 0"]
        lines+=["frames 2"]
        if r1:lines+=["key 7 down"]
        if r2:lines+=["r2note 48 1"]
        lines+=["frames 20"]
        if r1:lines+=["key 7 up"]
        if r2:lines+=["r2note 55 1"]
        return lines+["frames 80"]
    build_host()
    baseline=render("r1-before",scenario(r1=True))
    silence=render("silent-before",scenario())
    apply(root,upstream)
    build_host()
    r1=render("r1-after",scenario(r1=True))
    assert baseline==r1 and silence==render("silent-after",scenario()),"inactive R2 altered baseline mix"
    assert baseline==render("r1-r2-muted",scenario(r1=True,r2=True,volume=0)),"muted R2 altered R1"
    def energy(x):
        a=struct.iter_unpack("<h",x)
        return math.sqrt(sum(v[0]*v[0] for v in a)/max(1,len(x)//2))
    r2a=render("r2-formant",scenario(r2=True))
    r2b=render("r2-formant2",scenario(r2=True,mode=1))
    both=render("dual",scenario(r1=True,r2=True))
    assert len(r2a)==len(r1)==len(both) and min(energy(r1),energy(r2a),energy(r2b),energy(both))>1
    assert r2a!=r2b and both!=r1 and both!=r2a
    assert energy(silence)<1
    print("PASS actual host mixer: inactive and muted R2 are exact; independent R1, R2 formants and dual audio",*[energy(x) for x in (r1,r2a,r2b,both)])
    subprocess.run([sys.executable,"tools/sim.py","--test"],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location("build",root/"tools/build.py")
    build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app("locus");build.set_fs("48");build.PRODUCT="FM-1_902";build.VERSION="0.2";build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app()
    errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check()
    assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,"_bss_end")-0x01C08000)
    pool=344064-(symbol(syms,"_pool_end")-symbol(syms,"_pool_start"))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert "StringSynthPart7Process" in syms and not list(build.OUT.rglob("*.fwsc"))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),
        app_sha256=hashlib.sha256(img).hexdigest(),r1_exact=True,
        host_rms=dict(r1=energy(r1),r2_formant=energy(r2a),r2_formant2=energy(r2b),dual=energy(both)),
        limitation="No panel or sequencer R2 route yet; UI/preset migration and target real-time timing pending.")
    (work/"dual.json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("reference",type=Path);p.add_argument("upstream",type=Path)
    a=p.parse_args();main(a.reference.resolve(),a.upstream.resolve())
