#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12R: signed main Orbiter Deja Vu readout, LOCK at noon."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

def apply(root):
    a=root/'firmware/apps/locus/app.c'
    replace(a,'static void draw_orbiter_panel(void)',r'''/* The existing 0..1000 knob and DSP mappings remain unchanged.
 * Its 10-unit steps are displayed as -50..+50 around the lock point. */
static void rs_dv_readout(char* out,int raw){
    int v=(raw+5)/10-50;
    if(v==0){str_cpy(out,"LOCK",20);return;}
    if(v>0){out[0]='+';fmt_int(out+1,v);}
    else fmt_int(out,v);
}
static void draw_orbiter_panel(void)''')
    replace(a,'else if(touched==3)fmt_int(v,rs_orb_length(panel_values[touched]));',
        'else if(touched==0)rs_dv_readout(v,panel_values[touched]);\n            else if(touched==3)fmt_int(v,rs_orb_length(panel_values[touched]));')
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "tmode")) rs_orb_set_tmode(atoi(a));',r'''    if (str_eq(cmd, "rdeja")) {rs_orb_set_control(OP_DEJA,atoi(a));shown_page=-1;}
    if (str_eq(cmd, "rdejashow")) {
        char v[20];rs_dv_readout(v,rs_orb_control(OP_DEJA));
        printf("RDEJA %u %s\n",rs_orb_control(OP_DEJA),v);
    }
    if (str_eq(cmd, "rdejacheck")){
        for(int n=-50;n<=50;n++){
            char v[20],expected[20];rs_dv_readout(v,(n+50)*10);
            if(n==0)str_cpy(expected,"LOCK",sizeof expected);
            else snprintf(expected,sizeof expected,"%+d",n);
            if(!str_eq(v,expected))abort();
        }
        puts("RDEJA FORMAT PASS");
    }
    if (str_eq(cmd, "tmode")) rs_orb_set_tmode(atoi(a));''')

def main(root):
    prev=json.loads((root/'build/stage12q/layout.json').read_text())
    assert prev['app_sha256']=='837a585f9d6c03a974aa7ff1c00c268dc2eb83f8b959cb7c6bab56c94b4685a3'
    work=root/'build/stage12r';work.mkdir(parents=True,exist_ok=True)
    script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    def run(name,lines):
        w=work/(name+'.wav')
        r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(['master 800','frames 20']+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    seq=['r2route']+tap('PLAY')+['frames 160']
    build_host()
    zero_before=run('before-default',seq)[0]
    # Explicit DJ controls in the post-patch simulator do not change audio code.
    apply(root);build_host();assert zero_before==run('after-default',seq)[0]
    from PIL import Image
    settings=[('minimum',10,-1,'0 -50'),('negative',500,-1,'490 -1'),
              ('lock',490,1,'500 LOCK'),('positive',500,1,'510 +1'),
              ('maximum',990,1,'1000 +50')]
    for name,raw,delta,expected in settings:
        _,out=run(name,tap('SEQ')+['rdejacheck',f'rdeja {raw}','frames 2',f'knob K4 {delta}','frames 2','rdejashow',f'screen {work/(name+".ppm")}'])
        assert 'RDEJA FORMAT PASS' in out and 'RDEJA '+expected in out,out
        im=Image.open(work/(name+'.ppm'));assert im.size==(240,240);im.save(work/(name+'.png'))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'));flash=build.APP_SLOT-len(img)
    assert ram>=4096 and pool>=8192
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=flash,app_sha256=hashlib.sha256(img).hexdigest(),audio_exact=True,screens=5,signed_readout=True,encoder_endpoints=True,all_101_values=True)
    (work/'layout.json').write_text(json.dumps(report,indent=2)+'\n');print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
