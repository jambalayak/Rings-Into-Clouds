#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12H: independently clocked X channels, with panel diversity modes."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

HEAD=r'''
/* Legacy common clock and identical panel response remain defaults.
   The high 3 bits of the existing packed word were unused in Stage 12G. */
static inline unsigned rs_x_clock(void){return ((unsigned)orb_param[OP_DRUM]>>12)&1u;}
static inline unsigned rs_x_mode(void){unsigned v=((unsigned)orb_param[OP_DRUM]>>13)&3u;return v<3?v:0;}
static inline void rs_x_set_clock(unsigned v){orb_param[OP_DRUM]=(int16_t)(((unsigned)orb_param[OP_DRUM]&~(1u<<12))|((v&1u)<<12));}
static inline void rs_x_set_mode(unsigned v){orb_param[OP_DRUM]=(int16_t)(((unsigned)orb_param[OP_DRUM]&~(3u<<13))|((v<3?v:0)<<13));}
static inline unsigned rs_x_shape(unsigned i,unsigned v,unsigned max){
    unsigned mode=rs_x_mode();
    if(mode==1&&i!=1)return max-v;
    if(mode==2){if(i==0)return max-v;if(i==1)return (max+1u)/2u;}
    return v;
}
static inline unsigned rs_x_steps(unsigned i){return rs_x_shape(i,rs_orb_control(OP_STEPS),1000);}
static inline unsigned rs_x_any_slew(void){return rs_x_steps(0)<500||rs_x_steps(1)<500||rs_x_steps(2)<500;}
'''
# New X1 random history only used in individually clocked mode. All common-
# clock sequences with identical response retain their original random choices.
X_STATE=r'''
static marbles_engine_t rs_x1 FW_POOL;
static uint8_t rs_x_hold[3] FW_POOL;
static void rs_x_reset(void){
    marbles_engine_init(&rs_x1,0x9b721d63u);
    for(unsigned i=0;i<3;i++)rs_x_hold[i]=60;
}
static unsigned rs_x_value(unsigned i,const marbles_control_t* c,const marbles_event_t* e){
    if(!rs_x_mode())return e->note;
    return rs_orb_dist(rs_x_shape(i,c->value[MARBLES_RANDOM_SPREAD],65535u),
        rs_x_shape(i,c->value[MARBLES_RANDOM_BIAS],65535u),e->choice>>16);
}
static void rs_x_advance(rs_orbiter_t* s,const marbles_control_t* c,uint32_t base,rs_orbiter_event_t* o,unsigned mask){
    if(mask&1u){marbles_event_t e=marbles_engine_next(&rs_x1,c,base);rs_x_hold[0]=rs_x_value(0,c,&e);}
    if(mask&2u){marbles_event_t e=marbles_engine_next(&s->lane[1],c,base);rs_x_hold[1]=rs_x_value(1,c,&e);}
    if(mask&4u){marbles_event_t e=marbles_engine_next(&s->lane[2],c,base);rs_x_hold[2]=rs_x_value(2,c,&e);}
    for(unsigned i=0;i<3;i++)o->x[i]=rs_x_hold[i];
}
'''
SLEW=r'''
static struct {uint8_t from[3],to[3];uint16_t elapsed[3],duration[3];} rs_orb_slew FW_POOL;
static void rs_orb_slew_tick(const rs_orbiter_event_t *o,unsigned bpm){
    if(o->t2)orb_view.x[3]=o->x[3];
    unsigned scale=rs_orb_scale(),clock=rs_x_clock();
    for(unsigned i=0;i<3;i++){
        unsigned steps=rs_x_steps(i),level=rs_orb_steps_level(steps);
        unsigned edge=(!clock||i==1)?o->t2:i==0?o->t1:o->t3;
        if(edge){
            rs_orb_slew.elapsed[i]=0;
            rs_orb_slew.duration[i]=steps<500?(uint16_t)((rs_orb_rate_interval(rs_orb_control(OP_RATE),bpm,0)/48u)*(500-steps)/500u):0;
            rs_orb_slew.from[i]=orb_view.x[i];rs_orb_slew.to[i]=o->x[i];
            if(!rs_orb_slew.duration[i])orb_view.x[i]=(uint8_t)rs_orb_cv_quant(o->x[i],scale,level);
        }
        if(steps>=500){rs_orb_slew.duration[i]=0;continue;}
        if(!rs_orb_slew.duration[i]||rs_orb_slew.elapsed[i]>=rs_orb_slew.duration[i])continue;
        unsigned p=++rs_orb_slew.elapsed[i]*256u/rs_orb_slew.duration[i];
        unsigned smooth=p*p*(768u-2u*p)>>16;
        orb_view.x[i]=(uint8_t)((rs_orb_slew.from[i]*(256u-smooth)+rs_orb_slew.to[i]*smooth+128u)>>8);
    }
}
'''
def apply(root):
    d=root/'firmware/apps/locus';h,q,a=(d/n for n in ('locus.h','locus_seq.c','app.c'))
    replace(h,'static inline unsigned rs_orb_tmode(void){',HEAD+'\nstatic inline unsigned rs_orb_tmode(void){')
    replace(a,'i==OP_DRUM?0x0ffcu:0x3ffcu','i==OP_DRUM?0x7ffcu:0x3ffcu')
    replace(q,'static inline void rs_orbiter_reset(rs_orbiter_t *s) {',X_STATE+'\nstatic inline void rs_orbiter_reset(rs_orbiter_t *s) {\n    rs_x_reset();')
    replace(q,'if(mask)for(unsigned i=0;i<4;i++)o.x[i]=orb_view.x[i];','''if(mask){
                for(unsigned i=0;i<4;i++)o.x[i]=orb_view.x[i];
                if(rs_x_clock())rs_x_advance(s,c,base_samples,&o,(o.t1?1u:0u)|(o.t3?4u:0u));
            }''')
    replace(q,'for(unsigned i=0;i<4;i++){\n        marbles_event_t e=marbles_engine_next(&s->lane[i],c,base_samples);\n        o.x[i]=e.note;','''for(unsigned i=0;i<4;i++){
        if(rs_x_clock()&&(i==1||i==2))continue;
        marbles_event_t e=marbles_engine_next(&s->lane[i],c,base_samples);
        o.x[i]=i<3?rs_x_value(i,c,&e):e.note;''')
    s=q.read_text();i=s.index('static inline rs_orbiter_event_t rs_orbiter_tick');j=s.index('    return o;\n}',i)
    s=s[:j]+'''    if(rs_x_clock())rs_x_advance(s,c,base_samples,&o,(o.t1?1u:0u)|2u|(o.t3?4u:0u));
    else for(unsigned i=0;i<3;i++)rs_x_hold[i]=o.x[i];
'''+s[j:];q.write_text(s)
    s=q.read_text();i=s.index('static struct {uint8_t from[3],to[3];');j=s.index('\n}',s.index('static void rs_orb_slew_tick(',i))+3;s=s[:i]+SLEW+'\n'+s[j:];q.write_text(s)
    replace(q,'if(rs_orb_has_dest(i+3,target)){sum+=(int)o->x[i]-64;', 'if(rs_orb_has_dest(i+3,target)){sum+=(int)(rs_x_mode()&&i<3?orb_view.x[i]:o->x[i])-64;')
    replace(q,'if(n&&x&&level)return','if(n&&x&&level&&!rs_x_mode())return')
    replace(q,'if(o.t1)++orb_view.t1;if(o.t3)++orb_view.t3;','''if(o.t1)++orb_view.t1;if(o.t3)++orb_view.t3;
        if(rs_x_clock()&&!o.t2&&(o.t1||o.t3)){
            pitch_orbiter=rs_orb_routed_pitch(&o);slew_pitch=1;
        }''')
    replace(q,'rs_orb_control(OP_STEPS)<500&&(rs_orb_has_dest','rs_x_any_slew()&&(rs_orb_has_dest')
    replace(q,'if(p&&(o.t2||rs_orb_control(OP_STEPS)<500))','if(p&&(o.t2||(rs_x_clock()&&(o.t1||o.t3))||rs_x_any_slew()))')
    replace(a,'if(panel_is_orbiter(p))return 3;','if(panel_is_orbiter(p))return 4;')
    replace(a,'panel_bank==0?"T 1/3":panel_bank==1?"X 2/3":"STEPS 3/3"','panel_bank==0?"T 1/4":panel_bank==1?"X 2/4":panel_bank==2?"STEPS 3/4":"X SET 4/4"')
    replace(a,'rs_fit(0,2,70,panel_bank==2?"3 T MODE":"T MODE",RS_PANEL_JADE);','''if(panel_bank==3){
        const char* const modes[]={"IDENTICAL","BUMP","TILT"};
        rs_fit(0,2,95,"1 X CLOCK",RS_PANEL_JADE);
        rs_fit(96,2,144,rs_x_clock()?"T1 / T2 / T3":"COMMON T2",RS_PANEL_CHAMP);
        rs_fit(0,18,95,"2 X MODE",RS_PANEL_LILAC);rs_fit(96,18,144,modes[rs_x_mode()],RS_PANEL_CHAMP);
        cv_blit(0,206);le_prepare();return;
    }
    rs_fit(0,2,70,panel_bank==2?"3 T MODE":"T MODE",RS_PANEL_JADE);''')
    replace(a,'if(panel_bank==2){\n                    if(k==0){prm_set(O_STEPS', '''if(panel_bank==3){
                    if(k==0){int n=(int)rs_x_clock()+d;rs_x_set_clock(n>0);}
                    if(k==1){int n=(int)rs_x_mode()+d;rs_x_set_mode(n<0?0:n>2?2:n);}
                    shown_page=-1;touched=-1;
                }else if(panel_bank==2){
                    if(k==0){prm_set(O_STEPS''')
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "tmode"))',r'''    if (str_eq(cmd, "xconf")){rs_x_set_clock(atoi(a));rs_x_set_mode(atoi(b));}
    if (str_eq(cmd, "xshow")) printf("XSHOW %u %u %u %u %u\n",rs_x_clock(),rs_x_mode(),orb_view.x[0],orb_view.x[1],orb_view.x[2]);
    if (str_eq(cmd, "xspread")){rs_orb_set_control(OP_SPREAD,atoi(a));rs_orb_set_control(OP_BIAS,atoi(b));rs_orb_set_control(OP_STEPS,500);}
    if (str_eq(cmd, "xstore")) {
        rs_x_set_clock(1);rs_x_set_mode(2);rs_orb_set_tmode(4);rs_orb_set_scale(3);
        if(!project_save())abort();rs_x_set_clock(0);rs_x_set_mode(0);rs_orb_set_tmode(0);rs_orb_set_scale(0);
        if(!project_load_slot()||rs_x_clock()!=1||rs_x_mode()!=2||rs_orb_tmode()!=4||rs_orb_scale()!=3)abort();
        printf("X STORE PASS\n");
    }
    if (str_eq(cmd, "tmode"))''')

def main(root):
    prev=json.loads((root/'build/stage12g/t_modes.json').read_text())
    assert prev['app_sha256']=='1f76c4a166595bcb1c08be7d22c09ea6e2244999dae7e7c485263d2bab6df9cd'
    assert prev['coin_exact'] and prev['mode_save'] and len(prev['t_modes'])==6
    work=root/'build/stage12h';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',seq);apply(root);build_host();assert before==run('after',seq)[0]
    def xrows(name,prefix):
        _,s=run(name,['r2route']+prefix+tap('PLAY')+(['frames 8','xshow']*50))
        return [list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('XSHOW ')]
    a=xrows('independent',['xconf 1 0','tbias 0'])
    assert len({v[2] for v in a})>3 and len({v[3] for v in a})>3 and len({v[4] for v in a})==1,a
    b=xrows('common',['xconf 0 0','tbias 0'])
    assert len({v[4] for v in b})>3,b
    c=xrows('bump',['xconf 0 1','xspread 0 0'])
    assert c[-1][2:]==[127,0,127],c
    d=xrows('tilt',['xconf 0 2','xspread 0 0'])
    assert d[-1][2]==127 and d[-1][4]==0 and len({v[3] for v in d})>3,d
    _,s=run('ui',tap('SEQ')+['knob SELECT 3','frames 2','knob K1 1','knob K2 2','frames 3','xshow',f'screen {work/"x-config.ppm"}','xstore'])
    print(s);assert 'XSHOW 1 2 ' in s and 'X STORE PASS' in s
    from PIL import Image
    Image.open(work/'x-config.ppm').save(work/'x-config.png')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),legacy_exact=True,independent=True,diversity=True,x_save=True)
    (work/'x_modes.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
