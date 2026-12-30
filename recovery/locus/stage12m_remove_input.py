#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12M: remove note sampling and scale learning; preserve self patches and V10 layout."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace
import stage12l_learning as prior

def apply(root):
    d=root/'firmware/apps/locus';h,q,a=(d/n for n in ('locus.h','locus_seq.c','app.c'))
    replace(h,prior.HEAD+'\nstatic inline unsigned rs_dv_mode(unsigned section){','static inline unsigned rs_dv_mode(unsigned section){')
    replace(a,prior.PANEL+'\nstatic void draw_orbiter_panel(void)','static void draw_orbiter_panel(void)')
    replace(h,'if(!level)return cents;\n    if(scale>=6){\n        int octave=cents/1200,f=cents%1200;if(f<0){f+=1200;--octave;}\n        unsigned mask=rs_custom_mask(scale-6,level);int best=0,dist=3000;\n        for(int o=-1;o<=1;o++)for(unsigned i=0;i<12;i++)if(mask&(1u<<i)){\n            int v=o*1200+(int)i*100,d=v-f;if(d<0)d=-d;\n            if(d<dist){dist=d;best=v;}\n        }\n        return octave*1200+best;\n    }','if(!level)return cents;')
    replace(h,'static inline unsigned rs_orb_scale_mask(unsigned scale,unsigned level){\n    if(scale>=6)return rs_custom_mask(scale-6,level);','static inline unsigned rs_orb_scale_mask(unsigned scale,unsigned level){')
    replace(h,'if(v>=6){rs_custom_selected=(uint8_t)(v>11?6:v-5);return;}\n    rs_custom_selected=0;','if(v>=6)v=5;')
    replace(h,'static inline unsigned rs_orb_scale(void){\n    if(rs_custom_selected>=1&&rs_custom_selected<=6)return 5+rs_custom_selected;','static inline unsigned rs_orb_scale(void){')
    replace(q,'if(rs_sample_mode&&(i==0||rs_sample_mode==2))return rs_external_cv(e->sampled_note);\n    if(!rs_x_mode())return e->note;','if(!rs_x_mode())return e->note;')
    replace(q,'(uint8_t)gate,1u,e->step,word,e->samples[(e->head+16u-len+e->step)&15u]};','(uint8_t)gate,1u,e->step,word};')
    replace(q,'e->memory[e->head]=marbles_random(e);e->samples[e->head]=rs_sample_note;','e->memory[e->head]=marbles_random(e);')
    replace(q,'for(unsigned i=0;i<16;i++){e->memory[i]=marbles_random(e);e->samples[i]=rs_sample_note;}','for(unsigned i=0;i<16;i++)e->memory[i]=marbles_random(e);')
    replace(q,'uint32_t choice;\n    uint8_t sampled_note;','uint32_t choice;')
    replace(q,'uint32_t rng, memory[MARBLES_SEQUENCE_MAX];\n    uint8_t samples[MARBLES_SEQUENCE_MAX];','uint32_t rng, memory[MARBLES_SEQUENCE_MAX];')
    replace(q,'void ls_init(void){\n    rs_sample_note=60;','void ls_init(void){')
    replace(a,'        onset|=rs_midi_keys_event(&midi_keys,m.cable,m.status,m.d1,m.d2);\n        if(type==0x90u&&m.d2)rs_input_note(m.d1);','        onset|=rs_midi_keys_event(&midi_keys,m.cable,m.status,m.d1,m.d2);')
    replace(a,'    const unsigned midi_onset=midi_in();\n    if(page==P_CHANCE||page==P_ORB_MOD)for(unsigned k=0;k<FW_KEYS;k++)if(in->keys_pressed&FW_BIT(k)){int n=(int)FW_KEY_BASE_NOTE+(int)k+12*key_oct;rs_input_note(n<0?0:n>127?127:n);}','    const unsigned midi_onset=midi_in();')
    replace(a,'    if(page!=P_CHANCE&&page!=P_ORB_MOD)rs_input_note(n<0?0:n>127?127:n);\n    if(page==P_RES2){le_r2_event(n<0?0:n>127?127:n,1);return;}','    if(page==P_RES2){le_r2_event(n<0?0:n>127?127:n,1);return;}')
    replace(a,'if(panel_bank==7){\n                    if(k==0){int n=(int)rs_sample_mode+d;rs_sample_mode=(uint8_t)(n<0?0:n>2?2:n);}\n                    else if(k==1){int n=(int)rs_learn_slot+d;rs_learn_slot=(uint8_t)(n<0?0:n>5?5:n);rs_orb_set_scale(rs_learn_slot+6);}\n                    else if(k==2){rs_learn_active=d>0;if(rs_learn_active)rs_orb_set_scale(rs_learn_slot+6);}\n                    else for(unsigned i=0;i<12;i++)rs_custom_weight[rs_learn_slot][i]=0;\n                    shown_page=-1;touched=-1;\n                }else if(panel_bank==6){\n                    if(k==0)','if(panel_bank==6){\n                    if(k==0)')
    replace(a,'if(panel_bank==7){rs_learn_page();shown_page=page;return;}\n        if(panel_bank==6){rs_gate_page();shown_page=page;return;}','if(panel_bank==6){rs_gate_page();shown_page=page;return;}')
    replace(a,'panel_bank==0?"T 1/8":panel_bank==1?"X 2/8":panel_bank==2?"STEPS 3/8":"X SET 4/8"','panel_bank==0?"T 1/7":panel_bank==1?"X 2/7":panel_bank==2?"STEPS 3/7":"X SET 4/7"')
    replace(a,'if(panel_is_orbiter(p))return 8;','if(panel_is_orbiter(p))return 7;')
    replace(a,'rs_orb_set_scale(next<0?0:next>11?11:next)','rs_orb_set_scale(next<0?0:next>5?5:next)')
    replace(a,'"GAMELAN PELOG","RAAG BHAIRAV","RAAG SHREE","USER 1","USER 2","USER 3","USER 4","USER 5","USER 6"}','"GAMELAN PELOG","RAAG BHAIRAV","RAAG SHREE"}')
    for name in ('Y 5','DEJA 6','GATE 7'):replace(a,'"'+name+'/8"','"'+name+'/7"')
    for line in ('volatile uint8_t rs_custom_weight[6][12] FW_POOL;','volatile uint8_t rs_custom_selected FW_POOL,rs_sample_mode FW_POOL;','volatile uint8_t rs_learn_slot FW_POOL,rs_learn_active FW_POOL,rs_sample_note FW_POOL;'):
        replace(q,line+'\n','')
    # Preserve V10 record size so old snapshots still load; never restore or save learning state.
    replace(a,'p->orb_gate[3]=0;\n    for(unsigned i=0;i<6;i++)for(unsigned n=0;n<12;n++)p->orb_learning[i*12+n]=rs_custom_weight[i][n];\n    p->orb_learning[72]=rs_custom_selected;p->orb_learning[73]=rs_sample_mode;p->orb_learning[74]=rs_learn_slot;p->orb_learning[75]=0;','p->orb_gate[3]=0;memset(p->orb_learning,0,sizeof p->orb_learning);')
    replace(a,'rs_cv_range=p->orb_gate[2]<=3?p->orb_gate[2]:0;\n    for(unsigned i=0;i<6;i++)for(unsigned n=0;n<12;n++)rs_custom_weight[i][n]=p->orb_learning[i*12+n];\n    rs_custom_selected=p->orb_learning[72]<=6?p->orb_learning[72]:0;\n    rs_sample_mode=p->orb_learning[73]<=2?p->orb_learning[73]:0;\n    rs_learn_slot=p->orb_learning[74]<=5?p->orb_learning[74]:0;rs_learn_active=0;rs_sample_note=60;','rs_cv_range=p->orb_gate[2]<=3?p->orb_gate[2]:0;\n    if(p->orb_learning[72])rs_orb_set_scale(0);')
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "learnset")){rs_learn_slot=atoi(a);rs_learn_active=atoi(b);rs_orb_set_scale(6+rs_learn_slot);}\n    if (str_eq(cmd, "learnnote"))rs_input_note(atoi(a));\n    if (str_eq(cmd, "learnshow"))printf("LEARN %u %u %u %u %u %u\\n",rs_sample_mode,rs_learn_slot,rs_learn_active,rs_orb_scale(),rs_orb_scale_mask(rs_orb_scale(),2),orb_view.x[0]);\n    if (str_eq(cmd, "sampleset"))rs_sample_mode=atoi(a);\n    if (str_eq(cmd, "selfcv"))rs_orb_set_route(6,3,26);\n    if (str_eq(cmd, "selfroute")){rs_orb_set_route(0,0,19);rs_orb_set_route(3,1,26);}\n    if (str_eq(cmd, "learnlegacy")){\n        project_t temp={0};bank_v9_t v9={0};bank_v8_t v8={0};\n        v9.magic=BANK_MAGIC_V9;v9.size=sizeof v9;v9.valid=3;\n        v8.magic=BANK_MAGIC_V8;v8.size=sizeof v8;v8.valid=3;\n        for(unsigned i=0;i<2;i++){\n            rs_gate_width=20+i;rs_gate_random=17;rs_cv_range=3;\n            le_mfx_set(0,3);le_mfx_set(1,26);le_mfx_set(2,71);\n            rs_orb_set_route(0,3,16);rs_orb_set_route(3,2,21);\n            capture_core(&temp.core);capture_extra(&temp);\n            memcpy(&v9.p[i],&temp,sizeof v9.p[i]);memcpy(&v8.p[i],&temp,sizeof v8.p[i]);\n        }\n        if(fw_store_save(0,&v9,sizeof v9))abort();read_bank(0);\n        if(bank.magic!=BANK_MAGIC||bank.valid!=3)abort();\n        for(unsigned i=0;i<2;i++){\n            restore_project(&bank.p[i]);\n            if(rs_gate_width!=20+i||rs_gate_random!=17||rs_cv_range!=3||rs_sample_mode||rs_custom_selected||rs_orb_route(0,3)!=16||rs_orb_route(3,2)!=21||le_mfx_get(1)!=26)abort();\n        }\n        if(fw_store_save(0,&v8,sizeof v8))abort();read_bank(0);\n        if(bank.magic!=BANK_MAGIC||bank.valid!=3)abort();\n        for(unsigned i=0;i<2;i++){\n            restore_project(&bank.p[i]);\n            if(rs_gate_width||rs_gate_random||rs_cv_range||rs_sample_mode||rs_custom_selected||rs_orb_route(0,3)!=16||rs_orb_route(3,2)!=21||le_mfx_get(1)!=26)abort();\n        }\n        printf("LEARN LEGACY PASS\\n");\n    }\n    if (str_eq(cmd, "learnstore")){\n        rs_sample_mode=2;rs_learn_slot=3;rs_learn_active=1;rs_orb_set_scale(9);\n        rs_input_note(62);rs_input_note(65);rs_input_note(69);\n        rs_orb_set_route(0,3,19);rs_orb_set_route(3,2,26);\n        if(!project_save())abort();\n        rs_sample_mode=0;rs_custom_selected=0;rs_custom_weight[3][2]=0;rs_orb_set_route(0,3,1);rs_orb_set_route(3,2,1);\n        if(!project_load_slot()||rs_sample_mode!=2||rs_learn_active||rs_orb_scale()!=9||rs_custom_weight[3][2]!=1||rs_orb_route(0,3)!=19||rs_orb_route(3,2)!=26)abort();\n        if(rs_orb_scale_mask(9,2)!=((1u<<2)|(1u<<5)|(1u<<9)))abort();\n        if(rs_orb_quantize_cents(0,9,2)!=200||rs_orb_quantize_cents(1180,9,2)!=1400)abort();\n        printf("LEARN STORE PASS\\n");\n    }\n    if (str_eq(cmd, "gateset"))','    if (str_eq(cmd, "selfcv"))rs_orb_set_route(6,3,26);\n    if (str_eq(cmd, "selfroute")){rs_orb_set_route(0,0,19);rs_orb_set_route(3,1,26);}\n    if (str_eq(cmd, "mshow"))printf("MSHOW %u %u %u %u\\n",panel_bank_count(page),panel_bank,rs_orb_scale(),orb_view.x[0]);\n    if (str_eq(cmd, "mstore")){\n        bank_t old={0};old.magic=BANK_MAGIC;old.size=sizeof old;old.valid=3;\n        for(unsigned i=0;i<2;i++){\n            rs_orb_set_scale(2);rs_gate_width=20+i;rs_cv_range=3;\n            le_mfx_set(1,26);rs_orb_set_route(0,3,19);rs_orb_set_route(3,2,26);\n            capture_core(&old.p[i].core);capture_extra(&old.p[i]);\n            old.p[i].orb_learning[72]=i?3:0;old.p[i].orb_learning[73]=2;old.p[i].orb_learning[0]=12;\n        }\n        if(fw_store_save(0,&old,sizeof old))abort();read_bank(0);\n        if(bank.magic!=BANK_MAGIC||bank.valid!=3)abort();\n        for(unsigned i=0;i<2;i++){\n            restore_project(&bank.p[i]);\n            if(rs_orb_scale()!=(i?0:2)||rs_gate_width!=20+i||rs_cv_range!=3||rs_orb_route(0,3)!=19||rs_orb_route(3,2)!=26||le_mfx_get(1)!=26)abort();\n        }\n        project_t temp={0};memset(temp.orb_learning,255,sizeof temp.orb_learning);capture_extra(&temp);\n        for(unsigned i=0;i<sizeof temp.orb_learning;i++)if(temp.orb_learning[i])abort();\n        rs_orb_set_scale(99);if(rs_orb_scale()!=5)abort();\n        puts("INPUT REMOVAL STORE PASS");\n    }\n    if (str_eq(cmd, "gateset"))')
    for path in (h,q,a):
        for token in ('rs_sample_mode','rs_custom_weight','rs_learn_active','rs_input_note','rs_learn_page','INPUT 8/8','USER 1'):
            assert token not in path.read_text(),(path,token)

def main(root):
    prev=json.loads((root/'build/stage12l/learning.json').read_text())
    assert prev['app_sha256']=='4d77269135a6713d4f42d869b3bf770ee72522525ab8149a4f7d276ef6ee8622'
    work=root/'build/stage12m';work.mkdir(parents=True,exist_ok=True)
    script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    cv=['r2route','yset 0 11','yset 1 0','yset 2 31','yset 3 16','selfcv']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',seq);before_cv,_=run('before-cv',cv)
    apply(root);build_host();assert before==run('after',seq)[0],'factory audio drift'
    assert before_cv==run('after-cv',cv)[0],'self-patched audio drift'
    _,s=run('self',['r2route','selfroute','tbias 1000']+tap('PLAY')+['frames 80','mshow'])
    assert [int(l.split()[-1]) for l in s.splitlines() if l.startswith('MSHOW ')][-1]==60,s
    _,s=run('ui',tap('SEQ')+['knob SELECT 6','frames 2','mshow',f'screen {work/"gate-bank.ppm"}','knob SELECT 1','frames 2','mshow','mstore'])
    print(s)
    rows=[list(map(int,l.split()[1:])) for l in s.splitlines() if l.startswith('MSHOW ')]
    assert rows[0][:2]==[7,6] and rows[1][:2]==[7,0],rows
    assert 'INPUT REMOVAL STORE PASS' in s
    from PIL import Image
    Image.open(work/'gate-bank.ppm').save(work/'gate-bank.png')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    flash=build.APP_SLOT-len(img)
    assert ram>=prev['ram_free'] and pool>=prev['pool_free'] and flash>=prev['flash_free'],(ram,pool,flash)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=flash,app_sha256=hashlib.sha256(img).hexdigest(),legacy_exact=True,self_cv_exact=True,self_clock=True,seven_banks=True,v10_compat=True,input_removed=True)
    (work/'removal.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
