#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12O: factory Y defaults permanently enabled; remove Y settings bank."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

def apply(root):
    d=root/'firmware/apps/locus';h,q,a,e=(d/n for n in ('locus.h','locus_seq.c','app.c','locus_engine.cc'))
    # Upstream Marbles settings.cc: spread/bias 128/256, steps 0,
    # bipolar range, documented X2/16. Keep the original project record layout.
    s=h.read_text();old_comment='''/* OP_BIAS high nibble stores Y divider index+1 (zero = legacy).
   OP_MOD was retired in Stage 11E and stores three 5-bit Y controls.
   Original 12 divider choices; full-depth direct routing unchanged. */''';assert s.count(old_comment)==1;s=s.replace(old_comment,'')
    i=s.index('static inline unsigned rs_y_index(void){');j=s.index('/* X1/2/3 always follow',i)
    assert 'rs_dv_mode' in s[:i] and 'rs_gate_percent' in s[:i] and 'rs_cv_norm' in s[:i]
    s=s[:i]+'''/* Y is always bipolar, smooth and independent of X controls. */
static inline unsigned rs_y_divider(void){return 16u;}
static inline unsigned rs_y_raw(unsigned i){return i<2?16u:0u;}
static inline unsigned rs_y_control(unsigned i){return i<2?500u:0u;}
static inline void rs_y_migrate(void){
    orb_param[OP_BIAS]=(int16_t)rs_orb_control(OP_BIAS);
    orb_param[OP_MOD]=0;
}
static inline int rs_cv_lane_norm(unsigned i,unsigned v){return i==3?(int)v-64:rs_cv_norm(v);}
static inline int rs_cv_lane_cents(unsigned i,unsigned v){
    if(i==3)return ((int)v-64)*6000/(v>64?63:64);
    return rs_cv_cents(v);
}
'''+s[j:];h.write_text(s)
    # Restore ignores retired controls; no Y quantisation or range override.
    replace(q,'uint8_t count,from,to,divider;} rs_y FW_POOL;','uint8_t count,from,to;} rs_y FW_POOL;')
    replace(q,'rs_y.count=0;rs_y.divider=0;rs_y.from=rs_y.to=60;','rs_y.count=0;rs_y.from=rs_y.to=60;')
    replace(q,'unsigned div=rs_y_divider(),steps=rs_y_control(2);\n    if(rs_y.divider!=div){rs_y.divider=div;rs_y.count=0;}','const unsigned div=16u;')
    replace(q,'rs_orb_dist(rs_y_control(0)*65535u/1000u,rs_y_control(1)*65535u/1000u,rs_y.rng>>16)','rs_orb_dist(32767u,32767u,rs_y.rng>>16)')
    replace(q,'(uint8_t)(rs_cv_range?value:rs_orb_cv_quant(value,rs_orb_scale(),rs_orb_steps_level(steps)))','(uint8_t)value')
    replace(q,'rs_y.duration=steps<500?(rs_orb_rate_interval(rs_orb_control(OP_RATE),bpm,0)/48u)*div*(500u-steps)/500u:0;','rs_y.duration=(rs_orb_rate_interval(rs_orb_control(OP_RATE),bpm,0)/48u)*div;')
    replace(q,'    if(rs_cv_range){\n        int total=0,count=0;','    if(rs_cv_range||rs_orb_has_dest(6,target)){\n        int total=0,count=0;')
    replace(q,'int c=rs_cv_cents(orb_view.x[i]);','int c=rs_cv_lane_cents(i,orb_view.x[i]);')
    replace(q,'rs_cv_norm(orb_view.x[i])*512','rs_cv_lane_norm(i,orb_view.x[i])*512')
    replace(e,'(int32_t)rs_cv_norm(orb_view.x[i])*51200','(int32_t)rs_cv_lane_norm(i,orb_view.x[i])*51200')
    replace(e,'sum+=rs_cv_norm(orb_view.x[i]);','sum+=rs_cv_lane_norm(i,orb_view.x[i]);')
    # X range affects X only. Keep the existing X/Y reset as distinct from range.
    replace(a,'"X/Y RANGE"','"X RANGE"')
    s=a.read_text();i=s.index('static void rs_y_page(void){');j=s.index('\n}',i)+2;s=s[:i]+s[j:];a.write_text(s)
    replace(a,'if(panel_is_orbiter(p))return 6;','if(panel_is_orbiter(p))return 5;')
    replace(a,'panel_bank==0?"T 1/6":panel_bank==1?"X 2/6":"STEPS 3/6"','panel_bank==0?"T 1/5":panel_bank==1?"X 2/5":"STEPS 3/5"')
    replace(a,'"DEJA 5/6"','"DEJA 4/5"');replace(a,'"GATE 6/6"','"GATE 5/5"')
    replace(a,'        if(panel_bank==3){rs_y_page();shown_page=page;return;}\n','')
    replace(a,'if(panel_bank==5){rs_gate_page();shown_page=page;return;}','if(panel_bank==4){rs_gate_page();shown_page=page;return;}')
    replace(a,'if(panel_bank==4){rs_dv_page();shown_page=page;return;}','if(panel_bank==3){rs_dv_page();shown_page=page;return;}')
    replace(a,'if(panel_bank==5){\n                    if(k==0)','if(panel_bank==4){\n                    if(k==0)')
    replace(a,'}else if(panel_bank==4){\n                    if(k<2)','}else if(panel_bank==3){\n                    if(k<2)')
    replace(a,'''                }else if(panel_bank==3){
                    if(k==0){int n=(int)rs_y_index()+d;rs_y_set_index(n<0?0:n>11?11:n);}
                    else{int n=(int)rs_y_raw(k-1)+d;rs_y_set_raw(k-1,n<0?0:n>31?31:n);}
                    shown_page=-1;touched=-1;
                }else if(panel_bank==2){''','''                }else if(panel_bank==2){''')
    host=root/'host/sim.c';s=host.read_text()
    i=s.index('    if (str_eq(cmd, "yset"))');j=s.index('    if (str_eq(cmd, "xshow"))',i);s=s[:i]+s[j:]
    i=s.index('    if (str_eq(cmd, "nstore"))');j=s.index('    if (str_eq(cmd, "gateset"))',i)
    s=s[:i]+r'''    if (str_eq(cmd, "ystorefixed")){
        bank_t old={0};old.magic=BANK_MAGIC;old.size=sizeof old;old.valid=3;
        for(unsigned i=0;i<2;i++){
            rs_orb_set_route(6,0,16);rs_orb_set_route(6,1,7);rs_orb_set_route(6,2,21);rs_orb_set_route(6,3,26);
            rs_orb_set_scale(2);rs_gate_width=31;rs_cv_range=1;le_mfx_set(1,26);
            orb_param[OP_BIAS]=(int16_t)(321u|((i?12u:1u)<<10));orb_param[OP_MOD]=32767;
            capture_core(&old.p[i].core);capture_extra(&old.p[i]);
        }
        if(fw_store_save(0,&old,sizeof old))abort();read_bank(0);
        if(bank.valid!=3)abort();
        for(unsigned i=0;i<2;i++){
            restore_project(&bank.p[i]);
            if(rs_y_divider()!=16||rs_y_raw(0)!=16||rs_y_raw(1)!=16||rs_y_raw(2)!=0||orb_param[OP_BIAS]!=321||orb_param[OP_MOD])abort();
            if(rs_orb_route(6,0)!=16||rs_orb_route(6,1)!=7||rs_orb_route(6,2)!=21||rs_orb_route(6,3)!=26||rs_orb_scale()!=2||rs_gate_width!=31||rs_cv_range!=1||le_mfx_get(1)!=26)abort();
        }
        for(unsigned range=0;range<4;range++){
            rs_cv_range=range;
            if(rs_cv_lane_cents(3,0)!=-6000||rs_cv_lane_cents(3,64)!=0||rs_cv_lane_cents(3,127)!=6000||rs_cv_lane_norm(3,0)!=-64||rs_cv_lane_norm(3,64)!=0||rs_cv_lane_norm(3,127)!=63)abort();
        }
        puts("FIXED Y STORE PASS");
    }
'''+s[j:];host.write_text(s)
    for token in ('rs_y_page','rs_y_set_index','rs_y_set_raw','Y RATE','Y 4/6','X/Y RANGE'):
        assert token not in a.read_text(),token
    assert 'rs_y_set_raw' not in h.read_text()

def main(root):
    prev=json.loads((root/'build/stage12n/fixed-x.json').read_text())
    assert prev['app_sha256']=='d297f8691ff8e88973e64cf059ce99de22cdca321fbc285054e555410c8bf2ed'
    work=root/'build/stage12o';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',seq)
    def rows(name,params):
        _,s=run(name,['r2route']+params+tap('PLAY')+(['frames 8','yshow']*100))
        return [list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('YSHOW ')]
    baseline=rows('baseline',['yset 0 4','yset 1 16','yset 2 16','yset 3 0','rangeset 3'])
    apply(root);build_host();assert before==run('after',seq)[0],'unpatched Y audio changed'
    a=rows('default',['rangeset 3']);b=rows('x-range-and-lock',['rangeset 1','dvset 1 2'])
    assert a==baseline,'factory Y stream changed from matching old settings'
    assert a==b,'Y depends on X range or X Deja Vu'
    assert all(r[:4]==[16,16,16,0] for r in a) and len({r[4] for r in a})>8,a
    # At least one pair changes on the same T2 count: genuinely smooth.
    assert any(u[5]==v[5] and u[4]!=v[4] for u,v in zip(a,a[1:])),a
    _,s=run('ui',tap('SEQ')+['knob SELECT 3','frames 2','nshow',f'screen {work/"deja-bank.ppm"}','knob SELECT 1','frames 2','nshow',f'screen {work/"gate-bank.ppm"}','knob SELECT 1','frames 2','nshow','ystorefixed'])
    print(s);ui=[list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('NSHOW ')]
    assert ui==[[5,3,1,0],[5,4,1,0],[5,0,1,0]],ui
    assert 'FIXED Y STORE PASS' in s
    from PIL import Image
    for n in ('deja-bank','gate-bank'):Image.open(work/(n+'.ppm')).save(work/(n+'.png'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'));flash=build.APP_SLOT-len(img)
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=flash,app_sha256=hashlib.sha256(img).hexdigest(),fixed_y=True,bipolar=True,smooth=True,x_independent=True,default_stream_exact=True,unpatched_audio_exact=True,five_banks=True,preset_migration=True)
    (work/'fixed-y.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
