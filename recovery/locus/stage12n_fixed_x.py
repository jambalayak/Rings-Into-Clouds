#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12N: permanent independent X timing and uniform X control response."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

def apply(root):
    d=root/'firmware/apps/locus';h,q,a=(d/n for n in ('locus.h','locus_seq.c','app.c'))
    # Compile-time fixed modes. Remove setters and all variable shaping.
    s=h.read_text();i=s.index('static inline unsigned rs_x_clock(void){');j=s.index('static inline unsigned rs_x_steps(',i)
    s=s[:i]+'''/* X1/2/3 always follow T1/2/3; all X outputs share knob settings. */
static inline unsigned rs_x_clock(void){return 1u;}
static inline unsigned rs_x_mode(void){return 0u;}
static inline unsigned rs_x_shape(unsigned i,unsigned v,unsigned max){(void)i;(void)max;return v;}
'''+s[j:];h.write_text(s)
    # Remove the optional X-clock patch destinations, without renumbering other IDs.
    replace(h,'dest<=(output<3?21u:27u)','dest<=(output<3?18u:27u)')
    s=q.read_text();i=s.index('static unsigned rs_x_self_clock(void){');j=s.index('static unsigned rs_self_value(',i)
    s=s[:i]+'''static unsigned rs_x_edge_mask(const rs_orbiter_event_t* o){
    return (o->t1?1u:0u)|(o->t2?2u:0u)|(o->t3?4u:0u);
}
'''+s[j:]
    s=s.replace('(rs_x_clock()||rs_x_self_clock())','(rs_x_clock())').replace('&&!rs_x_self_clock()','')
    q.write_text(s)
    replace(a,'{1,2,16,3,7,8,10,11,12,9,14,13,6,4,5,17,18,19,20,21}','{1,2,16,3,7,8,10,11,12,9,14,13,6,4,5,17,18}')
    replace(a,'count=output<3?20:27','count=output<3?17:27')
    replace(a,'"D BEL","OFF","R2 STR","O TRS","O XRS","O X1","O X2","O X3"}','"D BEL","OFF","R2 STR","O TRS","O XRS"}')
    replace(a,'"BELL","OFF","R2 STRUM","ORB T RESET","ORB X RESET","ORB X1 CLOCK","ORB X2 CLOCK","ORB X3 CLOCK"}','"BELL","OFF","R2 STRUM","ORB T RESET","ORB X RESET"}')
    # Restore clears deprecated clock/mode bits and invalidates legacy clock routes.
    replace(a,'i==OP_DRUM?0x7ffcu:0x3ffcu','i==OP_DRUM?0x0ffcu:0x3ffcu')
    replace(a,'if(rs_orb_valid_route(i,p->extra[i][row]))rs_orb_set_route(i,row,p->extra[i][row]);','''if(i<3&&p->extra[i][row]>=19&&p->extra[i][row]<=21)rs_orb_set_route(i,row,ORB_OFF);
        else if(rs_orb_valid_route(i,p->extra[i][row]))rs_orb_set_route(i,row,p->extra[i][row]);''')
    # Remove X SET and reindex subsequent banks (routing remains a separate page).
    replace(a,'if(panel_is_orbiter(p))return 7;','if(panel_is_orbiter(p))return 6;')
    replace(a,'panel_bank==0?"T 1/7":panel_bank==1?"X 2/7":panel_bank==2?"STEPS 3/7":"X SET 4/7"','panel_bank==0?"T 1/6":panel_bank==1?"X 2/6":"STEPS 3/6"')
    for old,new in [('Y 5/7','Y 4/6'),('DEJA 6/7','DEJA 5/6'),('GATE 7/7','GATE 6/6')]:replace(a,'"'+old+'"','"'+new+'"')
    s=a.read_text();i=s.index('if(panel_bank==3){\n        const char* const modes[]={"IDENTICAL","BUMP","TILT"};');j=s.index('    rs_fit(0,2,70,panel_bank==2?',i);s=s[:i]+s[j:];a.write_text(s)
    replace(a,'if(panel_bank==6){rs_gate_page();shown_page=page;return;}','if(panel_bank==5){rs_gate_page();shown_page=page;return;}')
    replace(a,'if(panel_bank==5){rs_dv_page();shown_page=page;return;}','if(panel_bank==4){rs_dv_page();shown_page=page;return;}')
    replace(a,'if(panel_bank==4){rs_y_page();shown_page=page;return;}','if(panel_bank==3){rs_y_page();shown_page=page;return;}')
    replace(a,'if(panel_bank==6){\n                    if(k==0)','if(panel_bank==5){\n                    if(k==0)')
    replace(a,'}else if(panel_bank==5){\n                    if(k<2)','}else if(panel_bank==4){\n                    if(k<2)')
    replace(a,'}else if(panel_bank==4){\n                    if(k==0){int n=(int)rs_y_index()+d;','}else if(panel_bank==3){\n                    if(k==0){int n=(int)rs_y_index()+d;')
    replace(a,'''                }else if(panel_bank==3){
                    if(k==0){int n=(int)rs_x_clock()+d;rs_x_set_clock(n>0);}
                    if(k==1){int n=(int)rs_x_mode()+d;rs_x_set_mode(n<0?0:n>2?2:n);}
                    shown_page=-1;touched=-1;
                }else if(panel_bank==2){''','''                }else if(panel_bank==2){''')
    host=root/'host/sim.c';s=host.read_text()
    i=s.index('    if (str_eq(cmd, "xconf"))');j=s.index('\n',i);s=s[:i]+s[j+1:]
    i=s.index('    if (str_eq(cmd, "xstore"))');j=s.index('    if (str_eq(cmd, "tmode"))',i);s=s[:i]+s[j:]
    i=s.index('    if (str_eq(cmd, "selfroute"))');j=s.index('    if (str_eq(cmd, "gateset"))',i)
    s=s[:i]+r'''    if (str_eq(cmd, "nshow"))printf("NSHOW %u %u %u %u\n",panel_bank_count(page),panel_bank,rs_x_clock(),rs_x_mode());
    if (str_eq(cmd, "nstore")){
        bank_t old={0};old.magic=BANK_MAGIC;old.size=sizeof old;old.valid=3;
        for(unsigned i=0;i<2;i++){
            rs_orb_set_route(0,0,2);rs_orb_set_route(0,3,17);
            rs_orb_set_route(1,1,18);rs_orb_set_route(3,2,26);
            rs_orb_set_scale(2);rs_gate_width=31;le_mfx_set(1,26);
            orb_param[OP_DRUM]=(int16_t)(((unsigned)orb_param[OP_DRUM]&0xfffu)|(i?0x5000u:0x2000u));
            capture_core(&old.p[i].core);capture_extra(&old.p[i]);
            old.p[i].extra[0][0]=19;old.p[i].extra[1][2]=20;old.p[i].extra[2][3]=21;
        }
        if(fw_store_save(0,&old,sizeof old))abort();read_bank(0);
        if(bank.valid!=3)abort();
        for(unsigned i=0;i<2;i++){
            restore_project(&bank.p[i]);
            if(rs_x_clock()!=1||rs_x_mode()!=0||((unsigned)orb_param[OP_DRUM]&0x7000u))abort();
            if(rs_orb_route(0,0)!=ORB_OFF||rs_orb_route(1,2)!=ORB_OFF||rs_orb_route(2,3)!=ORB_OFF)abort();
            if(rs_orb_route(0,3)!=17||rs_orb_route(1,1)!=18||rs_orb_route(3,2)!=26||rs_orb_scale()!=2||rs_gate_width!=31||le_mfx_get(1)!=26)abort();
        }
        for(unsigned i=0;i<3;i++)for(unsigned d=19;d<=21;d++)if(rs_orb_valid_route(i,d))abort();
        puts("FIXED X STORE PASS");
    }
'''+s[j:];host.write_text(s)
    for token in ('X SET','COMMON T2','BUMP','TILT','rs_x_set_clock','rs_x_set_mode','ORB X1 CLOCK','ORB X2 CLOCK','ORB X3 CLOCK'):
        assert token not in a.read_text(),token
    assert 'rs_x_self_clock' not in q.read_text()

def main(root):
    prev=json.loads((root/'build/stage12m/removal.json').read_text())
    assert prev['app_sha256']=='07775a24e8254dd8fa589f09385ae560891f62e36d748f1c9173fca4ab37a62d'
    work=root/'build/stage12n';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',['xconf 1 0']+seq)
    apply(root);build_host();assert before==run('after',seq)[0],'independent uniform audio drift'
    for bias,held,active in [(0,4,2),(1000,2,4)]:
        _,s=run('bias'+str(bias),['r2route',f'tbias {bias}']+tap('PLAY')+(['frames 8','xshow']*50))
        rows=[list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('XSHOW ')]
        assert all(r[:2]==[1,0] for r in rows),rows
        assert len({r[held] for r in rows})==1 and len({r[active] for r in rows})>3 and len({r[3] for r in rows})>3,rows
        assert any(r[active]!=r[3] for r in rows),rows
    _,s=run('ui',tap('SEQ')+['knob SELECT 3','frames 2','nshow',f'screen {work/"y-bank.ppm"}','knob SELECT 2','frames 2','nshow',f'screen {work/"gate-bank.ppm"}','knob SELECT 1','frames 2','nshow','nstore'])
    print(s);rows=[list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('NSHOW ')]
    assert rows==[[6,3,1,0],[6,5,1,0],[6,0,1,0]],rows
    assert 'FIXED X STORE PASS' in s
    from PIL import Image
    for n in ('y-bank','gate-bank'):Image.open(work/(n+'.ppm')).save(work/(n+'.png'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'));flash=build.APP_SLOT-len(img)
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=flash,app_sha256=hashlib.sha256(img).hexdigest(),fixed_clock=True,uniform=True,independent_exact=True,six_banks=True,legacy_migration=True)
    (work/'fixed-x.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
