#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12B1: reclaim mutually exclusive R1 modal storage; no production R2 routes."""
import argparse, hashlib, importlib.util, json, os, re, subprocess
from pathlib import Path
from stage12a_feasibility import BASE_SHA

def replace(path, old, new):
    s=path.read_text()
    assert s.count(old)==1, (path,old,s.count(old))
    path.write_text(s.replace(old,new))

def apply(root):
    dsp=root/"third_party/eurorack/rings/dsp"
    h=dsp/"part.h"; c=dsp/"part.cc"; sh=dsp/"string.h"
    # Keep FM state resident (its Init intentionally does not reset previous_sample_).
    # String's low-frequency resampling phase also survives Init in the reference.
    replace(sh,"  inline StringDelayLine* mutable_string()", """  inline float stored_src_phase() const { return src_phase_; }
  inline void restore_src_phase(float value) { src_phase_ = value; }

  inline StringDelayLine* mutable_string()""")
    replace(h,"  Part() { }\n  ~Part() { }", """  Part() : bank_(BANK_NONE), string_src_phase_{} { }
  ~Part() { DestroyBank(); }""")
    replace(h,"  Resonator resonator_[kMaxPolyphony];\n  String string_[kNumStrings];", """  // Modal and string renderers never run in the same model. Explicit
  // lifetimes avoid aliasing nontrivial C++ objects or double construction.
  struct ModalBank { Resonator voices[kMaxPolyphony]; };
  struct StringBank { String voices[kNumStrings]; };
  union ModelStorage {
    ModalBank modal;
    StringBank strings;
    ModelStorage() { }
    ~ModelStorage() { }
  } storage_;
  enum Bank { BANK_NONE, BANK_MODAL, BANK_STRINGS } bank_;
  float string_src_phase_[kNumStrings];
  void DestroyBank();
  void SelectBank(Bank next);""")
    replace(c,'#include "rings/dsp/part.h"', '#include "rings/dsp/part.h"\n#include <new>\n#include <string.h>')
    replace(c,"void Part::ConfigureResonators() {", """void Part::DestroyBank() {
  if (bank_ == BANK_MODAL) storage_.modal.~ModalBank();
  if (bank_ == BANK_STRINGS) {
    for (int i=0; i<kNumStrings; ++i)
      string_src_phase_[i] = storage_.strings.voices[i].stored_src_phase();
    storage_.strings.~StringBank();
  }
  bank_ = BANK_NONE;
}

void Part::SelectBank(Bank next) {
  if (bank_ == next) return;
  DestroyBank();
  if (next == BANK_MODAL) {
    // The original starts with zero-initialized backing storage.
    memset(&storage_.modal, 0, sizeof(ModalBank));
    new (&storage_.modal) ModalBank;
  } else if (next == BANK_STRINGS) {
    memset(&storage_.strings, 0, sizeof(StringBank));
    new (&storage_.strings) StringBank;
    for (int i=0; i<kNumStrings; ++i)
      storage_.strings.voices[i].restore_src_phase(string_src_phase_[i]);
  }
  bank_ = next;
}

void Part::ConfigureResonators() {""")
    replace(c,"  switch (model_) {", """  // FM is independent. Retain the last modal/string bank while in FM.
  if (model_ == RESONATOR_MODEL_MODAL) SelectBank(BANK_MODAL);
  else if (model_ != RESONATOR_MODEL_FM_VOICE) SelectBank(BANK_STRINGS);
  switch (model_) {""")
    s=c.read_text()
    assert s.count("resonator_[")==3 and s.count("string_[")==2
    c.write_text(s.replace("resonator_[","storage_.modal.voices[").replace("string_[","storage_.strings.voices["))

HOST=r'''
#include <cassert>
#include <cmath>
#include <cstdio>
#include "rings/dsp/part.h"
#include "stmlib/utils/random.h"
static rings::Part engine;
static float in[rings::kMaxBlockSize],l[rings::kMaxBlockSize],r[rings::kMaxBlockSize];
int main(){
  engine.Init(nullptr);
  const int models[]={0,1,3,2,4,0,3,1,4,2,0,3,4,1,0};
  const int polys[]={1,2,4,2,1,4};
  stmlib::Random::Seed(0x12345678);
  for(unsigned pass=0;pass<3;++pass)for(unsigned j=0;j<sizeof(models)/sizeof(*models);++j){
    engine.set_model(static_cast<rings::ResonatorModel>(models[j]));
    engine.set_polyphony(polys[(j+pass)%6]);
    engine.Configure();
    for(unsigned k=0;k<576;++k){
      rings::PerformanceState s={}; rings::Patch p={};
      s.note= k<128 ? 0.f : 24.f+(k/48)%60;
      s.strum=k%48==0; s.internal_exciter=true; s.internal_note=true;
      s.chord=(k/48)%11;
      p.structure=.1f+.8f*(k%97)/96.f;
      p.brightness=.25f+.5f*(k%31)/30.f;
      p.damping=.72f;p.position=.2f+.6f*(k%43)/42.f;
      engine.Process(s,p,in,l,r,rings::kMaxBlockSize);
      for(unsigned i=0;i<rings::kMaxBlockSize;++i){assert(std::isfinite(l[i]));assert(std::isfinite(r[i]));}
      assert(fwrite(l,sizeof(float),rings::kMaxBlockSize,stdout)==rings::kMaxBlockSize);
      assert(fwrite(r,sizeof(float),rings::kMaxBlockSize,stdout)==rings::kMaxBlockSize);
    }
  }
}
'''
def main(root):
    base=json.loads((root/"build/resonant-sky-reference.json").read_text())
    assert base["app_sha256"]==BASE_SHA
    work=root/"build/stage12b";work.mkdir(parents=True,exist_ok=True)
    host=work/"compare.cc";host.write_text(HOST)
    vendor=root/"third_party/eurorack"
    src=[vendor/"rings/dsp"/x for x in ("part.cc","resonator.cc","fm_voice.cc","string.cc")]+[vendor/x for x in ("rings/resources.cc","stmlib/dsp/units.cc","stmlib/utils/random.cc","stmlib/dsp/atan.cc")]
    common=[os.environ.get("CXX","clang++"),"-O2","-std=c++11","-DTEST","-DFW_FS48=1",f"-I{root/'firmware/sys'}",f"-I{vendor}",str(host),*map(str,src),"-lm","-fsanitize=address,undefined","-fno-sanitize=shift-base","-fno-sanitize-recover=undefined"]
    def run_host(name):
        exe=work/name
        subprocess.run([*common,"-o",str(exe)],check=True)
        with (work/(name+".pcm")).open("wb") as f:subprocess.run([str(exe)],stdout=f,check=True)
        return (work/(name+".pcm")).read_bytes()
    old=run_host("original")
    apply(root)
    new=run_host("shared")
    assert old==new, ("R1 exact audio mismatch",next((i for i,(a,b) in enumerate(zip(old,new)) if a!=b),-1),len(old),len(new))
    print("PASS bit-identical R1 model switches, polyphony changes, low notes and tails",len(new),hashlib.sha256(new).hexdigest())
    spec=importlib.util.spec_from_file_location("build",root/"tools/build.py")
    build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app("locus");build.set_fs("48");build.PRODUCT="FM-1_902";build.VERSION="0.2";build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app()
    errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check()
    assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,"_bss_end")-0x01C08000)
    pool=344064-(symbol(syms,"_pool_end")-symbol(syms,"_pool_start"))
    assert ram>=4096 and pool>=8192 and pool>=base["pool_free"]+5000,(ram,pool)
    assert not list(build.OUT.rglob("*.fwsc"))
    report=dict(base=base,ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),
        app_sha256=hashlib.sha256(img).hexdigest(),pool_reclaimed=pool-base["pool_free"],
        r1_pcm_bytes=len(new),r1_pcm_sha256=hashlib.sha256(new).hexdigest(),
        lower_bound_pool_after_r2_state=pool-2052,
        limitation="R2 not linked into production audio; no target real-time timing or packaging.")
    (work/"memory.json").write_text(json.dumps(report,indent=2)+"\n")
    print(json.dumps(report,indent=2))
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("reference",type=Path)
    main(p.parse_args().reference.resolve())
