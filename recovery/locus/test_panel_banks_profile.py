#!/usr/bin/env python3
"""Actual main-loop bank ownership, visual geometry and identical-setting audio comparison."""
from pathlib import Path
import os,sys,subprocess
import panel_banks_profile as s
import test_drums_profile as d

def pixels(path):
    header,wh,mx,data=path.read_bytes().split(b"\n",3)
    assert (header,wh,mx)==(b"P6",b"240 240",b"255") and len(data)==172800
    return data
def rgb565(r,g,b):return bytes(((r>>3)*255//31,(g>>2)*255//63,(b>>3)*255//31))
def main(root):
    s.verify(root)
    base=s.prev.expected(root);variant=s.expected(root)
    work=root/"build/rs-panel-banks";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    setup=b"""
#include <assert.h>
static void banks_audio_setup(void){
    const char* mode=getenv("RS_BANK_AUDIO");
    if(!mode)return;
    if(!strncmp(mode,"model",5)){page=P_RES;le_param[LP_RES_MODEL]=atoi(mode+5);}
    else if(!strncmp(mode,"sky",3)){page=P_LOC_A;le_param[LP_LOC_MODE]=atoi(mode+3);le_sky_enabled=1;}
    else if(!strcmp(mode,"drums"))page=P_DRUM;

}
"""
    probe=b"""
static void bank_press(int b){host_button(b,1);host_frames(1);host_button(b,0);host_frames(1);}
static void bank_turn(unsigned knob,int delta){fm1_in.enc_steps[FW_KNOB_MATRIX[knob]]+=delta;host_frames(2);}
static void bank_change(int id,unsigned k){
    const unsigned knobs[]={FW_KNOB_1,FW_KNOB_2,FW_KNOB_3,FW_KNOB_4};
    int before=prm_get(id);bank_turn(knobs[k-1],before<PRM[id].hi?1:-1);
    assert(prm_get(id)!=before);
}
static void bank_test(void){
    if(!getenv("RS_BANK_TEST"))return;
    host_frames(2);assert(page==P_RES&&panel_bank==0&&home_track==0&&panel_bank_count(P_RES)==2);
    for(int p=0;p<P_COUNT;p++){
        unsigned seen=0;
        for(unsigned bank=0;bank<panel_bank_count(p);bank++){
            unsigned keys=0;
            for(int slot=0;slot<panel_slot_count(p);slot++){
                unsigned k=panel_slot_key(p,bank,slot);
                if(!k)continue;
                assert(k<=4&&!(keys&(1u<<k))&&!(seen&(1u<<slot)));
                assert(panel_key_slot(p,bank,k)==slot);
                keys|=1u<<k;seen|=1u<<slot;
            }
        }
        for(int slot=0;slot<panel_slot_count(p);slot++)assert(!!(seen&(1u<<slot))==(panel_param(p,slot)>=0&&!panel_dedicated_slot(p,slot)));
    }
    /* Resonator is directly editable on startup, no EDIT needed. */
    bank_change(R_STRUCT,1);bank_change(R_BRIGHT,2);bank_change(R_DAMP,3);bank_change(R_POS,4);
    int values[7];for(int i=0;i<7;i++)values[i]=prm_get(PAGE_PRM[P_RES][i]);
    /* SELECT no longer navigates Resonator. HOME is edge-triggered, and
       coincident K deltas cannot edit the new bank. */
    bank_turn(FW_KNOB_SELECT,1);assert(panel_bank==0);
    for(int i=0;i<7;i++)assert(values[i]==prm_get(PAGE_PRM[P_RES][i]));
    host_button(FW_BTN_HOME,1);
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_1]]+=1;
    host_frames(10);assert(page==P_RES&&panel_bank==1);
    for(int i=0;i<7;i++)assert(values[i]==prm_get(PAGE_PRM[P_RES][i]));
    host_button(FW_BTN_HOME,0);host_frames(2);
    bank_change(R_MODEL,1);bank_change(R_POLY,2);bank_change(R_TUNE,3);
    for(int i=0;i<7;i++)values[i]=prm_get(PAGE_PRM[P_RES][i]);
    bank_turn(FW_KNOB_4,1);bank_turn(FW_KNOB_SELECT,-1);
    bank_turn(FW_KNOB_ALGO,1);bank_turn(FW_KNOB_PRESET,1);
    assert(page==P_RES&&panel_bank==1);
    for(int i=0;i<7;i++)assert(values[i]==prm_get(PAGE_PRM[P_RES][i]));
    bank_press(FW_BTN_HOME);assert(page==P_HOME);
    bank_turn(FW_KNOB_ALGO,1);assert(home_track==1);
    bank_press(FW_BTN_EDIT);assert(page==P_DRUM&&panel_bank==0);
    bank_change(D_KIT,1);bank_change(D_VOLUME,2);bank_change(D_SEND,3);
    bank_press(FW_BTN_FX);assert(page==P_LOC_A&&panel_bank==0);
    bank_change(L_POS,1);bank_change(L_SIZE,2);bank_change(L_DENS,3);bank_change(L_TEX,4);
    /* Dedicated controls work with each bank, including mode wrap at both ends. */
    for(unsigned bank=0;bank<3;bank++){
        assert(panel_bank==bank);
        int mode=prm_get(L_MODE),freeze=le_param[LP_LOC_FREEZE];
        bank_turn(FW_KNOB_ALGO,1);assert(prm_get(L_MODE)==(mode+1)%4);
        bank_turn(FW_KNOB_ALGO,-1);assert(prm_get(L_MODE)==mode);
        bank_turn(FW_KNOB_PRESET,1);assert(le_sky_enabled);
        bank_turn(FW_KNOB_PRESET,1);assert(le_sky_enabled);
        bank_turn(FW_KNOB_PRESET,-1);assert(!le_sky_enabled);
        bank_turn(FW_KNOB_PRESET,-1);assert(!le_sky_enabled);
        bank_press(FW_BTN_EDIT);assert(le_param[LP_LOC_FREEZE]!=freeze&&!le_sky_enabled);
        bank_press(FW_BTN_REC);assert(le_param[LP_LOC_FREEZE]!=freeze);
        bank_press(FW_BTN_EDIT);assert(le_param[LP_LOC_FREEZE]==freeze&&!le_sky_enabled);
        if(bank==1){bank_change(L_PITCH,1);bank_change(L_BLEND,2);bank_change(L_SPREAD,3);bank_change(L_FB,4);}
        if(bank==2){
            bank_change(L_QUALITY,1);bank_change(O_RES_LOC,2);
            int sky_values[11];for(int i=0;i<11;i++)sky_values[i]=prm_get(panel_param(page,i));
            bank_turn(FW_KNOB_3,1);bank_turn(FW_KNOB_4,1);
            for(int i=0;i<11;i++)assert(sky_values[i]==prm_get(panel_param(page,i)));
        }
        bank_turn(FW_KNOB_SELECT,1);
    }
    assert(panel_bank==0&&page==P_LOC_A);
    prm_set(L_MODE,3);bank_turn(FW_KNOB_ALGO,1);assert(prm_get(L_MODE)==0);
    bank_turn(FW_KNOB_ALGO,-1);assert(prm_get(L_MODE)==3);
    int pos=prm_get(L_POS),pitch=prm_get(L_PITCH);
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_SELECT]]+=1;
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_1]]+=1;
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_ALGO]]+=1;
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_PRESET]]+=1;
    host_frames(2);assert(panel_bank==1&&prm_get(L_MODE)==0&&le_sky_enabled);
    assert(prm_get(L_POS)==pos&&prm_get(L_PITCH)==pitch);
    int mode=prm_get(L_MODE),enabled=le_sky_enabled;
    bank_press(FW_BTN_FX);assert(page==P_REVERB);
    bank_turn(FW_KNOB_ALGO,1);bank_turn(FW_KNOB_PRESET,-1);
    assert(prm_get(L_MODE)==mode&&le_sky_enabled==enabled);
    bank_press(FW_BTN_FX);assert(page==P_REV_SENDS);
    bank_press(FW_BTN_FX);assert(page==P_LOC_A&&panel_bank==0);
    bank_press(FW_BTN_HOME);assert(page==P_RES&&panel_bank==0);
    bank_press(FW_BTN_HOME);assert(page==P_RES&&panel_bank==1);
    bank_press(FW_BTN_HOME);assert(page==P_HOME);
    bank_turn(FW_KNOB_ALGO,-1);assert(home_track==0);
    bank_press(FW_BTN_EDIT);assert(page==P_RES&&panel_bank==0);
    bank_press(FW_BTN_SEQ);assert(page==P_CHANCE&&panel_bank==0);
    bank_change(O_RATE,1);bank_change(O_DENSITY,2);bank_change(O_JITTER,3);bank_change(O_DEJA,4);
    bank_turn(FW_KNOB_SELECT,1);assert(panel_bank==1);
    bank_change(O_SPREAD,1);bank_change(O_BIAS,2);bank_change(O_STEPS,3);bank_change(O_LENGTH,4);
    bank_turn(FW_KNOB_SELECT,1);assert(panel_bank==2);
    bank_change(O_STRUM,1);bank_change(O_PITCH,2);bank_change(O_DRUM,3);bank_change(O_MOD,4);
    bank_turn(FW_KNOB_SELECT,1);assert(panel_bank==3);
    bank_change(S_BPM,1);bank_change(S_TRANSPOSE,2);
    int orb_values[14];for(int i=0;i<14;i++)orb_values[i]=prm_get(panel_param(page,i));
    bank_turn(FW_KNOB_3,1);bank_turn(FW_KNOB_4,1);
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_SELECT]]+=1;
    fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_1]]+=1;
    host_frames(2);assert(panel_bank==0);
    for(int i=0;i<14;i++)assert(orb_values[i]==prm_get(panel_param(page,i)));
    bank_press(FW_BTN_SEQ);assert(page==P_SEQ);
    bank_press(FW_BTN_SEQ);assert(page==P_DRUM_SEQ);
    bank_press(FW_BTN_SEQ);assert(page==P_CHANCE&&panel_bank==0);
    bank_press(FW_BTN_SAVE);assert(page==P_PROJECT);
    int prev_slot=project_slot;bank_turn(FW_KNOB_SELECT,prev_slot<3?1:-1);assert(project_slot!=prev_slot);
    bank_press(FW_BTN_HOME);assert(page==P_RES&&panel_bank==0);
    bank_press(FW_BTN_HOME);assert(page==P_RES&&panel_bank==1);
    bank_press(FW_BTN_HOME);assert(page==P_HOME);
    bank_press(FW_BTN_HOME);assert(page==P_RES&&panel_bank==0);
    bank_press(FW_BTN_GLO);assert(page==P_VIS);
    bank_press(FW_BTN_GLO);assert(page==P_GLOBAL);
    bank_press(FW_BTN_GLO);assert(page==P_RES&&panel_bank==0);
    bank_press(FW_BTN_GLO);assert(page==P_VIS);
    int playing=ls_param[LS_PLAY];
    bank_press(FW_BTN_PLAY);assert(ls_param[LS_PLAY]!=playing&&page==P_VIS);
    bank_press(FW_BTN_HOME);assert(page==P_HOME&&ls_param[LS_PLAY]!=playing);
    bank_press(FW_BTN_PLAY);assert(ls_param[LS_PLAY]==playing);
    bank_press(FW_BTN_HOME);assert(page==P_RES&&panel_bank==0);
    puts("PASS all page banks unique K1-K4, inactive no-op, atomic bank change, Home track selection, FX/Orbiter/project navigation");
}
"""
    cmds=["master 800","frames 15","midi 0x90 60 110","frames 8","midi 0x90 67 85","frames 20","midi 0x80 60 0","midi 0x80 67 0","frames 40"]
    cases=[("model"+str(i),cmds) for i in range(5)]+[("sky"+str(i),cmds) for i in range(4)]+[
        ("drums",["master 800","frames 10","key 0 down","frames 2","key 0 up","frames 60"]),
        ("living",["btn GLO","frames 1","btn GLO up","frames 2"]+cmds),
        ("play",["master 800","frames 10","btn PLAY","frames 1","btn PLAY up","frames 60"])]
    try:
        for label,files in (("base",base),("variant",variant)):
            for path,data in files.items():(root/path).write_bytes(data)
            extra=probe if label=="variant" else b""
            call=b"    bank_test();\n" if extra else b""
            patched=original.replace(b"static int host_command(char *line)",setup+extra+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    banks_audio_setup();\n"+call+b"    while")
            assert b"    banks_audio_setup();" in patched
            host.write_bytes(patched)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:
                os.environ["RS_BANK_AUDIO"]=name
                d.render(root,work/f"{label}-{name}",lines)
            os.environ.pop("RS_BANK_AUDIO",None)
        for name,_ in cases:
            for ext in (".rings",".mix",".wav",".sky"):
                a=(work/f"base-{name}").with_suffix(ext);b=(work/f"variant-{name}").with_suffix(ext)
                assert a.stat().st_size and a.read_bytes()==b.read_bytes(),(name,ext)
        print("PASS exact Stage 9A audio under identical sound settings, all five models, four Sky modes, drums and transport")
        exe=root/"build/host/sim"
        subprocess.run([str(exe)],cwd=root,input="quit\n",text=True,check=True,env=dict(os.environ,RS_BANK_TEST="1"))
        def press(key):return [f"btn {key}","frames 1",f"btn {key} up","frames 2"]
        def capture(name,cmd):
            path=work/(name+".ppm")
            subprocess.run([str(exe)],cwd=root,input="\n".join(["frames 3"]+cmd+[f"screen {path}","quit"])+"\n",text=True,check=True)
            return pixels(path)
        home=capture("home",[])
        shape=capture("shape",press("HOME")*3)
        model=capture("model-bank",press("HOME"))
        overview=capture("overview",press("HOME")*2)
        def px(p,x,y):return p[(y*240+x)*3:(y*240+x)*3+3]
        cap=rgb565(37,62,68);dim=rgb565(17,31,34)
        assert px(shape,27,69)==dim and px(shape,147,69)==cap
        assert px(model,27,69)==cap and px(model,147,69)==dim
        assert home[:144*240*3]==shape[:144*240*3] and overview!=home and model!=home
        # Playback settles to one pose. Changing HOME bank after a completed
        # hit must not reset it to the initial position.
        note=["master 900","midi 0x90 60 110","frames 5","midi 0x80 60 0","frames 80"]
        settled=capture("mallet-settled",note)
        later=capture("mallet-later",note+["frames 80"])
        after_bank=capture("mallet-bank-change",note+press("HOME"))
        region=lambda frame:frame[144*240*3:]
        assert region(settled)==region(later)==region(after_bank)
        assert region(settled)!=region(home),"mallet returned to initial idle position"
        lower=[]
        for i in range(5):
            image=capture(f"resonator-model-{i}",press("HOME")+["knob K1 1","frames 2"]*i+["master 900","midi 0x90 60 110","frames 5"])
            lower.append(image[144*240*3:])
        assert len(set(lower))==5,"missing distinct model geometry"
        capture("home-drums",press("HOME")+press("HOME")+["knob ALGO 1","frames 3"])
        capture("drum-controls",press("HOME")+press("HOME")+["knob ALGO 1","frames 3"]+press("EDIT"))
        sky1=capture("sky-bank-1",press("FX"))
        sky2=capture("sky-bank-2",press("FX")+["knob SELECT 1","frames 3"])
        sky3=capture("sky-bank-3",press("FX")+["knob SELECT 2","frames 3"])
        # Sample the center of each physical knob, away from its pointer.
        # 45% RGB565 compositing over C_BG (rounding to nearest channel).
        faded=rgb565(16,40,40)
        assert px(sky1,40,88)==cap and px(sky2,40,88)==faded and px(sky3,40,88)==faded
        assert px(sky1,200,88)==faded and px(sky2,200,88)==cap
        assert px(sky1,30,157)==faded and px(sky3,30,157)==cap
        assert len({sky1,sky2,sky3})==3
        def mode_pixels(p):
            return b"".join(p[(y*240)*3:(y*240+120)*3] for y in range(24,54))
        assert mode_pixels(sky1)==mode_pixels(sky2)==mode_pixels(sky3)
        live=capture("sky-live",press("FX")+["knob PRESET 1","frames 3"])
        frozen=capture("sky-frozen",press("FX")+["knob PRESET 1","frames 3"]+press("EDIT"))
        assert live[219*240*3:]!=frozen[219*240*3:]
        orb_frames=[capture("orbiter-bank-"+str(i+1),press("SEQ")+([] if i==0 else ["knob SELECT "+str(i),"frames 3"])) for i in range(4)]
        assert len(set(orb_frames))==4
        # Fixed knob centers and 45% compositing (sample away from pointers).
        # Pointer crosses some cap pixels at every setting: use a central
        # square and majority RGB565 color rather than a single pixel.
        def orb_cap(frame,x,y,color):
            return sum(px(frame,x+dx,y+dy)==color for dx in range(-5,6) for dy in range(-5,6))>80
        assert orb_cap(orb_frames[0],59,70,cap) and orb_cap(orb_frames[1],59,70,faded)
        assert orb_cap(orb_frames[0],181,70,faded) and orb_cap(orb_frames[1],181,70,cap)
        assert orb_cap(orb_frames[2],59,70,faded) and orb_cap(orb_frames[3],181,70,faded)
        assert capture("orbiter-playing",press("SEQ")+press("PLAY")+["frames 30"])==orb_frames[0]
        print("PASS Orbiter all eight original dials, six routing/tempo controls, 45% inactive ink and static playback panel")
        drum=press("HOME")+press("HOME")+["knob ALGO 1","frames 3"]+press("EDIT")
        capture("visual-drums-active",drum+["key 0 down","frames 4","key 0 up","frames 2"])
        capture("visual-orbiter-active",press("SEQ")+press("PLAY")+["frames 30"])
        capture("visual-reverb",press("FX")+press("FX"))
        capture("visual-lfo",press("LFO"))
        capture("visual-env",press("ENV"))
        capture("visual-patchbay",press("ARP"))
        living_idle=capture("living-sky-bypass",press("GLO")+["frames 12"])
        living=[]
        for mode in range(4):
            commands=press("FX")+["knob PRESET 1","frames 2"]+["knob ALGO 1","frames 2"]*mode+press("GLO")+["frames 12"]
            living.append(capture(f"living-sky-mode-{mode}",commands))
        assert len(set(living+[living_idle]))==5
        commands=press("FX")+["knob PRESET 1","frames 2"]+press("GLO")+["frames 12"]+press("REC")+["frames 12"]
        frozen1=capture("living-sky-freeze",commands)
        frozen2=capture("living-sky-freeze-later",commands+["frames 30"])
        assert frozen1==frozen2
        capture("living-sky-return",press("GLO")+press("HOME"))
        print("PASS Living Sky GLO navigation, four backgrounds, bypass and frozen phase")

        print("PASS module visualizer capture set (drums, Orbiter, reverb, LFO, ENV, patchbay)")
        print("PASS actual HOME cycle, two bank highlights, retained mallet endpoint and five distinct model visuals")
    finally:
        os.environ.pop("RS_BANK_AUDIO",None)
        host.write_bytes(original)
        for path,data in variant.items():(root/path).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())



