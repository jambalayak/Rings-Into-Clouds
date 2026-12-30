#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12Q: compact single-line footer, non-overlapping scale label, lowercase R1 title."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

def apply(root):
    a=root/'firmware/apps/locus/app.c'
    s=a.read_text()
    assert s.count('"PHYSICAL MODELLER"')==2
    s=s.replace('"PHYSICAL MODELLER"','"physical modeller"')
    i=s.index('static void rs_orb_outputs(void){');j=s.index('\n}',i)+2
    assert 'cv_begin(240,25,C_BG)' in s[i:j]
    s=s[:i]+'''/* The compact DIN face has a one-pixel space. Give words two
 * extra pixels of separation without widening the whole footer. */
static int rs_orb_footer_width(const char* text,unsigned small){
    int w=small?text_w(&FONT_T,text):text_w(&FONT_O,text);
    for(const char* p=text;*p;p++)if(*p==' ')w+=2;
    return w;
}
static void rs_orb_footer_text(int x,int y,const char* text,unsigned small,uint16_t color){
    char ch[2]={0,0};
    for(;*text;text++){
        ch[0]=*text;
        if(small)cv_text(x,y,&FONT_T,ch,color);
        else cv_text(x,y,&FONT_O,ch,color);
        x+=small?text_w(&FONT_T,ch):text_w(&FONT_O,ch);
        if(*text==' ')x+=2;
    }
}
static void rs_orb_outputs(void){
    cv_begin(240,20,C_BG);
    cv_rect(0,0,240,1,C_LINE);
    const char* title=panel_bank==2?"3 TRIGGER MODE":"TRIGGER MODE";
    const char* mode=rs_t_mode_name();
    const char* hint="SEQ: ROUTING";
    /* All three fields always share one font size. Check even the longest
     * mode and the encoder badge so size stays stable between modes. */
    unsigned small=rs_orb_footer_width("3 TRIGGER MODE",0)
        +rs_orb_footer_width("RANDOM RATIO",0)+rs_orb_footer_width(hint,0)+22>240;
    int y=small?5:3;
    int left=4,mid=left+rs_orb_footer_width(title,small)+7;
    int right=236-rs_orb_footer_width(hint,small);
    rs_orb_footer_text(left,y,title,small,RS_PANEL_JADE);
    rs_orb_footer_text(mid,y,mode,small,RS_PANEL_CHAMP);
    rs_orb_footer_text(right,y,hint,small,C_GRAY);
    cv_blit(0,220);le_prepare();
}'''+s[j:]
    a.write_text(s)
    # Offset the STEPS word left by 8 pixels while retaining its knob center.
    replace(a,'cv_text((w-text_w(&FONT_S,name))/2,slot>=4?h-21:h-16,&FONT_S,name,label);',
        'cv_text((w-text_w(&FONT_S,name))/2-(slot==7?8:0),slot>=4?h-21:h-16,&FONT_S,name,label);')
    replace(a,'cv_text((w-text_w(&FONT_O,name))/2,slot>=4?h-19:h-14,&FONT_O,name,label);',
        'cv_text((w-text_w(&FONT_O,name))/2-(slot==7?8:0),slot>=4?h-19:h-14,&FONT_O,name,label);')
    s=a.read_text();i=s.index('static void rs_orb_scale_label(void){');j=s.index('\n}',i)+2
    assert 'cv_blit(170,180)' in s[i:j]
    s=s[:i]+'''static void rs_orb_scale_label(void){
    cv_begin(67,24,C_BG);
    const char* scale=rs_orb_scale_name(rs_orb_scale());
    int x=66-text_w(&FONT_T,scale);if(x>7)x=7;if(x<1)x=1;
    if(panel_bank==2)rs_knob_number(x,15,2,RS_PANEL_JADE);
    cv_text(x,5,&FONT_T,scale,C_WHITE);
    cv_blit(173,180);le_prepare();
}'''+s[j:]
    a.write_text(s)
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "tmode")) rs_orb_set_tmode(atoi(a));',r'''    if (str_eq(cmd, "qscale")) {rs_orb_set_scale(atoi(a));shown_page=-1;}
    if (str_eq(cmd, "qfit")) {
        const char* hint="SEQ: ROUTING";
        unsigned small=rs_orb_footer_width("3 TRIGGER MODE",0)+rs_orb_footer_width("RANDOM RATIO",0)+rs_orb_footer_width(hint,0)+22>240;
        unsigned old=rs_orb_tmode();
        for(unsigned m=0;m<6;m++){
            rs_orb_set_tmode(m);
            int end=4+rs_orb_footer_width("3 TRIGGER MODE",small)+7+rs_orb_footer_width(rs_t_mode_name(),small);
            int right=236-rs_orb_footer_width(hint,small);
            if(end+6>right)abort();
        }
        rs_orb_set_tmode(old);
        int steps_right=120+(66+text_w(&FONT_S,"STEPS"))/2-8;
        for(unsigned n=0;n<6;n++){
            int w=text_w(&FONT_T,rs_orb_scale_name(n)),x=66-w;if(x>7)x=7;if(x<1)x=1;
            if(x+w>67||173+x-steps_right<6)abort();
        }
        printf("QFIT PASS font=%u\n",small?9:12);
    }
    if (str_eq(cmd, "tmode")) rs_orb_set_tmode(atoi(a));''')

def main(root):
    prev=json.loads((root/'build/stage12p/layout.json').read_text())
    assert prev['app_sha256']=='db2eb3fa7cb50a18de9380a3676d51af57d7eac35ced05ecd985c929ac0cbfe0'
    work=root/'build/stage12q';work.mkdir(parents=True,exist_ok=True)
    script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav')
        r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host();before,_=run('before',seq)
    apply(root);build_host();assert before==run('after',seq)[0]
    from PIL import Image
    def capture(name,lines):
        _,out=run(name,lines+[f'screen {work/(name+".ppm")}'])
        im=Image.open(work/(name+'.ppm'));assert im.size==(240,240)
        im.save(work/(name+'.png'))
        return out
    out=capture('orbiter-trigger',tap('SEQ')+['qfit','qscale 0','frames 2'])
    assert 'QFIT PASS' in out,out
    for m in range(6):
        capture(f'orbiter-steps-{m}',tap('SEQ')+['knob SELECT 2','frames 2',f'tmode {m}',f'qscale {m}','frames 2'])
    capture('resonator-physical-modeller',[])
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'));flash=build.APP_SLOT-len(img)
    assert ram>=4096 and pool>=8192
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=flash,app_sha256=hashlib.sha256(img).hexdigest(),audio_exact=True,screens=8,all_modes_scales_fit=True)
    (work/'layout.json').write_text(json.dumps(report,indent=2)+'\n');print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
