#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12L: learnable scales, keyboard/MIDI sample input and virtual self patch."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

HEAD=r'''
/* Six user scale slots contain note-class occurrence counts, independent of
   the six immutable factory scales. Input sampling is virtual: no ADC. */
extern volatile uint8_t rs_custom_weight[6][12],rs_custom_selected,rs_sample_mode;
extern volatile uint8_t rs_learn_slot,rs_learn_active,rs_sample_note;
static inline void rs_input_note(unsigned note){
    if(note>127)return;rs_sample_note=(uint8_t)note;
    if(!rs_learn_active)return;
    unsigned i=note%12,slot=rs_learn_slot;
    if(rs_custom_weight[slot][i]==255){
        for(unsigned j=0;j<12;j++)rs_custom_weight[slot][j]=(rs_custom_weight[slot][j]+1u)/2u;
    }
    ++rs_custom_weight[slot][i];
}
static inline unsigned rs_external_cv(unsigned note){
    int cents=((int)note-60)*100;
    int v=rs_cv_range==1?cents*127/2400:rs_cv_range==2?cents*127/6000:
          rs_cv_range==3?64+cents*64/6000:64+cents*64/1200;
    return v<0?0:v>127?127:(unsigned)v;
}
static inline unsigned rs_custom_mask(unsigned slot,unsigned level){
    unsigned max=0,mask=0;
    static const uint8_t threshold[]={0,0,16,32,64,128,192,255};
    for(unsigned i=0;i<12;i++)if(rs_custom_weight[slot][i]>max)max=rs_custom_weight[slot][i];
    if(!max||level<2)return 4095u;
    for(unsigned i=0;i<12;i++)if(rs_custom_weight[slot][i]&&rs_custom_weight[slot][i]*255u>=max*threshold[level])mask|=1u<<i;
    return mask;
}
'''
DSP=r'''
volatile uint8_t rs_custom_weight[6][12] FW_POOL;
volatile uint8_t rs_custom_selected FW_POOL,rs_sample_mode FW_POOL;
static uint8_t rs_self_t_reset FW_POOL;
volatile uint8_t rs_learn_slot FW_POOL,rs_learn_active FW_POOL,rs_sample_note FW_POOL;
static unsigned rs_x_self_clock(void){
    for(unsigned i=0;i<3;i++)for(unsigned d=19;d<22;d++)if(rs_orb_has_dest(i,d))return 1;
    return 0;
}
static unsigned rs_x_edge_mask(const rs_orbiter_event_t* o){
    unsigned edges=(o->t1?1u:0u)|(o->t2?2u:0u)|(o->t3?4u:0u),mask=0;
    for(unsigned lane=0;lane<3;lane++){
        unsigned src=0;
        for(unsigned t=0;t<3;t++)if(rs_orb_has_dest(t,19+lane))src|=1u<<t;
        if(!src)src=rs_x_clock()?1u<<lane:2u;
        if(edges&src)mask|=1u<<lane;
    }
    return mask;
}
static unsigned rs_self_value(unsigned raw,unsigned dest){
    int sum=0;
    for(unsigned i=0;i<4;i++)if(rs_orb_has_dest(i+3,dest))sum+=rs_cv_norm(orb_view.x[i])*512;
    int v=(int)raw+sum;return v<0?0:v>65535?65535:(unsigned)v;
}
static void rs_self_controls(marbles_control_t* tc,marbles_control_t* xc){
    tc->value[MARBLES_RANDOM_T]=rs_self_value(tc->value[MARBLES_RANDOM_T],22);
    tc->value[MARBLES_CLOCK_JITTER]=rs_self_value(tc->value[MARBLES_CLOCK_JITTER],23);
    if(!rs_dv_mode(0))tc->value[MARBLES_RANDOM_DEJA_VU]=rs_self_value(tc->value[MARBLES_RANDOM_DEJA_VU],24);
    if(!rs_dv_mode(1))xc->value[MARBLES_RANDOM_DEJA_VU]=rs_self_value(xc->value[MARBLES_RANDOM_DEJA_VU],25);
    xc->value[MARBLES_RANDOM_SPREAD]=rs_self_value(xc->value[MARBLES_RANDOM_SPREAD],26);
    xc->value[MARBLES_RANDOM_BIAS]=rs_self_value(xc->value[MARBLES_RANDOM_BIAS],27);
}
'''
PANEL=r'''
static void rs_learn_page(void){
    const int force=shown_page!=page;
    unsigned mode=rs_sample_mode,slot=rs_learn_slot,learn=rs_learn_active,mask=rs_custom_mask(slot,2);
    unsigned bpm=prm_get(S_BPM),trans=prm_get(S_TRANSPOSE);
    if(!force&&panel_values[0]==mode&&panel_values[1]==slot&&panel_values[2]==learn&&panel_values[3]==mask&&panel_values[4]==bpm&&panel_values[5]==trans)return;
    panel_values[0]=mode;panel_values[1]=slot;panel_values[2]=learn;panel_values[3]=mask;panel_values[4]=bpm;panel_values[5]=trans;
    if(force)lcd_fill(0,0,240,240,C_BG);
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"Orbiter",C_WHITE);rs_fit(145,4,90,"INPUT 8/8",RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();rs_orb_transport_corners();
    cv_begin(240,74,C_BG);
    rs_knob_number(7,5,1,RS_PANEL_JADE);rs_fit(0,5,120,"NOTE INPUT",C_HI);
    rs_fit(0,30,120,mode==0?"OFF":mode==1?"X1":"ALL X",RS_PANEL_CHAMP);
    rs_knob_number(127,5,2,RS_PANEL_LILAC);rs_fit(120,5,120,"USER SCALE",C_HI);
    rs_fit(120,30,120,rs_orb_scale_name(6+slot),RS_PANEL_CHAMP);cv_blit(0,53);le_prepare();
    cv_begin(240,66,C_BG);
    rs_knob_number(7,5,3,RS_PANEL_JADE);rs_fit(0,5,120,"LEARN",C_HI);rs_fit(0,26,120,learn?"ON":"OFF",learn?RS_PANEL_JADE:C_GRAY);
    rs_knob_number(127,5,4,RS_PANEL_LILAC);rs_fit(120,5,120,"CLEAR SCALE",C_HI);
    rs_fit(120,26,120,"TURN",C_GRAY);
    for(unsigned i=0;i<12;i++){
        unsigned w=rs_custom_weight[slot][i];if(w>18)w=18;
        cv_rect(5+19*i,62-w,15,w?w:1,w?RS_PANEL_LILAC:C_LINE);
    }
    cv_blit(0,127);le_prepare();
    cv_begin(240,34,C_BG);cv_rect(0,0,240,1,C_LINE);rs_fit(0,10,240,"KEYBOARD / MIDI",C_GRAY);cv_blit(0,206);le_prepare();
}
'''
def apply(root):
    d=root/'firmware/apps/locus';h,q,a=(d/n for n in ('locus.h','locus_seq.c','app.c'))
    replace(h,'static inline unsigned rs_dv_mode(unsigned section){',HEAD+'\nstatic inline unsigned rs_dv_mode(unsigned section){')
    replace(h,'dest<=(output<3?16u:21u)','dest<=(output<3?21u:27u)')
    replace(h,'static inline unsigned rs_orb_scale(void){','static inline unsigned rs_orb_scale(void){\n    if(rs_custom_selected>=1&&rs_custom_selected<=6)return 5+rs_custom_selected;')
    replace(h,'if(v>=6)v=5;','if(v>=6){rs_custom_selected=(uint8_t)(v>11?6:v-5);return;}\n    rs_custom_selected=0;')
    replace(h,'static inline unsigned rs_orb_scale_mask(unsigned scale,unsigned level){','static inline unsigned rs_orb_scale_mask(unsigned scale,unsigned level){\n    if(scale>=6)return rs_custom_mask(scale-6,level);')
    replace(h,'if(!level)return cents;','''if(!level)return cents;
    if(scale>=6){
        int octave=cents/1200,f=cents%1200;if(f<0){f+=1200;--octave;}
        unsigned mask=rs_custom_mask(scale-6,level);int best=0,dist=3000;
        for(int o=-1;o<=1;o++)for(unsigned i=0;i<12;i++)if(mask&(1u<<i)){
            int v=o*1200+(int)i*100,d=v-f;if(d<0)d=-d;
            if(d<dist){dist=d;best=v;}
        }
        return octave*1200+best;
    }''')
    # DSP helpers precede X generator reset. Previous tick's CV is read before
    # any same-tick outputs are advanced. T clock routes share the existing
    # gate edges, not a recursive callback.
    replace(q,'static marbles_engine_t rs_x1 FW_POOL;',DSP+'\nstatic marbles_engine_t rs_x1 FW_POOL;')
    replace(q,'void ls_init(void){','void ls_init(void){\n    rs_sample_note=60;')
    replace(q,'rs_x_clock()?0x9b721d63u:0x2545F491u','(rs_x_clock()||rs_x_self_clock())?0x9b721d63u:0x2545F491u')
    replace(q,'uint32_t rng, memory[MARBLES_SEQUENCE_MAX];','uint32_t rng, memory[MARBLES_SEQUENCE_MAX];\n    uint8_t samples[MARBLES_SEQUENCE_MAX];')
    replace(q,'uint32_t choice;','uint32_t choice;\n    uint8_t sampled_note;')
    replace(q,'for(unsigned i=0;i<16;i++)e->memory[i]=marbles_random(e);','for(unsigned i=0;i<16;i++){e->memory[i]=marbles_random(e);e->samples[i]=rs_sample_note;}')
    replace(q,'e->memory[e->head]=marbles_random(e);','e->memory[e->head]=marbles_random(e);e->samples[e->head]=rs_sample_note;')
    replace(q,'(uint8_t)gate,1u,e->step,word};','(uint8_t)gate,1u,e->step,word,e->samples[(e->head+16u-len+e->step)&15u]};')
    replace(q,'if(!rs_x_mode())return e->note;','if(rs_sample_mode&&(i==0||rs_sample_mode==2))return rs_external_cv(e->sampled_note);\n    if(!rs_x_mode())return e->note;')
    replace(q,'unsigned mode=rs_orb_tmode();','rs_self_controls(&tc,&xc);\n    unsigned mode=rs_orb_tmode();')
    replace(q,'c->value[MARBLES_RANDOM_T],e.choice,e.interval_samples,e.gate','tc.value[MARBLES_RANDOM_T],e.choice,e.interval_samples,e.gate')
    replace(q,'if(rs_x_clock())rs_x_advance(s,&xc,base_samples,&o,(o.t1?1u:0u)|(o.t3?4u:0u));','if(rs_x_clock()||rs_x_self_clock())rs_x_advance(s,&xc,base_samples,&o,rs_x_edge_mask(&o));')
    replace(q,'if(rs_x_clock()&&(i==1||i==2))continue;','if((rs_x_clock()||rs_x_self_clock())&&(i==1||i==2))continue;')
    replace(q,'if(i==0&&!rs_x_clock()){','if(i==0&&!rs_x_clock()&&!rs_x_self_clock()){')
    replace(q,'if(rs_x_clock())rs_x_advance(s,&xc,base_samples,&o,(o.t1?1u:0u)|2u|(o.t3?4u:0u));','if(rs_x_clock()||rs_x_self_clock())rs_x_advance(s,&xc,base_samples,&o,rs_x_edge_mask(&o));')
    replace(q,'unsigned scale=rs_orb_scale(),clock=rs_x_clock();','unsigned scale=rs_orb_scale(),mask=rs_x_edge_mask(o);')
    replace(q,'unsigned edge=(!clock||i==1)?o->t2:i==0?o->t1:o->t3;','unsigned edge=mask&(1u<<i);')
    replace(q,'if(rs_x_clock()&&!o.t2&&(o.t1||o.t3))','if((rs_x_clock()||rs_x_self_clock())&&!o.t2&&(o.t1||o.t3))')
    replace(q,'(rs_x_clock()&&(o.t1||o.t3))','((rs_x_clock()||rs_x_self_clock())&&(o.t1||o.t3))')
    replace(q,'if(rs_orb_has_dest(i,ORB_ENV)&&left>env)env=left;','''if(rs_orb_has_dest(i,ORB_ENV)&&left>env)env=left;
            if(rs_orb_has_dest(i,17))rs_self_t_reset=1;
            if(rs_orb_has_dest(i,18))++rs_reset_request[1];''')
    replace(q,'    if(rs_reset_seen[0]!=rs_reset_request[0]){','    if(rs_self_t_reset){rs_self_t_reset=0;s->lane[0].step=(uint8_t)(len-1u);s->lane[0].phase=0;rs_t_reset(rs_orb_tmode());}\n    if(rs_reset_seen[0]!=rs_reset_request[0]){')
    replace(q,'d==ORB_SKY||d==ORB_ENV||d==RS_ORB_R2_STR','d==ORB_SKY||d==ORB_ENV||d==RS_ORB_R2_STR||d>=17')
    # Physical inputs, not audio oscillator samples.
    replace(a,'    if(page==P_RES2){le_r2_event(n<0?0:n>127?127:n,1);return;}','    if(page!=P_CHANCE&&page!=P_ORB_MOD)rs_input_note(n<0?0:n>127?127:n);\n    if(page==P_RES2){le_r2_event(n<0?0:n>127?127:n,1);return;}')
    replace(a,'    const unsigned midi_onset=midi_in();','    const unsigned midi_onset=midi_in();\n    if(page==P_CHANCE||page==P_ORB_MOD)for(unsigned k=0;k<FW_KEYS;k++)if(in->keys_pressed&FW_BIT(k)){int n=(int)FW_KEY_BASE_NOTE+(int)k+12*key_oct;rs_input_note(n<0?0:n>127?127:n);}')
    replace(a,'        onset|=rs_midi_keys_event(&midi_keys,m.cable,m.status,m.d1,m.d2);','        onset|=rs_midi_keys_event(&midi_keys,m.cable,m.status,m.d1,m.d2);\n        if(type==0x90u&&m.d2)rs_input_note(m.d1);')
    replace(a,'{1,2,16,3,7,8,10,11,12,9,14,13,6,4,5}','{1,2,16,3,7,8,10,11,12,9,14,13,6,4,5,17,18,19,20,21}')
    replace(a,'{1,2,3,4,5,6,7,16,17,18,19,20,21,10,13,11,15,8,9,14,12}','{1,2,3,4,5,6,7,16,17,18,19,20,21,10,13,11,15,8,9,14,12,22,23,24,25,26,27}')
    replace(a,'count=output<3?15:21','count=output<3?20:27')
    replace(a,'"D BEL","OFF","R2 STR"}','"D BEL","OFF","R2 STR","O TRS","O XRS","O X1","O X2","O X3"}')
    replace(a,'"R2 DMP","R2 POS"}','"R2 DMP","R2 POS","O TBI","O JIT","O TDV","O XDV","O SPR","O XBI"}')
    replace(a,'"BELL","OFF","R2 STRUM"}','"BELL","OFF","R2 STRUM","ORB T RESET","ORB X RESET","ORB X1 CLOCK","ORB X2 CLOCK","ORB X3 CLOCK"}')
    replace(a,'"R2 DAMP","R2 POS"}','"R2 DAMP","R2 POS","ORB T BIAS","ORB JITTER","ORB T DEJA","ORB X DEJA","ORB SPREAD","ORB X BIAS"}')
    replace(a,'"GAMELAN PELOG","RAAG BHAIRAV","RAAG SHREE"}','"GAMELAN PELOG","RAAG BHAIRAV","RAAG SHREE","USER 1","USER 2","USER 3","USER 4","USER 5","USER 6"}')
    replace(a,'rs_orb_set_scale(next<0?0:next>5?5:next)','rs_orb_set_scale(next<0?0:next>11?11:next)')
    replace(a,'if(panel_is_orbiter(p))return 7;','if(panel_is_orbiter(p))return 8;')
    replace(a,'panel_bank==0?"T 1/7":panel_bank==1?"X 2/7":panel_bank==2?"STEPS 3/7":"X SET 4/7"','panel_bank==0?"T 1/8":panel_bank==1?"X 2/8":panel_bank==2?"STEPS 3/8":"X SET 4/8"')
    for x,y in [('Y 5/7','Y 5/8'),('DEJA 6/7','DEJA 6/8'),('GATE 7/7','GATE 7/8')]:replace(a,'"'+x+'"','"'+y+'"')
    replace(a,'static void draw_orbiter_panel(void)',PANEL+'\nstatic void draw_orbiter_panel(void)')
    replace(a,'if(panel_bank==6){rs_gate_page();shown_page=page;return;}','if(panel_bank==7){rs_learn_page();shown_page=page;return;}\n        if(panel_bank==6){rs_gate_page();shown_page=page;return;}')
    replace(a,'if(panel_bank==6){\n                    if(k==0)', '''if(panel_bank==7){
                    if(k==0){int n=(int)rs_sample_mode+d;rs_sample_mode=(uint8_t)(n<0?0:n>2?2:n);}
                    else if(k==1){int n=(int)rs_learn_slot+d;rs_learn_slot=(uint8_t)(n<0?0:n>5?5:n);rs_orb_set_scale(rs_learn_slot+6);}
                    else if(k==2){rs_learn_active=d>0;if(rs_learn_active)rs_orb_set_scale(rs_learn_slot+6);}
                    else for(unsigned i=0;i<12;i++)rs_custom_weight[rs_learn_slot][i]=0;
                    shown_page=-1;touched=-1;
                }else if(panel_bank==6){
                    if(k==0)''')
    # V10 extends V9's record by 76 bytes. Migrate V9, V8 and V7 in place;
    # the already implemented V3–V6/V2 migrations initialize the new data.
    src=a.read_text();i=src.index('#define BANK_MAGIC 0x52535039u');j=src.index('} bank_t;',i)+len('} bank_t;')
    old=src[i:j];oldtypes=old.replace('#define BANK_MAGIC 0x52535039u','#define BANK_MAGIC_V9 0x52535039u').replace('project_t','project_v9_t').replace('bank_t','bank_v9_t')
    new=old.replace('0x52535039u','0x5253503au').replace('uint8_t orb_gate[4];','uint8_t orb_gate[4];\n    uint8_t orb_learning[76];')
    a.write_text(src[:i]+oldtypes+'\n'+new+src[j:])
    replace(a,'memset(p->orb_gate,0,sizeof p->orb_gate);','memset(p->orb_gate,0,sizeof p->orb_gate);memset(p->orb_learning,0,sizeof p->orb_learning);')
    replace(a,'p->orb_gate[3]=0;','''p->orb_gate[3]=0;
    for(unsigned i=0;i<6;i++)for(unsigned n=0;n<12;n++)p->orb_learning[i*12+n]=rs_custom_weight[i][n];
    p->orb_learning[72]=rs_custom_selected;p->orb_learning[73]=rs_sample_mode;p->orb_learning[74]=rs_learn_slot;p->orb_learning[75]=0;''')
    replace(a,'rs_cv_range=p->orb_gate[2]<=3?p->orb_gate[2]:0;','''rs_cv_range=p->orb_gate[2]<=3?p->orb_gate[2]:0;
    for(unsigned i=0;i<6;i++)for(unsigned n=0;n<12;n++)rs_custom_weight[i][n]=p->orb_learning[i*12+n];
    rs_custom_selected=p->orb_learning[72]<=6?p->orb_learning[72]:0;
    rs_sample_mode=p->orb_learning[73]<=2?p->orb_learning[73]:0;
    rs_learn_slot=p->orb_learning[74]<=5?p->orb_learning[74]:0;rs_learn_active=0;rs_sample_note=60;''')
    replace(a,'    /* V7/V8 two-slot bank;', '''    if(len==(int)sizeof(bank_v9_t)&&bank.magic==BANK_MAGIC_V9&&bank.size==sizeof(bank_v9_t)&&bank.active<2&&(bank.valid&~3u)==0){
        uint8_t* first=(uint8_t*)&bank.p[0];
        for(unsigned i=2;i>0;i--){
            uint8_t* src=first+(i-1)*sizeof(project_v9_t);uint8_t* dst=(uint8_t*)&bank.p[i-1];
            for(unsigned j=sizeof(project_v9_t);j>0;j--)dst[j-1]=src[j-1];
            memset(bank.p[i-1].orb_learning,0,sizeof bank.p[i-1].orb_learning);
            if(!valid_core(&bank.p[i-1].core)||!le_mod_valid(&bank.p[i-1].mod))bank.valid&=(uint8_t)~(1u<<(i-1));
        }
        bank.magic=BANK_MAGIC;bank.size=sizeof bank;return;
    }
    /* V7/V8 two-slot bank;''')
    replace(a,'memset(bank.p[i-1].orb_gate,0,sizeof bank.p[i-1].orb_gate);','memset(bank.p[i-1].orb_gate,0,sizeof bank.p[i-1].orb_gate);memset(bank.p[i-1].orb_learning,0,sizeof bank.p[i-1].orb_learning);')
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "gateset"))',r'''    if (str_eq(cmd, "learnset")){rs_learn_slot=atoi(a);rs_learn_active=atoi(b);rs_orb_set_scale(6+rs_learn_slot);}
    if (str_eq(cmd, "learnnote"))rs_input_note(atoi(a));
    if (str_eq(cmd, "learnshow"))printf("LEARN %u %u %u %u %u %u\n",rs_sample_mode,rs_learn_slot,rs_learn_active,rs_orb_scale(),rs_orb_scale_mask(rs_orb_scale(),2),orb_view.x[0]);
    if (str_eq(cmd, "sampleset"))rs_sample_mode=atoi(a);
    if (str_eq(cmd, "selfcv"))rs_orb_set_route(6,3,26);
    if (str_eq(cmd, "selfroute")){rs_orb_set_route(0,0,19);rs_orb_set_route(3,1,26);}
    if (str_eq(cmd, "learnlegacy")){
        project_t temp={0};bank_v9_t v9={0};bank_v8_t v8={0};
        v9.magic=BANK_MAGIC_V9;v9.size=sizeof v9;v9.valid=3;
        v8.magic=BANK_MAGIC_V8;v8.size=sizeof v8;v8.valid=3;
        for(unsigned i=0;i<2;i++){
            rs_gate_width=20+i;rs_gate_random=17;rs_cv_range=3;
            le_mfx_set(0,3);le_mfx_set(1,26);le_mfx_set(2,71);
            rs_orb_set_route(0,3,16);rs_orb_set_route(3,2,21);
            capture_core(&temp.core);capture_extra(&temp);
            memcpy(&v9.p[i],&temp,sizeof v9.p[i]);memcpy(&v8.p[i],&temp,sizeof v8.p[i]);
        }
        if(fw_store_save(0,&v9,sizeof v9))abort();read_bank(0);
        if(bank.magic!=BANK_MAGIC||bank.valid!=3)abort();
        for(unsigned i=0;i<2;i++){
            restore_project(&bank.p[i]);
            if(rs_gate_width!=20+i||rs_gate_random!=17||rs_cv_range!=3||rs_sample_mode||rs_custom_selected||rs_orb_route(0,3)!=16||rs_orb_route(3,2)!=21||le_mfx_get(1)!=26)abort();
        }
        if(fw_store_save(0,&v8,sizeof v8))abort();read_bank(0);
        if(bank.magic!=BANK_MAGIC||bank.valid!=3)abort();
        for(unsigned i=0;i<2;i++){
            restore_project(&bank.p[i]);
            if(rs_gate_width||rs_gate_random||rs_cv_range||rs_sample_mode||rs_custom_selected||rs_orb_route(0,3)!=16||rs_orb_route(3,2)!=21||le_mfx_get(1)!=26)abort();
        }
        printf("LEARN LEGACY PASS\n");
    }
    if (str_eq(cmd, "learnstore")){
        rs_sample_mode=2;rs_learn_slot=3;rs_learn_active=1;rs_orb_set_scale(9);
        rs_input_note(62);rs_input_note(65);rs_input_note(69);
        rs_orb_set_route(0,3,19);rs_orb_set_route(3,2,26);
        if(!project_save())abort();
        rs_sample_mode=0;rs_custom_selected=0;rs_custom_weight[3][2]=0;rs_orb_set_route(0,3,1);rs_orb_set_route(3,2,1);
        if(!project_load_slot()||rs_sample_mode!=2||rs_learn_active||rs_orb_scale()!=9||rs_custom_weight[3][2]!=1||rs_orb_route(0,3)!=19||rs_orb_route(3,2)!=26)abort();
        if(rs_orb_scale_mask(9,2)!=((1u<<2)|(1u<<5)|(1u<<9)))abort();
        if(rs_orb_quantize_cents(0,9,2)!=200||rs_orb_quantize_cents(1180,9,2)!=1400)abort();
        printf("LEARN STORE PASS\n");
    }
    if (str_eq(cmd, "gateset"))''')

def main(root):
    prev=json.loads((root/'build/stage12k/gates.json').read_text())
    assert prev['app_sha256']=='6c087a55ef58fae16a794c98114b6c0cd266477aa7eef03449a56933a7e26896'
    assert prev['legacy_exact'] and prev['gate_width'] and prev['gate_save'] and prev['range_audio']
    work=root/'build/stage12l';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',seq);apply(root);build_host();assert before==run('after',seq)[0],'legacy audio drift'
    _,s=run('sample',['r2route','sampleset 1','dvset 0 1','learnnote 66']+tap('PLAY')+['frames 80','learnshow','learnnote 54','frames 80','learnshow'])
    rows=[list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('LEARN ')]
    assert rows[0][-1]==96 and rows[1][-1]==32,rows
    _,s=run('locked-sample',['r2route','sampleset 1','dvlen 0','dvset 0 2','learnnote 66']+tap('PLAY')+['frames 80','learnshow','learnnote 54','frames 80','learnshow'])
    rows=[list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('LEARN ')]
    assert rows[0][-1]==rows[1][-1]==96,rows
    _,s=run('self',['r2route','selfroute','tbias 1000']+tap('PLAY')+['frames 80','learnshow'])
    r=[list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('LEARN ')]
    assert r[-1][-1]==60,r
    inputs=['r2route','yset 0 11','yset 1 0','yset 2 31','yset 3 16']
    assert run('selfcv-off',inputs+tap('PLAY')+['frames 160'])[0]!=run('selfcv-on',inputs+['selfcv']+tap('PLAY')+['frames 160'])[0],'self-patched spread did not alter routed pitch'
    _,s=run('ui',tap('SEQ')+['knob SELECT 7','frames 2','knob K1 1','knob K2 1','knob K3 1','frames 3','key 7 down','frames 2','key 7 up','frames 2','learnshow',f'screen {work/"learn-bank.ppm"}','learnstore','learnlegacy'])
    print(s);assert 'LEARN 1 1 1 7 ' in s and 'LEARN STORE PASS' in s and 'LEARN LEGACY PASS' in s
    ui=[list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('LEARN ') and l.split()[1].isdigit()];assert ui[0][4] not in (0,4095),ui
    from PIL import Image
    Image.open(work/'learn-bank.ppm').save(work/'learn-bank.png')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),legacy_exact=True,note_sample=True,custom_scale=True,self_clock=True,self_cv=True,learn_save=True,legacy_migration=True)
    (work/'learning.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
