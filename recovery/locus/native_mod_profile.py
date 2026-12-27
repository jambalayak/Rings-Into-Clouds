#!/usr/bin/env python3
"""Stage 8B: production tick adapter for verified modulation cores.
No public editor, project schema, or additional audio engine in this variant.
"""
import argparse
from pathlib import Path
import re
import design_fx_profile as prev
sky=prev.sky
rep=sky.replace
SEQ="firmware/apps/locus/locus_seq.c"
def expected(root):
    files=prev.expected(root)
    here=Path(__file__).parent/"modulation"
    engine,app,header,seq=(files[p] for p in (sky.ENGINE,sky.APP,sky.HEADER,SEQ))
    def text(n):return (here/n).read_text()
    code=(here.parent/"env/env.h").read_text()+"\n"+text("lfo.h")+"\n"+text("cv.h")
    # Core functions are private to the engine translation unit.
    # Insert before existing namespace, after public C declarations.
    engine=rep(engine,"\nnamespace {\n","\n"+code+"\nnamespace {\n")
    engine=rep(engine,"float sm[LP_COUNT];","float sm[LP_COUNT];\n"+text("native_engine.inc"))
    engine=rep(engine,"  design_filters();","  rs_mod_init();\n  design_filters();")
    engine=rep(engine,"void le_event(uint32_t flags, int32_t note) {",text("native_publish.inc")+"\nvoid le_event(uint32_t flags, int32_t note) {")
    engine=rep(engine,"  rt->patch.structure = std::min(sm[LP_RES_STRUCT] * 0.001f, 0.9995f);","  rs_mod_tick(static_cast<unsigned>(sm[LP_RES_MODEL]));\n  rt->patch.structure = std::min(rs_mod_param(LP_RES_STRUCT,RS_CV_RES_STRUCT) * 0.001f, 0.9995f);")
    for lp,dst in (("RES_BRIGHT","RES_BRIGHT"),("RES_DAMP","RES_DAMP"),("RES_POS","RES_POS"),("RES_TUNE","RES_FREQ"),
                   ("LOC_POS","SKY_POS"),("LOC_SIZE","SKY_SIZE"),("LOC_PITCH","SKY_PITCH"),("LOC_DENS","SKY_DENS"),
                   ("LOC_TEX","SKY_TEX"),("LOC_BLEND","SKY_BLEND"),("LOC_SPREAD","SKY_SPREAD"),("LOC_FB","SKY_FB")):
        engine=rep(engine,"sm[LP_"+lp+"]","rs_mod_param(LP_"+lp+",RS_CV_"+dst+")")
    header=rep(header,"void le_init(void);",text("native_api.inc")+"\nvoid le_init(void);")
    # Only musical keybed notes, not drum keys or step editing. MIDI and
    # sequencer/Orbiter gate ownership are deferred, not silently emulated.
    app=rep(app,"    if(page==P_PROJECT){\n        if(in->knob",'''    const unsigned musical_keys=page!=P_PROJECT&&page!=P_DRUM&&page!=P_DRUM_SEQ&&page!=P_SEQ&&!(in->pressed&FW_BIT(FW_BTN_SAVE));
    le_mod_keys(musical_keys&&in->keys,musical_keys&&in->keys_pressed);
    if(page==P_PROJECT){
        if(in->knob''')
    app=rep(app,"    le_init();\n    project_load();","    le_init();\n    static const le_mod_config_t empty_mod={0};\n    le_mod_publish(&empty_mod);\n    project_load();")
    seq=rep(seq,"const unsigned orb_active=strum_src==RS_SRC_ORBITER || pitch_src==RS_SRC_ORBITER || drum_src==RS_DRUM_ORBITER;",
            "const unsigned orb_active=strum_src==RS_SRC_ORBITER || pitch_src==RS_SRC_ORBITER || drum_src==RS_DRUM_ORBITER || le_mod_orbiter_active;")
    files[sky.ENGINE],files[sky.APP],files[sky.HEADER],files[SEQ]=engine,app,header,seq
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
