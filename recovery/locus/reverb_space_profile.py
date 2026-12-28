#!/usr/bin/env python3
"""Stage 9K: longer, wider reverb, with more wet at maximum Mix.
The Stage 9J UI, project format, FDN storage and two sends remain unchanged.
"""
import argparse
from pathlib import Path
import fx_panel_profile as prev
sky=prev.sky
rep=sky.replace

def tune_fdn(engine):
    engine=rep(engine,"float Read() {","float Read(float damping) {")
    engine=rep(engine,"damp[I]+=0.30f*(v-damp[I]);","damp[I]+=damping*(v-damp[I]);")
    engine=rep(engine,"const float v[4]={Read<0,0>(),Read<1,557>(),Read<2,1416>(),Read<3,2609>()};",
        """const float d2=decay_smooth*decay_smooth;
    // Retain the short dark chamber at low decay; open the damping smoothly
    // toward the long end without increasing memory or adding delay taps.
    const float damping=0.30f+0.40f*d2*d2;
    const float v[4]={Read<0,0>(damping),Read<1,557>(damping),Read<2,1416>(damping),Read<3,2609>(damping)};""")
    engine=rep(engine,"0.70f+0.285f*decay_smooth","0.70f+0.285f*decay_smooth+0.011f*d2")
    engine=rep(engine,"*out_l=0.85f*(v[0]+v[1]-v[2]+v[3]);\n    *out_r=0.85f*(v[0]-v[1]+v[2]+v[3]);",
        """// Preserve the mono-summed mid return and widen the decorrelated side.
    const float mid_return=0.85f*(v[0]+v[3]);
    const float side_return=1.05f*(v[1]-v[2]);
    *out_l=mid_return+side_return;
    *out_r=mid_return-side_return;""")
    return engine

def expected(root):
    files=prev.expected(root)
    engine=tune_fdn(files[sky.ENGINE])
    old_mix="""      const float mix_target=lt.master_mix*0.001f;
      master_mix_smooth+=(mix_target-master_mix_smooth)*(1.f/240.f);
      if(lt.master_mix==0 && master_mix_smooth<0.000001f)master_mix_smooth=0.f;
      rev_io[0][i] = 2.f * wet_l * master_mix_smooth;
      rev_io[1][i] = 2.f * wet_r * master_mix_smooth;"""
    engine=rep(engine,old_mix,"""      rev_io[0][i] = 2.5f * wet_l * master_mix_smooth;
      rev_io[1][i] = 2.5f * wet_r * master_mix_smooth;""")
    engine=rep(engine,"""      if(drum!=0.f) {
        const float dry_drum=drum;""",
        """      const float mix_target=lt.master_mix*0.001f;
      master_mix_smooth+=(mix_target-master_mix_smooth)*(1.f/240.f);
      if(lt.master_mix==0 && master_mix_smooth<0.000001f)master_mix_smooth=0.f;
      // Only the sent part of each track is attenuated at high Mix.
      // Unsent tracks and USB remain dry and unaffected. Mix 0 is exact dry.
      const float duck=0.60f*master_mix_smooth*master_mix_smooth;
      const float res_duck=duck*master_reverb.send*master_reverb.send;
      if(res_duck!=0.f) {
        rev_dry[0][i]-=res_duck*rev_l;
        rev_dry[1][i]-=res_duck*rev_r;
      }
      if(drum!=0.f) {
        const float dry_drum=drum*(1.f-duck*drum_send*drum_send);""")
    files[sky.ENGINE]=engine
    return files

def verify(root,apply=False):
    if apply:
        prev.verify(root)
        for p,data in expected(root).items():(root/p).write_bytes(data)
    for p,data in expected(root).items():assert (root/p).read_bytes()==data,p
    storage=sky.storage;git=sky.stage1.git
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    assert set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines())==set(expected(root))|{storage.PATH}
    assert not git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host")

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true");a=p.parse_args();verify(a.root.resolve(),a.apply)
