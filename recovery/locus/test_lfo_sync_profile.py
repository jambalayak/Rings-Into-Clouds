#!/usr/bin/env python3
"""Production clock, actual LFO audio, physical controls and preset migration."""
from pathlib import Path
import os,sys,subprocess,tempfile
import lfo_sync_profile as s
import test_drums_profile as d
import test_resonator_profile as rs
import test_sky_profile as st

def main(root):
    s.verify(root)
    v=s.expected(root);base=s.prev.expected(root)
    here=Path(__file__).parent/"modulation"
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp);(p/"fw.h").write_text('#define FW_FS_HZ 48000\n#define FW_POOL\n#define RING_PUBLISH() __asm__ volatile("" ::: "memory")\n')
        flags=[os.environ.get("CC","cc"),"-O2","-g","-fsanitize=address,undefined","-fno-sanitize-recover=all"]
        subprocess.run(flags+["-Wall","-Wextra","-Werror",str(here/"test_lfo_sync.c"),"-o",str(p/"test")],check=True)
        subprocess.run([str(p/"test")],check=True)
        subprocess.run(flags+["-I"+tmp,"-I"+str((root/s.SEQ).parent),str(root/s.SEQ),str(here/"test_lfo_clock.c"),"-o",str(p/"test")],check=True)
        subprocess.run([str(p/"test")],check=True)
    work=root/"build/rs-lfo-sync";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    common=b"""
#include <assert.h>
static void lfo_sync_setup(void){
    const char* mode=getenv("RS_LFO_SYNC_TEST");
    if(!mode||!strcmp(mode,"panel"))return;
    host_frames(1);
    le_mod_config_t c={0};
    c.count=1;c.route[0]=(le_mod_route_t){4,2,100};
    c.lfo[0]=(le_mod_lfo_t){17180000u,0,32767,2,0};
    if(!strcmp(mode,"tempo"))c.lfo[0].unipolar=4;
    if(!strcmp(mode,"trigger"))c.lfo[0].unipolar=64;
    assert(le_mod_publish(&c));ls_param[LS_PLAY]=1;
}
"""
    panel=b"""
static void lfs_press(unsigned b){host_button(b,1);host_frames(1);host_button(b,0);host_frames(1);}
static void lfs_knob(unsigned k,int delta){fm1_in.enc_steps[FW_KNOB_MATRIX[k]]+=delta;host_frames(2);}
static void lfo_sync_panel_test(void){
    const char* mode=getenv("RS_LFO_SYNC_TEST");
    if(!mode||strcmp(mode,"panel"))return;
    lfs_press(FW_BTN_LFO);assert(page==P_LFO1);
    lfs_press(FW_BTN_EDIT);assert(page==P_LFO_SYNC&&mod_lfo_selected==0);
    lfs_knob(FW_KNOB_1,2);lfs_knob(FW_KNOB_2,2);lfs_knob(FW_KNOB_3,1);
    assert(mod_ui.lfo[0].unipolar==69);
    lfs_press(FW_BTN_EDIT);assert(page==P_LFO1);
    lfs_press(FW_BTN_LFO);assert(page==P_LFO2);
    lfs_press(FW_BTN_EDIT);assert(page==P_LFO_SYNC&&mod_lfo_selected==1);
    lfs_knob(FW_KNOB_1,1);lfs_knob(FW_KNOB_2,1);
    assert(mod_ui.lfo[1].unipolar==34&&mod_ui.lfo[0].unipolar==69);
    assert(!mod_ui.lfo[2].unipolar&&!mod_ui.lfo[3].unipolar);
    lfs_press(FW_BTN_LFO);assert(page==P_LFO3);
    lfs_press(FW_BTN_EDIT);assert(page==P_LFO_SYNC&&mod_lfo_selected==2);
    lfs_knob(FW_KNOB_2,3);assert(mod_ui.lfo[2].unipolar==96);
    lfs_press(FW_BTN_LFO);assert(page==P_LFO4);
    lfs_press(FW_BTN_EDIT);assert(page==P_LFO_SYNC&&mod_lfo_selected==3);
    lfs_knob(FW_KNOB_1,1);assert(mod_ui.lfo[3].unipolar==2);
    le_mod_config_t saved=mod_ui;
    lfs_press(FW_BTN_SAVE);lfs_press(FW_BTN_SAVE);assert(project_result==1);
    mod_defaults(&mod_ui);project_active=-1;project_epoch=0;project_load();
    assert(!memcmp(&saved,&mod_ui,sizeof saved));
    /* V4 legacy flags are polarity only. Preserve ENV selection and all
     * other data; do not interpret corrupt old high bits as a sync mode. */
    read_bank(0);bank.magic=BANK_MAGIC_V4;bank.valid=3;bank.p[1]=bank.p[0];
    for(unsigned j=0;j<4;j++){bank.p[0].mod.lfo[j].unipolar=j&1u;bank.p[1].mod.lfo[j].unipolar=0;}
    bank.p[0].mod.env_source=2;bank.p[0].mod.attack=444;bank.p[1].mod.lfo[2].unipolar=2;
    assert(!fw_store_save(0,&bank,sizeof bank));project_scan();assert(project_occupied==1);
    project_slot=0;assert(project_load_slot()&&mod_ui.env_source==2&&mod_ui.attack==444);
    for(unsigned j=0;j<4;j++)assert(mod_ui.lfo[j].unipolar==(j&1u));
    read_bank(0);bank.magic=BANK_MAGIC_V3;bank.p[0].mod.env_source=255;
    assert(!fw_store_save(0,&bank,sizeof bank));project_scan();assert(project_occupied==1);
    assert(project_load_slot()&&mod_ui.env_source==0);
    le_mod_config_t invalid=mod_ui;invalid.lfo[0].unipolar=31;
    assert(!le_mod_valid(&invalid));
    puts("PASS four independent LFO sync controls, V5 recall, V3/V4 migration, invalid flag rejection");
}
"""
    def patched(extra=b""):
        call=b"    lfo_sync_setup();\n"+(b"    lfo_sync_panel_test();\n" if extra else b"")
        src=original.replace(b"static int host_command(char *line)",common+extra+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n"+call+b"    while")
        assert b"lfo_sync_setup();" in src
        return src
    cases=[(name,lines) for name,lines,mp in rs.test_cases() if mp and mp[1]==0]
    cases += [("sky-"+str(m),st.commands(m,True)) for m in range(4)]
    cases += [("play",["master 800","frames 10","btn PLAY","frames 1","btn PLAY up","frames 60"]),
              ("drums",["master 800","frames 10","btn EDIT","frames 1","btn EDIT up","frames 2","key 0 down","frames 2","key 0 up","frames 60"])]
    ext=(".rings",".mix",".wav",".sky")
    def equal(a,b):
        return all((work/a).with_suffix(e).read_bytes()==(work/b).with_suffix(e).read_bytes() and (work/a).with_suffix(e).stat().st_size for e in ext)
    try:
        for label,files in (("base",base),("variant",v)):
            for p,data in files.items():(root/p).write_bytes(data)
            host.write_bytes(patched(panel if label=="variant" else b""))
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
            os.environ["RS_LFO_SYNC_TEST"]="free"
            d.render(root,work/f"{label}-free",["master 800","frames 100"])
            os.environ.pop("RS_LFO_SYNC_TEST")
        for name,_ in cases:assert equal("base-"+name,"variant-"+name),name
        assert equal("base-free","variant-free")
        print("PASS exact Stage 8E unpatched audio (11 cases) and active free LFO")
        for mode in ("tempo","trigger"):
            os.environ["RS_LFO_SYNC_TEST"]=mode
            d.render(root,work/mode,["master 800","frames 100"])
            assert not equal("variant-free",mode),mode
        print("PASS actual production audio changes with tempo and trigger sync")
        os.environ["RS_LFO_SYNC_TEST"]="panel"
        subprocess.run([str(root/"build/host/sim")],cwd=root,input="quit\n",text=True,check=True)
    finally:
        os.environ.pop("RS_LFO_SYNC_TEST",None)
        host.write_bytes(original)
        for p,data in v.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
