#!/usr/bin/env python3
"""Production control, project migration and stereo PCM tests for Stage 9J."""
from pathlib import Path
import os,sys,subprocess
import fx_panel_profile as s
import test_drums_profile as d

def main(root):
    s.verify(root)
    base=s.prev.expected(root);variant=s.expected(root)
    work=root/"build/rs-fx9j";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    common=b"""
#include <assert.h>
static void fx_press(int b){host_button(b,1);host_frames(1);host_button(b,0);host_frames(1);}
static void fx_turn(unsigned knob,int delta){fm1_in.enc_steps[FW_KNOB_MATRIX[knob]]+=delta;host_frames(2);}
"""
    setup=b"""
static void fx_audio_setup(void){
    const char* m=getenv("RS_FX_AUDIO");
    if(!m)return;
    if(!strncmp(m,"model",5))le_param[LP_RES_MODEL]=atoi(m+5);
    else if(!strncmp(m,"sky",3)){le_param[LP_LOC_MODE]=atoi(m+3);le_sky_enabled=1;}
}
"""
    new_setup=setup.replace(b"    if(!m)return;",b"""    if(!m)return;
    if(!strcmp(m,"res-wet")){le_master_amount=1000;le_master_mix=1000;}
    if(!strcmp(m,"drum-wet")){le_drum_send=1000;le_master_mix=1000;}
    if(!strcmp(m,"both-wet")){le_master_amount=1000;le_drum_send=1000;le_master_mix=1000;}
    if(!strcmp(m,"both-muted")){le_master_amount=1000;le_drum_send=1000;le_master_mix=0;}
    if(!strcmp(m,"tail")||!strcmp(m,"dry-tail"))le_master_decay=1000;
    if(!strcmp(m,"tail")){le_master_amount=1000;le_master_mix=1000;}
""")
    probe=b"""
static void fx_change(int id,unsigned knob){
    int v=prm_get(id);fx_turn(knob,v<PRM[id].hi?1:-1);assert(prm_get(id)!=v);
}
static void fx_test(void){
    if(!getenv("RS_FX_TEST"))return;
    host_frames(2);assert(page==P_RES);
    fx_press(FW_BTN_FX);assert(page==P_LOC_A&&panel_bank==0&&panel_bank_count(page)==2);
    int grains[]={L_POS,L_SIZE,L_DENS,L_TEX},blend[]={L_PITCH,L_BLEND,L_SPREAD,L_FB};
    for(unsigned i=0;i<4;i++){assert(panel_param(page,panel_key_slot(page,0,i+1))==grains[i]);fx_change(grains[i],FW_KNOB_1+i);}
    fx_change(O_RES_LOC,FW_KNOB_SELECT);assert(page==P_LOC_A&&panel_bank==0);
    int freeze=le_param[LP_LOC_FREEZE];fx_press(FW_BTN_EDIT);assert(le_param[LP_LOC_FREEZE]!=freeze);
    fx_press(FW_BTN_EDIT);assert(le_param[LP_LOC_FREEZE]==freeze);
    int pitch=prm_get(L_PITCH),pos=prm_get(L_POS);
    host_button(FW_BTN_FX,1);fm1_in.enc_steps[FW_KNOB_MATRIX[FW_KNOB_1]]+=1;
    host_frames(10);assert(page==P_LOC_B&&panel_bank==1&&prm_get(L_PITCH)==pitch&&prm_get(L_POS)==pos);
    host_button(FW_BTN_FX,0);host_frames(2);
    for(unsigned i=0;i<4;i++){assert(panel_param(page,panel_key_slot(page,1,i+1))==blend[i]);fx_change(blend[i],FW_KNOB_1+i);}
    fx_change(O_RES_LOC,FW_KNOB_SELECT);assert(panel_bank==1);
    int mode=prm_get(L_MODE);fx_turn(FW_KNOB_ALGO,1);assert(prm_get(L_MODE)==(mode+1)%4);
    fx_turn(FW_KNOB_PRESET,1);assert(le_sky_enabled);
    fx_turn(FW_KNOB_PRESET,-1);assert(!le_sky_enabled);
    fx_press(FW_BTN_FX);assert(page==P_REVERB&&panel_bank_count(page)==1);
    const int rev[]={G_MASTER_ENABLE,G_MASTER_DECAY,G_MASTER_AMOUNT,D_SEND};
    for(unsigned i=0;i<4;i++){assert(panel_param(page,panel_key_slot(page,0,i+1))==rev[i]);fx_change(rev[i],FW_KNOB_1+i);}
    prm_set(G_MASTER_AMOUNT,0);prm_set(D_SEND,0);host_frames(5);assert(!le_rev_diag[RD_ON]);
    prm_set(G_MASTER_AMOUNT,500);host_frames(5);assert(le_rev_diag[RD_ON]);
    prm_set(G_MASTER_AMOUNT,0);prm_set(D_SEND,500);host_frames(5);assert(le_rev_diag[RD_ON]);
    prm_set(D_SEND,0);host_frames(5);assert(!le_rev_diag[RD_ON]&&le_rev_diag[RD_MON]==0);
    fx_press(FW_BTN_FX);assert(page==P_LOC_A&&panel_bank==0);
    fx_press(FW_BTN_GLO);assert(page==P_VIS);fx_press(FW_BTN_GLO);assert(page==P_GLOBAL);
    assert(panel_param(page,panel_key_slot(page,0,4))==L_QUALITY);fx_change(L_QUALITY,FW_KNOB_4);
    fx_press(FW_BTN_GLO);assert(page==P_LOC_A);
    /* Exercise actual persisted V5 -> V6 migration, both bypassed and active,
       with the unchanged record size and real storage API. */
    memset(&bank,0,sizeof bank);bank.magic=BANK_MAGIC_V5;bank.size=sizeof bank;bank.valid=3;
    for(int i=0;i<2;i++){
        capture_core(&bank.p[i].core);capture_extra(&bank.p[i]);bank.p[i].rev=i;
        bank.p[i].send=321;bank.p[i].drum_send=654;
    }
    assert(!fw_store_save(0,&bank,sizeof bank));read_bank(0);
    assert(bank.magic==BANK_MAGIC&&bank.valid==3);
    assert(bank.p[0].rev==1000&&bank.p[0].send==0&&bank.p[0].drum_send==0);
    assert(bank.p[1].rev==1000&&bank.p[1].send==321&&bank.p[1].drum_send==654);
    restore_project(&bank.p[1]);assert(le_master_mix==1000&&le_master_amount==321&&le_drum_send==654);
    le_master_mix=730;capture_extra(&bank.p[1]);assert(!fw_store_save(0,&bank,sizeof bank));
    read_bank(0);restore_project(&bank.p[1]);assert(le_master_mix==730&&le_master_amount==321&&le_drum_send==654);
    puts("PASS exact FX button cycle, all two-bank Sky controls, dedicated controls, automatic reverb, quality and V5/V6 project roundtrip");
}
"""
    def press(key):return [f"btn {key}","frames 1",f"btn {key} up","frames 2"]
    notes=["master 800","frames 30","midi 0x90 60 110","frames 8","midi 0x80 60 0","frames 20"]
    drums=press("HOME")*2+["knob ALGO 1","frames 3"]+press("EDIT")+["key 0 down","frames 2","key 0 up","frames 90"]
    cases=[("model"+str(i),notes+["frames 40"]) for i in range(5)]+[("sky"+str(i),notes+["frames 40"]) for i in range(4)]+[("dry-drums",["master 800","frames 30"]+drums),("dry-both",notes+drums)]
    try:
        for label,files in (("base",base),("variant",variant)):
            for p,data in files.items():(root/p).write_bytes(data)
            code=(new_setup+common+probe if label=="variant" else setup)
            call=b"    fx_audio_setup();\n"+(b"    fx_test();\n" if label=="variant" else b"")
            patched=original.replace(b"static int host_command(char *line)",code+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n"+call+b"    while")
            assert b"    fx_audio_setup();" in patched
            host.write_bytes(patched)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:
                os.environ["RS_FX_AUDIO"]=name
                d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:
            for ext in (".rings",".sky",".mix",".wav"):
                a=(work/f"base-{name}").with_suffix(ext);b=(work/f"variant-{name}").with_suffix(ext)
                assert a.stat().st_size and a.read_bytes()==b.read_bytes(),(name,ext)
        print("PASS bit-exact Stage 9I dry playback all five models, four Sky algorithms, drums and both tracks")
        os.environ.pop("RS_FX_AUDIO",None)
        exe=root/"build/host/sim"
        subprocess.run([str(exe)],cwd=root,input="quit\n",text=True,check=True,env=dict(os.environ,RS_FX_TEST="1"))
        # Host processes are fresh; ensure dry/sends/Mix endpoints and
        # independent sends are exercised through the production mixer.
        audio={}
        for mode,lines in (("res-wet",notes+["frames 40"]),("drum-wet",["master 800","frames 30"]+drums),
                           ("both-wet",notes+drums),("both-muted",notes+drums)):
            os.environ["RS_FX_AUDIO"]=mode
            audio[mode]=d.mix(d.render(root,work/mode,lines))
        baseline=d.mix(work/"variant-dry-both")
        assert audio["both-muted"]==baseline,"Mix zero must be exactly dry"
        assert audio["res-wet"]!=d.mix(work/"variant-model0")
        assert audio["drum-wet"]!=d.mix(work/"variant-dry-drums")
        assert audio["both-wet"]!=baseline
        for mode,pcm in audio.items():
            assert max(max(abs(l),abs(r)) for l,r in pcm)<32767,mode
        # Sending zero stops new excitation but not the already-generated tail.
        tail_cmd=["master 800","frames 30"]+press("FX")*3+[
            "midi 0x90 60 110","frames 12","midi 0x80 60 0","frames 2",
            "knob K3 -100","frames 3","frames 24"]
        for mode in ("tail","dry-tail"):
            os.environ["RS_FX_AUDIO"]=mode
            audio[mode]=d.mix(d.render(root,work/mode,tail_cmd))
        assert audio["tail"][-8000:]!=audio["dry-tail"][-8000:],"tail cut at zero send"
        print("PASS both independent sends, Mix zero exact dry, audible wet return, no hard rails, natural zero-send tail")
        os.environ.pop("RS_FX_AUDIO",None)
        def capture(name,cmd):
            p=work/(name+".ppm")
            subprocess.run([str(exe)],cwd=root,input="\n".join(["frames 3"]+cmd+[f"screen {p}","quit"])+"\n",text=True,check=True)
            assert p.stat().st_size>172800
        capture("sky-grains",press("FX"))
        capture("sky-blend",press("FX")*2)
        capture("sky-frozen",press("FX")+press("EDIT"))
        capture("master-reverb",press("FX")*3)
        capture("global-quality",press("GLO")*2)
    finally:
        os.environ.pop("RS_FX_AUDIO",None)
        host.write_bytes(original)
        for p,data in variant.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
