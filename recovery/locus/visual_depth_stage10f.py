#!/usr/bin/env python3
"""Stage 10F: signal metering and two-bank navigation; no audio-path changes."""
import argparse
from pathlib import Path
import visual_depth_stage10e as prev
sky=prev.sky
rep=sky.replace

def expected(root):
    files=prev.expected(root)
    app,engine,header=files[sky.APP],files[sky.ENGINE],files[sky.HEADER]
    a=app.index(b"/* Stage 10E: shared visual-only")
    b=app.index(b"static void draw_home(",a)
    app=app[:a]+(Path(__file__).parent/"ui/reactive_resonator_signal.inc").read_bytes()+b"\n"+app[b:]
    app=rep(app,"return panel_is_sky(p)&&(slot==3||slot==9);","return (p==P_RES&&slot==0)||(panel_is_sky(p)&&(slot==3||slot==9));")
    app=rep(app,"const int hot=key&&slot==touched&&fm1_ms-touched_ms<1500u;","const int model_select=page==P_RES&&slot==0;\n    const int hot=(key||model_select)&&slot==touched&&fm1_ms-touched_ms<1500u;")
    app=rep(app,"uint16_t text=key?C_HI:RS_DIM_TEXT;","uint16_t text=(key||model_select)?C_HI:RS_DIM_TEXT;")
    app=rep(app,"if(!key)accent=RS_DIM_EDGE;","if(!key&&!model_select)accent=RS_DIM_EDGE;")
    app=rep(app,"rs_fit(12,2,w-14,value,hot?RS_PANEL_CHAMP:text);\n            if(key)rs_knob_number(1,4,key,accent);","rs_fit(12,2,w-14,value,hot?RS_PANEL_CHAMP:text);\n            if(model_select)cv_text(1,2,&FONT_S,\"S\",accent);\n            else if(key)rs_knob_number(1,4,key,accent);")
    app=rep(app,"/* HOME: shape -> model/frequency -> overview -> shape. */\n                if(page==P_RES&&panel_bank==0){panel_bank=1;touched=-1;shown_page=-1;}\n                else if(page==P_RES||page==P_VIS)page=P_HOME;\n                else page=P_RES;",
        "/* HOME cycles only the two Resonator banks. */\n                if(page==P_RES){panel_bank^=1;touched=-1;shown_page=-1;}\n                else page=P_RES;")
    app=rep(app,"if(page!=P_RES&&!panel_is_sky(page)&&delta&&count>1){",
        "if(page==P_RES&&delta){prm_set(R_MODEL,prm_get(R_MODEL)+delta);touched=0;touched_ms=in->ms;}\n        if(page!=P_RES&&!panel_is_sky(page)&&delta&&count>1){")
    app=rep(app,"else if (page == P_GLOBAL)\n            page = page_back;","else if (page == P_GLOBAL)\n            page = P_HOME;\n        else if (page == P_HOME)\n            page = page_back;")
    app=rep(app,"if (page != P_VIS && page != P_GLOBAL)","if (page != P_VIS && page != P_GLOBAL && page != P_HOME)")
    app=rep(app,"fw_led_button(FW_BTN_HOME, page == P_RES || page == P_HOME);","fw_led_button(FW_BTN_HOME, page == P_RES);")
    app=rep(app,"fw_led_button(FW_BTN_GLO, page == P_VIS || page == P_GLOBAL);","fw_led_button(FW_BTN_GLO, page == P_VIS || page == P_GLOBAL || page == P_HOME);")
    # Only the overview header; the drum return hint still means HOME.
    a=app.index(b"static void draw_home(");b=app.index(b"\n}\n",a)+3
    home=app[a:b].replace(b"HOME: RES",b"GLO: BACK")
    assert home!=app[a:b]
    app=app[:a]+home+app[b:]
    engine=rep(engine,"volatile uint16_t le_visual_res_position;","volatile uint16_t le_visual_res_position, le_visual_res_peak;")
    header=rep(header,"extern volatile uint16_t le_visual_res_position;","extern volatile uint16_t le_visual_res_position, le_visual_res_peak;")
    a=engine.index(b"void rings_batch(");b=engine.index(b"\n}\n",a)+3
    batch=engine[a:b]
    batch=rep(batch,"Batch* b = &batch[which];","Batch* b = &batch[which];\n  float visual_peak = 0.f;")
    batch=rep(batch,"part->Process(ps, p, &res_in[k], &b->res_out[t][k], &b->res_aux[t][k], kRingsBlock);",
        """part->Process(ps, p, &res_in[k], &b->res_out[t][k], &b->res_aux[t][k], kRingsBlock);
      // Read only: short peak hold from both unmodified resonator channels.
      for (int i=k; i<k+kRingsBlock; i+=2) {
        float l=b->res_out[t][i], r=b->res_aux[t][i];
        l=l<0.f?-l:l; r=r<0.f?-r:r;
        if(l>visual_peak)visual_peak=l;
        if(r>visual_peak)visual_peak=r;
      }
      // Publish once after the last block; keep the established host trace
      // anchor at the end of rings_batch intact.
      if(t==b->n-1 && k+kRingsBlock==kTick) {
        uint16_t measured=visual_peak>=1.f?32767u:static_cast<uint16_t>(visual_peak*32767.f);
        uint16_t held=static_cast<uint16_t>((le_visual_res_peak*7u)/8u);
        le_visual_res_peak=measured>held?measured:held;
      }""")
    engine=engine[:a]+batch+engine[b:]
    files.update({sky.APP:app,sky.ENGINE:engine,sky.HEADER:header})
    return files

def verify(root,apply=False):
    if apply:
        prev.prev.verify(root)
        for path,data in expected(root).items():(root/path).write_bytes(data)
    files=expected(root)
    for path,data in files.items():assert (root/path).read_bytes()==data,path
    baseline=prev.expected(root)
    assert set(files)==set(baseline)
    assert all(files[p]==baseline[p] for p in files if p not in (sky.APP,sky.ENGINE,sky.HEADER))
    git=sky.stage1.git;storage=sky.storage
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    tracked=set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines())
    assert tracked==(set(files)-{prev.prev.LOGO})|{storage.PATH},tracked
    assert set(git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host").decode().splitlines())<={prev.prev.LOGO}

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true")
    a=p.parse_args();verify(a.root.resolve(),a.apply)
