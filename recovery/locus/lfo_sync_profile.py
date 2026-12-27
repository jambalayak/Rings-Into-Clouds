#!/usr/bin/env python3
"""Stage 8F: four independent tempo/trigger synchronized LFOs, existing V4 data layout."""
import argparse
from pathlib import Path
import env_source_profile as prev
sky=prev.sky
rep=sky.replace
SEQ=prev.SEQ
def expected(root):
    files=prev.expected(root)
    app,engine,header,seq=(files[p] for p in (sky.APP,sky.ENGINE,sky.HEADER,SEQ))
    src=(Path(__file__).parent/"modulation/lfo_sync.h").read_text().replace('#include "lfo.h"\n','')
    header=rep(header,"uint32_t le_env_transport_snapshot(unsigned source);",'''uint32_t le_env_transport_snapshot(unsigned source);
enum { LE_LFO_PLAY=1,LE_LFO_EXT=2,LE_LFO_PULSE=4,LE_LFO_RESET=8 };
extern uint8_t le_lfo_clock_flags;''')
    header=rep(header,"uint8_t waveform, unipolar;","uint8_t waveform, unipolar; /* flags: polarity bit0, division bits1-4, reset source bits5-6 */")
    engine=rep(engine,"\nnamespace {\n","\n"+src+"\nnamespace {\n")
    engine=rep(engine,"static rs_lfo_config_t rs_mod_lfo_cfg[RS_LFO_COUNT];",
        "static rs_lfo_config_t rs_mod_lfo_cfg[RS_LFO_COUNT];\nstatic rs_lfo_sync_t rs_mod_lfo_sync[RS_LFO_COUNT];\nstatic uint8_t rs_mod_lfo_flags[RS_LFO_COUNT];")
    engine=rep(engine,"  rs_lfo_bank_init(rs_mod_lfo,0x52534d4fu);",
        "  rs_lfo_bank_init(rs_mod_lfo,0x52534d4fu);\n  for(unsigned i=0;i<RS_LFO_COUNT;i++){rs_mod_lfo_sync[i]={};rs_mod_lfo_flags[i]=0;}")
    engine=rep(engine,"  for(unsigned i=0;i<RS_LFO_COUNT;i++)\n    rs_mod_lfo_cfg[i]={c.lfo[i].increment,c.lfo[i].offset,c.lfo[i].depth,\n                      c.lfo[i].waveform,c.lfo[i].unipolar};",
        "  for(unsigned i=0;i<RS_LFO_COUNT;i++){\n    rs_mod_lfo_flags[i]=c.lfo[i].unipolar;\n    rs_mod_lfo_cfg[i]={c.lfo[i].increment,c.lfo[i].offset,c.lfo[i].depth,\n                      c.lfo[i].waveform,(uint8_t)(c.lfo[i].unipolar&1u)};\n  }")
    engine=rep(engine,"  le_mod_orbiter_active=(uint8_t)orb;",
        "  if(c.count)for(unsigned i=0;i<RS_LFO_COUNT;i++)if(RS_LFO_TRIG(rs_mod_lfo_flags[i])==3u)orb=1;\n  le_mod_orbiter_active=(uint8_t)orb;")
    engine=rep(engine,"  const rs_env_gate_input_t input=rs_env_gate_read(&rs_mod_gate,rs_mod_env_source,snapshots);",
        "  const rs_env_gate_input_t input=rs_env_gate_read(&rs_mod_gate,rs_mod_env_source,snapshots);\n  unsigned reset_mask=0;\n  for(unsigned i=0;i<RS_LFO_COUNT;i++)reset_mask|=rs_lfo_sync_trigger(&rs_mod_lfo_sync[i],rs_mod_lfo_flags[i],snapshots)<<i;")
    engine=rep(engine,"  rs_lfo_bank_tick(rs_mod_lfo,rs_mod_lfo_cfg,0,&sources[RS_CV_LFO1]);",
        "  for(unsigned i=0;i<RS_LFO_COUNT;i++)sources[RS_CV_LFO1+i]=rs_lfo_sync_tick(&rs_mod_lfo[i],&rs_mod_lfo_sync[i],&rs_mod_lfo_cfg[i],rs_mod_lfo_flags[i],ls_param[LS_BPM],le_lfo_clock_flags,(reset_mask>>i)&1u);")
    engine=rep(engine,"config->lfo[i].unipolar>1u","!rs_lfo_flags_valid(config->lfo[i].unipolar)")
    # Clock flags are audio-core-owned, consumed by take_tick AFTER lseq_tick.
    seq=rep(seq,"static rs_env_transport_t env_transport;","static rs_env_transport_t env_transport;\nuint8_t le_lfo_clock_flags;")
    seq=rep(seq,"if(reset_seen!=ls_transport_reset||ext_mode!=(unsigned)ls_clock_mode){",
        "if(reset_seen!=ls_transport_reset||ext_mode!=(unsigned)ls_clock_mode){\n        le_lfo_clock_flags|=LE_LFO_RESET;")
    seq=rep(seq,"if(s==0xfa){step_i=-1;","if(s==0xfa){le_lfo_clock_flags|=LE_LFO_RESET;step_i=-1;")
    seq=rep(seq,"    const unsigned pulse=clock_event();\n    const int play=ls_param[LS_PLAY]!=0;",
        "    le_lfo_clock_flags=0;\n    const unsigned pulse=clock_event();\n    const int play=ls_param[LS_PLAY]!=0;\n    le_lfo_clock_flags|=(play?LE_LFO_PLAY:0)|(ext_mode?LE_LFO_EXT:0)|(pulse?LE_LFO_PULSE:0);")
    seq=rep(seq,"if(play && !was_playing && (!ext_mode || step_i<0)){",
        "if(play && !was_playing && (!ext_mode || step_i<0)){\n        if(!ext_mode)le_lfo_clock_flags|=LE_LFO_RESET;")
    # V3/V4 contain only 0/1 polarity; preserve old values and reject invalid
    # legacy flags instead of silently interpreting them as sync settings.
    app=rep(app,"#define BANK_MAGIC 0x52535034u","#define BANK_MAGIC_V4 0x52535034u\n#define BANK_MAGIC 0x52535035u")
    app=rep(app,"(bank.magic==BANK_MAGIC||bank.magic==BANK_MAGIC_V3)",
        "(bank.magic==BANK_MAGIC||bank.magic==BANK_MAGIC_V4||bank.magic==BANK_MAGIC_V3)")
    app=rep(app,"        if(bank.magic==BANK_MAGIC_V3){\n            for(unsigned i=0;i<2;i++)bank.p[i].mod.env_source=0;\n            bank.magic=BANK_MAGIC;\n        }",
        """        if(bank.magic!=BANK_MAGIC){
            for(unsigned i=0;i<2;i++){
                if(bank.magic==BANK_MAGIC_V3)bank.p[i].mod.env_source=0;
                for(unsigned j=0;j<4;j++)
                    if(bank.p[i].mod.lfo[j].unipolar>1u)bank.valid&=(uint8_t)~(1u<<i);
            }
            bank.magic=BANK_MAGIC;
        }""")
    # One secondary page, selected oscillator retained, original four main
    # pages remain unchanged. EDIT toggles sync settings for that oscillator.
    app=rep(app,"P_LFO4, P_PATCH, P_COUNT","P_LFO4, P_PATCH, P_LFO_SYNC, P_COUNT")
    app=rep(app,"A_LPHASE,A_PSRC","A_LPHASE,A_LSYNC,A_LTRIG,A_LPOL,A_PSRC")
    app=rep(app,"M_LPHASE,M_PSRC","M_LPHASE,M_LSYNC,M_LTRIG,M_LPOL,M_PSRC")
    app=rep(app,'static const char* const N_LFO_WAVE[]={"SINE","TRI","SAW","SQUARE","S&H"};',
        'static const char* const N_LFO_WAVE[]={"SINE","TRI","SAW","SQUARE","S&H"};\nstatic const char* const N_LFO_SYNC[]={"FREE","1/32","1/16","1/8","1/4","1/2","1 BAR","2 BAR","4 BAR"};\nstatic const char* const N_LFO_TRIG[]={"OFF","KEY","SEQ","ORB"};\nstatic const char* const N_LFO_POL[]={"BI","UNI"};')
    app=rep(app,'    [M_LRATE]={"RATE Hz",B_APP,A_LRATE,F_INT,1,2000,5,0},',
        '    [M_LRATE]={"FREE Hz",B_APP,A_LRATE,F_INT,1,2000,5,0},\n    [M_LSYNC]={"CLOCK",B_APP,A_LSYNC,F_ENUM,0,8,1,N_LFO_SYNC},\n    [M_LTRIG]={"RESET",B_APP,A_LTRIG,F_ENUM,0,3,1,N_LFO_TRIG},\n    [M_LPOL]={"POLARITY",B_APP,A_LPOL,F_ENUM,0,1,1,N_LFO_POL},')
    app=rep(app,"    [P_PATCH] = {-1,-1,-1,M_PSRC,M_PMOD,M_PDEST,M_PAMT},",
        "    [P_PATCH] = {-1,-1,-1,M_PSRC,M_PMOD,M_PDEST,M_PAMT},\n    [P_LFO_SYNC] = {-1,-1,-1,M_LSYNC,M_LTRIG,M_LPOL,-1},")
    app=rep(app,'"LFO 4", "PATCHBAY" };','"LFO 4", "PATCHBAY", "LFO SYNC" };')
    app=rep(app,"static unsigned mod_lfo_index(void){return (unsigned)(page-P_LFO1);}",
        "static uint8_t mod_lfo_selected;\nstatic unsigned mod_lfo_index(void){return page==P_LFO_SYNC?mod_lfo_selected:(unsigned)(page-P_LFO1);}")
    app=rep(app,"    case A_LPHASE:return (mod_ui.lfo[mod_lfo_index()].offset+5965232u)/11930464u;",
        "    case A_LPHASE:return (mod_ui.lfo[mod_lfo_index()].offset+5965232u)/11930464u;\n    case A_LSYNC:return (mod_ui.lfo[mod_lfo_index()].unipolar>>1)&15u;\n    case A_LTRIG:return (mod_ui.lfo[mod_lfo_index()].unipolar>>5)&3u;\n    case A_LPOL:return mod_ui.lfo[mod_lfo_index()].unipolar&1u;")
    app=rep(app,"    case A_LPHASE:mod_ui.lfo[mod_lfo_index()].offset=(uint32_t)v*11930464u;mod_dirty=1;break;",
        """    case A_LPHASE:mod_ui.lfo[mod_lfo_index()].offset=(uint32_t)v*11930464u;mod_dirty=1;break;
    case A_LSYNC:mod_ui.lfo[mod_lfo_index()].unipolar=(uint8_t)((mod_ui.lfo[mod_lfo_index()].unipolar&~30u)|((unsigned)v<<1));mod_dirty=1;break;
    case A_LTRIG:mod_ui.lfo[mod_lfo_index()].unipolar=(uint8_t)((mod_ui.lfo[mod_lfo_index()].unipolar&~96u)|((unsigned)v<<5));mod_dirty=1;break;
    case A_LPOL:mod_ui.lfo[mod_lfo_index()].unipolar=(uint8_t)((mod_ui.lfo[mod_lfo_index()].unipolar&~1u)|(unsigned)v);mod_dirty=1;break;""")
    app=rep(app,"    if(in->pressed&FW_BIT(FW_BTN_LFO))page=page>=P_LFO1&&page<P_LFO4?page+1:P_LFO1;",
        """    if(in->pressed&FW_BIT(FW_BTN_LFO)){
        if(page==P_LFO_SYNC)page=P_LFO1+((mod_lfo_selected+1u)&3u);
        else page=page>=P_LFO1&&page<P_LFO4?page+1:P_LFO1;
    }
    if(in->pressed&FW_BIT(FW_BTN_EDIT)){
        if(page>=P_LFO1&&page<=P_LFO4){mod_lfo_selected=(uint8_t)mod_lfo_index();page=P_LFO_SYNC;}
        else if(page==P_LFO_SYNC)page=P_LFO1+mod_lfo_selected;
    }""")
    app=rep(app,"fw_led_button(FW_BTN_LFO,page>=P_LFO1&&page<=P_LFO4);",
        "fw_led_button(FW_BTN_LFO,(page>=P_LFO1&&page<=P_LFO4)||page==P_LFO_SYNC);")
    app=rep(app,'        cv_text(8,6,&FONT_S,"FREE RUN / BIPOLAR",C_GRAY);\n        cv_text(8,30,&FONT_S,"LFO: NEXT OSCILLATOR",C_WHITE);',
        '''        unsigned l=mod_lfo_index(),flags=mod_ui.lfo[l].unipolar;
        fmt_int(v,l+1);cv_text(8,6,&FONT_S,"LFO",C_GRAY);cv_text(50,6,&FONT_S,v,C_WHITE);
        cv_text(80,6,&FONT_S,N_LFO_SYNC[(flags>>1)&15u],C_WHITE);
        cv_text(8,30,&FONT_S,page==P_LFO_SYNC?"EDIT: MAIN":"EDIT: SYNC / RESET",C_WHITE);''')
    app=rep(app,"case P_LFO4: case P_PATCH: draw_mod_panel(); break;",
        "case P_LFO4: case P_PATCH: case P_LFO_SYNC: draw_mod_panel(); break;")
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
