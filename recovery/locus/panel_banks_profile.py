#!/usr/bin/env python3
"""Stage 9I: fixed Marbles-style Orbiter panel; existing audio and Living Sky preserved."""
import argparse
from pathlib import Path
import rotary_panel_profile as prev
sky=prev.sky
rep=sky.replace

def expected(root):
    files=prev.expected(root)
    app=files[sky.APP];here=Path(__file__).parent/"ui"
    app=rep(app,"P_PATCH, P_LFO_SYNC, P_COUNT","P_PATCH, P_LFO_SYNC, P_HOME, P_COUNT")
    app=rep(app,"    [P_LFO_SYNC] = {-1,-1,-1,M_LSYNC,M_LTRIG,M_LPOL,-1},",
        "    [P_LFO_SYNC] = {-1,-1,-1,M_LSYNC,M_LTRIG,M_LPOL,-1},\n    [P_HOME] = {-1,-1,-1,-1,-1,-1,-1},")
    app=rep(app,'"PATCHBAY", "LFO SYNC" };','"PATCHBAY", "LFO SYNC", "HOME" };')
    app=rep(app,"static void draw_header(void)",(here/"panel_banks.inc").read_text()+"\nstatic void draw_header(void)")
    a=app.index(b"static void draw_header(void)");b=app.index(b"/* Stage 9A:",a)
    header=app[a:b]
    header=rep(header,'    else if (page == P_RES)\n        str_cpy(s, "EDIT: DRUMS", sizeof s);',
        '''    else if (page == P_RES)
        str_cpy(s,panel_bank_name(),sizeof s);
    else if(panel_bank_count(page)>1)
        str_cpy(s,panel_bank_name(),sizeof s);''')
    header=rep(header,'"HOME: RES"','"HOME: BACK"')
    header=rep(header,'le_sky_enabled ? "EDIT: ON" : "EDIT: BYPASS"','le_sky_enabled ? "PRESET: ON" : "PRESET: BYPASS"')
    app=app[:a]+header+app[b:]
    a=app.index(b"/* Stage 9A:");b=app.index(b"static void draw_slots(void)",a)
    app=app[:a]+(here/"banked_rotary.inc").read_bytes()+b"\n"+app[b:]
    app=rep(app,"static void draw_page(void)",(here/"resonator_view.inc").read_text()+"\n"+(here/"sky_panel.inc").read_text()+"\n"+(here/"orbiter_panel.inc").read_text()+"\nstatic void draw_page(void)")
    app=rep(app,"    if(page==P_PROJECT){draw_project();shown_page=page;return;}",
        '''    if(page==P_PROJECT){draw_project();shown_page=page;return;}
    if(panel_is_sky(page)){draw_sky_panel();shown_page=page;le_prepare();return;}
    if(panel_is_orbiter(page)){draw_orbiter_panel();shown_page=page;le_prepare();return;}
    if(page==P_HOME){
        if(shown_page!=page||frame_n%3u==0u)draw_home();
        shown_page=page;le_prepare();return;
    }''')
    app=rep(app,"        case P_ROUTE: draw_route(); break;","        case P_RES: draw_resonator(); break;\n        case P_ROUTE: draw_route(); break;")
    app=rep(app,"    static const int PAGE_OF[] = { P_RES, P_LOC_A, P_ROUTE, P_SEQ, P_CHANCE };",
        "    static const int PAGE_OF[] = { P_RES, P_LOC_A, P_ROUTE, P_SEQ, P_CHANCE };\n    const int prior_page=page;\n    const unsigned prior_bank=panel_bank;")
    app=rep(app,"            if (PAGE_BTN[i] == FW_BTN_SEQ)","            if (PAGE_BTN[i] == FW_BTN_HOME){\n                /* HOME: shape -> model/frequency -> overview -> shape. */\n                if(page==P_RES&&panel_bank==0){panel_bank=1;touched=-1;shown_page=-1;}\n                else if(page==P_RES||page==P_VIS)page=P_HOME;\n                else page=P_RES;\n            }else if (PAGE_BTN[i] == FW_BTN_SEQ)")
    app=rep(app,"page = page == P_LOC_A ? P_LOC_B : page == P_LOC_B ? P_REVERB :",
        "page = (page == P_LOC_A || page == P_LOC_B) ? P_REVERB :")
    app=rep(app,"    if (page == P_RES && (in->pressed & FW_BIT(FW_BTN_EDIT))) page = P_DRUM;",
        "    if (prior_page==P_HOME && page == P_HOME && (in->pressed & FW_BIT(FW_BTN_EDIT))) page=home_track?P_DRUM:P_RES;")
    # EDIT freezes only on Sky; REC remains unchanged elsewhere.
    app=rep(app,"/* EDIT is Sky bypass only on the FX pages; sequencer EDIT stays intact. */","/* EDIT is Sky Freeze only on the FX page; sequencer EDIT stays intact. */")
    app=rep(app,"    if ((page == P_LOC_A || page == P_LOC_B) && (in->pressed & FW_BIT(FW_BTN_EDIT)))\n        le_sky_enabled = (int16_t)!le_sky_enabled;",
        "    if (prior_page==page && panel_is_sky(page) && (in->pressed & FW_BIT(FW_BTN_EDIT)))\n        le_param[LP_LOC_FREEZE] = (int16_t)!le_param[LP_LOC_FREEZE];")
    app=rep(app,"    if (in->pressed & FW_BIT(FW_BTN_REC))\n        le_param[LP_LOC_FREEZE] = (int16_t)!le_param[LP_LOC_FREEZE];",
        "    if (!panel_is_sky(page) && (in->pressed & FW_BIT(FW_BTN_REC)))\n        le_param[LP_LOC_FREEZE] = (int16_t)!le_param[LP_LOC_FREEZE];")
    app=rep(app,"((page == P_LOC_A || page == P_LOC_B) && le_sky_enabled)",
        "(panel_is_sky(page) && le_param[LP_LOC_FREEZE])")
    app=rep(app,"fw_led_button(FW_BTN_REC, le_param[LP_LOC_FREEZE] != 0);",
        "fw_led_button(FW_BTN_REC, !panel_is_sky(page) && le_param[LP_LOC_FREEZE] != 0);")
    a=app.index(b"    /* the encoders: faster when turned fast */")
    b=app.index(b"    mod_flush();",a)
    app=app[:a]+b'''    /* A bank change never commits a simultaneous parameter delta. */
    const int changing_page=prior_page!=page;
    if(changing_page){panel_bank=0;touched=-1;shown_page=-1;}
    const int changing_res_bank=prior_page==P_RES&&page==P_RES&&prior_bank!=panel_bank;
    if(page==P_HOME){
        const int delta=in->knob[FW_KNOB_ALGO];
        if(delta){home_track=delta>0?1:0;shown_page=-1;}
    }else if(!changing_page&&!changing_res_bank){
        /* Dedicated Sky controls are independent of SELECT and all K banks.
         * A bank change still suppresses simultaneous K1-K4 deltas. */
        if(panel_is_sky(page)){
            const int algo=in->knob[FW_KNOB_ALGO],preset=in->knob[FW_KNOB_PRESET];
            if(algo){
                int mode=(prm_get(L_MODE)+algo)%4;
                prm_set(L_MODE,mode<0?mode+4:mode);
            }
            if(preset)prm_set(L_VERB,preset>0?1:0);
        }
        const int count=(int)panel_bank_count(page);
        const int delta=in->knob[FW_KNOB_SELECT];
        if(page!=P_RES&&delta&&count>1){
            int next=((int)panel_bank+delta)%count;
            panel_bank=(uint8_t)(next<0?next+count:next);
            touched=-1;shown_page=-1;
        }else for(unsigned k=1;k<=4;k++){
            int slot=panel_key_slot(page,panel_bank,k);
            if(slot<0)continue;
            int id=panel_param(page,slot);
            const int32_t d=in->knob[FW_KNOB_1+k-1u];
            if(!d)continue;
            prm_set(id,prm_get(id)+d*PRM[id].step*(d>2||d< -2?4:1));
            touched=slot;touched_ms=in->ms;
            if(id==S_LENGTH&&sel_step>=ed_pat()->length)sel_step=ed_pat()->length-1;
        }
    }
'''+app[b:]
    app=rep(app,"fw_led_button(FW_BTN_HOME, page == P_RES);","fw_led_button(FW_BTN_HOME, page == P_RES || page == P_HOME);")
    # Stage 9F: UI-only event counters and real modulation samples.
    engine,header=files[sky.ENGINE],files[sky.HEADER]
    declarations="volatile uint8_t le_visual_res_hit, le_visual_drum_hit[8], le_visual_cv_active;\nvolatile uint16_t le_visual_res_position;\nvolatile int16_t le_visual_cv[5];"
    engine=rep(engine,"volatile uint32_t le_drum_dropped, le_drum_ticks;","volatile uint32_t le_drum_dropped, le_drum_ticks;\n"+declarations)
    header=rep(header,"extern volatile uint32_t le_drum_dropped, le_drum_ticks;","extern volatile uint32_t le_drum_dropped, le_drum_ticks;\nextern "+declarations.replace("\n","\nextern "))
    engine=rep(engine,"      ps.strum = ps.strum || explicit_strum;","      ps.strum = ps.strum || explicit_strum;\n      if(ps.strum){le_visual_res_position=(uint16_t)(p.position*1000.f);++le_visual_res_hit;}")
    engine=rep(engine,"      if(lt.drum_velocity[j] && !(j==4 && lt.drum_velocity[3]))\n        rs_drums::rs_drums_hit(&drum_track,j,lt.drum_velocity[j]);",
        "      if(lt.drum_velocity[j] && !(j==4 && lt.drum_velocity[3])){\n        rs_drums::rs_drums_hit(&drum_track,j,lt.drum_velocity[j]);++le_visual_drum_hit[j];\n      }")
    engine=rep(engine,"  if(!rs_mod_routes.count) {\n    /* No routes:","  if(!rs_mod_routes.count) {\n    le_visual_cv_active=0;\n    /* No routes:")
    engine=rep(engine,"  rs_cv_sum(&rs_mod_routes,sources,model,rs_mod_sum);","  for(unsigned i=0;i<5;i++)le_visual_cv[i]=sources[RS_CV_LFO1+i];\n  le_visual_cv_active=1;\n  rs_cv_sum(&rs_mod_routes,sources,model,rs_mod_sum);")
    files[sky.ENGINE],files[sky.HEADER]=engine,header
    # Supersede only the lower-tile renderers. Global diagnostics remain.
    for name in ("draw_orbiter","draw_drums","draw_mod_panel"):
        start=app.index(("static void "+name+"(void)").encode())
        end=app.index(b"\n}\n",start)+3
        app=app[:start]+app[end:]
    app=rep(app,"static void draw_page(void)",(here/"visualizer_views.inc").read_text()+"\nstatic void draw_page(void)")
    app=rep(app,"static void draw_page(void)\n{","static void draw_page(void)\n{\n    rs_resonator_observe();")
    app=rep(app,"draw_orbiter(); break;","break; /* full panel above */")
    app=rep(app,"draw_drums(); break;","draw_rs_drums(); break;")
    app=rep(app,"draw_mod_panel(); break;","draw_rs_mod(); break;")
    app=rep(app,"case P_GLOBAL: case P_REVERB: case P_REV_SENDS: draw_global(); break;","case P_GLOBAL: draw_global(); break;\n        case P_REVERB: case P_REV_SENDS: draw_rs_reverb(); break;")
    # GLO already enters P_VIS, then Global, then the prior page.
    # Keep that sequence; HOME exits the performance view to Overview.
    app=rep(app,"static void draw_page(void)",(here/"living_sky.inc").read_text()+"\nstatic void draw_page(void)")
    app=rep(app,"avis_start(in->ms);","shown_page=-1;")
    app=rep(app,"avis_frame(in->ms);","draw_living_sky();")
    files[sky.APP]=app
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



