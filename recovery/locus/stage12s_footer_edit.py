#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12S: matching 12px footer and persistent OFF/ON indicators."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

def apply(root):
    a=root/'firmware/apps/locus/app.c'
    replace(a,'static void draw_header(void)',r'''/* A single compact state label, used on sequencer and routing panels.
 * The inactive value remains visible at lower contrast. */
static int rs_edit_status_width(void){return text_w(&FONT_O,"EDIT: OFF/ON")+2;}
static void rs_edit_status(int x,int y,unsigned on){
    const uint16_t faint=RGB(50,65,67);
    cv_text(x,y,&FONT_O,"EDIT:",C_GRAY);
    x+=text_w(&FONT_O,"EDIT:")+3;
    cv_text(x,y,&FONT_O,"OFF",on?faint:C_WHITE);
    x+=text_w(&FONT_O,"OFF");
    cv_text(x,y,&FONT_O,"/",C_GRAY);x+=text_w(&FONT_O,"/");
    cv_text(x,y,&FONT_O,"ON",on?RGB(91,205,180):faint);
}
static void draw_header(void)''')
    # The lower-most free row begins after the eight dial tiles. This leaves
    # the larger status label clear of jitter, steps, scale and the footer.
    replace(a,'''        cv_begin(54,26,C_BG);
        cv_text(4,13,&FONT_O,"EDIT: OFF",C_GRAY);
        cv_blit(0,188);le_prepare();''','''        cv_begin(90,14,C_BG);
        rs_edit_status(4,0,0);
        cv_blit(0,202);le_prepare();''')
    replace(a,'rs_fit(0,10,240,"EDIT: ON",RS_PANEL_JADE);','rs_edit_status((240-rs_edit_status_width())/2,10,1);')
    replace(a,'rs_fit(101,59,84,"EDIT: OFF",C_GRAY);','rs_edit_status(101+(84-rs_edit_status_width())/2,60,0);')
    replace(a,'rs_fit(0,4,240,"EDIT: OFF",C_GRAY);','rs_edit_status((240-rs_edit_status_width())/2,4,0);')
    s=a.read_text();i=s.index('/* The compact DIN face has a one-pixel space.');j=s.index('\n}',s.index('static void rs_orb_outputs(void){',i))+2
    s=s[:i]+'''/* Use the exact same 12px face as EDIT: OFF/ON. Spend available
 * space on readable word gaps, and compress only the gaps for long modes. */
static int rs_orb_footer_width(const char* text,unsigned extra){
    int w=text_w(&FONT_O,text);
    for(const char* p=text;*p;p++)if(*p==' ')w+=extra;
    return w;
}
static void rs_orb_footer_text(int x,int y,const char* text,unsigned extra,uint16_t color){
    char ch[2]={0,0};
    for(;*text;text++){
        ch[0]=*text;cv_text(x,y,&FONT_O,ch,color);x+=text_w(&FONT_O,ch);
        if(*text==' ')x+=extra;
    }
}
static unsigned rs_orb_footer_spacing(const char* title,const char* mode,const char* hint){
    unsigned extra=2;
    while(extra&&rs_orb_footer_width(title,extra)+rs_orb_footer_width(mode,extra)+rs_orb_footer_width(hint,extra)+12>240)--extra;
    return extra;
}
static void rs_orb_outputs(void){
    cv_begin(240,24,C_BG);
    cv_rect(0,0,240,1,C_LINE);
    const char* title=panel_bank==2?"3 TRIGGER MODE":"TRIGGER MODE";
    const char* mode=rs_t_mode_name();
    const char* hint="SEQ: ROUTING";
    unsigned extra=rs_orb_footer_spacing(title,mode,hint);
    int left=2,mid=left+rs_orb_footer_width(title,extra)+4;
    int right=238-rs_orb_footer_width(hint,extra);
    rs_orb_footer_text(left,5,title,extra,RS_PANEL_JADE);
    rs_orb_footer_text(mid,5,mode,extra,RS_PANEL_CHAMP);
    rs_orb_footer_text(right,5,hint,extra,C_GRAY);
    cv_blit(0,216);le_prepare();
}'''+s[j:]
    # Expose the indicator on the two auxiliary Orbiter banks too.
    old='cv_begin(240,34,C_BG);cv_rect(0,0,240,1,C_LINE);rs_fit(0,10,240,"SEQ: ROUTING",C_GRAY);cv_blit(0,206);le_prepare();'
    assert s.count(old)==2,s.count(old)
    s=s.replace(old,'''cv_begin(240,34,C_BG);cv_rect(0,0,240,1,C_LINE);
    rs_edit_status(4,10,0);
    cv_text(236-text_w(&FONT_O,"SEQ: ROUTING"),10,&FONT_O,"SEQ: ROUTING",C_GRAY);
    cv_blit(0,206);le_prepare();''')
    a.write_text(s)
    host=root/'host/sim.c';s=host.read_text()
    i=s.index('        unsigned small=rs_orb_footer_width("3 TRIGGER MODE",0)');j=s.index('        rs_orb_tmode',i) if False else s.index('        rs_orb_set_tmode(old);',i)
    s=s[:i]+'''        unsigned old=rs_orb_tmode();
        for(unsigned m=0;m<6;m++){
            rs_orb_set_tmode(m);
            for(unsigned bank=0;bank<2;bank++){
                const char* title=bank?"3 TRIGGER MODE":"TRIGGER MODE";
                const char* mode=rs_t_mode_name();
                unsigned extra=rs_orb_footer_spacing(title,mode,hint);
                int end=2+rs_orb_footer_width(title,extra)+4+rs_orb_footer_width(mode,extra);
                int right=238-rs_orb_footer_width(hint,extra);
                if(end+4>right)abort();
            }
        }
'''+s[j:]
    s=s.replace('printf("QFIT PASS font=%u\\n",small?9:12);','puts("QFIT PASS font=12");')
    assert 'small?9:12' not in s
    host.write_text(s)

def main(root):
    prev=json.loads((root/'build/stage12r/layout.json').read_text())
    assert prev['app_sha256']=='e55e46a57ffd574603efaf35e70f91a3177628f2d1536230202b4b07c779fb7d'
    work=root/'build/stage12s';work.mkdir(parents=True,exist_ok=True)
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
        im.save(work/(name+'.png'));return out
    out=capture('orbiter-edit-off',tap('SEQ')+['qfit','frames 2'])
    assert 'QFIT PASS font=12' in out,out
    capture('orbiter-edit-on',tap('SEQ')+tap('EDIT'))
    for m in range(6):
        capture(f'orbiter-steps-{m}',tap('SEQ')+['knob SELECT 2','frames 2',f'tmode {m}',f'qscale {m}','frames 2'])
    capture('orbiter-deja-bank',tap('SEQ')+['knob SELECT 3','frames 2'])
    capture('orbiter-gate-bank',tap('SEQ')+['knob SELECT 4','frames 2'])
    capture('orbiter-routing',tap('SEQ')+tap('SEQ'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'));flash=build.APP_SLOT-len(img)
    assert ram>=4096 and pool>=8192
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=flash,app_sha256=hashlib.sha256(img).hexdigest(),audio_exact=True,screens=11,footer_font=12,all_modes_fit=True,edit_both_states=True)
    (work/'layout.json').write_text(json.dumps(report,indent=2)+'\n');print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
