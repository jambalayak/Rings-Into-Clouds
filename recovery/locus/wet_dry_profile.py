#!/usr/bin/env python3
"""Stage 9L: true master wet/dry crossfade, with automatic tail-safe bypass."""
import argparse
from pathlib import Path
import reverb_space_profile as prev
sky=prev.sky
rep=sky.replace

def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    engine=files[sky.ENGINE]
    app=rep(app,'[G_MASTER_ENABLE] = { "MIX", B_APP, A_MASTER_ENABLE, F_PCT, 0, 1000, 10, 0 },',
        '[G_MASTER_ENABLE] = { "WET/DRY", B_APP, A_MASTER_ENABLE, F_PCT, 0, 1000, 10, 0 },')
    engine=rep(engine,"master_mix_smooth=1.f;","master_mix_smooth=0.f;")
    engine=rep(engine,"""      const float mix_target=lt.master_mix*0.001f;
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
        const float dry_drum=drum*(1.f-duck*drum_send*drum_send);
        rev_dry[0][i]+=dry_drum;
        rev_dry[1][i]+=dry_drum;
      }""",
        """      if(drum!=0.f) {
        rev_dry[0][i]+=drum;
        rev_dry[1][i]+=drum;
      }
      // True master crossfade: dry and calibrated wet are complementary
      // linear gains. Unsent tracks do not excite the FDN but are still
      // part of the master dry bus. Keep the requested blend during a tail;
      // once both sends are off and the FDN is exactly cold, ramp to dry.
      const float mix_target=(lt.master_amount!=0.f || lt.drum_amount!=0.f ||
          !master_reverb.cold) ? lt.master_mix*0.001f : 0.f;
      master_mix_smooth+=(mix_target-master_mix_smooth)*(1.f/240.f);
      if(fabsf(mix_target-master_mix_smooth)<0.00001f)master_mix_smooth=mix_target;
      if(master_mix_smooth!=0.f) {
        const float dry_gain=1.f-master_mix_smooth;
        rev_dry[0][i]*=dry_gain;
        rev_dry[1][i]*=dry_gain;
      }""")
    files[sky.APP],files[sky.ENGINE]=app,engine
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
