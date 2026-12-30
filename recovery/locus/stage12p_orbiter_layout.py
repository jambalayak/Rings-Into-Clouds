#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12P: compact Trigger Mode footer and larger Orbiter generator controls."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

def apply(root):
    a=root/'firmware/apps/locus/app.c'
    s=a.read_text()
    i=s.index('static const uint8_t orb_tiles[8][5]={')
    j=s.index('};',i)+2
    s=s[:i]+'''static const uint8_t orb_tiles[8][5]={
    /* x, y, width, height, radius */
    {90,24,60,51,13},   /* Deja Vu */
    {25,50,65,65,18},   /* Rate */
    {150,50,65,65,18},  /* Spread */
    {90,75,60,59,14},   /* Length */
    {0,115,54,56,14},   /* T Bias */
    {186,115,54,56,14}, /* X Bias */
    {54,138,66,64,15},  /* Jitter */
    {120,138,66,64,15}  /* Steps */
};'''+s[j:]
    a.write_text(s)
    replace(a,'cv_text((w-text_w(&FONT_O,name))/2,slot>=4?h-21:h-14,&FONT_O,name,label);',
        '''/* Use a larger label whenever it fits the tile; subdivision text stays intact. */
        if(text_w(&FONT_S,name)<=w-2)
            cv_text((w-text_w(&FONT_S,name))/2,slot>=4?h-21:h-16,&FONT_S,name,label);
        else
            cv_text((w-text_w(&FONT_O,name))/2,slot>=4?h-19:h-14,&FONT_O,name,label);''')
    # Main generator edit indicator and scale label follow the larger lower row.
    replace(a,'cv_blit(0,159);le_prepare();','cv_blit(0,188);le_prepare();')
    replace(a,'cv_blit(170,161);le_prepare();','cv_blit(170,180);le_prepare();')
    s=a.read_text()
    i=s.index('static void rs_orb_outputs(void){');j=s.index('\n}',i)+2
    old=s[i:j]
    assert 'rs_t_mode_name()' in old and 'SEQ: ROUTING' in old
    s=s[:i]+'''static void rs_orb_outputs(void){
    cv_begin(240,25,C_BG);
    cv_rect(0,0,240,1,C_LINE);
    const char* title=panel_bank==2?"3 TRIGGER MODE":"TRIGGER MODE";
    const char* mode=rs_t_mode_name();
    cv_text(5,2,&FONT_O,title,RS_PANEL_JADE);
    cv_text(174-text_w(&FONT_O,mode)/2,2,&FONT_O,mode,RS_PANEL_CHAMP);
    const char* hint="SEQ: ROUTING";
    cv_text((240-text_w(&FONT_T,hint))/2,15,&FONT_T,hint,C_GRAY);
    cv_blit(0,215);le_prepare();
}'''+s[j:]
    a.write_text(s)

def main(root):
    prev=json.loads((root/'build/stage12o/fixed-y.json').read_text())
    assert prev['app_sha256']=='71cd7c8cd4420d0dacfba579b4b15ae26276ef16b9962418f66fbf2b09f5343e'
    work=root/'build/stage12p';work.mkdir(parents=True,exist_ok=True)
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
    for bank in range(3):
        for m in (0,1,5):
            name=f'orbiter-bank{bank+1}-mode{m}'
            lines=tap('SEQ')+([f'knob SELECT {bank}','frames 2'] if bank else [])+[f'tmode {m}','frames 2',f'screen {work/(name+".ppm")}']
            # Force a complete redraw after setting the mode, via a bank round trip.
            lines=tap('SEQ')+[f'tmode {m}','knob SELECT 1','frames 2','knob SELECT -1','frames 2']+([f'knob SELECT {bank}','frames 2'] if bank else [])+[f'screen {work/(name+".ppm")}']
            run(name,lines)
            im=Image.open(work/(name+'.ppm')); assert im.size==(240,240)
            im.save(work/(name+'.png'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'));flash=build.APP_SLOT-len(img)
    assert ram>=4096 and pool>=8192
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=flash,app_sha256=hashlib.sha256(img).hexdigest(),audio_exact=True,screens=9)
    (work/'layout.json').write_text(json.dumps(report,indent=2)+'\n');print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
