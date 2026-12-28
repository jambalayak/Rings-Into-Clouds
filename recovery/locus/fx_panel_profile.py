#!/usr/bin/env python3
"""Stage 9J: two Sky banks and send-driven, one-page master reverb.
Keeps the accepted reverb FDN, Sky DSP, transport and preset record size.
"""
import argparse
from pathlib import Path
import panel_banks_profile as prev
sky=prev.sky
rep=sky.replace

def expected(root):
    files=prev.expected(root)
    app,engine,header=(files[p] for p in (sky.APP,sky.ENGINE,sky.HEADER))
    # Sky: quality stays editable in Global; SELECT is the dedicated input gain.
    app=rep(app,"[P_GLOBAL] = { -1, -1, -1, G_MIDI, G_KEYS_GRAIN, G_CLOCK, -1 }",
        "[P_GLOBAL] = { -1, -1, -1, G_MIDI, G_KEYS_GRAIN, G_CLOCK, L_QUALITY }")
    app=rep(app,"[P_REVERB] = { -1,-1,-1,G_MASTER_ENABLE,G_MASTER_DECAY,G_REV_MON,-1 },",
        "[P_REVERB] = { -1,-1,-1,G_MASTER_ENABLE,G_MASTER_DECAY,G_MASTER_AMOUNT,D_SEND },")
    app=rep(app,"[P_REV_SENDS] = { -1,-1,-1,G_MASTER_AMOUNT,D_SEND,-1,-1 },",
        "[P_REV_SENDS] = { -1,-1,-1,-1,-1,-1,-1 },")
    app=rep(app,'page = (page == P_LOC_A || page == P_LOC_B) ? P_REVERB :\n                       page == P_REVERB ? P_REV_SENDS : P_LOC_A;',
        'page = page==P_LOC_A ? P_LOC_B : page==P_LOC_B ? P_REVERB : P_LOC_A;')
    app=rep(app,"if(changing_page){panel_bank=0;touched=-1;shown_page=-1;}",
        "if(changing_page){panel_bank=page==P_LOC_B?1:0;touched=-1;shown_page=-1;}")
    app=rep(app,"if(preset)prm_set(L_VERB,preset>0?1:0);",
        """if(preset)prm_set(L_VERB,preset>0?1:0);
            const int gain=in->knob[FW_KNOB_SELECT];
            if(gain)prm_set(O_RES_LOC,prm_get(O_RES_LOC)+gain*PRM[O_RES_LOC].step*(gain>2||gain< -2?4:1));""")
    app=rep(app,"if(page!=P_RES&&delta&&count>1)","if(page!=P_RES&&!panel_is_sky(page)&&delta&&count>1)")
    app=rep(app,"L_BLEND,L_SPREAD,L_FB,L_MODE,L_QUALITY};","L_BLEND,L_SPREAD,L_FB,L_MODE};")
    app=rep(app,"return panel_is_sky(p)&&slot==9;","return panel_is_sky(p)&&(slot==3||slot==9);")
    app=rep(app,"panel_is_sky(p)?11:7","panel_is_sky(p)?10:7")
    app=rep(app,"if(panel_is_sky(p))return 3;","if(panel_is_sky(p))return 2;")
    app=rep(app,"""static const uint8_t keys[3][11]={
            {1,2,0,0,3,4,0,0,0,0,0},
            {0,0,1,0,0,0,2,3,4,0,0},
            {0,0,0,2,0,0,0,0,0,0,1}
        };
        return bank<3?keys[bank][slot]:0;""",
        """static const uint8_t keys[2][10]={
            {1,2,0,0,3,4,0,0,0,0},
            {0,0,1,0,0,0,2,3,4,0}
        };
        return bank<2?keys[bank][slot]:0;""")
    app=rep(app,'panel_bank==0?"GRAINS 1/3":panel_bank==1?"BLEND 2/3":"SETUP 3/3"',
        'panel_bank==0?"GRAINS 1/2":"BLEND 2/2"')
    app=rep(app,'"FEEDBACK","MODE","QUALITY"','"FEEDBACK","MODE"')
    app=rep(app,'sky_dial(w/2,slot<3?34:30,slot<3?17:12,v,&PRM[id],k);',
        'sky_dial(w/2,slot<3?34:30,slot<3?17:12,v,&PRM[id],active);')
    app=rep(app,'rs_fit(1,1,w-2,names[slot],label);','rs_fit(1,1,w-2,names[slot],label);\n        if(slot==3)cv_text(1,25,&FONT_S,"S",RS_PANEL_LILAC);')
    app=rep(app,'''cv_text(6,4,&FONT_S,"SKY",C_WHITE);
        const char* name=panel_bank_name();
        cv_text(234-text_w(&FONT_S,name),4,&FONT_S,name,RS_PANEL_LILAC);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();''',
        '''const char* title="SKY: GRANULAR AUDIO PROCESSOR";
        cv_text((240-text_w(&FONT_S,title))/2,4,&FONT_S,title,C_WHITE);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
        cv_begin(120,30,C_BG);
        rs_fit(0,0,120,panel_bank_name(),RS_PANEL_LILAC);
        rs_fit(0,14,120,"FX: NEXT",C_GRAY);
        cv_blit(120,24);le_prepare();''')
    app=rep(app,"for(int slot=0;slot<11;slot++)","for(int slot=0;slot<10;slot++)")
    app=rep(app,'"EDIT: LIVE"','"EDIT: FREEZE"')
    # Existing enum ID reused for Mix, avoiding a new parameter table/state slot.
    app=rep(app,'[G_MASTER_ENABLE] = { "REV", B_APP, A_MASTER_ENABLE, F_ENUM, 0, 1, 1, N_SKY },',
        '[G_MASTER_ENABLE] = { "MIX", B_APP, A_MASTER_ENABLE, F_PCT, 0, 1000, 10, 0 },')
    app=rep(app,'[G_MASTER_DECAY] = { "REV DECAY"','[G_MASTER_DECAY] = { "DECAY"')
    app=rep(app,'case A_MASTER_ENABLE: return le_master_enabled != 0;','case A_MASTER_ENABLE: return le_master_enabled;')
    # Hidden monitor has no user-accessible page or effect on the signal.
    app=rep(app,"case A_REV_MON: le_rev_monitor = (int16_t)v; break;","case A_REV_MON: break;")
    app=rep(app,'const char* l=prm_label(id);','const char* l=prm_label(id);\n        if(page==P_REVERB){if(id==D_SEND)l="DRM SND";else if(id==G_MASTER_AMOUNT)l="RES SND";}')
    # V6 retains the V5 record size. Former rev boolean holds wet return
    # gain now. A previously bypassed project had no effective send.
    app=rep(app,"#define BANK_MAGIC 0x52535035u","#define BANK_MAGIC_V5 0x52535035u\n#define BANK_MAGIC 0x52535036u")
    app=rep(app,"(bank.magic==BANK_MAGIC||bank.magic==BANK_MAGIC_V4||bank.magic==BANK_MAGIC_V3)",
        "(bank.magic==BANK_MAGIC||bank.magic==BANK_MAGIC_V5||bank.magic==BANK_MAGIC_V4||bank.magic==BANK_MAGIC_V3)")
    app=rep(app,"le_sky_enabled=!!p->sky;le_master_enabled=!!p->rev;",
        "le_sky_enabled=!!p->sky;le_master_enabled=project_clamp(p->rev,0,1000);")
    app=rep(app,"static void read_bank(unsigned n)","""static void migrate_reverb(project_t* p){
    if(!p->rev){p->send=0;p->drum_send=0;}
    p->rev=1000;
}
static void read_bank(unsigned n)""")
    app=rep(app,"if(bank.magic==BANK_MAGIC_V3)bank.p[i].mod.env_source=0;",
        "if(bank.magic==BANK_MAGIC_V3)bank.p[i].mod.env_source=0;\n                migrate_reverb(&bank.p[i]);")
    app=rep(app,"mod_defaults(&bank.p[i-1].mod);","mod_defaults(&bank.p[i-1].mod);\n            migrate_reverb(&bank.p[i-1]);")
    # Reverb uses the same independently smoothed Resonator and drum sends,
    # and same FDN. Mix is a smoothed additive return; dry is unaffected.
    engine=rep(engine,"uint8_t master_on, master_monitor;","uint16_t master_mix;")
    engine=rep(engine,"lt->master_amount = le_master_enabled ? le_master_amount * 0.001f : 0.f;",
        "lt->master_amount = le_master_amount * 0.001f;")
    engine=rep(engine,"lt->master_on = le_master_enabled != 0;\n  lt->master_monitor = le_rev_monitor;",
        "lt->master_mix = static_cast<uint16_t>(le_master_enabled);")
    engine=rep(engine,"lt->drum_amount = lt->master_on ? le_drum_send * 0.001f : 0.f;",
        "lt->drum_amount = le_drum_send * 0.001f;")
    engine=rep(engine,"static float drum_send, drum_level;","static float drum_send, drum_level, master_mix_smooth;")
    engine=rep(engine,"le_master_enabled = 0;","le_master_enabled = 1000;\n  master_mix_smooth=1.f;")
    engine=rep(engine,"const float dry_drum=drum*(1.f-0.65f*drum_send*drum_send);","const float dry_drum=drum;")
    engine=rep(engine,"""      const float duck = 0.65f * master_reverb.send * master_reverb.send;
      if (duck != 0.f) {
        rev_dry[0][i] -= duck * rev_l;
        rev_dry[1][i] -= duck * rev_r;
      }
      rev_io[0][i] = 2.f * wet_l;
      rev_io[1][i] = 2.f * wet_r;""",
        """      const float mix_target=lt.master_mix*0.001f;
      master_mix_smooth+=(mix_target-master_mix_smooth)*(1.f/240.f);
      if(lt.master_mix==0 && master_mix_smooth<0.000001f)master_mix_smooth=0.f;
      rev_io[0][i] = 2.f * wet_l * master_mix_smooth;
      rev_io[1][i] = 2.f * wet_r * master_mix_smooth;""")
    engine=rep(engine,"""      if (lt.master_monitor == 1) { l = wet_l; r = wet_r; }
      else if (lt.master_monitor == 2) { l = 0.f; r = 0.f; }
      else {
        if (wet_l != 0.f) l += wet_l;
        if (wet_r != 0.f) r += wet_r;
      }""",
        """      if (wet_l != 0.f) l += wet_l;
      if (wet_r != 0.f) r += wet_r;""")
    engine=rep(engine,"le_rev_diag[RD_ON] = lt.master_on;","le_rev_diag[RD_ON] = lt.master_amount!=0.f || lt.drum_amount!=0.f;")
    engine=rep(engine,"le_rev_diag[RD_MON] = lt.master_monitor;","le_rev_diag[RD_MON] = 0;")
    # Tail indication follows actual return even after both sends reach zero.
    app=rep(app,"if(!le_master_enabled)e=0;","const int rev_active=le_master_amount||le_drum_send||wet;")
    assert app.count(b"le_master_enabled?45+e*3:23")==2
    app=app.replace(b"le_master_enabled?45+e*3:23",b"rev_active?45+e*3:23")
    app=rep(app,'le_master_enabled?"CHAMBER":"BYPASS"','rev_active?"CHAMBER":"IDLE"')
    app=rep(app,"if(le_master_enabled&&le_rev_diag[RD_WET])","if(le_rev_diag[RD_WET])")
    # Rename the reused native field. No remaining manual switch semantics.
    app=app.replace(b"le_master_enabled",b"le_master_mix")
    engine=engine.replace(b"le_master_enabled",b"le_master_mix")
    header=header.replace(b"le_master_enabled",b"le_master_mix")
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
