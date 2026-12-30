#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12I: independently divided, smoothed Y CV with persisted controls."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

Y_HEAD=r'''
/* OP_BIAS high nibble stores Y divider index+1 (zero = legacy).
   OP_MOD was retired in Stage 11E and stores three 5-bit Y controls.
   Original 12 divider choices; full-depth direct routing unchanged. */
static inline unsigned rs_y_index(void){
    unsigned n=((unsigned)orb_param[OP_BIAS]>>10)&15u;return n>=1&&n<=12?n-1:4;
}
static inline unsigned rs_y_divider(void){
    static const uint8_t divs[]={64,48,32,24,16,12,8,6,4,3,2,1};
    return divs[rs_y_index()];
}
static inline void rs_y_set_index(unsigned n){
    if(n>11)n=11;orb_param[OP_BIAS]=(int16_t)(rs_orb_control(OP_BIAS)|((n+1u)<<10));
}
static inline unsigned rs_y_raw(unsigned i){return ((unsigned)orb_param[OP_MOD]>>(5u*i))&31u;}
static inline unsigned rs_y_control(unsigned i){unsigned n=rs_y_raw(i);return n<=16?(n*500u+8u)/16u:500u+((n-16u)*500u+7u)/15u;}
static inline void rs_y_set_raw(unsigned i,unsigned n){
    if(i>=3)return;if(n>31)n=31;
    unsigned b=5u*i;orb_param[OP_MOD]=(int16_t)(((unsigned)orb_param[OP_MOD]&~(31u<<b))|(n<<b));
}
static inline void rs_y_migrate(void){
    unsigned n=((unsigned)orb_param[OP_BIAS]>>10)&15u;
    if(!n||n>12){rs_y_set_index(4);orb_param[OP_MOD]=(int16_t)(31u|(16u<<5));}
}
'''
Y_DSP=r'''
/* Y owns a new random draw stream, with no connection to either Deja Vu
   memory. The current X clock (T2) supplies its divider phase. */
static struct {uint32_t rng,elapsed,duration;uint8_t count,from,to,divider;} rs_y FW_POOL;
static void rs_y_reset(void){
    rs_y.rng=0x73ab4e91u;rs_y.elapsed=rs_y.duration=0;
    rs_y.count=0;rs_y.divider=0;rs_y.from=rs_y.to=60;
}
static void rs_y_tick(unsigned edge,unsigned bpm){
    unsigned div=rs_y_divider(),steps=rs_y_control(2);
    if(rs_y.divider!=div){rs_y.divider=div;rs_y.count=0;}
    if(edge){
        if(!rs_y.count){
            rs_y.rng=rs_orb_scramble(rs_y.rng+0x9e3779b9u);
            unsigned value=rs_orb_dist(rs_y_control(0)*65535u/1000u,rs_y_control(1)*65535u/1000u,rs_y.rng>>16);
            rs_y.from=orb_view.x[3];rs_y.to=(uint8_t)rs_orb_cv_quant(value,rs_orb_scale(),rs_orb_steps_level(steps));
            rs_y.elapsed=0;
            rs_y.duration=steps<500?(rs_orb_rate_interval(rs_orb_control(OP_RATE),bpm,0)/48u)*div*(500u-steps)/500u:0;
            if(!rs_y.duration)orb_view.x[3]=rs_y.to;
        }
        rs_y.count=(rs_y.count+1u)%div;
    }
    if(rs_y.elapsed<rs_y.duration){
        unsigned p=++rs_y.elapsed*256u/rs_y.duration;
        unsigned smooth=p*p*(768u-2u*p)>>16;
        orb_view.x[3]=(uint8_t)((rs_y.from*(256u-smooth)+rs_y.to*smooth+128u)>>8);
    }
}
'''
Y_PANEL=r'''
static void rs_y_page(void){
    const int force=shown_page!=page;
    unsigned v[4]={rs_y_index(),rs_y_control(0),rs_y_control(1),rs_y_control(2)};
    int bpm=prm_get(S_BPM),trans=prm_get(S_TRANSPOSE);
    if(!force&&panel_values[0]==v[0]&&panel_values[1]==v[1]&&panel_values[2]==v[2]&&panel_values[3]==v[3]&&panel_values[4]==bpm&&panel_values[5]==trans)return;
    panel_values[4]=bpm;panel_values[5]=trans;
    if(force)lcd_fill(0,0,240,240,C_BG);
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"Orbiter",C_WHITE);rs_fit(165,4,70,"Y 5/5",RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();rs_orb_transport_corners();
    const char* const labels[]={"Y RATE","SPREAD","BIAS","STEPS"};
    for(unsigned i=0;i<4;i++){
        panel_values[i]=(int16_t)v[i];
        cv_begin(120,76,C_BG);rs_fit(0,2,120,labels[i],C_HI);rs_knob_number(5,14,i+1,RS_PANEL_CHAMP);
        rs_dial(60,35,19,v[i],0,i?1000:11,RS_PANEL_CHAMP,1);
        char b[16];if(i==0){b[0]='1';b[1]='/';fmt_int(b+2,rs_y_divider());}
        else if(i==3)str_cpy(b,v[i]<250?"SMOOTH":v[i]<500?"GLIDE":v[i]<550?"STEPS":"QUANT",sizeof b);
        else fmt_int(b,(v[i]+5)/10);
        rs_fit(0,59,120,b,C_WHITE);cv_blit((i&1u)*120,50+(i>>1)*76);le_prepare();
    }
    cv_begin(240,34,C_BG);cv_rect(0,0,240,1,C_LINE);rs_fit(0,10,240,"SEQ: ROUTING",C_GRAY);cv_blit(0,206);le_prepare();
}
'''

def apply(root):
    d=root/'firmware/apps/locus';h,q,a=(d/n for n in ('locus.h','locus_seq.c','app.c'))
    replace(h,'static inline unsigned rs_x_clock(void){',Y_HEAD+'\nstatic inline unsigned rs_x_clock(void){')
    replace(q,'static inline void rs_orbiter_reset(rs_orbiter_t *s) {',Y_DSP+'\nstatic inline void rs_orbiter_reset(rs_orbiter_t *s) {\n    rs_y_reset();')
    replace(q,'orb_param[OP_SPREAD]=500;orb_param[OP_BIAS]=500;','orb_param[OP_SPREAD]=500;orb_param[OP_BIAS]=500;rs_y_migrate();')
    replace(q,'if(o->t2)orb_view.x[3]=o->x[3];','rs_y_tick(o->t2,bpm);')
    # Keep the existing R2/random drum note path compatible but use actual
    # Y instead of the obsolete fourth full-rate draw when explicitly routed.
    replace(q,'rs_orb_slew_tick(&o,(unsigned)bpm);','rs_orb_slew_tick(&o,(unsigned)bpm);\n        o.x[3]=orb_view.x[3];')
    replace(q,'if(rs_x_any_slew()&&(rs_orb_has_dest(3,2)||rs_orb_has_dest(4,2)||rs_orb_has_dest(5,2)))','if((rs_x_any_slew()&&(rs_orb_has_dest(3,2)||rs_orb_has_dest(4,2)||rs_orb_has_dest(5,2)))||(rs_orb_has_dest(6,2)&&rs_y_control(2)<500))')
    replace(q,'||rs_x_any_slew()))','||rs_x_any_slew()||(rs_orb_has_dest(6,RS_ORB_R2_PIT)&&rs_y_control(2)<500)))')
    # Remove the unused fourth generator draw: no other lane shares its RNG.
    replace(q,'marbles_engine_t lane[4];','marbles_engine_t lane[3];')
    replace(q,'for(unsigned i=0;i<4;i++) marbles_engine_init(&s->lane[i]','for(unsigned i=0;i<3;i++) marbles_engine_init(&s->lane[i]')
    replace(q,'for(unsigned i=0;i<4;i++){\n        if(rs_x_clock()&&(i==1||i==2))continue;','for(unsigned i=0;i<3;i++){\n        if(rs_x_clock()&&(i==1||i==2))continue;')
    # Allow legacy OP_BIAS high bits and OP_MOD repurposed word on restore.
    replace(a,'unsigned secondary=i>=OP_RATE&&i<OP_RATE+7?u&0x3c00u:0;','unsigned secondary=(i>=OP_RATE&&i<OP_RATE+7)||i==OP_BIAS?u&0x3c00u:0;')
    replace(a,'orb_param[i]=(int16_t)(secondary|project_clamp(u&1023u,0,1000));','orb_param[i]=(int16_t)(i==OP_MOD?u&0x7fffu:secondary|project_clamp(u&1023u,0,1000));')
    replace(a,'rs_orb_migrate_scale();','rs_orb_migrate_scale();rs_y_migrate();')
    replace(a,'if(panel_is_orbiter(p))return 4;','if(panel_is_orbiter(p))return 5;')
    replace(a,'panel_bank==0?"T 1/4":panel_bank==1?"X 2/4":panel_bank==2?"STEPS 3/4":"X SET 4/4"','panel_bank==0?"T 1/5":panel_bank==1?"X 2/5":panel_bank==2?"STEPS 3/5":"X SET 4/5"')
    replace(a,'static void draw_orbiter_panel(void)',Y_PANEL+'\nstatic void draw_orbiter_panel(void)')
    replace(a,'    if(panel_is_orbiter(page)){\n        draw_orbiter_panel();','    if(panel_is_orbiter(page)){\n        if(panel_bank==4){rs_y_page();shown_page=page;return;}\n        draw_orbiter_panel();')
    replace(a,'if(panel_bank==3){\n                    if(k==0){int n=(int)rs_x_clock()+d;', '''if(panel_bank==4){
                    if(k==0){int n=(int)rs_y_index()+d;rs_y_set_index(n<0?0:n>11?11:n);}
                    else{int n=(int)rs_y_raw(k-1)+d;rs_y_set_raw(k-1,n<0?0:n>31?31:n);}
                    shown_page=-1;touched=-1;
                }else if(panel_bank==3){
                    if(k==0){int n=(int)rs_x_clock()+d;''')
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "xconf"))',r'''    if (str_eq(cmd, "yshow")) printf("YSHOW %u %u %u %u %u %u\n",rs_y_divider(),rs_y_raw(0),rs_y_raw(1),rs_y_raw(2),orb_view.x[3],orb_view.t2);
    if (str_eq(cmd, "yset")){unsigned i=atoi(a);if(i==0)rs_y_set_index(atoi(b));else rs_y_set_raw(i-1,atoi(b));}
    if (str_eq(cmd, "ydeja")) rs_orb_set_control(OP_DEJA,atoi(a));
    if (str_eq(cmd, "ystore")) {
        rs_y_set_index(8);rs_y_set_raw(0,24);rs_y_set_raw(1,10);rs_y_set_raw(2,17);
        if(!project_save())abort();rs_y_set_index(0);rs_y_set_raw(0,0);rs_y_set_raw(1,0);rs_y_set_raw(2,0);
        if(!project_load_slot()||rs_y_divider()!=4||rs_y_raw(0)!=24||rs_y_raw(1)!=10||rs_y_raw(2)!=17)abort();
        printf("Y STORE PASS\n");
    }
    if (str_eq(cmd, "xconf"))''')

def main(root):
    prev=json.loads((root/'build/stage12h/x_modes.json').read_text())
    assert prev['app_sha256']=='f13bca589079d0887ba897c3d42b86c502f4e01285fc776a02f088c07752a0f0'
    assert prev['legacy_exact'] and prev['independent'] and prev['diversity']
    work=root/'build/stage12i';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',seq);apply(root);build_host();assert before==run('after',seq)[0],'unpatched Y audio changed'
    def rows(name,params):
        _,s=run(name,['r2route']+params+tap('PLAY')+(['frames 8','yshow']*80))
        return [list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('YSHOW ')]
    d=rows('default',[])
    assert d[0][:4]==[16,31,16,0] and len({r[4] for r in d})>5,d
    a=rows('fresh',['yset 0 11','yset 1 24','yset 3 16','ydeja 0'])
    b=rows('locked',['yset 0 11','yset 1 24','yset 3 16','ydeja 500'])
    assert [r[4] for r in a]==[r[4] for r in b] and len({r[4] for r in a})>8,(a,b)
    _,s=run('ui',tap('SEQ')+['knob SELECT 4','frames 2','knob K1 1','knob K2 -3','knob K3 1','knob K4 1','frames 3','yshow',f'screen {work/"y-bank.ppm"}','ystore'])
    print(s);assert 'YSHOW 12 28 17 1 ' in s and 'Y STORE PASS' in s
    from PIL import Image
    Image.open(work/'y-bank.ppm').save(work/'y-bank.png')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),unpatched_exact=True,y_divider=True,y_independent=True,y_save=True)
    (work/'y.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
