#!/usr/bin/env python3
"""Stage 8E production ENV source routing; retain Stage 8D audio and storage size."""
import argparse
from pathlib import Path
import mod_panel_profile as prev
sky=prev.sky
rep=sky.replace
SEQ="firmware/apps/locus/locus_seq.c"
def expected(root):
    files=prev.expected(root)
    app,engine,header,seq=(files[p] for p in (sky.APP,sky.ENGINE,sky.HEADER,SEQ))
    here=Path(__file__).parent/"env"
    gate=(here/"env_gate.h").read_text()
    transport=(here/"env_transport.h").read_text().replace('#include "env_gate.h"\n','')
    # Use the old tail padding for source selection, with a distinct bank
    # magic and explicit V3 migration (old padding was not a stored field).
    header=rep(header,"    le_mod_route_t route[LE_MOD_ROUTES];","    le_mod_route_t route[LE_MOD_ROUTES];\n    uint8_t env_source; /* 0 KEY, 1 SEQ, 2 ORB */")
    header=rep(header,"int le_mod_valid(const le_mod_config_t* config);",
        "typedef char le_mod_size_unchanged[sizeof(le_mod_config_t)==132?1:-1];\nuint32_t le_env_transport_snapshot(unsigned source);\nint le_mod_valid(const le_mod_config_t* config);")
    engine=rep(engine,"\nnamespace {\n","\n"+gate+"\nnamespace {\n")
    engine=rep(engine,"static uint32_t rs_mod_key_seen;","static rs_env_gate_t rs_mod_gate;\nstatic uint8_t rs_mod_env_source;")
    engine=rep(engine,"rs_mod_pending=0;rs_mod_key_event=rs_mod_key_seen=0;",
        "rs_mod_pending=0;rs_mod_key_event=0;rs_env_gate_init(&rs_mod_gate);rs_mod_env_source=RS_ENV_KEYBOARD;")
    engine=rep(engine,"  rs_mod_env_cfg={c.attack,c.decay,c.sustain,c.release,c.env_mode};",
        "  rs_mod_env_cfg={c.attack,c.decay,c.sustain,c.release,c.env_mode};\n  rs_mod_env_source=c.env_source;")
    engine=rep(engine,"    if(r.source<=RS_CV_Y)orb=1;",
        "    if(r.source<=RS_CV_Y||(r.source==RS_CV_ENV&&c.env_source==RS_ENV_ORBITER))orb=1;")
    engine=rep(engine,"  if(!rs_mod_routes.count) {",
        "  const uint32_t snapshots[RS_ENV_SOURCE_COUNT]={rs_mod_key_event,le_env_transport_snapshot(RS_ENV_SEQUENCER),le_env_transport_snapshot(RS_ENV_ORBITER)};\n  const rs_env_gate_input_t input=rs_env_gate_read(&rs_mod_gate,rs_mod_env_source,snapshots);\n  if(!rs_mod_routes.count) {")
    engine=rep(engine,"    rs_mod_key_seen=rs_mod_key_event;\n","")
    engine=rep(engine,"  uint32_t keys=rs_mod_key_event;\n  unsigned trigger=(keys>>1)!=(rs_mod_key_seen>>1);\n  rs_mod_key_seen=keys;\n  sources[RS_CV_ENV]=(int16_t)(rs_env_tick(&rs_mod_env,&rs_mod_env_cfg,keys&1u,trigger)>>1);",
        "  sources[RS_CV_ENV]=(int16_t)(rs_env_tick(&rs_mod_env,&rs_mod_env_cfg,input.gate,input.trigger)>>1);")
    engine=rep(engine,"config->env_mode>RS_ENV_LOOP)return 0;",
        "config->env_mode>RS_ENV_LOOP||config->env_source>=RS_ENV_SOURCE_COUNT)return 0;")
    engine=rep(engine,"rs_mod_key_event=((old+(trigger?2u:0u))&~1u)|(gate?1u:0u);",
        "rs_mod_key_event=rs_env_gate_publish(old,gate,trigger);")
    # Tap the raw Standard step and actual Orbiter event BEFORE source
    # routing/strum coalescing, so ENV works independently of sound routing.
    seq=rep(seq,"static uint8_t pitch_standard=60,pitch_orbiter=60,pending_t3;",
        gate+"\n"+transport+'''\nstatic rs_env_transport_t env_transport;
uint32_t le_env_transport_snapshot(unsigned source){
    return source==RS_ENV_SEQUENCER?env_transport.standard:
           source==RS_ENV_ORBITER?env_transport.orbiter:0;
}
static uint8_t pitch_standard=60,pitch_orbiter=60,pending_t3;''')
    seq=seq.replace(b"rs_orbiter_reset(&orb);",b"rs_env_transport_clear(&env_transport);rs_orbiter_reset(&orb);")
    seq=rep(seq,"uint8_t x[4], t1, t2, t3;","uint8_t x[4], t1, t2, t3;\n    uint32_t interval_samples;")
    assert seq.count(b"rs_orbiter_event_t o={{60,60,60,60},0,0,0};")==2
    seq=seq.replace(b"rs_orbiter_event_t o={{60,60,60,60},0,0,0};",b"rs_orbiter_event_t o={{60,60,60,60},0,0,0,0};")
    seq=rep(seq,"o.t1=e.gate;o.t2=e.pulse;s->remaining=","o.t1=e.gate;o.t2=e.pulse;o.interval_samples=e.interval_samples;s->remaining=")
    seq=rep(seq,"uint32_t standard=0,out=0;","uint32_t standard=0,out=0;\n    unsigned env_step_due=0;")
    seq=rep(seq,"        if(ext_mode?ext_step:step_phase>=1.f){","        if(ext_mode?ext_step:step_phase>=1.f){\n            env_step_due=1;")
    seq=rep(seq,"    *drums=play?rs_drum_source(drum_src,standard_drums,&o):0;",
        "    rs_env_transport_tick(&env_transport,play,env_step_due,standard&LE_EV_STRUM,o.t1||o.t3,o.interval_samples,ext_mode?(pulse?1000u:0u):48u);\n    *drums=play?rs_drum_source(drum_src,standard_drums,&o):0;")
    # V3 layout is identical in size; never interpret its old padding as an
    # ENV source. Existing V2 conversion/defaults remain valid.
    app=rep(app,"#define BANK_MAGIC 0x52535033u","#define BANK_MAGIC_V3 0x52535033u\n#define BANK_MAGIC 0x52535034u")
    app=rep(app,"if(len==(int)sizeof bank&&bank.magic==BANK_MAGIC&&bank.size==sizeof bank&&bank.active<2&&(bank.valid&~3u)==0){",
        "if(len==(int)sizeof bank&&(bank.magic==BANK_MAGIC||bank.magic==BANK_MAGIC_V3)&&bank.size==sizeof bank&&bank.active<2&&(bank.valid&~3u)==0){\n        if(bank.magic==BANK_MAGIC_V3){\n            for(unsigned i=0;i<2;i++)bank.p[i].mod.env_source=0;\n            bank.magic=BANK_MAGIC;\n        }")
    app=rep(app,"A_EA,A_ED,A_ES,A_ER,A_EMODE,A_LWAVE","A_EA,A_ED,A_ES,A_ER,A_EMODE,A_EINPUT,A_LWAVE")
    app=rep(app,"M_EA,M_ED,M_ES,M_ER,M_EMODE,M_LWAVE","M_EA,M_ED,M_ES,M_ER,M_EMODE,M_EINPUT,M_LWAVE")
    app=rep(app,'static const char* const N_ENV_MODE[]={"GATE","SHOT","LOOP"};',
        'static const char* const N_ENV_MODE[]={"GATE","SHOT","LOOP"};\nstatic const char* const N_ENV_INPUT[]={"KEY","SEQ","ORB"};')
    app=rep(app,'    [M_EMODE]={"MODE",B_APP,A_EMODE,F_ENUM,0,2,1,N_ENV_MODE},',
        '    [M_EMODE]={"MODE",B_APP,A_EMODE,F_ENUM,0,2,1,N_ENV_MODE},\n    [M_EINPUT]={"TRIGGER",B_APP,A_EINPUT,F_ENUM,0,2,1,N_ENV_INPUT},')
    app=rep(app,"[P_ENV_CFG] = {-1,-1,-1,M_EMODE,-1,-1,-1}","[P_ENV_CFG] = {-1,-1,-1,M_EMODE,M_EINPUT,-1,-1}")
    app=rep(app,"case A_EMODE:return mod_ui.env_mode;","case A_EMODE:return mod_ui.env_mode;\n    case A_EINPUT:return mod_ui.env_source;")
    app=rep(app,"case A_EMODE:mod_ui.env_mode=(uint8_t)v;mod_dirty=1;break;",
        "case A_EMODE:mod_ui.env_mode=(uint8_t)v;mod_dirty=1;break;\n    case A_EINPUT:mod_ui.env_source=(uint8_t)v;mod_dirty=1;break;")
    app=rep(app,'cv_text(8,6,&FONT_S,"KEY GATE / TRIGGER",C_GRAY);',
        'cv_text(8,6,&FONT_S,"TRIGGER",C_GRAY);cv_text(100,6,&FONT_S,N_ENV_INPUT[mod_ui.env_source],C_WHITE);')
    files[sky.APP],files[sky.ENGINE],files[sky.HEADER],files[SEQ]=app,engine,header,seq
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
