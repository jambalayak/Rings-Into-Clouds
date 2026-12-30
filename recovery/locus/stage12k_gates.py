#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12J: independent T and X random-repeat controls, hard-lock, reseed."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

HEAD=r'''
/* V9 project extension, separate from the Stage 12F master FX fields.
   Width zero is 50%; range zero retains the legacy pitch mapping. */
extern volatile uint8_t rs_gate_width,rs_gate_random,rs_cv_range,rs_reset_request[2];
extern volatile uint8_t rs_gate_levels;
static inline unsigned rs_gate_percent(void){return rs_gate_width?rs_gate_width:50u;}
static inline int rs_cv_cents(unsigned v){
    switch(rs_cv_range){case 1:return (int)v*2400/127;case 2:return (int)v*6000/127;
    case 3:return ((int)v-64)*6000/64;default:return ((int)v-64)*1200/64;}
}
static inline int rs_cv_norm(unsigned v){
    switch(rs_cv_range){case 1:return (int)v*64*2/(127*5);case 2:return (int)v*64/127;
    default:return (int)v-64;}
}
'''
DSP=r'''
volatile uint8_t rs_gate_width FW_POOL,rs_gate_random FW_POOL,rs_cv_range FW_POOL;
volatile uint8_t rs_reset_request[2] FW_POOL,rs_gate_levels FW_POOL;
static uint8_t rs_reset_seen[2] FW_POOL;
static struct {uint32_t left[3],interval,rng;} rs_gates FW_POOL;
static void rs_gate_reset(void){
    for(unsigned i=0;i<3;i++)rs_gates.left[i]=0;
    rs_gates.interval=0;rs_gates.rng=0x316a1b19u;rs_gate_levels=0;
}
static void rs_loop_reset(rs_orbiter_t* s,const marbles_control_t* c){
    unsigned len=1u+(c->value[MARBLES_CLOCK_LENGTH]*15u+32767u)/65535u;
    if(rs_reset_seen[0]!=rs_reset_request[0]){
        rs_reset_seen[0]=rs_reset_request[0];s->lane[0].step=(uint8_t)(len-1u);
        s->lane[0].phase=0;s->remaining=0;rs_t_reset(rs_orb_tmode());
    }
    if(rs_reset_seen[1]!=rs_reset_request[1]){
        rs_reset_seen[1]=rs_reset_request[1];rs_x1.step=(uint8_t)(len-1u);
        for(unsigned i=1;i<3;i++)s->lane[i].step=(uint8_t)(len-1u);
        rs_y.count=0;
    }
}
/* Track actual high states, independently of the one-shot destinations. */
static uint32_t rs_gate_tick(const rs_orbiter_event_t* o,unsigned quantum){
    if(o->t2&&o->interval_samples)rs_gates.interval=o->interval_samples;
    unsigned levels=0;uint32_t env=0;
    for(unsigned i=0;i<3;i++){
        uint32_t left=rs_gates.left[i];left=left>quantum?left-quantum:0;
        unsigned edge=i==0?o->t1:i==1?o->t2:o->t3;
        if(edge){
            uint32_t period=rs_gates.interval;
            if(i!=1&&(rs_orb_tmode()==1||rs_orb_tmode()==4)){
                unsigned p=i==0?rs_t_state.ratio.p1:rs_t_state.ratio.p3;
                unsigned q=i==0?rs_t_state.ratio.q1:rs_t_state.ratio.q3;
                if(p&&q)period=period*q/p;
            }
            unsigned width=i==1?50:rs_gate_percent();
            if(i!=1&&rs_gate_random){
                rs_gates.rng=rs_orb_scramble(rs_gates.rng+0x9e3779b9u);
                int delta=(int)(rs_gates.rng>>24)-128;
                int w=(int)width+(delta*(int)rs_gate_random)/128;
                width=w<1?1:w>99?99:(unsigned)w;
            }
            left=width==50?(period>>1)+(period&1u):(period*width+50u)/100u;
            if(!left)left=1;
            if(rs_orb_has_dest(i,ORB_ENV)&&left>env)env=left;
        }
        rs_gates.left[i]=left;if(left)levels|=1u<<i;
    }
    rs_gate_levels=(uint8_t)levels;
    return env;
}
'''
PANEL=r'''
static void rs_gate_page(void){
    const int force=shown_page!=page;
    unsigned val[3]={rs_gate_percent(),rs_gate_random,rs_cv_range};
    int bpm=prm_get(S_BPM),trans=prm_get(S_TRANSPOSE);
    if(!force&&panel_values[0]==val[0]&&panel_values[1]==val[1]&&panel_values[2]==val[2]&&panel_values[4]==bpm&&panel_values[5]==trans)return;
    panel_values[4]=bpm;panel_values[5]=trans;
    for(unsigned i=0;i<3;i++)panel_values[i]=(int16_t)val[i];
    if(force)lcd_fill(0,0,240,240,C_BG);
    cv_begin(240,24,C_BG);cv_text(5,4,&FONT_S,"Orbiter",C_WHITE);rs_fit(145,4,90,"GATE 7/7",RS_PANEL_CHAMP);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();rs_orb_transport_corners();
    static const char* const ranges[]={"LEGACY","0-2 V","0-5 V","+/-5 V"};
    for(unsigned i=0;i<3;i++){
        const char* label=i==0?"GATE WIDTH":i==1?"GATE RANDOM":"X/Y RANGE";
        cv_begin(120,76,C_BG);rs_fit(0,2,120,label,C_HI);rs_knob_number(5,14,i+1,RS_PANEL_CHAMP);
        rs_dial(60,35,19,val[i],0,i==2?3:100,RS_PANEL_CHAMP,1);
        char b[12];fmt_int(b,val[i]);rs_fit(0,59,120,i==2?ranges[val[i]]:b,C_WHITE);
        cv_blit((i&1u)*120,50+(i>>1)*76);le_prepare();
    }
    cv_begin(120,76,C_BG);rs_knob_number(5,14,4,RS_PANEL_CHAMP);rs_fit(0,2,120,"RESET",C_HI);
    rs_fit(0,30,120,"LEFT: T",RS_PANEL_JADE);rs_fit(0,49,120,"RIGHT: X/Y",RS_PANEL_LILAC);cv_blit(120,126);le_prepare();
    cv_begin(240,34,C_BG);cv_rect(0,0,240,1,C_LINE);rs_fit(0,10,240,"SEQ: ROUTING",C_GRAY);cv_blit(0,206);le_prepare();
}
'''
def apply(root):
    d=root/'firmware/apps/locus';h,q,a,e=(d/n for n in ('locus.h','locus_seq.c','app.c','locus_engine.cc'))
    replace(h,'static inline unsigned rs_dv_mode(unsigned section){',HEAD+'\nstatic inline unsigned rs_dv_mode(unsigned section){')
    replace(q,'static inline void rs_orbiter_reset(rs_orbiter_t *s) {',DSP+'\nstatic inline void rs_orbiter_reset(rs_orbiter_t *s) {\n    rs_gate_reset();')
    replace(q,'rs_dv_reseed(s);','rs_dv_reseed(s);rs_loop_reset(s,c);')
    # The legacy ENV helper consumes an interval and holds it for half that
    # time. Pass twice the actual width; preserve the legacy exact rounding.
    replace(q,'rs_env_transport_tick(&env_transport,play,env_step_due,standard&LE_EV_STRUM,rs_orb_gate_count(&o,ORB_ENV)!=0,o.interval_samples,ext_mode?(pulse?1000u:0u):48u);','''unsigned gate_quantum=ext_mode?(pulse?1000u:0u):48u;
    uint32_t gate_env=0;
    if(play)gate_env=rs_gate_tick(&o,gate_quantum);else rs_gate_reset();
    rs_env_transport_tick(&env_transport,play,env_step_due,standard&LE_EV_STRUM,gate_env!=0,gate_env*2u,gate_quantum);''')
    replace(q,'static uint8_t rs_orb_routed_pitch_target(const rs_orbiter_event_t *o,unsigned target) {','''static uint8_t rs_orb_routed_pitch_target(const rs_orbiter_event_t *o,unsigned target) {
    if(rs_cv_range){
        int total=0,count=0;
        for(unsigned i=0;i<4;i++)if(rs_orb_has_dest(i+3,target)){
            unsigned level=rs_orb_steps_level(i==3?rs_y_control(2):rs_x_steps(i));
            int c=rs_cv_cents(orb_view.x[i]);
            total+=rs_orb_quantize_cents(c,rs_orb_scale(),level);++count;
        }
        int note=60+(count?rs_orb_round(total/count,100):0);
        return note<0?0:note>127?127:(uint8_t)note;
    }''')
    # New physical range values are quantized in the selected range at pitch
    # routing, rather than being quantized twice in the legacy octave domain.
    replace(q,'(uint8_t)rs_orb_cv_quant(o->x[i],scale,level)','(uint8_t)(rs_cv_range?o->x[i]:rs_orb_cv_quant(o->x[i],scale,level))')
    replace(q,'(uint8_t)rs_orb_cv_quant(value,rs_orb_scale(),rs_orb_steps_level(steps))','(uint8_t)(rs_cv_range?value:rs_orb_cv_quant(value,rs_orb_scale(),rs_orb_steps_level(steps)))')
    replace(e,'((int32_t)orb_view.x[i]-64)*51200','(int32_t)rs_cv_norm(orb_view.x[i])*51200')
    replace(e,'sum+=(int)orb_view.x[i]-64;','sum+=rs_cv_norm(orb_view.x[i]);')
    # V7/V8 had the same size. Keep master FX reserve bytes untouched.
    src=a.read_text();i=src.index('#define BANK_MAGIC 0x52535038u');j=src.index('} bank_t;',i)+len('} bank_t;')
    old=src[i:j];assert 'r2_standard,reserved[3]' in old
    oldtypes=old.replace('#define BANK_MAGIC 0x52535038u','#define BANK_MAGIC_V8 0x52535038u').replace('project_t','project_v8_t').replace('bank_t','bank_v8_t')
    new=old.replace('0x52535038u','0x52535039u').replace('uint8_t r2_standard,reserved[3];','uint8_t r2_standard,reserved[3];\n    uint8_t orb_gate[4];')
    a.write_text(src[:i]+oldtypes+'\n'+new+src[j:])
    replace(a,'p->r2_standard=0;p->reserved[0]=0;p->reserved[1]=p->reserved[2]=50;','p->r2_standard=0;p->reserved[0]=0;p->reserved[1]=p->reserved[2]=50;memset(p->orb_gate,0,sizeof p->orb_gate);')
    replace(a,'p->r2_standard=rs_r2_standard;for(unsigned i=0;i<3;i++)p->reserved[i]=(uint8_t)le_mfx_get(i);','p->r2_standard=rs_r2_standard;for(unsigned i=0;i<3;i++)p->reserved[i]=(uint8_t)le_mfx_get(i);p->orb_gate[0]=rs_gate_width;p->orb_gate[1]=rs_gate_random;p->orb_gate[2]=rs_cv_range;p->orb_gate[3]=0;')
    replace(a,'rs_r2_standard=p->r2_standard&3u;for(unsigned i=0;i<3;i++)le_mfx_set(i,p->reserved[i]);','rs_r2_standard=p->r2_standard&3u;for(unsigned i=0;i<3;i++)le_mfx_set(i,p->reserved[i]);rs_gate_width=p->orb_gate[0]<=99?p->orb_gate[0]:0;rs_gate_random=p->orb_gate[1]<=100?p->orb_gate[1]:0;rs_cv_range=p->orb_gate[2]<=3?p->orb_gate[2]:0;')
    replace(a,'(bank.magic==BANK_MAGIC||bank.magic==BANK_MAGIC_V7)&&bank.size==sizeof bank','bank.magic==BANK_MAGIC&&bank.size==sizeof bank')
    src=a.read_text();i=src.index('        if(bank.magic==BANK_MAGIC_V7){',src.index('static void read_bank'));j=src.index('            bank.magic=BANK_MAGIC;',i);j=src.index('}',j)+1;src=src[:i]+src[j:];a.write_text(src)
    replace(a,'    /* V3–V6 used the original two packed routes.', '''    /* V7/V8 two-slot bank; migrate backwards in place, preserving every
       route, R2 value and master effect. */
    if(len==(int)sizeof(bank_v8_t)&&(bank.magic==BANK_MAGIC_V8||bank.magic==BANK_MAGIC_V7)&&bank.size==sizeof(bank_v8_t)&&bank.active<2&&(bank.valid&~3u)==0){
        uint8_t* first=(uint8_t*)&bank.p[0];
        for(unsigned i=2;i>0;i--){
            uint8_t* src=first+(i-1)*sizeof(project_v8_t);
            uint8_t* dst=(uint8_t*)&bank.p[i-1];
            for(unsigned j=sizeof(project_v8_t);j>0;j--)dst[j-1]=src[j-1];
            memset(bank.p[i-1].orb_gate,0,sizeof bank.p[i-1].orb_gate);
            if(bank.magic==BANK_MAGIC_V7){
                bank.p[i-1].r2[LE_R2_FX]=0;
                bank.p[i-1].reserved[0]=0;bank.p[i-1].reserved[1]=bank.p[i-1].reserved[2]=50;
            }
            if(!valid_core(&bank.p[i-1].core)||!le_mod_valid(&bank.p[i-1].mod))bank.valid&=(uint8_t)~(1u<<(i-1));
        }
        bank.magic=BANK_MAGIC;bank.size=sizeof bank;return;
    }
    /* V3–V6 used the original two packed routes.''')
    replace(a,'if(panel_is_orbiter(p))return 6;','if(panel_is_orbiter(p))return 7;')
    replace(a,'panel_bank==0?"T 1/6":panel_bank==1?"X 2/6":panel_bank==2?"STEPS 3/6":"X SET 4/6"','panel_bank==0?"T 1/7":panel_bank==1?"X 2/7":panel_bank==2?"STEPS 3/7":"X SET 4/7"')
    replace(a,'"Y 5/6"','"Y 5/7"');replace(a,'"DEJA 6/6"','"DEJA 6/7"')
    replace(a,'static void draw_orbiter_panel(void)',PANEL+'\nstatic void draw_orbiter_panel(void)')
    replace(a,'if(panel_bank==5){rs_dv_page();shown_page=page;return;}','if(panel_bank==6){rs_gate_page();shown_page=page;return;}\n        if(panel_bank==5){rs_dv_page();shown_page=page;return;}')
    replace(a,'if(panel_bank==5){\n                    if(k<2)', '''if(panel_bank==6){
                    if(k==0){int n=(int)rs_gate_percent()+d;rs_gate_width=(uint8_t)(n<1?1:n>99?99:n);}
                    else if(k==1){int n=(int)rs_gate_random+d;rs_gate_random=(uint8_t)(n<0?0:n>100?100:n);}
                    else if(k==2){int n=(int)rs_cv_range+d;rs_cv_range=(uint8_t)(n<0?0:n>3?3:n);}
                    else ++rs_reset_request[d>0];
                    shown_page=-1;touched=-1;
                }else if(panel_bank==5){
                    if(k<2)''')
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "dvset"))',r'''    if (str_eq(cmd, "gateset")){rs_gate_width=atoi(a);rs_gate_random=atoi(b);}
    if (str_eq(cmd, "rangeset"))rs_cv_range=atoi(a);
    if (str_eq(cmd, "rangetest")){
        unsigned save=rs_cv_range;
        rs_cv_range=1;if(rs_cv_cents(0)!=0||rs_cv_cents(127)!=2400)abort();
        rs_cv_range=2;if(rs_cv_cents(0)!=0||rs_cv_cents(127)!=6000)abort();
        rs_cv_range=3;if(rs_cv_cents(0)!=-6000||rs_cv_cents(64)!=0||rs_cv_cents(127)<5900)abort();
        rs_cv_range=save;printf("RANGE PASS\n");
    }
    if (str_eq(cmd, "gateshow"))printf("GATESHOW %u %u %u %u %u %u %u\n",rs_gate_percent(),rs_gate_random,rs_cv_range,rs_gate_levels,orb_view.t1,orb_view.t2,orb_view.t3);
    if (str_eq(cmd, "resetloop"))++rs_reset_request[atoi(a)&1];
    if (str_eq(cmd, "gatestore")){
        le_mfx_set(0,3);le_mfx_set(1,26);le_mfx_set(2,71);
        rs_gate_width=20;rs_gate_random=17;rs_cv_range=3;
        if(!project_save())abort();rs_gate_width=rs_gate_random=rs_cv_range=0;
        if(!project_load_slot()||rs_gate_width!=20||rs_gate_random!=17||rs_cv_range!=3||le_mfx_get(0)!=3||le_mfx_get(1)!=26||le_mfx_get(2)!=71)abort();
        printf("GATE STORE PASS\n");
    }
    if (str_eq(cmd, "dvset"))''')

def main(root):
    prev=json.loads((root/'build/stage12j/deja.json').read_text())
    assert prev['app_sha256']=='dac31b572c0b35688751668518fd419b7a369f7c15b37a9d9fd29ece7aede39d'
    assert prev['legacy_exact'] and prev['t_lock'] and prev['x_lock'] and prev['dv_save']
    work=root/'build/stage12k';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',seq);apply(root);build_host();assert before==run('after',seq)[0],'legacy audio drift'
    def rows(name,setting):
        _,s=run(name,['r2route','tbias 0',setting]+tap('PLAY')+(['frames 1','gateshow']*220))
        return [list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('GATESHOW ')]
    narrow=rows('narrow','gateset 10 0');wide=rows('wide','gateset 90 0')
    assert sum(bool(r[3]&1) for r in wide)>2*sum(bool(r[3]&1) for r in narrow)>0,(narrow,wide)
    assert [r[4:] for r in narrow]==[r[4:] for r in wide],'gate width changed edge timing'
    assert [r[3]&2 for r in narrow]==[r[3]&2 for r in wide],'T2 width changed'
    assert run('range',['r2route','rangeset 2']+tap('PLAY')+['frames 160'])[0]!=before,'voltage range did not affect routed pitch'
    _,s=run('ui',tap('SEQ')+['knob SELECT 6','frames 2','knob K1 -5','knob K2 3','knob K3 2','frames 3','gateshow',f'screen {work/"gate-bank.ppm"}','gatestore','rangetest'])
    print(s);assert 'GATESHOW 45 3 2 ' in s and 'GATE STORE PASS' in s and 'RANGE PASS' in s
    from PIL import Image
    Image.open(work/'gate-bank.ppm').save(work/'gate-bank.png')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),legacy_exact=True,gate_width=True,t2_unchanged=True,gate_save=True,range_audio=True)
    (work/'gates.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
