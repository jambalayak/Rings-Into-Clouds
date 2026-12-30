#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12J: independent T and X random-repeat controls, hard-lock, reseed."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

HEAD=r'''
/* Four previously unused bits in the packed route/control words:
   0 = follow knob (legacy), 1 = fresh, 2 = locked. */
static inline unsigned rs_dv_mode(unsigned section){
    unsigned id=OP_RATE+2u*section;
    unsigned v=(((unsigned)orb_param[id]>>14)&1u)|(((unsigned)orb_param[id+1]>>13)&2u);
    return v<3?v:0;
}
static inline void rs_dv_set(unsigned section,unsigned v){
    if(section>1)return;if(v>2)v=2;
    unsigned id=OP_RATE+2u*section;
    orb_param[id]=(int16_t)(((unsigned)orb_param[id]&~0x4000u)|((v&1u)<<14));
    orb_param[id+1]=(int16_t)(((unsigned)orb_param[id+1]&~0x4000u)|((v&2u)<<13));
}
static inline unsigned rs_dv_value(unsigned section,unsigned raw){
    unsigned mode=rs_dv_mode(section);return mode==1?0:mode==2?32768u:raw;
}
extern volatile uint8_t rs_dv_request[2];
'''
DSP=r'''
static uint8_t rs_dv_seen[2] FW_POOL;
volatile uint8_t rs_dv_request[2] FW_POOL;
static void rs_dv_reseed(rs_orbiter_t* s){
    if(rs_dv_seen[0]!=rs_dv_request[0]){
        rs_dv_seen[0]=rs_dv_request[0];
        marbles_engine_init(&s->lane[0],rs_orb_scramble(s->lane[0].rng+0x8741u));rs_t_reset(rs_orb_tmode());
    }
    if(rs_dv_seen[1]!=rs_dv_request[1]){
        rs_dv_seen[1]=rs_dv_request[1];
        marbles_engine_init(&rs_x1,rs_orb_scramble(rs_x1.rng+0x4871u));
        for(unsigned i=1;i<3;i++)marbles_engine_init(&s->lane[i],rs_orb_scramble(s->lane[i].rng+0x7418u));
    }
}
'''
PANEL=r'''
static const char* rs_dv_name(unsigned n){return n==1?"FRESH":n==2?"LOCKED":"KNOB";}
static void rs_dv_page(void){
    const int force=shown_page!=page;
    int t=rs_dv_mode(0),x=rs_dv_mode(1),bpm=prm_get(S_BPM),trans=prm_get(S_TRANSPOSE);
    if(!force&&panel_values[0]==t&&panel_values[1]==x&&panel_values[2]==bpm&&panel_values[3]==trans)return;
    panel_values[0]=t;panel_values[1]=x;panel_values[2]=bpm;panel_values[3]=trans;
    if(force)lcd_fill(0,0,240,240,C_BG);
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"Orbiter",C_WHITE);rs_fit(146,4,88,"DEJA 6/6",RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();rs_orb_transport_corners();
    cv_begin(240,76,C_BG);
    rs_knob_number(7,6,1,RS_PANEL_JADE);rs_fit(4,6,110,"T DEJA VU",C_HI);
    rs_knob_number(127,6,2,RS_PANEL_LILAC);rs_fit(124,6,110,"X DEJA VU",C_HI);
    rs_dial(60,36,19,t,0,2,RS_PANEL_JADE,1);rs_dial(180,36,19,x,0,2,RS_PANEL_LILAC,1);
    rs_fit(0,60,120,rs_dv_name(t),RS_PANEL_CHAMP);rs_fit(120,60,120,rs_dv_name(x),RS_PANEL_CHAMP);
    cv_blit(0,53);le_prepare();
    cv_begin(240,42,C_BG);rs_knob_number(7,8,3,RS_PANEL_JADE);rs_fit(10,8,104,"RESEED T",C_HI);
    rs_knob_number(127,8,4,RS_PANEL_LILAC);rs_fit(130,8,104,"RESEED X",C_HI);cv_blit(0,138);le_prepare();
    cv_begin(240,34,C_BG);cv_rect(0,0,240,1,C_LINE);rs_fit(0,10,240,"SEQ: ROUTING",C_GRAY);cv_blit(0,206);le_prepare();
}
'''

def apply(root):
    d=root/'firmware/apps/locus';h,q,a=(d/n for n in ('locus.h','locus_seq.c','app.c'))
    replace(h,'static inline unsigned rs_y_index(void){',HEAD+'\nstatic inline unsigned rs_y_index(void){')
    replace(h,'((unsigned)orb_param[id]&0x3c00u)|(value&1023u)','((unsigned)orb_param[id]&0x7c00u)|(value&1023u)')
    replace(h,'(rs_orb_control(id)|((dest&15u)<<10))','(rs_orb_control(id)|((unsigned)orb_param[id]&0x4000u)|((dest&15u)<<10))')
    replace(a,'u&0x3c00u:0;','u&(i<OP_RATE+4?0x7c00u:0x3c00u):0;')
    # Separate common X1 from the trigger RNG, replicating the historical
    # seed and cadence for default controls so common mode PCM is exact.
    replace(q,'marbles_engine_init(&rs_x1,0x9b721d63u);','marbles_engine_init(&rs_x1,rs_x_clock()?0x9b721d63u:0x2545F491u);')
    replace(q,'static inline void rs_orbiter_reset(rs_orbiter_t *s) {',DSP+'\nstatic inline void rs_orbiter_reset(rs_orbiter_t *s) {\n    rs_dv_seen[0]=rs_dv_request[0];rs_dv_seen[1]=rs_dv_request[1];')
    replace(q,'unsigned mode=rs_orb_tmode();','''rs_dv_reseed(s);
    marbles_control_t xc=*c,tc=*c;
    xc.value[MARBLES_RANDOM_DEJA_VU]=rs_dv_value(1,c->value[MARBLES_RANDOM_DEJA_VU]);
    tc.value[MARBLES_RANDOM_DEJA_VU]=rs_dv_value(0,c->value[MARBLES_RANDOM_DEJA_VU]);
    unsigned mode=rs_orb_tmode();''')
    s=q.read_text();assert s.count('rs_x_advance(s,c,base_samples,&o,')==2;s=s.replace('rs_x_advance(s,c,base_samples,&o,','rs_x_advance(s,&xc,base_samples,&o,');q.write_text(s)
    replace(q,'marbles_event_t e=marbles_engine_next(&s->lane[i],c,base_samples);\n        o.x[i]=i<3?rs_x_value(i,c,&e):e.note;','''marbles_event_t e=marbles_engine_next(&s->lane[i],i?&xc:&tc,base_samples);
        if(i==0&&!rs_x_clock()){
            marbles_event_t x=marbles_engine_next(&rs_x1,&xc,base_samples);
            o.x[0]=rs_x_value(0,&xc,&x);
        }else o.x[i]=rs_x_value(i,&xc,&e);''')
    # Ensure stopped-panel reseed survives next transport reset by applying
    # request changes only after generator initialization.
    replace(q,'rs_dv_seen[0]=rs_dv_request[0];rs_dv_seen[1]=rs_dv_request[1];','')
    replace(a,'if(panel_is_orbiter(p))return 5;','if(panel_is_orbiter(p))return 6;')
    replace(a,'panel_bank==0?"T 1/5":panel_bank==1?"X 2/5":panel_bank==2?"STEPS 3/5":"X SET 4/5"','panel_bank==0?"T 1/6":panel_bank==1?"X 2/6":panel_bank==2?"STEPS 3/6":"X SET 4/6"')
    replace(a,'"Y 5/5"','"Y 5/6"')
    replace(a,'static void draw_orbiter_panel(void)',PANEL+'\nstatic void draw_orbiter_panel(void)')
    replace(a,'if(panel_bank==4){rs_y_page();shown_page=page;return;}','if(panel_bank==5){rs_dv_page();shown_page=page;return;}\n        if(panel_bank==4){rs_y_page();shown_page=page;return;}')
    replace(a,'if(panel_bank==4){\n                    if(k==0){int n=(int)rs_y_index()+d;','''if(panel_bank==5){
                    if(k<2){int n=(int)rs_dv_mode(k)+d;rs_dv_set(k,n<0?0:n>2?2:n);}
                    else ++rs_dv_request[k-2];
                    shown_page=-1;touched=-1;
                }else if(panel_bank==4){
                    if(k==0){int n=(int)rs_y_index()+d;''')
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "yshow"))',r'''    if (str_eq(cmd, "dvset")){rs_dv_set(0,atoi(a));rs_dv_set(1,atoi(b));}
    if (str_eq(cmd, "dvshow")) printf("DVSHOW %u %u %u %u %u %u %u\n",rs_dv_mode(0),rs_dv_mode(1),orb_view.t1,orb_view.t2,orb_view.t3,orb_view.x[0],orb_view.x[1]);
    if (str_eq(cmd, "dvlen")) rs_orb_set_control(OP_LENGTH,atoi(a));
    if (str_eq(cmd, "dvreseed")) ++rs_dv_request[atoi(a)&1];
    if (str_eq(cmd, "dvstore")) {
        rs_dv_set(0,2);rs_dv_set(1,1);rs_orb_set_route(0,1,16);
        if(!project_save())abort();rs_dv_set(0,0);rs_dv_set(1,0);rs_orb_set_route(0,1,1);
        if(!project_load_slot()||rs_dv_mode(0)!=2||rs_dv_mode(1)!=1||rs_orb_route(0,1)!=16)abort();
        printf("DV STORE PASS\n");
    }
    if (str_eq(cmd, "yshow"))''')

def main(root):
    prev=json.loads((root/'build/stage12i/y.json').read_text())
    assert prev['app_sha256']=='06a240165d94c12283dde736361aa6d0b401025422753ec39cfbac73a18a2693'
    assert prev['unpatched_exact'] and prev['y_independent'] and prev['y_save']
    work=root/'build/stage12j';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',seq);apply(root);build_host();assert before==run('after',seq)[0],'default audio drift'
    def rows(name,prefix):
        _,s=run(name,['r2route','dvlen 0']+prefix+tap('PLAY')+(['frames 8','dvshow']*60))
        return [list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('DVSHOW ')]
    t=rows('locked-t',['dvset 2 1']);assert (t[-1][2]==0 or t[-1][4]==0) and len({r[5] for r in t[4:]})>4,t
    x=rows('locked-x',['dvset 1 2']);assert x[-1][2]>0 and x[-1][4]>0 and len({r[5] for r in x[4:]})==1,x
    _,s=run('ui',tap('SEQ')+['knob SELECT 5','frames 2','knob K1 2','knob K2 1','frames 3','dvshow',f'screen {work/"deja-bank.ppm"}','dvstore'])
    print(s);assert 'DVSHOW 2 1 ' in s and 'DV STORE PASS' in s
    from PIL import Image
    Image.open(work/'deja-bank.ppm').save(work/'deja-bank.png')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),legacy_exact=True,t_lock=True,x_lock=True,dv_save=True)
    (work/'deja.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
