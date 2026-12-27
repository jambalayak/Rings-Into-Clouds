#!/usr/bin/env python3
"""Stage 5: exact Stage 4 base, Orbiter and dual-track step transport."""
import argparse
from pathlib import Path
import re
import drums_profile as drums
sky=drums.sky
rep=sky.replace
SEQ="firmware/apps/locus/locus_seq.c"

def expected(root):
    files=drums.expected(root)
    engine,app,header=(files[p] for p in (sky.ENGINE,sky.APP,sky.HEADER))
    path=Path(__file__).parent/"orbiter"
    code="\n".join(re.sub(r'^#include "(marbles_control|marbles_engine)\.h"\n','',(path/n).read_text(),flags=re.M) for n in ("marbles_control.h","marbles_engine.h","orbiter.h"))
    files[SEQ]=(path/"sequence.c").read_text().replace("/* ORBITER_CORE embedded by the exact overlay here. */",code).encode()
    header=rep(header,"#define LE_EV_ACCENT 4u","#define LE_EV_ACCENT 4u\n#define LE_EV_PITCH 8u /* update pitch without strumming */")
    header=rep(header,"extern volatile int16_t ls_param[LS_COUNT];","""extern volatile int16_t ls_param[LS_COUNT];
enum { OP_STRUM, OP_PITCH, OP_DRUM, OP_RATE, OP_JITTER, OP_DEJA, OP_DENSITY,
       OP_LENGTH, OP_STEPS, OP_SPREAD, OP_BIAS, OP_MOD, OP_COUNT };
extern volatile int16_t orb_param[OP_COUNT];
typedef struct { uint8_t x[4]; uint32_t t1,t2,t3; } orb_view_t;
extern volatile orb_view_t orb_view;
extern volatile uint8_t ls_drums[LS_PATTERNS][LS_STEPS];""")
    engine=rep(engine,"uint32_t lseq_tick(int32_t* note);","uint32_t lseq_tick(int32_t* note,uint8_t* drums);")
    engine=rep(engine,"  const uint32_t f = lseq_tick(&note);","  uint8_t drum_step=0;\n  const uint32_t f = lseq_tick(&note,&drum_step);")
    engine=rep(engine,"    if (strum) {\n      last_note", "    if (f & (LE_EV_STRUM | LE_EV_PITCH)) {\n      last_note")
    engine=rep(engine,"  rt->patch.damping = sm[LP_RES_DAMP] * 0.001f;","""  // X3 and Y modulate only the Resonator, never drums or Sky.
  if(ls_param[LS_PLAY] && (orb_param[OP_STRUM] || orb_param[OP_PITCH]) && orb_param[OP_MOD]) {
    const float depth=orb_param[OP_MOD]*0.001f;
    rt->patch.structure=std::min(0.9995f,clamp01(rt->patch.structure+depth*(orb_view.x[2]-64)*(1.f/64.f)));
    rt->patch.brightness=clamp01(rt->patch.brightness+depth*(orb_view.x[3]-64)*(1.f/64.f));
  }
  rt->patch.damping = sm[LP_RES_DAMP] * 0.001f;""")
    engine=rep(engine,"  lt->drum_velocity[lane] = static_cast<uint8_t>(e >> 3);","  lt->drum_velocity[lane] = static_cast<uint8_t>(e >> 3);")
    engine=rep(engine,"    drum_r = drum_r + 1;\n  }","""    drum_r = drum_r + 1;
  }
  // Live manual hits override the same lane's sequenced velocity.
  for(unsigned j=0;j<8;++j)
    if((drum_step & (1u<<j)) && !lt->drum_velocity[j]) lt->drum_velocity[j]=100;""")
    for a,b in [
        ("P_DRUM, P_COUNT","P_DRUM, P_ORB_MOD, P_DRUM_SEQ, P_COUNT"),
        ("B_LE, B_LS, B_APP };","B_LE, B_LS, B_APP, B_ORB };"),
        ("A_DRUM_VOLUME, A_DRUM_SEND };","A_DRUM_VOLUME, A_DRUM_SEND, A_DSEQ_LANE };"),
        ("    C_MODE, C_RATE, C_SHAPE, C_TARGET,","    O_STRUM, O_PITCH, O_DRUM, O_RATE, O_JITTER, O_DEJA, O_DENSITY,\n    O_LENGTH, O_STEPS, O_SPREAD, O_BIAS, O_MOD, DSEQ_LANE,"),
        ('static const char* const N_CHANCE[] = { "OFF", "GEIGER", "LORENZ", "AUTOMATON", "DRIP" };\nstatic const char* const N_TARGET[] = { "RES", "GRAINS", "BOTH" };','static const char* const N_SRC[] = { "SEQ", "ORB" };\nstatic const char* const N_DRUM_SRC[] = { "OFF", "SEQ", "ORB" };\nstatic const char* const N_DLANE[] = { "KICK","SNARE","CLAP","HAT CL","HAT OP","TOM","RIM","BELL" };'),
        ('    [C_MODE] = { "CHANCE", B_LS, LS_CHANCE, F_ENUM, 0, 4, 1, N_CHANCE },\n    [C_RATE] = { "RATE", B_LS, LS_RATE, F_PCT, 0, 1000, 10, 0 },\n    [C_SHAPE] = { "SHAPE", B_LS, LS_SHAPE, F_SHAPE, 0, 1000, 10, 0 },\n    [C_TARGET] = { "TARGET", B_LS, LS_TARGET, F_ENUM, 0, 2, 1, N_TARGET },', '''    [O_STRUM] = { "STRUM", B_ORB, OP_STRUM, F_ENUM, 0, 1, 1, N_SRC },
    [O_PITCH] = { "V/OCT", B_ORB, OP_PITCH, F_ENUM, 0, 1, 1, N_SRC },
    [O_DRUM] = { "DRUM SRC", B_ORB, OP_DRUM, F_ENUM, 0, 2, 1, N_DRUM_SRC },
    [O_RATE] = { "RATE", B_ORB, OP_RATE, F_PCT, 0, 1000, 10, 0 },
    [O_JITTER] = { "JITTER", B_ORB, OP_JITTER, F_PCT, 0, 1000, 10, 0 },
    [O_DEJA] = { "DEJA VU", B_ORB, OP_DEJA, F_PCT, 0, 1000, 10, 0 },
    [O_DENSITY] = { "GATES", B_ORB, OP_DENSITY, F_PCT, 0, 1000, 10, 0 },
    [O_LENGTH] = { "MEMORY", B_ORB, OP_LENGTH, F_PCT, 0, 1000, 10, 0 },
    [O_STEPS] = { "STEPS", B_ORB, OP_STEPS, F_PCT, 0, 1000, 10, 0 },
    [O_SPREAD] = { "SPREAD", B_ORB, OP_SPREAD, F_PCT, 0, 1000, 10, 0 },
    [O_BIAS] = { "BIAS", B_ORB, OP_BIAS, F_PCT, 0, 1000, 10, 0 },
    [O_MOD] = { "MOD", B_ORB, OP_MOD, F_PCT, 0, 1000, 10, 0 },
    [DSEQ_LANE] = { "LANE", B_APP, A_DSEQ_LANE, F_ENUM, 0, 7, 1, N_DLANE },'''),
        ("[P_CHANCE] = { C_MODE, -1, -1, C_RATE, C_SHAPE, C_TARGET, S_TRANSPOSE },","[P_CHANCE] = { O_STRUM, O_PITCH, O_DRUM, O_RATE, O_JITTER, O_DEJA, O_DENSITY },\n    [P_ORB_MOD] = { O_LENGTH, O_STEPS, O_MOD, O_SPREAD, O_BIAS, S_BPM, S_TRANSPOSE },\n    [P_DRUM_SEQ] = { S_PATTERN, S_LENGTH, S_BPM, DSEQ_LANE, S_SWING, -1, -1 },"),
        ('"CHANCE", "GLOBAL", "", "DRUMS" };','"ORBITER", "GLOBAL", "", "DRUMS", "ORB CONTROL", "DRUM SEQ" };'),
        ("static uint32_t chance_seen;","static int drum_lane;"),
        ("    case B_LS: return ls_param[p->idx];","    case B_LS: return ls_param[p->idx];\n    case B_ORB: return orb_param[p->idx];"),
        ("    case B_LS: ls_param[p->idx] = (int16_t)v; return;","    case B_LS: ls_param[p->idx] = (int16_t)v; return;\n    case B_ORB: orb_param[p->idx] = (int16_t)v; return;"),
        ("    case A_DRUM_KIT: return le_drum_kit;","    case A_DSEQ_LANE: return drum_lane;\n    case A_DRUM_KIT: return le_drum_kit;"),
        ("    case A_DRUM_KIT: le_drum_kit", "    case A_DSEQ_LANE: drum_lane = (int)v; break;\n    case A_DRUM_KIT: le_drum_kit"),
        ("        if (id == C_SHAPE && shown_val[s] != v + 4096 * ls_param[LS_CHANCE])\n            force = 1;\n",""),
        ("(id == C_SHAPE ? v + 4096 * ls_param[LS_CHANCE] : v)","v"),
        ("shown_val[s] = id == C_SHAPE ? v + 4096 * ls_param[LS_CHANCE] : v;","shown_val[s] = v;"),
        ("        case P_CHANCE: draw_chance(); break;","        case P_CHANCE: case P_ORB_MOD: draw_orbiter(); break;\n        case P_DRUM_SEQ: draw_drum_steps(); break;"),
        ("    chance_follow();\n",""),
        ("            if (PAGE_OF[i] == P_LOC_A", """            if (PAGE_BTN[i] == FW_BTN_SEQ)
                page = page == P_CHANCE || page == P_ORB_MOD ? P_SEQ : page == P_SEQ ? P_DRUM_SEQ : P_CHANCE;
            else if (PAGE_BTN[i] == FW_BTN_ARP)
                page = page == P_CHANCE ? P_ORB_MOD : P_CHANCE;
            else if (PAGE_OF[i] == P_LOC_A"""),
        ("    fw_led_button(FW_BTN_SEQ, page == P_SEQ);","    fw_led_button(FW_BTN_SEQ, page == P_SEQ || page == P_DRUM_SEQ || page == P_CHANCE || page == P_ORB_MOD);"),
        ("    fw_led_button(FW_BTN_ARP, page == P_CHANCE);","    fw_led_button(FW_BTN_ARP, page == P_CHANCE || page == P_ORB_MOD);"),
        ("    if (page == P_SEQ)\n        seq_keys(in);","""    if (page == P_DRUM_SEQ) {
        for(int j=0;j<16;j++) if(in->keys_pressed & FW_BIT(WHITE[j])) {
            const int step=step_page*16+j;
            if(step<ed_pat()->length) ls_drums[ls_param[LS_PATTERN]&(LS_PATTERNS-1)][step]^=(uint8_t)(1u<<drum_lane);
        }
    } else if (page == P_SEQ)
        seq_keys(in);"""),
    ]:
        app=rep(app,a,b)
    app=app.replace(b"if (page == P_SEQ)\n            step_page",b"if (page == P_SEQ || page == P_DRUM_SEQ)\n            step_page")
    # Delete the old chance UI, visualizer storage and mode-specific labels.
    a=app.index(b"    case F_SHAPE:");b=app.index(b"    default:\n        fmt_int(b, v);",a)
    app=app[:a]+app[b:]
    a=app.index(b"    if (id == C_SHAPE)");b=app.index(b"    return PRM[id].label;",a)
    app=app[:a]+app[b:]
    a=app.index(b"/* the chance triggers:");b=app.index(b"static void diag_value",a)
    app=app[:a]+b'''static void draw_orbiter(void)
{
    static const char* const names[4]={"X1","X2","X3","Y"};
    char v[12];
    cv_begin(240,VIS_H,C_BG);
    for(int i=0;i<4;i++){
        int x=i*60;
        cv_text(x+8,1,&FONT_S,names[i],C_GRAY);
        fmt_int(v,orb_view.x[i]);
        cv_text(x+8,22,&FONT_S,v,C_WHITE);
        cv_rect(x+5,43,(int)orb_view.x[i]*50/127,4,C_WARM);
    }
    fmt_int(v,(int32_t)(orb_view.t1%10000u));cv_text(22,66,&FONT_S,v,C_WHITE);
    cv_text(0,66,&FONT_S,"T1",C_GRAY);
    fmt_int(v,(int32_t)(orb_view.t2%10000u));cv_text(102,66,&FONT_S,v,C_WHITE);
    cv_text(80,66,&FONT_S,"T2",C_GRAY);
    fmt_int(v,(int32_t)(orb_view.t3%10000u));cv_text(182,66,&FONT_S,v,C_WHITE);
    cv_text(160,66,&FONT_S,"T3",C_GRAY);
    cv_blit(0,VIS_Y);
}
static void draw_drum_steps(void)
{
    const unsigned p=ls_param[LS_PATTERN]&(LS_PATTERNS-1);
    cv_begin(240,VIS_H,C_BG);
    for(int i=0;i<LS_STEPS;i++){
        int x=(i&15)*15,y=(i>>4)*30+4;
        int on=ls_drums[p][i]&(1u<<drum_lane);
        cv_rect(x+1,y,13,24,i>=ls_pat[p].length?RGB(18,18,20):on?C_WARM:C_LINE);
        if(ls_param[LS_PLAY]&&ls_view.pattern==p&&ls_view.step==i)cv_rect(x+1,y+24,13,2,C_WHITE);
    }
    cv_text(6,72,&FONT_S,N_DLANE[drum_lane],C_GRAY);
    cv_blit(0,VIS_Y);
}

'''+app[b:]
    files[sky.ENGINE],files[sky.APP],files[sky.HEADER]=engine,app,header
    return files

def verify(root,apply=False):
    if apply:
        drums.verify(root)
        for p,data in expected(root).items():(root/p).write_bytes(data)
    for p,data in expected(root).items():assert (root/p).read_bytes()==data,p
    storage=sky.storage;git=sky.stage1.git
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    assert set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines())==set(expected(root))|{storage.PATH}
    assert not git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host")
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true");a=p.parse_args()
    verify(a.root.resolve(),a.apply)
