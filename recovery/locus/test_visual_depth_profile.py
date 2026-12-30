#!/usr/bin/env python3
"""Actual framebuffer captures and exact before/after audio comparison."""
import os,sys,subprocess,re
from PIL import ImageFont
import orbiter_output_profile as orb_outputs
from pathlib import Path
import visual_depth_profile as s
import test_drums_profile as d

def pixels(path):
    hdr,wh,mx,data=path.read_bytes().split(b"\n",3)
    assert (hdr,wh,mx)==(b"P6",b"240 240",b"255") and len(data)==172800
    return data

def press(key):return [f"btn {key}","frames 1",f"btn {key} up","frames 2"]
def transition_stress():
    # ALGO model and SELECT voice encoders, with MIDI notes held through
    # switches. Walk all directed model pairs at 1, 2, and 4 voices.
    cmd=["frames 3","master 900","frames 4"]
    current=0
    for poly in range(3):
        if poly:cmd+=["knob SELECT 1","frames 4"]
        for start in range(5):
            for end in range(5):
                if start==end:continue
                for dest in (start,end):
                    if dest!=current:
                        step=1 if dest>current else -1
                        for _ in range(abs(dest-current)):
                            cmd += [f"knob ALGO {step}","frames 1"]
                        current=dest
                    if dest==start:
                        cmd+=["midi 0x90 60 110","midi 0x90 67 105","frames 3"]
                    else:
                        cmd+=["frames 4","midi 0x80 60 0","midi 0x80 67 0","frames 2"]
    return cmd+["midi 0x90 64 110","frames 10","midi 0x80 64 0","frames 20"]

def main(root):
    s.verify(root)
    # Match the actual DIN font generator's advances for every footer label.
    font=ImageFont.truetype(str(root/s.FONT),12,layout_engine=ImageFont.Layout.BASIC)
    footer=orb_outputs.OUTPUTS.split("static const char* rs_orb_dest_full")[0]
    labels=re.findall(r'"([A-Z ]+)"',footer)
    assert {"D RIM","R STR","S DNS","R DMP","S TRG"}<=set(labels)
    for label in labels:
        width=sum(1 if c==" " else round(font.getlength(c)) for c in label)
        assert width<=31,(label,width)
    print("PASS all prefixed DIN destination labels fit 33px output columns")
    work=root/"build/rs-visual-depth";work.mkdir(parents=True,exist_ok=True)
    base=s.prev.expected(root);variant=s.expected(root)
    # The eight generator tiles must end before the 55px footer and not overlap.
    tile_block=variant[s.sky.APP].split(b"static const uint8_t orb_tiles[8][5]={",1)[1].split(b"};",1)[0]
    tiles=[tuple(map(int,m)) for m in re.findall(rb"\{(\d+),(\d+),(\d+),(\d+),(\d+)\}",tile_block)]
    assert len(tiles)==8,tiles
    for i,(x,y,w,h,radius) in enumerate(tiles):
        assert x>=0 and y>=24 and x+w<=240 and y+h<=185 and radius in (11,15),tiles
        for x2,y2,w2,h2,_ in tiles[:i]:
            assert x+w<=x2 or x2+w2<=x or y+h<=y2 or y2+h2<=y,(i,tiles)
    assert max(y+h for x,y,w,h,radius in tiles)==185
    for left,top,width,height in ((0,24,90,26),(150,24,90,26)):
        for x,y,w,h,_ in tiles:
            assert x+w<=left or left+width<=x or y+h<=top or top+height<=y
    app=variant[s.sky.APP]
    assert b'slot>=4?h-21:h-14,&FONT_O,name,label' in app
    assert b'cv_text(4,4,&FONT_S,"Orbiter",C_WHITE);' in app
    assert b'cv_text(4,13,&FONT_O,"EDIT: OFF",C_GRAY);' in app
    assert b'cv_blit(0,159);le_prepare();' in app
    assert sum(1 if c==" " else round(font.getlength(c)) for c in "EDIT: OFF")<=50
    for x,y,w,h,radius in tiles[4:]:
        assert h-21-(2*radius+4)==7
    print("PASS compact Orbiter generator tiles, seven pixel label gap for lower four controls, edit label above routing and 55px footer geometry")
    hit=["master 900","midi 0x90 60 110","frames 5"]
    release=["midi 0x80 60 0","frames 30"]
    cases={}
    for i in range(5):
        cases[f"resonator-{i}"]=["frames 3"]+["knob ALGO 1","frames 2"]*i+hit
    for i in range(4):
        cases[f"living-{i}"]=press("FX")+["knob PRESET 1","frames 2"]+["knob ALGO 1","frames 2"]*i+press("HOME")*2+hit
    cases["reverb"]=press("FX")*3+["knob K3 100","frames 4"]+hit
    cases["drums"]=["frames 3"]+press("GLO")*2+["knob ALGO 1","frames 3"]+press("EDIT")+["key 0 down","frames 4","key 0 up","frames 2"]
    cases["lfo"]=press("LFO")
    cases["env"]=press("ENV")
    cases["patchbay"]=press("ARP")
    cases["sky"]=press("FX")
    cases["orbiter"]=press("SEQ")
    cases["transition-stress"]=transition_stress()
    cases["tune-tap"]=["frames 3"]+press("OCT+")+hit
    captures={}
    try:
        for label,files in (("base",base),("depth",variant)):
            for path,data in files.items():(root/path).write_bytes(data)
            if label=="base":
                # Only the variant owns the new generator; build the baseline
                # with the immutable Terminus generator for exact audio comparison.
                (root/s.FONT_GEN).write_bytes(s.sky.stage1.git(root,"show",f"HEAD:{s.FONT_GEN}"))
            if label=="depth":
                # Host-only control state probe; the production overlay is restored
                # before native verification. Never alter the audio render path.
                app=files[s.sky.APP]
                hook=b"    if (page == P_VIS) {\n        draw_living_sky();"
                assert app.count(hook)==1
                app=b"#include <stdio.h>\n#include <stdlib.h>\n"+app.replace(hook,b"""    if(getenv("RS_PANEL_TRACE"))printf("RS_PANEL %d %u %d %d %d %d %d %d %d %d %d\\n",
                    page==P_RES,panel_bank,(int)prm_get(R_MODEL),(int)prm_get(R_POLY),
                    (int)prm_get(R_TUNE),key_oct,page==P_SEQ,step_page,page==P_VIS,page==P_GLOBAL,page==P_HOME);
"""+hook)
                app=app.replace(hook,b"""    if(getenv("RS_LFO_TRACE")&&rs_lfo_page(page))printf("RS_LFO %u %u %u %u %u %d\\n",mod_lfo_index(),rs_lfo_mode(),mod_ui.count,mod_src,mod_dst_id(),mod_route_amount());\n"""+hook)
                # Count actual lower-tile draws, not the ordinary UI frames.
                # The trace is host-only and sits after the cache guard.
                marker=b"    panel_values[1]=(int16_t)(signature>>12);"
                assert app.count(marker)==1
                app=app.replace(marker,marker+b'\n    if(getenv("RS_REVERB_TRACE"))printf("RS_REVERB %u\\n",(unsigned)signature);')
                # Host-only Orbiter bank and transport trace.
                orb_hook=b"    if(panel_is_orbiter(page)){\n        draw_orbiter_panel();"
                assert app.count(orb_hook)==1
                app=app.replace(orb_hook,b"""    if(getenv("RS_ORB_TRACE")&&panel_is_orbiter(page))
        printf("RS_ORB %u %d %d %d %d %d %d %u %u %u %u %u %u %u\\n",panel_bank,
            (int)rs_orb_source(OP_STRUM),(int)rs_orb_source(OP_PITCH),(int)rs_orb_source(OP_DRUM),
            (int)orb_param[OP_MOD],(int)ls_param[LS_BPM],(int)ls_param[LS_TRANSPOSE],rs_orb_dest(0),rs_orb_dest(1),rs_orb_dest(2),rs_orb_dest(3),rs_orb_dest(4),rs_orb_dest(5),rs_orb_dest(6));
    if(getenv("RS_ORB_TRACE")&&panel_is_orbiter(page))
        printf("RS_ORB2 %u %u %u %u %u %u %u\\n",rs_orb_second(0),rs_orb_second(1),rs_orb_second(2),rs_orb_second(3),rs_orb_second(4),rs_orb_second(5),rs_orb_second(6));
    if(getenv("RS_ORB_TRACE")&&panel_is_orbiter(page))
        printf("RS_RATE %u %u\\n",rs_orb_control(OP_RATE),rs_orb_rate_index(rs_orb_control(OP_RATE)));
    if(getenv("RS_ORB_TRACE")&&panel_is_orbiter(page))
        printf("RS_STEPS %u %u %u\\n",rs_orb_control(OP_STEPS),rs_orb_scale(),rs_orb_steps_level(rs_orb_control(OP_STEPS)));
    if(getenv("RS_ORB_TRACE")&&panel_is_orbiter(page))
        printf("RS_LENGTH %u\\n",rs_orb_length(rs_orb_control(OP_LENGTH)));
"""+orb_hook)
                # Host-only step data probe: never part of native firmware.
                app=app.replace(hook,b"""    if(getenv("RS_SEQ_TRACE")&&(page==P_SEQ||page==P_DRUM_SEQ)){
        const unsigned pat=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
        printf("RS_SEQ %d %u %d %d %d %d %d %d %d %d %u %d %d %d %d\\n",
            page==P_DRUM_SEQ,pat,(int)ed_pat()->length,step_page,sel_step,drum_lane,
            (int)ed_pat()->step[0].flags,(int)ed_pat()->step[0].note,
            (int)ls_drums[pat][0],(int)ls_drums[pat][16],panel_bank,
            (int)rs_orb_source(OP_STRUM),(int)rs_orb_source(OP_PITCH),(int)rs_orb_source(OP_DRUM),(int)orb_param[OP_MOD]);
    }
"""+hook)
                # Host-only setup for cold drum-only A/B. The production
                # tick, velocity adapter, mixer and render remain unmodified.
                app=app.replace(hook,b"""    static int dynamics_setup;
    const char* dyn=getenv("RS_DYNAMICS_TEST");
    if(dyn&&!dynamics_setup){
        dynamics_setup=1;
        ls_param[LS_PATTERN]=1;
        ls_pat[1].length=1;
        ls_pat[1].step[0].flags=atoi(dyn)?LS_DRUM_ACCENT:0;
        ls_drums[1][0]=1;
        orb_param[OP_DRUM]=1;
        orb_param[OP_STRUM]=0;
        orb_param[OP_PITCH]=0;
        le_drum_send=0;
    }
"""+hook)
                app=app.replace(hook,b"""    if(getenv("RS_ARP_UI"))printf("RS_ARP_UI %d %d %d %d %d %d %u\\n",page==P_ARP,page==P_PATCH,(int)ls_param[LS_CHANCE],(int)ls_param[LS_RATE],(int)ls_param[LS_TARGET],(int)ls_param[LS_SHAPE],(unsigned)mod_src);\n"""+hook)
                (root/s.sky.APP).write_bytes(app)
                seqpath=root/s.ratchet.SEQ
                seqpath.write_bytes(b"#include <stdio.h>\n#include <stdlib.h>\n"+files[s.ratchet.SEQ].replace(b"        return 1;\n    }\n    ls_view.arp_clock",b'        if(getenv("RS_ARP_NOTES"))printf("RS_ARP_NOTE %d\\n",(int)*note);\n        return 1;\n    }\n    ls_view.arp_clock'))
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,cmd in cases.items():
                if name=="patchbay" and label=="depth":cmd=press("ENV")*3
                elif name=="patchbay":cmd=press("ARP")+["frames 6"]
                stem=work/f"{label}-{name}"
                if name=="transition-stress":
                    env=dict(os.environ,RS_RINGS_TRACE=str(stem.with_suffix(".rings")),
                             RS_MIX_TRACE=str(stem.with_suffix(".mix")),RS_SKY_TRACE=str(stem.with_suffix(".sky")))
                    subprocess.run([str(root/"build/host/sim")],cwd=root,env=env,check=True,timeout=120,
                        input="\n".join(cmd+[f"screen {stem.with_suffix('.ppm')}"]+release+[f"wav {stem.with_suffix('.wav')}","quit"])+"\n",
                        text=True,stdout=subprocess.DEVNULL)
                    assert d.rms(d.mix(stem))>1,"mode switching silenced audio"
                else:
                    d.render(root,stem,cmd+[f"screen {stem.with_suffix('.ppm')}"]+release)
                captures[(label,name)]=pixels(stem.with_suffix(".ppm"))
            if label=="depth":
                hdr=(root/"build/gen/felucca_font.h")
                if not hdr.exists():
                    candidates=list((root/"build").rglob("felucca_font.h"))
                    assert candidates
                    hdr=candidates[0]
                assert "D-DIN.ttf" in hdr.read_text() and "FONT_T" in hdr.read_text()
                exe=root/"build/host/sim"
                def capture(name,cmd):
                    path=work/(name+".ppm")
                    subprocess.run([str(exe)],cwd=root,input="\n".join(cmd+[f"screen {path}","quit"])+"\n",text=True,check=True,timeout=60)
                    return pixels(path)
                # Idle on Master Rev for many frames: one tile transfer,
                # then a low send (the reported state), another idle interval,
                # and a Home/FX round trip. The tile must repaint on re-entry.
                def rev_trace(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_REVERB_TRACE="1"),
                        input="\n".join(cmd+["quit"])+"\n",text=True,check=True,timeout=60,
                        stdout=subprocess.PIPE)
                    return [int(row.split()[1]) for row in run.stdout.splitlines() if row.startswith("RS_REVERB ")]
                rev=press("FX")*3+["knob K3 -100","knob K4 -100","frames 12"]
                idle=rev_trace(rev)
                assert idle and rev_trace(rev+["frames 90"])==idle,("idle tile redraw",idle)
                low=rev+["knob K3 1","frames 12"]
                active=rev_trace(low)
                assert len(active)==len(idle)+1 and active[-1]&32,("low-send tile did not repaint",active)
                assert rev_trace(low+["frames 90"])==active,"low-send unchanged tile redraw"
                reenter=rev_trace(low+press("HOME")+press("FX")*3+["frames 12"])
                assert reenter==active+[active[-1]],("re-entry tile missing",reenter)
                print("PASS unchanged master reverb tile skips transfers; low send and page re-entry repaint")
                def lfo_state(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_LFO_TRACE="1"),
                        input="\n".join(cmd+["frames 4","quit"])+"\n",text=True,check=True,timeout=60,stdout=subprocess.PIPE)
                    rows=[tuple(map(int,row.split()[1:])) for row in run.stdout.splitlines() if row.startswith("RS_LFO ")]
                    assert rows,run.stdout
                    return rows[-1]
                route=press("LFO")+["knob SELECT 1","frames 3"]
                initial=lfo_state(route)
                assert initial[:2]==(0,1) and initial[3]==4,initial
                changed=lfo_state(route+["knob K3 10","frames 3"])
                assert changed[-1]!=initial[-1],changed
                two=route+["knob K3 10","frames 3","knob K2 1","frames 3","knob K3 -6","frames 3"]
                second=lfo_state(two)
                assert second[4]!=changed[4] and second[-1]<0,second
                assert second[2]>=changed[2],second
                other=lfo_state(two+press("LFO"))
                assert other[0]==1 and other[3]==5 and other[2]==second[2],other
                capture("lfo-routes",two)
                capture("lfo-sync",press("LFO")+press("EDIT"))
                print("PASS LFO dashboard routes independent of oscillator navigation")
                def arp_run(cmd,trace):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,**{trace:"1"}),
                        input="\n".join(cmd+["quit"])+"\n",text=True,check=True,timeout=60,stdout=subprocess.PIPE)
                    return [tuple(map(int,row.split()[1:])) for row in run.stdout.splitlines() if row.startswith("RS_ARP_UI " if trace=="RS_ARP_UI" else "RS_ARP_NOTE ")]
                arp=press("ARP")
                assert arp_run(arp,"RS_ARP_UI")[-1][:6]==(1,0,0,3,1,1050)
                edits=arp+["knob K1 1","knob K2 1","knob K3 1","knob K4 -25","frames 3"]
                assert arp_run(edits,"RS_ARP_UI")[-1][:6]==(1,0,1,4,2,1025)
                assert arp_run(press("ENV")*3,"RS_ARP_UI")[-1][1]==1
                assert arp_run(press("ENV")*3,"RS_ARP_UI")[-1][-1]==8
                chord=["midi 0x90 60 100","midi 0x90 64 100","midi 0x90 67 100","frames 60"]
                release=["midi 0x80 60 0","midi 0x80 64 0","midi 0x80 67 0","frames 60"]
                notes=arp_run(edits+chord,"RS_ARP_NOTES")
                assert len(notes)>=6 and notes[:6]==[(60,),(64,),(67,),(72,),(76,),(79,)],notes
                assert arp_run(edits+chord+release,"RS_ARP_NOTES")==notes
                saved_arp=edits+press("SAVE")*2+press("ARP")
                recalled_arp=saved_arp+["knob K1 -1","knob K2 -1","knob K3 -1","knob K4 25","frames 3"]+press("SAVE")+press("EDIT")+press("ARP")
                assert arp_run(recalled_arp,"RS_ARP_UI")[-1][:6]==(1,0,1,4,2,1025)
                capture("arp",edits)
                print("PASS ARP physical encoders, MIDI chord, release and relocated ENV patchbay")
                # Stage 10M: actual FM-1 key press, held edit, and release.
                def seq_state(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_SEQ_TRACE="1"),
                        input="\n".join(cmd+["frames 4","quit"])+"\n",text=True,check=True,
                        timeout=60,stdout=subprocess.PIPE)
                    rows=[tuple(map(int,row.split()[1:])) for row in run.stdout.splitlines() if row.startswith("RS_SEQ ")]
                    assert rows,run.stdout
                    return rows[-1]
                def pad(k):return [f"key {k} down","frames 2",f"key {k} up","frames 2"]
                melody=press("SEQ")*2+["knob PRESET 1","frames 3"]
                blank=seq_state(melody)
                assert blank[:2]==(0,1) and not blank[6]&1,blank
                on=seq_state(melody+pad(0));assert on[6]&1,on
                assert not seq_state(melody+pad(0)*2)[6]&1
                edit=melody+pad(0)+["key 0 down","frames 2","knob K1 1","frames 2","key 0 up","frames 3"]
                tuned=seq_state(edit)
                assert tuned[6]&1 and tuned[7]==on[7]+1,(on,tuned)
                capture("sequencer-melody",edit)
                # EDIT opens a shared routing view. Verify independent
                # source choices, page exit, and bidirectional Orbiter parity.
                route=press("EDIT")
                mroutes=melody+route+["knob K1 10","knob K2 10","knob K3 10","knob K4 1","frames 4"]
                ms=seq_state(mroutes)
                assert ms[10:14]==(128,1,1,2) and ms[14]==blank[14],ms
                assert seq_state(mroutes+pad(0))[:10]==ms[:10]
                capture("routing-melody",mroutes)
                editor=mroutes+route
                assert seq_state(editor)[10:]==(0,*ms[11:]),seq_state(editor)
                droutes=editor+press("SEQ")+route
                ds=seq_state(droutes)
                assert ds[0]==1 and ds[10:]==ms[10:],ds
                capture("routing-drums",droutes)
                update=droutes+["knob K2 -10","knob K3 -1","frames 3"]
                us=seq_state(update)
                assert us[10:14]==(128,1,0,1),us
                # Shared routing from Orbiter is visible in Melody.
                back=update+press("SEQ")+route+["knob K1 -10","frames 3"]+press("SEQ")+route
                bs=seq_state(back)
                assert bs[0]==0 and bs[10:14]==(128,0,0,1) and bs[14]==us[14],bs
                assert seq_state(melody+["knob SELECT 1","frames 3"])[10]==0
                assert seq_state(mroutes+["knob SELECT -1","frames 3"])[10]==128
                # Held EDIT + key records a note, not a routing toggle.
                entered=seq_state(melody+["btn EDIT","frames 2","key 0 down","frames 2","key 0 up","frames 2","btn EDIT up","frames 3"])
                assert entered[10]==0 and entered[6]&1,entered
                assert seq_state(editor+route+route)[10:]==seq_state(editor)[10:]
                print("PASS EDIT routing from Melody, Drums and Orbiter; held note entry and SELECT isolation")
                def orb_states(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_ORB_TRACE="1"),
                        input="\n".join(cmd+["frames 4","quit"])+"\n",text=True,check=True,timeout=60,
                        stdout=subprocess.PIPE)
                    rows=[tuple(map(int,row.split()[1:])) for row in run.stdout.splitlines() if row.startswith("RS_ORB ")]
                    assert rows,run.stdout
                    return rows
                def orb_state(cmd):return orb_states(cmd)[-1]
                orb=press("SEQ")
                t0=orb_state(orb)
                assert t0[0]==0 and t0[7:]==(2,5,1,2,1,1,1),t0
                # Dedicated transport controls work without changing banks or routes.
                def orb_hold(btn,n=40):return [f"btn {btn}",f"frames {n}",f"btn {btn} up","frames 3"]
                bp=orb_state(orb+["knob ALGO 7","frames 3"])
                assert bp[5]==t0[5]+7 and bp[:5]==t0[:5] and bp[6:]==t0[6:],bp
                assert orb_state(orb+["knob ALGO 100","frames 3"]*4)[5]==300
                assert orb_state(orb+["knob ALGO -100","frames 3"]*4)[5]==30
                for btn,sign in (("OCT+",1),("OCT-",-1)):
                    assert orb_state(orb+press(btn))[6]==t0[6]+sign
                    timeline=orb_states(orb+orb_hold(btn,100))
                    assert timeline[-1][6]==t0[6]+12*sign
                    assert set(row[6] for row in timeline)=={t0[6],t0[6]+12*sign}
                    assert orb_state(orb+orb_hold(btn,15))[6]==t0[6]+sign
                assert orb_state(orb+orb_hold("OCT+",40)*4)[6]==24
                assert orb_state(orb+orb_hold("OCT-",40)*4)[6]==-24
                assert orb_state(orb+orb_hold("OCT+",40)+press("OCT-"))[6]==11
                assert orb_state(orb+["btn OCT+","frames 8","btn OCT-","frames 50","btn OCT+ up","btn OCT- up","frames 3"])[6]==t0[6]
                # A held button cannot transfer its unfinished action between pages.
                assert orb_state(orb+["btn OCT+","frames 8"]+press("FX")+["frames 40","btn OCT+ up","frames 3"]+press("SEQ"))[6]==t0[6]
                nxt=["knob SELECT 1","frames 3"]
                for n in range(7):
                    moved=orb_state(orb+nxt*n+["knob ALGO 1","frames 3"]+press("OCT+"))
                    assert moved[0]==n and moved[5:7]==(t0[5]+1,t0[6]+1) and moved[7:]==t0[7:],moved
                original=capture("orbiter-transport-default",orb)
                changed=capture("orbiter-transport-direct",orb+["knob ALGO 17","frames 3"]+orb_hold("OCT+",40))
                # Only the direct transport corner values change on the main generator bank.
                crop=lambda im,x0,x1,y0,y1:b"".join(im[(y*240+x0)*3:(y*240+x1)*3] for y in range(y0,y1))
                for x0,x1 in ((0,90),(150,240)):
                    assert crop(original,x0,x1,24,37)==crop(changed,x0,x1,24,37) # labels stay put
                    assert crop(original,x0,x1,37,50)!=crop(changed,x0,x1,37,50) # values beneath labels
                assert crop(original,0,240,50,240)==crop(changed,0,240,50,240)
                # EDIT rejoins each original generator bank without altering
                # destination IDs; SELECT during the route view is ignored.
                for n in range(7):
                    entry=orb+nxt*n
                    resumed=entry+route+["knob SELECT 3","frames 3"]+route
                    assert orb_state(resumed)==orb_state(entry)
                capture("orbiter-edit-on",orb+nxt*4+route)
                edit_off=capture("orbiter-edit-off",orb+nxt*4+route+route)
                assert crop(edit_off,0,54,159,185)==crop(original,0,54,159,185)
                assert len(set(crop(edit_off,0,54,172,184)[i:i+3] for i in range(0,54*12*3,3)))>1
                capture("orbiter-compact-labels",orb)
                assert orb_state(orb+nxt*7)[0]==0
                assert orb_state(orb+["knob SELECT -1","frames 3"])[0]==6
                def rate_state(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_ORB_TRACE="1"),
                        input="\n".join(cmd+["frames 4","quit"])+"\n",text=True,check=True,timeout=60,stdout=subprocess.PIPE)
                    return tuple(map(int,[row for row in run.stdout.splitlines() if row.startswith("RS_RATE ")][-1].split()[1:]))
                anchors=[0,33,67,133,200,333,467,733,1000]
                assert rate_state(orb)==(200,4)
                for delta in range(-5,6):
                    cmd=orb+[f"knob K1 {delta}","frames 3"]
                    index=max(0,min(8,4+delta))
                    assert rate_state(cmd)==(anchors[index],index)
                    assert orb_state(cmd)[5:]==t0[5:]
                assert rate_state(orb+["knob K1 1","frames 3","knob K1 -1","frames 3"])==(200,4)
                capture("orbiter-rate-quarter",orb+["knob K1 -4","frames 3"])
                capture("orbiter-rate-triplet",orb+["knob K1 1","frames 3"])
                capture("orbiter-rate-sixty-fourth",orb+["knob K1 4","frames 3"])
                print("PASS Orbiter rate subdivisions, default, encoder steps, clamps and unchanged BPM/routes")
                print("PASS Orbiter direct ALGO BPM and OCT transpose tap/hold, clamps, seven-bank isolation and live corner redraw")
                x=orb+nxt
                assert orb_state(x)[0]==1
                # The four transport labels must differ only in the transpose value.
                note_frames=[capture("orbiter-transpose-"+tag,orb+cmd) for tag,cmd in (
                    ("c4",[]),("csharp4",press("OCT+")),("d4",press("OCT+")*2),
                    ("c2",orb_hold("OCT-",40)*2),("c6",orb_hold("OCT+",40)*2))]
                assert len({crop(im,150,240,37,50) for im in note_frames})==5
                assert all(crop(im,0,240,50,240)==crop(note_frames[0],0,240,50,240) for im in note_frames)
                def length_state(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_ORB_TRACE="1"),
                        input="\n".join(cmd+["frames 4","quit"])+"\n",text=True,check=True,timeout=60,stdout=subprocess.PIPE)
                    return int([row for row in run.stdout.splitlines() if row.startswith("RS_LENGTH ")][-1].split()[1])
                assert length_state(x)==16
                for delta in range(-20,2):
                    assert length_state(x+[f"knob K4 {delta}","frames 3"])==max(1,min(16,16+delta))
                capture("orbiter-length-one",x+["knob K4 -15","frames 3"])
                capture("orbiter-length-eight",x+["knob K4 -8","frames 3"])
                graphs=[]
                for label,cmd in (
                    ("constant",["knob K1 -100","frames 3"]),
                    ("bell",["knob K1 -1","frames 3","knob K1 1","frames 3"]),
                    ("uniform",["knob K1 2","frames 2"]*12+["knob K1 1","frames 3"]),
                    ("binary",["knob K1 100","frames 3"]),
                    ("bias-low",["knob K2 -20","frames 3"]),
                    ("bias-high",["knob K2 20","frames 3"])):
                    im=capture("orbiter-distribution-"+label,x+cmd)
                    graphs.append(crop(im,75,141,1,22))
                    assert crop(im,0,240,185,240)==crop(capture("orbiter-x-routing",x),0,240,185,240)
                assert len(set(graphs))==len(graphs)
                print("PASS note-label redraw, exact length knob detents, SPREAD and X BIAS graph updates with unchanged routing")
                steps=x+nxt
                def step_state(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_ORB_TRACE="1"),
                        input="\n".join(cmd+["frames 4","quit"])+"\n",text=True,check=True,timeout=60,stdout=subprocess.PIPE)
                    return tuple(map(int,[row for row in run.stdout.splitlines() if row.startswith("RS_STEPS ")][-1].split()[1:]))
                assert step_state(steps)==(500,0,0)
                assert step_state(x+["knob K3 10","frames 3"])==(500,0,0)
                assert orb_state(steps)[0]==2
                for i in range(6):
                    cmd=steps+["knob K2 "+str(i),"frames 3"]
                    assert step_state(cmd)==(500,i,0)
                    assert orb_state(cmd)[5:]==t0[5:]
                assert step_state(steps+["knob K1 50","frames 3"])==(1000,0,7)
                assert step_state(steps+["knob K1 -50","frames 3"])==(0,0,0)
                idle=capture("orbiter-steps-idle",steps)
                slew=capture("orbiter-steps-slew",steps+["knob K1 -40","frames 3"])
                quant=capture("orbiter-steps-scale",steps+["knob K1 27","frames 3"])
                pelog=capture("orbiter-steps-pelog",steps+["knob K2 3","knob K1 20","frames 3"])
                root_frame=capture("orbiter-steps-root",steps+["knob K2 5","knob K1 50","frames 3"])
                graph=lambda im:crop(im,76,141,4,20)
                assert len({graph(idle),graph(slew),graph(quant),graph(root_frame)})==4
                # Scale-only edit redraws its name; all other generator tiles stay fixed.
                selected=capture("orbiter-steps-scale-only",steps+["knob K2 3","frames 3"])
                assert crop(idle,170,240,164,176)!=crop(selected,170,240,164,176)
                assert crop(idle,0,170,24,240)==crop(selected,0,170,24,240)
                assert crop(idle,0,240,185,240)==crop(root_frame,0,240,185,240)
                assert crop(idle,0,120,50,185)==crop(quant,0,120,50,185)
                assert crop(idle,120,170,131,169)!=crop(quant,120,170,131,169)
                # Exact compact DIN font width, with all six names at the right of STEPS.
                small=ImageFont.truetype(str(root/s.FONT),9,layout_engine=ImageFont.Layout.BASIC)
                for name in ("MAJOR","MINOR","PENTATONIC","GAMELAN PELOG","RAAG BHAIRAV","RAAG SHREE"):
                    assert sum(round(small.getlength(ch)) for ch in name)<=68,name
                saved_steps=steps+["knob K2 4","knob K1 30","frames 3"]+press("SAVE")*2+press("HOME")+press("SEQ")+nxt*2
                assert step_state(saved_steps)==(800,4,4)
                recall_steps=saved_steps+["knob K1 -30","knob K2 -4","frames 3"]+press("SAVE")+press("EDIT")+press("HOME")+press("SEQ")+nxt*2
                assert step_state(recall_steps)==(800,4,4)
                print("PASS STEPS shared panel, scale name beside dial, header waveform, seven-bank navigation and save/recall")
                rout=x+nxt*2+["knob K3 3","knob K4 1","frames 3"]
                rt=orb_state(rout)
                assert rt[0]==3 and rt[1:4]==t0[1:4] and rt[4]==t0[4] and rt[7:10]==(2,5,7),rt
                cv=rout+nxt+["knob K1 1","knob K2 1","knob K3 3","knob K4 10","frames 3"]
                cs=orb_state(cv)
                assert cs[0]==4 and cs[1:10]==rt[1:10] and cs[10:]==(3,4,15,2),cs
                low=["knob K1 -100","knob K2 -100","knob K3 -100","knob K4 -100","frames 3"]
                assert orb_state(rout+low)[7:10]==(1,1,1)
                assert orb_state(cv+low)[10:]==(1,1,1,1)
                high=["knob K1 100","knob K2 100","knob K3 100","knob K4 100","frames 3"]
                assert orb_state(rout+high)[7:10]==(5,5,5)
                assert orb_state(cv+high)[10:]==(12,12,12,12)
                # Physical encoder steps from OFF traverse the custom menus.
                assert orb_state(rout+low+["knob K1 1","knob K2 2","knob K3 3","frames 3"])[7:10]==(2,3,7)
                assert orb_state(cv+low+["knob K1 1","knob K2 2","knob K3 3","knob K4 4","frames 3"])[10:]==(3,4,5,2)
                def orb_second(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_ORB_TRACE="1"),
                        input="\n".join(cmd+["frames 4","quit"])+"\n",text=True,check=True,timeout=60,stdout=subprocess.PIPE)
                    return tuple(map(int,[r for r in run.stdout.splitlines() if r.startswith("RS_ORB2 ")][-1].split()[1:]))
                assert orb_second(cv)==(1,)*7
                t_second=cv+nxt+["knob K1 2","knob K2 3","knob K3 4","frames 3"]
                assert orb_state(t_second)[0]==5 and orb_state(t_second)[7:]==cs[7:]
                unused=["knob K4 100","frames 3"]
                assert orb_state(rout+unused)==rt and orb_second(rout+unused)==orb_second(rout)
                assert orb_state(t_second+unused)==orb_state(t_second) and orb_second(t_second+unused)==orb_second(t_second)
                assert crop(capture("orbiter-tb-idle",t_second),0,240,0,240)==crop(capture("orbiter-tb-k4-unused",t_second+unused),0,240,0,240)
                assert seq_state(mroutes+unused)==ms and seq_state(droutes+unused)==ds
                print("PASS unused fourth encoder on both trigger and shared sequencer route banks")
                assert orb_second(t_second)==(3,7,8,1,1,1,1)
                cv_second=t_second+nxt+["knob K1 1","knob K2 2","knob K3 3","knob K4 4","frames 3"]
                assert orb_state(cv_second)[0]==6 and orb_state(cv_second)[7:]==cs[7:]
                assert orb_second(cv_second)==(3,7,8,3,4,5,2)
                saved=cv_second+press("SAVE")*2+press("HOME")+press("SEQ")
                changed=saved+["knob SELECT 5","frames 3","knob K1 -100","knob K2 -100","knob K3 -100","frames 3"]
                assert orb_second(changed)[:3]==(1,1,1)
                recalled=changed+press("SAVE")+press("EDIT")+press("HOME")+press("SEQ")
                assert orb_second(recalled)==(3,7,8,3,4,5,2)
                assert orb_state(recalled)[7:]==cs[7:]
                print("PASS dual destinations persist through production preset save and recall")
                capture("orbiter-secondary-triggers",t_second)
                capture("orbiter-secondary-cv",cv_second)
                wrapped=cv_second+nxt
                assert orb_state(wrapped)==(0,)+orb_state(cv_second)[1:]
                assert orb_second(wrapped)==orb_second(cv_second)
                capture("orbiter-triggers-labelled",orb)
                capture("orbiter-pitch-labelled",x)
                capture("orbiter-trigger-destinations",rout)
                capture("orbiter-cv-destinations",cv)
                drums_dest=rout+["knob K1 9","knob K2 -6","knob K3 3","frames 3"]
                assert orb_state(drums_dest)[7:10]==(13,12,11)
                capture("orbiter-prefixed-drums",drums_dest)
                cv_dest=cv+["knob K1 4","knob K2 7","knob K3 8","frames 3"]
                assert orb_state(cv_dest)[10:]==(11,8,15,6)
                capture("orbiter-prefixed-cv",cv_dest)
                capture("orbiter-seven-bank-wrap",wrapped)
                print("PASS Orbiter custom destination rotary navigation, seven banks, CV encoder order Y/X1/X2/X3, fourteen independent destinations and unchanged shared sources")
                drum=press("SEQ")*3+["knob PRESET 1","frames 3"]
                solo=seq_state(drum+pad(0));assert solo[0]==1 and solo[8]==1,solo
                duo=drum+pad(0)+pad(3)+pad(0)
                both=seq_state(duo);assert both[5]==1 and both[8]==3,both
                moved=duo+["key 0 down","frames 2","knob K1 1","frames 2","key 0 up","frames 3"]
                shift=seq_state(moved);assert shift[5]==2 and shift[8]==5,shift
                assert seq_state(duo+pad(0))[8]==1
                page2=moved+["knob K4 4","frames 3"]+press("OCT+")+pad(0)
                second=seq_state(page2);assert second[2]==32 and second[3]==1 and second[9]==4,second
                capture("sequencer-drums",moved)
                capture("sequencer-drums-page2",page2)
                # Actual held pad + K3 edits the selected track's count only.
                held=["key 0 down","frames 2","knob K3 3","frames 2"]
                release_pad=["key 0 up","frames 3"]
                mr=melody+pad(0)+held
                m4=seq_state(mr+release_pad)
                assert m4[6]&1 and (m4[6]&24)==24 and not m4[6]&96,m4
                assert not seq_state(mr+release_pad+pad(0))[6]&25
                capture("ratchet-melody-held",mr)
                dr=drum+pad(0)+held
                d4=seq_state(dr+release_pad)
                assert d4[8]==1 and (d4[6]&96)==96 and not d4[6]&24,d4
                assert not seq_state(dr+release_pad+pad(0))[6]&96
                capture("ratchet-drums-held",dr)
                # Both counts coexist in the same flags byte without interference.
                mixed=mr+release_pad+press("SEQ")+pad(0)+held+release_pad
                both_rat=seq_state(mixed)
                assert both_rat[0]==1 and both_rat[6]&121==121 and both_rat[8]==1,both_rat
                print("PASS physical K3 ratchet editing, independent counts and deletion, actual held-pad screenshots")
                accent=["key 0 down","frames 2","knob K2 1","frames 2"]
                normal=["key 0 down","frames 2","knob K2 -1","frames 2"]
                ma=melody+pad(0)+accent
                assert seq_state(ma+release_pad)[6]&2
                assert not seq_state(ma+release_pad+normal+release_pad)[6]&2
                capture("dynamics-melody-held",ma)
                da=drum+pad(0)+accent
                assert seq_state(da+release_pad)[6]&128
                assert not seq_state(da+release_pad+normal+release_pad)[6]&128
                assert not seq_state(da+release_pad+pad(0))[6]&128
                capture("dynamics-drums-held",da)
                mix=ma+release_pad+press("SEQ")+pad(0)+accent+release_pad
                both_accent=seq_state(mix)
                assert both_accent[6]&130==130 and both_accent[8]==1,both_accent
                print("PASS physical K2 dynamics; independent melody/drum accents; clear and delete")
                try:
                    for level in ("0","1"):
                        os.environ["RS_DYNAMICS_TEST"]=level
                        d.render(root,work/("dynamics-audio-"+level),["master 700","frames 4"]+press("PLAY")+["frames 60"])
                finally:
                    os.environ.pop("RS_DYNAMICS_TEST",None)
                norm=work/"dynamics-audio-0"; acc=work/"dynamics-audio-1"
                nr,ar=d.rms(d.mix(norm)),d.rms(d.mix(acc))
                assert nr>1 and ar>nr,(nr,ar)
                for ext in (".rings",".sky"):
                    assert norm.with_suffix(ext).read_bytes()==acc.with_suffix(ext).read_bytes(),ext
                print("PASS actual drum-only accent amplitude and unchanged Rings/Sky",nr,ar)
                print("PASS SLOOP-style step set/remove, hold edit, lane move, two drum lanes and page-two input")
                settled=hit+["midi 0x80 60 0","master 0","frames 80"]
                a=capture("settled",settled)
                b=capture("settled-later",settled+["frames 80"])
                c=capture("settled-bank",settled+press("HOME")*2)
                assert a[163*240*3:]==b[163*240*3:]==c[163*240*3:],"mallet snaps"
                # A post-strike POSITION turn must reposition the head without
                # a subsequent note, while the vertical endpoint stays fixed.
                right=settled+["knob K4 25","frames 8"]
                left=right+["knob K4 -25","frames 8"]
                r=capture("mallet-right",right)
                l=capture("mallet-left",left)
                assert r[163*240*3:]!=l[163*240*3:],"mallet ignores position after a strike"
                assert l[163*240*3:]==capture("mallet-left-later",left+["frames 80"])[163*240*3:],"mallet snapped after knob turn"
                def px(im,x,y):return tuple(im[(y*240+x)*3:(y*240+x)*3+3])
                def gold(p):return all(abs(a-b)<=8 for a,b in zip(p,(219,200,169)))
                assert gold(px(r,172,191)) and gold(px(l,68,191)),("settled head endpoint",px(r,172,191),px(l,68,191))
                active=capture("mallet-active-right",hit+["knob K4 25","frames 4"])
                assert any(gold(px(active,172,y)) for y in range(191,205)),"mallet ignores position during recoil"
                # Actual physical K1-K4 input, two endpoints, all five models.
                # Compare only the visual tile (not the changed knob/readout).
                # Also compare the corresponding full Living Sky foreground.
                def region(im):return im[163*240*3:]
                def changed(a,b):return sum(a[i:i+3]!=b[i:i+3] for i in range(0,len(a),3))
                def luminance(im):return sum(im[0::3])*3+sum(im[1::3])*6+sum(im[2::3])
                for model in range(5):
                    shape=["knob ALGO 1","frames 2"]*model
                    for knob,param in enumerate(("structure","brightness","damp","position"),1):
                        views={}
                        for level,delta in (("min",-25),("max",25)):
                            stem=work/f"reactive-{model}-{param}-{level}"
                            idle=Path(str(stem)+"-idle.ppm")
                            active=Path(str(stem)+"-active.ppm")
                            living=Path(str(stem)+"-living.ppm")
                            cmd=shape+[f"knob K{knob} {delta}","frames 6",f"screen {idle}"]+hit+[f"screen {active}"]+press("HOME")+[f"screen {living}","quit"]
                            subprocess.run([str(exe)],cwd=root,input="\n".join(cmd)+"\n",text=True,check=True,timeout=60,stdout=subprocess.DEVNULL)
                            views[level]=(region(pixels(idle)),region(pixels(active)),pixels(living))
                        low,high=views["min"],views["max"]
                        for index,name in enumerate(("idle","active","living")):
                            n=changed(low[index],high[index])
                            assert n>=18,(model,param,name,n)
                        if param=="brightness":
                            assert all(luminance(high[i])>luminance(low[i]) for i in range(3)),(model,param)
                        print("PASS reactive",model,param,*(changed(low[i],high[i]) for i in range(3)))
                # The time since the strike is >600ms: the raw sound, not
                # the mallet timeline, determines motion. Check all modes,
                # and confirm that muting MASTER yields a stationary tile.
                for model in range(5):
                    setup=["knob ALGO 1","frames 2"]*model+["knob K3 25","frames 6"]+hit+["midi 0x80 60 0","frames 48"]
                    one=region(capture(f"tail-{model}-a",setup))
                    two=region(capture(f"tail-{model}-b",setup+["frames 8"]))
                    quiet=setup+["master 0","frames 80"]
                    ma=region(capture(f"tail-{model}-mute",quiet))
                    mb=region(capture(f"tail-{model}-mute-later",quiet+["frames 9"]))
                    assert ma==mb,("muted animation",model)
                    # Some models may decay to silence naturally; never force
                    # movement without a signal. Sustained Sympathy must move.
                    if model==1:assert one!=two,"sympathetic tail stopped"
                    print("TAIL",model,changed(one,two))
                # A single screen, forever. Test actual input values
                # via the host-only probe rather than interpreting pixels.
                shape=capture("navigation-shape",["frames 5"])
                assert shape==capture("navigation-home-cycle",press("HOME")*4+["frames 5"])
                living=capture("navigation-living",press("HOME")+["frames 5"])
                assert living!=shape
                overview=capture("navigation-overview",press("GLO")*2+["frames 5"])
                assert overview!=shape
                assert shape==capture("navigation-glo-return",press("GLO")*3+["frames 5"])
                def state(cmd):
                    run=subprocess.run([str(exe)],cwd=root,env=dict(os.environ,RS_PANEL_TRACE="1"),
                        input="\n".join(["frames 1"]+cmd+["frames 1","quit"])+"\n",text=True,check=True,
                        timeout=60,stdout=subprocess.PIPE)
                    states=[tuple(map(int,row.split()[1:])) for row in run.stdout.splitlines() if row.startswith("RS_PANEL ")]
                    assert states,run.stdout
                    return states
                # columns: resonator, bank, model, poly, tune, key octave, sequencer, step page
                idle=state([])[-1]
                mode=state(["knob ALGO 1","frames 3"])[-1]
                voices=state(["knob SELECT 1","frames 3"])[-1]
                voice4=state(["knob SELECT 2","frames 3"])[-1]
                assert idle[:2]==(1,0) and mode[2]==idle[2]+1 and mode[3]==idle[3]
                assert voices[3]==min(2,idle[3]+1) and voices[2]==idle[2]
                assert voice4[3]==2 and state(["knob SELECT -25","frames 3"])[-1][3]==0
                assert state(["knob SELECT -25","frames 3","knob SELECT 1","frames 3"])[-1][3]==1
                assert state(press("HOME")*4)[-1][:5]==idle[:5]
                assert state(press("HOME"))[-1][8:]==(1,0,0)
                assert state(press("HOME")*2)[-1][0]==1
                assert state(press("GLO"))[-1][8:]==(0,1,0)
                assert state(press("GLO")*2)[-1][8:]==(0,0,1)
                assert state(press("GLO")*3)[-1][0]==1
                assert state(press("HOME")+press("GLO")*3)[-1][8:]==(1,0,0)
                assert state(press("FX")+press("HOME"))[-1][0]==1
                assert state(press("FX")+["knob ALGO 1","knob SELECT 1","frames 4"]+press("HOME"))[-1][:5]==idle[:5]
                tapup=press("OCT+");tapdown=press("OCT-")
                def hold(button,n=40):return [f"btn {button}",f"frames {n}",f"btn {button} up","frames 3"]
                assert state(tapup)[-1][4]==idle[4]+1
                assert state(tapdown)[-1][4]==idle[4]-1
                assert state(tapup+tapdown)[-1][4]==idle[4]
                for btn,sign in (("OCT+",1),("OCT-",-1)):
                    timeline=state(hold(btn,100))
                    assert timeline[-1][4]==idle[4]+12*sign
                    assert set(row[4] for row in timeline)=={idle[4],idle[4]+12*sign},"hold made a preliminary semitone or repeated"
                    assert state(hold(btn,15))[-1][4]==idle[4]+sign
                assert state(hold("OCT+",40)*4)[-1][4]==24
                assert state(hold("OCT-",40)*4)[-1][4]==-24
                assert state(hold("OCT+",40)+tapdown)[-1][4]==11
                assert state(["btn OCT+","frames 8","btn OCT-","frames 50","btn OCT+ up","btn OCT- up","frames 3"])[-1][4]==idle[4]
                assert state(["btn OCT+","frames 8"]+press("FX")+["frames 40","btn OCT+ up","frames 3"]+press("HOME"))[-1][4]==idle[4]
                other=state(press("FX")+tapup+press("HOME"))[-1]
                assert other[4]==idle[4] and other[5]==idle[5]+1
                seq=state(press("SEQ")*2+tapup+tapdown)
                assert seq[-1][4]==idle[4] and seq[-1][5]==idle[5] and seq[-1][6]==1
                print("PASS two HOME screens; GLO Global/Overview/return; moving frequency dial; ALGO model; SELECT polyphony; semitone tap; one octave hold; bounds; page isolation")
                for knob in ("K1","K2","K3","K4"):
                    assert state([f"knob {knob} 1","frames 3"])[-1][:5]==idle[:5]
                t1=capture("navigation-tune-one",tapup)
                t12=capture("navigation-tune-octave",hold("OCT+",40))
                # Only sample the dial, excluding the numeric readout and hint.
                dial=lambda im:b"".join(im[(y*240+3)*3:(y*240+47)*3] for y in range(62,104))
                assert dial(t1)!=dial(t12),"frequency dial did not rotate"
                capture("navigation-tuning",hold("OCT+",40)+tapdown)
                capture("navigation-font-sky",press("FX"))
                capture("navigation-font-orbiter",press("SEQ"))
                capture("navigation-font-global",press("GLO"))
                capture("navigation-font-overview",press("GLO")*2)
                frozen=press("FX")+["knob PRESET 1","frames 2"]+press("HOME")*2+["frames 12"]+press("REC")+["frames 12"]
                assert capture("frozen",frozen)==capture("frozen-later",frozen+["frames 30"])
                assert len({captures[("depth",f"living-{i}")] for i in range(4)})==4
        for name in cases:
            a=work/f"base-{name}";b=work/f"depth-{name}"
            for ext in (".rings",".mix",".wav",".sky"):
                v=a.with_suffix(ext).read_bytes()
                assert v and v==b.with_suffix(ext).read_bytes(),(name,ext)
            old,new=captures[("base",name)],captures[("depth",name)]
            if name.startswith("living"):
                assert old==new,name # artwork / audio-reactive geometry only
            elif name.startswith("resonator") or name in ("transition-stress","tune-tap"):
                assert old[163*240*3:]!=new[163*240*3:],name
                assert old[:163*240*3]!=new[:163*240*3],name
            else:
                assert old!=new,name # font and/or page title changed
        print("PASS exact before/after audio and scaled Resonator geometry; DIN text and title-case page headers; five model and four Sky backgrounds, wet reverb, drums, LFO, ENV, patchbay; stable live-position mallet, freeze, all 60 directed mode transitions with held notes and 1/2/4 voices")
    finally:
        for path,data in variant.items():(root/path).write_bytes(data)
    s.verify(root)

if __name__=="__main__":main(Path(sys.argv[1]).resolve())

