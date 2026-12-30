#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12D: four explicit routes per Orbiter output; separate routing screen."""
import argparse, hashlib, importlib.util, json, subprocess, sys
from pathlib import Path
from stage12b_memory import replace

ROUTES=r'''
enum { RS_ORB_ROWS=4, RS_ORB_R2_STR=16, RS_ORB_R2_PIT=16 };
extern volatile uint8_t rs_orb_extra[7][4];
extern volatile uint8_t rs_r2_seq_flags,rs_r2_seq_note,rs_r2_standard;
static inline unsigned rs_orb_valid_route(unsigned output,unsigned dest){
    return output<7&&dest>=1&&dest<=(output<3?16u:21u)&&!(output<3&&dest==15);
}
static inline unsigned rs_orb_route(unsigned output,unsigned row){
    if(output>=7||row>=4)return ORB_OFF;
    unsigned v=rs_orb_extra[output][row];
    if(rs_orb_valid_route(output,v))return v;
    return row==0?rs_orb_dest(output):row==1?rs_orb_second(output):ORB_OFF;
}
static inline void rs_orb_set_route(unsigned output,unsigned row,unsigned dest){
    if(output>=7||row>=4)return;
    if(!rs_orb_valid_route(output,dest))dest=ORB_OFF;
    rs_orb_extra[output][row]=(uint8_t)((row>=2||dest>15)&&dest!=ORB_OFF?dest:0);
    if(row>=2)return;
    if(dest>15)dest=ORB_OFF;
    if(!row){rs_orb_set_dest(output,dest);return;}
    unsigned id=OP_RATE+output;
    if(dest==ORB_OFF)dest=0;
    orb_param[id]=(int16_t)(rs_orb_control(id)|((dest&15u)<<10));
}
static inline unsigned rs_orb_has_dest(unsigned output,unsigned dest){
    for(unsigned row=0;row<4;row++)if(rs_orb_route(output,row)==dest)return 1;
    return 0;
}
'''
UI=r'''
static void rs_orb_outputs(void){
    cv_begin(240,34,C_BG);
    cv_rect(0,0,240,1,C_LINE);
    rs_fit(0,10,240,"SEQ: ROUTING",C_GRAY);
    cv_blit(0,206);le_prepare();
}
static void rs_orb_route_page(void){
    if(shown_page==page)return;
    unsigned bank=panel_bank&7u,row=bank>>1,cv=bank&1u;
    static const char* const names[]={"T1","T2","T3","Y","X1","X2","X3"};
    static const char* const bnames[]={"T 1/4","CV 1/4","T 2/4","CV 2/4","T 3/4","CV 3/4","T 4/4","CV 4/4"};
    cv_begin(240,58,C_BG);
    cv_text(5,4,&FONT_S,"Orbiter Routing",C_WHITE);
    rs_fit(172,4,66,bnames[bank],RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);
    for(unsigned k=0;k<7;k++){
        unsigned i=rs_orb_panel_output(k);
        uint16_t ink=i<3?RS_PANEL_JADE:i==6?RS_PANEL_CHAMP:RS_PANEL_LILAC;
        int x=k*34;
        rs_fit(x,30,34,names[k],ink);
        if((k>=3)==cv)rs_knob_number(x+2,45,cv?k-2:k+1,ink);
    }
    cv_blit(0,0);le_prepare();
    for(unsigned r=0;r<4;r++){
        cv_begin(240,40,C_BG);
        cv_rect(0,0,240,1,C_LINE);
        for(unsigned k=0;k<7;k++){
            unsigned i=rs_orb_panel_output(k);
            uint16_t ink=i<3?RS_PANEL_JADE:i==6?RS_PANEL_CHAMP:RS_PANEL_LILAC;
            const char* name=rs_orb_dest_name(i,rs_orb_route(i,r));
            int x=k*34,active=r==row&&((k>=3)==cv);
            if(active)cv_rect(x+1,3,32,1,ink);
            const char* suffix=name;
            while(*suffix&&*suffix!=' ')++suffix;
            if(*suffix){
                char prefix[4]={0,0,0,0};
                unsigned n=(unsigned)(suffix-name);
                if(n>3)n=3;
                for(unsigned z=0;z<n;z++)prefix[z]=name[z];
                rs_fit(x,5,34,prefix,sky_ink(ink,active));
                rs_fit(x,20,34,suffix+1,sky_ink(ink,active));
            }else rs_fit(x,15,34,name,sky_ink(ink,active));
        }
        cv_blit(0,58+r*40);le_prepare();
    }
    cv_begin(240,22,C_BG);
    rs_fit(0,4,240,"EDIT: OFF",C_GRAY);
    cv_blit(0,218);le_prepare();
}
'''
def block(path,start,end,repl):
    s=path.read_text();a=s.index(start);b=s.index(end,a)
    path.write_text(s[:a]+repl+s[b:])
def apply(root):
    d=root/"firmware/apps/locus"
    h,q,e,a=(d/n for n in ("locus.h","locus_seq.c","locus_engine.cc","app.c"))
    block(h,"static inline unsigned rs_orb_route(","static inline unsigned rs_orb_second_sig(",ROUTES)
    replace(q,"volatile int16_t orb_param[OP_COUNT];","volatile int16_t orb_param[OP_COUNT];\nvolatile uint8_t rs_orb_extra[7][4] FW_POOL;\nvolatile uint8_t rs_r2_seq_flags FW_POOL,rs_r2_seq_note FW_POOL,rs_r2_standard FW_POOL;")
    replace(q,"void ls_init(void){","void ls_init(void){\n    for(unsigned i=0;i<7;i++)for(unsigned r=0;r<4;r++)rs_orb_extra[i][r]=0;\n    rs_r2_seq_flags=rs_r2_seq_note=rs_r2_standard=0;")
    s=q.read_text();assert s.count("row<2")==2;s=s.replace("row<2","row<4")
    s=s.replace("d==ORB_SKY||d==ORB_ENV","d==ORB_SKY||d==ORB_ENV||d==RS_ORB_R2_STR")
    s=s.replace("static uint8_t rs_orb_routed_pitch(const rs_orbiter_event_t *o) {","static uint8_t rs_orb_routed_pitch_target(const rs_orbiter_event_t *o,unsigned target) {")
    # Existing formula retains its exact integer arithmetic.
    s=s.replace("if(rs_orb_has_dest(i+3,2)){sum","if(rs_orb_has_dest(i+3,target)){sum")
    s=s.replace("static unsigned rs_orb_direct_active(void) {","static uint8_t rs_orb_routed_pitch(const rs_orbiter_event_t *o){return rs_orb_routed_pitch_target(o,2);}\nstatic unsigned rs_orb_direct_active(void) {")
    q.write_text(s)
    replace(q,"    if(rs_arp_tick(note,(unsigned)bpm,ext_mode,pulse,play,out&LE_EV_STRUM))",'''
    rs_r2_seq_flags=0;
    if(play){
        unsigned p=0;
        for(unsigned i=3;i<7;i++)p|=rs_orb_has_dest(i,RS_ORB_R2_PIT);
        if(p&&(o.t2||rs_orb_control(OP_STEPS)<500)){
            rs_orbiter_event_t cv={{orb_view.x[0],orb_view.x[1],orb_view.x[2],orb_view.x[3]},0,0,0};
            int n=rs_orb_routed_pitch_target(&cv,RS_ORB_R2_PIT)+ls_param[LS_TRANSPOSE];
            rs_r2_seq_note=(uint8_t)(n<12?12:n>120?120:n);rs_r2_seq_flags|=2;
        }
        if(rs_orb_gate_count(&o,RS_ORB_R2_STR))rs_r2_seq_flags|=1;
        if(standard&LE_EV_STRUM){
            if(rs_r2_standard&1)rs_r2_seq_flags|=1;
            if(rs_r2_standard&2){
                int n=pitch_standard+ls_param[LS_TRANSPOSE];
                rs_r2_seq_note=(uint8_t)(n<12?12:n>120?120:n);rs_r2_seq_flags|=2;
            }
        }
    }
    if(rs_arp_tick(note,(unsigned)bpm,ext_mode,pulse,play,out&LE_EV_STRUM))''')
    block(e,"static void rs_orb_direct_cv()","static void rs_mod_tick(unsigned model)",'''
static void rs_orb_direct_cv(){
  if(!ls_param[LS_PLAY])return;
  for(unsigned i=0;i<4;i++){
    unsigned seen=0;
    const int32_t value=((int32_t)orb_view.x[i]-64)*51200;
    for(unsigned row=0;row<4;row++){
      unsigned d=rs_orb_route(i+3,row);
      if(d>=3&&d-3<RS_CV_DESTINATIONS&&!(seen&(1u<<d))){
        seen|=1u<<d;rs_mod_sum[d-3]+=value;
      }
    }
  }
}
''')
    replace(e,"  t->note=r2_control.note;",'''
  if(rs_r2_seq_flags&2)r2_control.note=rs_r2_seq_note;
  if(rs_r2_seq_flags&1)t->strum=1;
  if(ls_param[LS_PLAY]){
    static const uint8_t params[]={LE_R2_TUNE,LE_R2_STRUCTURE,LE_R2_BRIGHTNESS,LE_R2_DAMPING,LE_R2_POSITION};
    for(unsigned d=17;d<=21;d++){
      int sum=0;
      for(unsigned i=0;i<4;i++)if(rs_orb_has_dest(i+3,d))sum+=(int)orb_view.x[i]-64;
      unsigned id=params[d-17];
      int lo=id==LE_R2_TUNE?-24:0,hi=id==LE_R2_TUNE?24:1000;
      int v=t->v[id]+sum*(id==LE_R2_TUNE?12:1000)/64;
      t->v[id]=(int16_t)std::min(std::max(lo,v),hi);
    }
  }
  t->note=r2_control.note;''')
    replace(a,"{1,2,3,7,8,10,11,12,9,14,13,6,4,5}","{1,2,16,3,7,8,10,11,12,9,14,13,6,4,5}")
    replace(a,"{1,2,3,4,5,6,7,10,13,11,15,8,9,14,12}","{1,2,3,4,5,6,7,16,17,18,19,20,21,10,13,11,15,8,9,14,12}")
    replace(a,"count=output<3?14:15","count=output<3?15:21")
    s=a.read_text()
    for old,new in [('"R STR"','"R1 STR"'),('"R PIT"','"R1 PIT"'),('"R FRQ"','"R1 FRQ"'),('"R BRI"','"R1 BRI"'),('"R DMP"','"R1 DMP"'),('"R POS"','"R1 POS"')]:
        # Only destination tables; no global labels changed.
        st=s.index("static const char* rs_orb_dest_name(");en=s.index("static void rs_orb_outputs(",st)
        s=s[:st]+s[st:en].replace(old,new)+s[en:]
    st=s.index("static const char* rs_orb_dest_name(");en=s.index("static void rs_orb_outputs(",st)
    names=s[st:en]
    names=names.replace('"D BEL","OFF"}','"D BEL","OFF","R2 STR"}').replace('"S FDB"}','"S FDB","R2 PIT","R2 FRQ","R2 STR","R2 BRI","R2 DMP","R2 POS"}')
    names=names.replace('"BELL","OFF"}','"BELL","OFF","R2 STRUM"}').replace('"SKY FDBK"}','"SKY FDBK","R2 PITCH","R2 FREQ","R2 STRUCT","R2 BRIGHT","R2 DAMP","R2 POS"}')
    s=s[:st]+names+s[en:]
    a.write_text(s)
    s=a.read_text();i=s.index("static void rs_orb_group(");j=s.index("\n}",s.index("static void rs_orb_outputs(void)",i))+2; a.write_text(s[:i]+UI+s[j:])
    replace(a,"if(panel_is_orbiter(p))return 7;","if(p==P_ORB_MOD)return 8;\n    if(panel_is_orbiter(p))return 3;")
    replace(a,"page = page == P_CHANCE || page == P_ORB_MOD ? P_SEQ : page == P_SEQ ? P_DRUM_SEQ : P_CHANCE;","page = page == P_CHANCE ? P_ORB_MOD : page == P_ORB_MOD ? P_SEQ : page == P_SEQ ? P_DRUM_SEQ : P_CHANCE;")
    replace(a,"    if(panel_is_orbiter(page)){\n        draw_orbiter_panel();","    if(page==P_ORB_MOD){rs_orb_route_page();shown_page=page;return;}\n    if(panel_is_orbiter(page)){\n        draw_orbiter_panel();")
    replace(a,"    }else if(page==P_RES2){\n        if(!changing_page)rs_r2_input(in);",'''
    }else if(page==P_ORB_MOD){
        if(!changing_page){
            int delta=in->knob[FW_KNOB_SELECT];
            if(delta){panel_bank=(uint8_t)((panel_bank+delta+80)&7u);shown_page=-1;}
            unsigned bank=panel_bank&7u;
            for(unsigned k=0;k<(bank&1u?4u:3u);k++){
                int d=in->knob[FW_KNOB_1+k];if(!d)continue;
                unsigned i=rs_orb_panel_output((bank&1u)?k+3:k),r=bank>>1;
                rs_orb_set_route(i,r,rs_orb_menu_step(i,rs_orb_route(i,r),d));shown_page=-1;
            }
        }
    }else if(page==P_RES2){
        if(!changing_page)rs_r2_input(in);''')
    replace(a,'panel_bank==0?"T 1/7":panel_bank==1?"X 2/7":panel_bank==2?"STEPS 3/7":panel_bank==3?"T A 4/7":panel_bank==4?"CV A 5/7":panel_bank==5?"T B 6/7":"CV B 7/7"','panel_bank==0?"T 1/3":panel_bank==1?"X 2/3":"STEPS 3/3"')
    # Standard sequence can independently enable R2 strum and pitch via K4.
    replace(a,'static const char* const rs_seq_route_names[]={"STRUM","V/OCT","DRUMS"};','static const char* const rs_seq_route_names[]={"R1 STR","R1 PIT","DRUMS"};')
    st=a.read_text();i=st.index("static void rs_seq_routes(void)");j=st.index("\n}",i)
    st=st[:j]+'''
    if(force||panel_values[3]!=rs_r2_standard){
    panel_values[3]=rs_r2_standard;
    cv_begin(240,44,C_BG);
    rs_knob_number(8,5,4,RS_PANEL_LILAC);
    rs_fit(30,13,100,"R2 STANDARD",C_HI);
    static const char* const opts[]={"OFF","R2 STR","R2 PIT","BOTH"};
    rs_fit(143,13,94,opts[rs_r2_standard&3u],RS_PANEL_CHAMP);
    cv_blit(0,156);le_prepare();
    }'''+st[j:]
    a.write_text(st)
    replace(a,"    }else if(page==P_HOME){\n        const int delta=in->knob[FW_KNOB_ALGO];","""        if(!seq_edit_switched&&!changing_page){
            int n=(int)rs_r2_standard+in->knob[FW_KNOB_4];
            rs_r2_standard=(uint8_t)(n<0?0:n>3?3:n);
        }
    }else if(page==P_HOME){
        const int delta=in->knob[FW_KNOB_ALGO];""")
    persistence(a)

def persistence(a):
    s=a.read_text()
    start=s.index("#define BANK_MAGIC 0x52535036u")
    end=s.index("static bank_t bank FW_POOL;",start)
    old=s[start:end]
    struct_end=old.index("/* Same header")
    types=old[:struct_end]
    v3=types.replace("BANK_MAGIC 0x52535036u","BANK_MAGIC_V6 0x52535036u").replace("project_t","project_v6_t").replace("bank_t","bank_v6_t")
    new=types.replace("0x52535036u","0x52535037u").replace("    le_mod_config_t mod;","    le_mod_config_t mod;\n    uint8_t extra[7][4];\n    int16_t r2[LE_R2_COUNT];\n    uint8_t r2_standard,reserved[3];")
    assertions=old[struct_end:].replace("sizeof(project_t)","sizeof(project_v6_t)").replace("sizeof(bank_t)","sizeof(bank_v6_t)")
    s=s[:start]+v3+new+assertions+s[end:]
    a.write_text(s)
    replace(a,"static void capture_extra(project_t* p)",'''
static void r2_project_defaults(project_t* p){
    static const int16_t defaults[LE_R2_COUNT]={500,400,600,650,500,0,0,0};
    memset(p->extra,0,sizeof p->extra);
    memcpy(p->r2,defaults,sizeof p->r2);
    p->r2_standard=0;memset(p->reserved,0,sizeof p->reserved);
}
static void capture_extra(project_t* p)''')
    replace(a,"    p->mod=mod_ui;",'''    p->mod=mod_ui;
    for(unsigned i=0;i<7;i++)for(unsigned row=0;row<4;row++)p->extra[i][row]=rs_orb_extra[i][row];
    for(unsigned i=0;i<LE_R2_COUNT;i++)p->r2[i]=(int16_t)le_r2_get(i);
    p->r2_standard=rs_r2_standard;memset(p->reserved,0,sizeof p->reserved);''')
    replace(a,"    rs_orb_migrate_destinations();\n    rs_orb_migrate_scale();",'''    rs_orb_migrate_destinations();
    rs_orb_migrate_scale();
    for(unsigned i=0;i<7;i++)for(unsigned row=0;row<4;row++){
        rs_orb_extra[i][row]=0;
        if(rs_orb_valid_route(i,p->extra[i][row]))rs_orb_set_route(i,row,p->extra[i][row]);
    }
    for(unsigned i=0;i<LE_R2_COUNT;i++)le_r2_set(i,p->r2[i]);
    rs_r2_standard=p->r2_standard&3u;''')
    replace(a,"            mod_defaults(&bank.p[i-1].mod);","            mod_defaults(&bank.p[i-1].mod);r2_project_defaults(&bank.p[i-1]);")
    # V3–V6 shared the same layout; retire their old in-place migration
    # from the new-size check and migrate only after copying their old records.
    replace(a,"(bank.magic==BANK_MAGIC||bank.magic==BANK_MAGIC_V5||bank.magic==BANK_MAGIC_V4||bank.magic==BANK_MAGIC_V3)","bank.magic==BANK_MAGIC")
    st=a.read_text();i=st.index("        if(bank.magic!=BANK_MAGIC){",st.index("static void read_bank"));j=st.index("\n        }",i)+10;a.write_text(st[:i]+st[j:])
    replace(a,"    /* V2 banks occupy",'''    /* V3–V6 used the original two packed routes. Retain both slots. */
    if(len==(int)sizeof(bank_v6_t)&&(bank.magic==BANK_MAGIC_V6||bank.magic==BANK_MAGIC_V5||bank.magic==BANK_MAGIC_V4||bank.magic==BANK_MAGIC_V3)&&bank.size==sizeof(bank_v6_t)&&bank.active<2&&(bank.valid&~3u)==0){
        uint8_t* first=(uint8_t*)&bank.p[0];
        for(unsigned i=2;i>0;i--){
            uint8_t* src=first+(i-1)*sizeof(project_v6_t);
            uint8_t* dst=(uint8_t*)&bank.p[i-1];
            for(unsigned j=sizeof(project_v6_t);j>0;j--)dst[j-1]=src[j-1];
            r2_project_defaults(&bank.p[i-1]);
            if(bank.magic!=BANK_MAGIC_V6){
                if(bank.magic==BANK_MAGIC_V3)bank.p[i-1].mod.env_source=0;
                migrate_reverb(&bank.p[i-1]);
                for(unsigned j=0;j<4;j++)if(bank.p[i-1].mod.lfo[j].unipolar>1u)bank.valid&=(uint8_t)~(1u<<(i-1));
            }
            if(!valid_core(&bank.p[i-1].core)||!le_mod_valid(&bank.p[i-1].mod))bank.valid&=(uint8_t)~(1u<<(i-1));
        }
        bank.magic=BANK_MAGIC;bank.size=sizeof bank;return;
    }
    /* V2 banks occupy''')
    replace(a,"capture_extra(&bank.p[0]);mod_defaults(&bank.p[0].mod);bank.valid=1;","capture_extra(&bank.p[0]);mod_defaults(&bank.p[0].mod);r2_project_defaults(&bank.p[0]);bank.valid=1;")

def main(root):
    prev=json.loads((root/"build/stage12c/ui.json").read_text())
    assert prev["app_sha256"]=="bec3ff794bc27accf2d2d997623cf795da21ae0fffb298f696c8e1eb11f92218"
    work=root/"build/stage12d";work.mkdir(parents=True,exist_ok=True)
    script=work/"build.sim";script.write_text("frames 1\n")
    def build_host():subprocess.run([sys.executable,"tools/sim.py",str(script)],cwd=root,check=True)
    def render(name):
        w=work/(name+".wav")
        commands=["master 800","frames 20","key 7 down","frames 20","key 7 up","frames 80",f"wav {w}","quit"]
        subprocess.run([str(root/"build/host/sim")],cwd=root,check=True,input="\n".join(commands)+"\n",text=True,capture_output=True)
        return w.read_bytes()
    build_host();before=render("r1-before")
    apply(root)
    host=root/"host/sim.c"
    replace(host,'    if (str_eq(cmd, "r2ui"))',r'''    if (str_eq(cmd, "routeui")) {
        printf("ROUTES %u %u %u",page==P_CHANCE,page==P_ORB_MOD,panel_bank);
        for(unsigned i=0;i<7;i++)for(unsigned r=0;r<4;r++)printf(" %u",rs_orb_route(i,r));
        printf("\n");
    }
    if (str_eq(cmd, "routetest")) {
        for(unsigned i=0;i<7;i++)for(unsigned r=0;r<4;r++)rs_orb_set_route(i,r,i<3?16:21);
        for(unsigned i=0;i<7;i++)for(unsigned r=0;r<4;r++)if(rs_orb_route(i,r)!=(i<3?16:21))abort();
        if(!project_save())abort();
        for(unsigned i=0;i<7;i++)for(unsigned r=0;r<4;r++)rs_orb_set_route(i,r,1);
        if(!project_load_slot())abort();
        for(unsigned i=0;i<7;i++)for(unsigned r=0;r<4;r++)if(rs_orb_route(i,r)!=(i<3?16:21))abort();
        printf("ROUTE SAVE PASS\n");
    }
    if (str_eq(cmd, "legacyroute")) {
        bank_v6_t old={0};
        project_t tmp={0};
        old.magic=BANK_MAGIC_V6;old.size=sizeof old;old.active=1;old.valid=3;
        for(unsigned slot=0;slot<2;slot++){
            rs_orb_set_route(0,0,slot?7:8);rs_orb_set_route(0,1,slot?8:7);
            capture_core(&tmp.core);capture_extra(&tmp);
            memcpy(&old.p[slot],&tmp,sizeof old.p[slot]);
        }
        if(fw_store_save(0,&old,sizeof old))abort();
        read_bank(0);
        if(bank.valid!=3||bank.active!=1||bank.magic!=BANK_MAGIC)abort();
        for(unsigned slot=0;slot<2;slot++){
            restore_project(&bank.p[slot]);
            if(rs_orb_route(0,0)!=(slot?7:8)||rs_orb_route(0,1)!=(slot?8:7)||rs_orb_route(0,2)!=1||rs_orb_route(0,3)!=1||le_r2_get(LE_R2_VOLUME)!=500)abort();
        }
        printf("LEGACY ROUTE PASS\n");
    }
    if (str_eq(cmd, "r2standard")) rs_r2_standard=3;
    if (str_eq(cmd, "r2route")) {
        for(unsigned i=0;i<7;i++)for(unsigned r=0;r<4;r++)rs_orb_set_route(i,r,1);
        rs_orb_set_route(1,3,16);rs_orb_set_route(3,3,16);
    }
    if (str_eq(cmd, "r2meter")) printf("R2METER %d\n",le_r2_meter());
    if (str_eq(cmd, "r2ui"))''')
    build_host();assert before==render("r1-after"),"R1 default audio changed"
    def tap(btn):return [f"btn {btn}","frames 1",f"btn {btn} up","frames 2"]
    lines=["frames 20","routeui"]+tap("SEQ")+["routeui"]+tap("SEQ")+["routeui","knob K1 1","frames 2","routeui",f"screen {work/'routing.ppm'}","routetest","routeui","legacyroute","quit"]
    proc=subprocess.run([str(root/"build/host/sim")],cwd=root,check=True,input="\n".join(lines)+"\n",text=True,capture_output=True)
    print(proc.stdout)
    rows=[list(map(int,s.split()[1:])) for s in proc.stdout.splitlines() if s.startswith("ROUTES ")]
    assert len(rows)==5,rows
    assert rows[0][3:]==[2,1,1,1,5,1,1,1,1,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],rows
    assert rows[1][:2]==[1,0] and rows[2][:2]==[0,1],rows
    assert rows[3][3]==16,rows
    assert "ROUTE SAVE PASS" in proc.stdout and "LEGACY ROUTE PASS" in proc.stdout
    audio=subprocess.run([str(root/"build/host/sim")],cwd=root,check=True,input="\n".join(["master 800","frames 20","r2route"]+tap("PLAY")+["frames 80","r2meter","quit"])+"\n",text=True,capture_output=True)
    assert any(int(line.split()[1])>0 for line in audio.stdout.splitlines() if line.startswith("R2METER ")),audio.stdout
    standard=subprocess.run([str(root/"build/host/sim")],cwd=root,check=True,input="\n".join(["master 800","frames 20","r2standard"]+tap("PLAY")+["frames 20","r2meter","quit"])+"\n",text=True,capture_output=True)
    assert any(int(line.split()[1])>0 for line in standard.stdout.splitlines() if line.startswith("R2METER ")),standard.stdout
    from PIL import Image
    im=Image.open(work/"routing.ppm");assert im.size==(240,240);im.save(work/"routing.png")
    subprocess.run([sys.executable,"tools/sim.py","--test"],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location("build",root/"tools/build.py")
    build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app("locus");build.set_fs("48");build.PRODUCT="FM-1_902";build.VERSION="0.2";build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app()
    errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,"_bss_end")-0x01C08000)
    pool=344064-(symbol(syms,"_pool_end")-symbol(syms,"_pool_start"))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob("*.fwsc"))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),route_slots=28,route_save=True,v6_migration=True,standard_r2=True,r1_exact=True)
    (work/"routing.json").write_text(json.dumps(report,indent=2)+"\n");print(json.dumps(report,indent=2))
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("reference",type=Path);main(p.parse_args().reference.resolve())
