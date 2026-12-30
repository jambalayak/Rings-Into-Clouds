#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12G: six t-generator modes, preserves default PCM and project layout."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

MODE_HEADER=r'''
/* Previously unused OP_DRUM bits: no change to existing route IDs or scale. */
static inline unsigned rs_orb_tmode(void){
    unsigned v=((unsigned)orb_param[OP_DRUM]>>9)&7u;
    return v<6?v:0;
}
static inline void rs_orb_set_tmode(unsigned v){
    orb_param[OP_DRUM]=(int16_t)(((unsigned)orb_param[OP_DRUM]&~(7u<<9))|((v<6?v:0)<<9));
}
'''
# The original factory rhythm and divider tables are MIT-licensed upstream
# Marbles t_generator.cc (Emilie Gillet, 2017); notice in the embedded PACK.
# Compact original integer scheduler uses the existing 1ms transport.
T_MODES=r'''
/* Separate transport state in DSP POOL. No main-RAM growth.
   Marbles t_generator.cc pattern data, MIT, copyright 2017 Emilie Gillet.
   See the MIT notice accompanying the Orbiter factory tables. */
typedef struct { uint8_t p1,q1,p3,q3,len; } rs_t_ratio_t;
static const rs_t_ratio_t rs_t_random[]={
 {1,1,1,1,1},{1,1,2,1,1},{1,2,1,1,2},{1,1,4,1,1},{1,2,2,1,2},
 {1,1,3,2,2},{1,4,4,1,4},{1,4,2,1,4},{1,2,3,2,2},{1,1,8,1,1},
 {1,1,3,1,1},{1,3,1,1,3},{1,1,5,4,4},{1,2,5,4,4},{1,1,6,1,1},
 {1,3,2,1,3},{1,1,16,1,1}};
static const rs_t_ratio_t rs_t_fixed[]={
 {8,1,1,8,8},{6,1,1,6,6},{4,1,1,4,4},{3,1,1,3,3},{2,1,1,2,2},
 {3,2,2,3,6},{4,3,3,4,12},{5,4,4,5,20},{1,1,1,1,1},{4,5,5,4,20},
 {3,4,4,3,12},{2,3,3,2,6},{1,2,2,1,2},{1,3,3,1,3},{1,4,4,1,4},
 {1,6,6,1,6},{1,8,8,1,8}};
static const uint8_t rs_t_drums[][8]={
 {1,0,0,0,2,0,0,0},{0,0,1,0,2,0,0,0},
 {1,0,1,0,2,0,0,0},{0,0,1,0,2,0,0,2},
 {1,0,1,0,2,0,1,0},{0,2,1,0,2,0,0,2},
 {1,0,0,0,2,0,1,0},{0,2,1,0,2,0,1,2},
 {1,0,0,1,2,0,0,0},{0,2,1,1,2,0,1,2},
 {1,0,0,1,2,0,1,0},{0,2,1,1,2,2,1,2},
 {1,0,0,1,2,0,1,2},{0,2,0,1,2,0,1,2},
 {1,0,1,1,2,0,1,2},{2,0,1,2,0,1,2,0},
 {1,2,1,1,2,0,1,2},{2,0,1,2,0,1,2,2}};
typedef struct {
 uint32_t due[2], spacing[2];
 uint8_t pending[2], phase[2], mode, left, drum_step, drum_index;
 rs_t_ratio_t ratio;
} rs_t_state_t;
static rs_t_state_t rs_t_state FW_POOL;
static void rs_t_reset(unsigned mode){
 rs_t_state_t* t=&rs_t_state;
 for(unsigned i=0;i<2;i++){t->due[i]=t->spacing[i]=0;t->pending[i]=t->phase[i]=0;}
 t->mode=mode;t->left=0;t->drum_step=0;t->drum_index=0;
}
static unsigned rs_t_subtick(uint32_t quantum){
 rs_t_state_t* t=&rs_t_state;unsigned mask=0;
 for(unsigned i=0;i<2;i++)if(t->pending[i]){
   uint32_t budget=quantum;
   while(t->pending[i]&&t->due[i]<=budget){
     budget-=t->due[i];--t->pending[i];mask|=1u<<i;t->due[i]=t->spacing[i];
   }
   if(t->pending[i])t->due[i]-=budget;
 }
 return mask;
}
static unsigned rs_t_master(unsigned mode,unsigned bias,uint32_t word,uint32_t interval,unsigned original){
 rs_t_state_t* t=&rs_t_state;
 if(mode==0)return original?1:2;
 unsigned u=rs_orb_scramble(word^0x9e3779b9u)>>16;
 unsigned v=rs_orb_scramble(word^0x7f4a7c15u)>>16;
 if(mode==3)return bias==0?1u:bias==65535u?2u:(u>=bias?1u:0u)|(v<bias?2u:0u);
 unsigned strength=bias>32768u?(bias-32768u)*2u:(32768u-bias)*2u;
 if(strength>65535u)strength=65535u;
 if(mode==5){
   unsigned none=49152u-strength/2u;
   unsigned threshold=none+((65536u-none)*(16384u+bias/2u)>>16);
   return u<none?0u:u<threshold?2u:1u;
 }
 if(mode==2){
   if(!t->drum_step){
     unsigned i=((u*strength)>>16)*18u>>16;
     if(bias<=32768u)i&=~1u;
     if(i>17)i=17;
     t->drum_index=(uint8_t)i;
   }
   unsigned mask=rs_t_drums[t->drum_index][t->drum_step];
   t->drum_step=(t->drum_step+1u)&7u;return mask;
 }
 // Ratios are selected for a complete rational cycle. A local ramp schedules
 // sub-pulses between t2 edges, including under MIDI clock quantisation.
 if(!t->left){
   unsigned i;
   if(mode==4){i=(bias*16u+32767u)/65535u;t->ratio=rs_t_fixed[i];}
   else{
     unsigned u2=(u*u)>>16,s2=(strength*strength)>>16;
     unsigned blend=u2+((s2*(u-u2))>>16);
     i=((blend*strength)>>16)*17u>>16;if(i>16)i=16;
     t->ratio=rs_t_random[i];
     if(bias<32768u){uint8_t p=t->ratio.p1,q=t->ratio.q1;t->ratio.p1=t->ratio.p3;t->ratio.q1=t->ratio.q3;t->ratio.p3=p;t->ratio.q3=q;}
   }
   t->left=t->ratio.len;t->phase[0]=t->phase[1]=0;
 }
 --t->left;unsigned mask=0;
 for(unsigned i=0;i<2;i++){
   unsigned p=i?t->ratio.p3:t->ratio.p1,q=i?t->ratio.q3:t->ratio.q1;
   unsigned first=(q-t->phase[i])%q, count=first<p?(p-1u-first)/q+1u:0;
   t->phase[i]=(t->phase[i]+p)%q;t->pending[i]=0;
   if(count&&first==0){mask|=1u<<i;--count;first+=q;}
   if(count){t->spacing[i]=interval*q/p;if(!t->spacing[i])t->spacing[i]=1;
     t->due[i]=interval*first/p;if(!t->due[i])t->due[i]=1;t->pending[i]=(uint8_t)count;}
 }
 return mask;
}
'''
UI=r'''
static const char* rs_t_mode_name(void){
    switch(rs_orb_tmode()){
    case 1:return "RANDOM RATIO";case 2:return "DRUMS";case 3:return "INDEPENDENT";
    case 4:return "CLOCK RATIO";case 5:return "THREE STATES";default:return "COIN TOSS";
    }
}
'''

def apply(root):
    d=root/'firmware/apps/locus';h,q,a=(d/n for n in ('locus.h','locus_seq.c','app.c'))
    replace(h,'static inline unsigned rs_orb_scale(void){',MODE_HEADER+'\nstatic inline unsigned rs_orb_scale(void){')
    replace(h,'((unsigned)orb_param[OP_DRUM]&63u)|((v+1u)<<6)','((unsigned)orb_param[OP_DRUM]&~(7u<<6))|((v+1u)<<6)')
    replace(a,'i==OP_DRUM?0x01fcu:0x3ffcu','i==OP_DRUM?0x0ffcu:0x3ffcu')
    replace(q,'uint8_t note,gate,pulse,step;','uint8_t note,gate,pulse,step;\n    uint32_t choice;')
    replace(q,'(uint8_t)gate,1u,e->step};','(uint8_t)gate,1u,e->step,word};')
    replace(q,'static inline void rs_orbiter_reset(rs_orbiter_t *s) {',T_MODES+'\nstatic inline void rs_orbiter_reset(rs_orbiter_t *s) {\n    rs_t_reset(rs_orb_tmode());')
    replace(q,'if(s->remaining>=quantum){s->remaining-=quantum;return o;}','''unsigned mode=rs_orb_tmode();
    if(rs_t_state.mode!=mode)rs_t_reset(mode);
    if(s->remaining>=quantum){
        s->remaining-=quantum;
        if(mode==1||mode==4){
            unsigned mask=rs_t_subtick(quantum);
            o.t1=mask&1u;o.t3=(mask>>1)&1u;
            if(mask)for(unsigned i=0;i<4;i++)o.x[i]=orb_view.x[i];
        }
        return o;
    }''')
    replace(q,'o.t1=e.gate;o.t3=!e.gate;','unsigned mask=rs_t_master(mode,c->value[MARBLES_RANDOM_T],e.choice,e.interval_samples,e.gate);o.t1=mask&1u;o.t3=(mask>>1)&1u;')
    replace(q,'++orb_view.t2;if(o.t1)++orb_view.t1;if(o.t3)++orb_view.t3;\n        }','++orb_view.t2;\n        }\n        if(o.t1)++orb_view.t1;if(o.t3)++orb_view.t3;')
    replace(a,'static void rs_orb_outputs(void){',UI+'\nstatic void rs_orb_outputs(void){')
    replace(a,'rs_fit(0,10,240,"SEQ: ROUTING",C_GRAY);','''rs_fit(0,2,70,panel_bank==2?"3 T MODE":"T MODE",RS_PANEL_JADE);
    rs_fit(72,2,166,rs_t_mode_name(),RS_PANEL_CHAMP);
    rs_fit(0,18,240,"SEQ: ROUTING",C_GRAY);''')
    replace(a,'if(k==1){int next=(int)rs_orb_scale()+d;', 'if(k==2){int n=(int)rs_orb_tmode()+d;rs_orb_set_tmode(n<0?0:n>5?5:n);shown_page=-1;touched=-1;}\n                    if(k==1){int next=(int)rs_orb_scale()+d;')
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "mfxset"))',r'''    if (str_eq(cmd, "tmode")) rs_orb_set_tmode(atoi(a));
    if (str_eq(cmd, "tcount")) printf("TCOUNT %u %u %u %u\n",rs_orb_tmode(),orb_view.t1,orb_view.t2,orb_view.t3);
    if (str_eq(cmd, "tbias")) rs_orb_set_control(OP_DENSITY,atoi(a));
    if (str_eq(cmd, "tmode_save")) {
        rs_orb_set_tmode(5);rs_orb_set_scale(3);if(!project_save())abort();
        rs_orb_set_tmode(0);rs_orb_set_scale(0);if(!project_load_slot())abort();
        if(rs_orb_tmode()!=5||rs_orb_scale()!=3)abort();printf("T MODE STORE PASS\n");
    }
    if (str_eq(cmd, "mfxset"))''')

def main(root):
    prev=json.loads((root/'build/stage12f/effects.json').read_text());assert prev['app_sha256']=='0693b47ffbd56bb29530cb10d63bf9a43b19236051f51a0ffd067f1279179869'
    work=root/'build/stage12g';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav')
        r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();baseline,_=run('before',seq);apply(root);build_host()
    assert baseline==run('coin',seq)[0],'default PCM drift'
    results=[]
    for m in range(6):
        _,out=run('mode'+str(m),['r2route',f'tmode {m}','tbias '+('0' if m in (1,4) else '500')]+tap('PLAY')+['frames 240','tcount'])
        print(out);row=[int(v) for v in next(x for x in out.splitlines() if x.startswith('TCOUNT ')).split()[1:]]
        assert row[0]==m and row[2]>0,row
        results.append(row)
    assert results[0][1]+results[0][3]==results[0][2],results
    assert results[4][1]>results[4][2] and results[4][3]<results[4][2],results
    assert results[5][1]+results[5][3]<results[5][2],results
    for bias in (0,1000):
        _,out=run('three-state-'+str(bias),['r2route','tmode 5','tbias '+str(bias)]+tap('PLAY')+['frames 960','tcount'])
        row=[int(v) for v in next(x for x in out.splitlines() if x.startswith('TCOUNT ')).split()[1:]]
        assert row[1]+row[3]<row[2] and (row[1]>row[3] if bias==0 else row[1]<row[3]),row
    _,out=run('panel',tap('SEQ')+['knob SELECT 2','frames 2','knob K3 1','frames 3','tcount',f'screen {work/"t-modes.ppm"}','tmode_save'])
    print(out);assert 'TCOUNT 1 ' in out and 'T MODE STORE PASS' in out
    from PIL import Image
    Image.open(work/'t-modes.ppm').save(work/'t-modes.png')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),coin_exact=True,t_modes=results,mode_save=True)
    (work/'t_modes.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
