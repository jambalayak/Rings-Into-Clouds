#!/usr/bin/env python3
"""Versioned four-slot persistence for native modulation settings.
Preserve Stage 6 V2 records and the existing A/B flash map.
"""
import argparse
from pathlib import Path
import native_mod_profile as prev
sky=prev.sky
rep=sky.replace
def expected(root):
    files=prev.expected(root)
    here=Path(__file__).parent/"modulation"
    app,engine,header=(files[p] for p in (sky.APP,sky.ENGINE,sky.HEADER))
    # Separate side-effect-free validation from mailbox busy check. This
    # allows checking a stored project without publishing it to the audio core.
    engine=rep(engine,"int le_mod_publish(const le_mod_config_t* config) {\n  if(!config||config->count>LE_MOD_ROUTES||config->env_mode>RS_ENV_LOOP||rs_mod_pending)return 0;",
               "int le_mod_valid(const le_mod_config_t* config) {\n  if(!config||config->count>LE_MOD_ROUTES||config->env_mode>RS_ENV_LOOP)return 0;")
    engine=rep(engine,"  rs_mod_mailbox=*config;","  return 1;\n}\nint le_mod_publish(const le_mod_config_t* config) {\n  if(rs_mod_pending||!le_mod_valid(config))return 0;\n  rs_mod_mailbox=*config;")
    header=rep(header,"int le_mod_publish(const le_mod_config_t* config);","int le_mod_valid(const le_mod_config_t* config);\nint le_mod_publish(const le_mod_config_t* config);")
    app=rep(app,"/* ---- the project, kept in the store's slot 0 */",(here/"panel_state.inc").read_text()+"\n/* ---- the project, kept in the store's slot 0 */")
    # Retain the exact old record types for deterministic bounded migration.
    a=app.index(b"#define BANK_MAGIC 0x52535032u")
    b=app.index(b"static bank_t bank FW_POOL;",a)
    old=app[a:b].decode()
    old=old.replace("BANK_MAGIC 0x52535032u","BANK_MAGIC_V2 0x52535032u").replace("project_t","project_v2_t").replace("bank_t","bank_v2_t")
    new=app[a:b].decode().replace("0x52535032u","0x52535033u").replace("    uint8_t drums[LS_PATTERNS][LS_STEPS];","    uint8_t drums[LS_PATTERNS][LS_STEPS];\n    le_mod_config_t mod;")
    app=app[:a]+(old+new+"""/* Same header and old project prefix; only append modulation. */
typedef char mod_prefix_fits[(sizeof(project_t)==sizeof(project_v2_t)+sizeof(le_mod_config_t))?1:-1];
typedef char mod_bank_fits[(sizeof(bank_t)==sizeof(bank_v2_t)+2*sizeof(le_mod_config_t))?1:-1];
""").encode()+app[b:]
    app=rep(app,"p->clock=ls_clock_mode;","p->clock=ls_clock_mode;\n    p->mod=mod_ui;")
    app=rep(app,"    sel_step=step_page=0;\n}","    sel_step=step_page=0;\n    mod_ui=p->mod;mod_dirty=1;mod_flush();\n}")
    app=rep(app,"for(unsigned i=0;i<2;i++)if(!valid_core(&bank.p[i].core))bank.valid&=(uint8_t)~(1u<<i);",
               "for(unsigned i=0;i<2;i++)if(!valid_core(&bank.p[i].core)||!le_mod_valid(&bank.p[i].mod))bank.valid&=(uint8_t)~(1u<<i);")
    app=rep(app,"    /* The old slot zero may hold a Stage 5 LOC1 record.",'''    /* V2 banks occupy the start of the same static buffer. Copy old records
       backwards (slot 1 first), then append unpatched defaults. Preserve
       valid bits, epoch, active slot and all original parameters/patterns. */
    if(len==(int)sizeof(bank_v2_t)&&bank.magic==BANK_MAGIC_V2&&bank.size==sizeof(bank_v2_t)&&bank.active<2&&(bank.valid&~3u)==0){
        uint8_t* first=(uint8_t*)&bank.p[0];
        for(unsigned i=2;i>0;i--){
            uint8_t* src=first+(i-1)*sizeof(project_v2_t);
            uint8_t* dst=(uint8_t*)&bank.p[i-1];
            for(unsigned j=sizeof(project_v2_t);j>0;j--)dst[j-1]=src[j-1];
            mod_defaults(&bank.p[i-1].mod);
            if(!valid_core(&bank.p[i-1].core))bank.valid&=(uint8_t)~(1u<<(i-1));
        }
        bank.magic=BANK_MAGIC;bank.size=sizeof bank;
        return;
    }
    /* The old slot zero may hold a Stage 5 LOC1 record.''')
    app=rep(app,"capture_extra(&bank.p[0]);bank.valid=1;","capture_extra(&bank.p[0]);mod_defaults(&bank.p[0].mod);bank.valid=1;")
    app=rep(app,"    static const le_mod_config_t empty_mod={0};\n    le_mod_publish(&empty_mod);\n    project_load();","    mod_defaults(&mod_ui);mod_dirty=1;\n    project_load();\n    mod_flush();")
    app=rep(app,"    midi_in();\n    frame_n++;","    midi_in();\n    mod_flush();\n    frame_n++;")
    files[sky.APP],files[sky.ENGINE],files[sky.HEADER]=app,engine,header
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
