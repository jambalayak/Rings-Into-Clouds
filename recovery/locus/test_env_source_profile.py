#!/usr/bin/env python3
"""Production ENV source gates, panel, V3 migration, and native-source audio."""
from pathlib import Path
import os,sys,subprocess,tempfile
import env_source_profile as s
import test_drums_profile as d
import test_resonator_profile as rs
import test_sky_profile as st

def main(root):
    s.verify(root)
    v=s.expected(root);base=s.prev.expected(root)
    here=Path(__file__).parent/"env"
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp);(p/"fw.h").write_text('#define FW_FS_HZ 48000\n#define FW_POOL\n#define RING_PUBLISH() __asm__ volatile("" ::: "memory")\n')
        cc=os.environ.get("CC","cc")
        flags=[cc,"-O2","-g","-fsanitize=address,undefined","-fno-sanitize-recover=all"]
        for test in ("test_env_gate.c","test_env_transport.c"):
            subprocess.run(flags+["-Wall","-Wextra","-Werror",str(here/test),"-o",str(p/"test")],check=True)
            subprocess.run([str(p/"test")],check=True)
        subprocess.run(flags+["-I"+tmp,"-I"+str((root/s.SEQ).parent),str(root/s.SEQ),str(here/"test_env_sequence.c"),"-o",str(p/"test")],check=True)
        subprocess.run([str(p/"test")],check=True)
    work=root/"build/rs-env-source";work.mkdir(parents=True,exist_ok=True)
    host=root/"host/sim.c";original=host.read_bytes()
    probe=b"""
#include <assert.h>
static void es_press(unsigned b){host_button(b,1);host_frames(1);host_button(b,0);host_frames(1);}
static void es_knob(unsigned k,int delta){fm1_in.enc_steps[FW_KNOB_MATRIX[k]]+=delta;host_frames(2);}
static void env_source_panel_test(void){
    /* The old V3 bank had no source field: synthesize nonzero old padding
       to prove migration does not treat it as a source or invalidate it. */
    assert(!mod_ui.env_source);
    es_press(FW_BTN_ENV);es_press(FW_BTN_ENV);assert(page==P_ENV_CFG);
    es_knob(FW_KNOB_2,1);assert(mod_ui.env_source==1);
    es_knob(FW_KNOB_2,1);assert(mod_ui.env_source==2);
    es_press(FW_BTN_SAVE);es_press(FW_BTN_SAVE);assert(project_result==1);
    read_bank(0);assert(bank.p[0].mod.env_source==2);
    bank.magic=BANK_MAGIC_V3;
    bank.p[0].mod.env_source=255;bank.p[0].mod.attack=333;
    assert(!fw_store_save(0,&bank,sizeof bank));
    project_scan();assert(project_occupied&1);
    assert(project_load_slot()&&mod_ui.env_source==0&&mod_ui.attack==333);
    es_press(FW_BTN_HOME);es_press(FW_BTN_ENV);es_press(FW_BTN_ENV);
    assert(page==P_ENV_CFG);
    es_knob(FW_KNOB_2,2);assert(mod_ui.env_source==2);
    es_press(FW_BTN_SAVE);es_press(FW_BTN_SAVE);es_press(FW_BTN_SAVE);
    assert(project_result==1);
    mod_defaults(&mod_ui);project_active=-1;project_epoch=0;project_load();
    assert(mod_ui.env_source==2&&mod_ui.attack==333);
    le_mod_config_t invalid=mod_ui;invalid.env_source=3;
    assert(!le_mod_valid(&invalid));
    puts("PASS physical ENV source, V3 padding migration, V4 recall, invalid source rejection");
}
static void env_source_setup(void){
    const char* mode=getenv("RS_ENV_SOURCE_TEST");
    if(!mode)return;
    if(!strcmp(mode,"panel")){env_source_panel_test();return;}
    host_frames(1);
    const char* model=getenv("RS_ENV_MODEL");
    assert(model);le_param[LP_RES_MODEL]=atoi(model);
    le_mod_config_t c={0};
    c.sustain=65535;c.release=100;
    if(strcmp(mode,"empty")){
        c.count=1;c.route[0]=(le_mod_route_t){8,2,100};
        c.env_source=!strcmp(mode,"seq")?1:2;
    }
    orb_param[OP_DENSITY]=1000;
    assert(le_mod_publish(&c));
    ls_param[LS_PLAY]=1;
}
"""
    patched=original.replace(b"static int host_command(char *line)",probe+b"\nstatic int host_command(char *line)").replace(b"    app_init();\n    while",b"    app_init();\n    env_source_setup();\n    while")
    assert b"env_source_setup();" in patched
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
            host.write_bytes(original if label=="base" else patched)
            d.build(root,root/s.sky.ENGINE,files[s.sky.ENGINE],work)
            for name,lines in cases:d.render(root,work/f"{label}-{name}",lines)
        for name,_ in cases:assert equal("base-"+name,"variant-"+name),name
        print("PASS exact Stage 8D unpatched audio across",len(cases),"Rings, Sky, transport and drum cases")
        for mode in ("empty","seq","orb"):
            os.environ["RS_ENV_SOURCE_TEST"]=mode
            for model in range(5):
                os.environ["RS_ENV_MODEL"]=str(model)
                d.render(root,work/f"{mode}-{model}",["master 800","frames 100"])
        for mode in ("seq","orb"):
            for model in range(5):
                assert equal(f"empty-{model}",f"{mode}-{model}")== (model!=3),(mode,model)
        print("PASS production audio: Standard and Orbiter ENV change FM Voice only")
        os.environ["RS_ENV_SOURCE_TEST"]="panel"
        subprocess.run([str(root/"build/host/sim")],cwd=root,input="quit\n",text=True,check=True)
    finally:
        os.environ.pop("RS_ENV_SOURCE_TEST",None)
        os.environ.pop("RS_ENV_MODEL",None)
        host.write_bytes(original)
        for p,data in v.items():(root/p).write_bytes(data)
    s.verify(root)
if __name__=="__main__":main(Path(sys.argv[1]).resolve())
