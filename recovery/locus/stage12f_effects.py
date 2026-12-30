#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12F: one R2 formant with dry bypass and compact shared master effects."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

DSP=r'''
// Compact original master effects. Only one processor is active at a time.
// 1024 mono int16 samples at 48 kHz; stereo taps, no feedback or allocation.
struct MasterEffects {
  volatile uint8_t control[3];
  uint8_t active;
  uint16_t head;
  uint32_t phase[3];
  float mix,character,low[3],band[3];
  int16_t line[1024];
  void Init(){memset(this,0,sizeof(*this));control[1]=control[2]=50;}
  void Switch(unsigned mode){
    active=mode;head=0;phase[0]=0;phase[1]=0x55555555u;phase[2]=0xaaaaaaaau;
    memset(line,0,sizeof(line));memset(low,0,sizeof(low));memset(band,0,sizeof(band));
  }
  float Tap(int base,int depth,uint32_t p){
    int a=p>>16;int tri=(a<32768?a:65535-a)*2-32767;
    int delay=base*256+tri*depth/128;
    unsigned i=(head-(delay>>8))&1023u;
    return (line[i]+(line[(i-1)&1023u]-line[i])*(delay&255)*(1.f/256.f))*(2.f/32767.f);
  }
  void Process(float& l,float& r,unsigned mode,float target,float shape){
    if(active!=mode){
      if(mix==0.f)Switch(mode);else target=0.f;
    }
    if(!active)return;
    mix+=(target-mix)*(1.f/240.f);
    if(fabsf(target-mix)<0.00001f)mix=target;
    character+=(shape-character)*(1.f/240.f);
    if(mix==0.f&&target==0.f)return;
    float m=(l+r)*.5f,wl=0.f,wr=0.f;
    if(active==1){
      // Three damped formant bands with continuous vowel morph.
      static const float vowels[5][3]={{.096f,.150f,.328f},{.063f,.240f,.360f},{.039f,.300f,.395f},{.060f,.120f,.330f},{.039f,.105f,.290f}};
      float v=character*4.f;int n=std::min(3,(int)v);float f=v-n;
      float s[3];
      for(int j=0;j<3;j++){
        float k=vowels[n][j]+(vowels[n+1][j]-vowels[n][j])*f;
        low[j]+=k*band[j];float hi=m-low[j]-.24f*band[j];band[j]+=k*hi;s[j]=band[j]*.20f;
      }
      wl=s[0]+s[1]+s[2]*.7f;wr=s[0]*.7f+s[1]+s[2];
    }else{
      line[head]=(int16_t)(std::min(1.f,std::max(-1.f,m*.5f))*32767.f);
      int depth=20+(int)(120.f*character);
      phase[0]+=26844u;phase[1]+=47424u;phase[2]+=65319u;
      if(active==2){
        wl=Tap(560,depth,phase[0]);wr=Tap(560,depth,phase[0]+0x80000000u);
      }else{
        float a=Tap(400,depth,phase[0]),b=Tap(625,depth,phase[1]),c=Tap(800,depth,phase[2]);
        wl=(a+b*.7f+c*.3f)*.5f;wr=(a*.3f+b*.7f+c)*.5f;
      }
      head=(head+1)&1023u;
    }
    l+=(wl-l)*mix;r+=(wr-r)*mix;
  }
};
static MasterEffects master_fx FW_POOL;
'''
PANEL=r'''
static const char* rs_mfx_name(int mode){
    switch(mode){case 1:return "FORMANT";case 2:return "CHORUS";case 3:return "ENSEMBLE";default:return "OFF";}
}
static void rs_mfx_page(void){
    const int force=shown_page!=page;
    int mode=le_mfx_get(0),mix=le_mfx_get(1),ch=le_mfx_get(2);
    if(force)lcd_fill(0,0,240,240,C_BG);
    if(!force&&panel_values[0]==mode&&panel_values[1]==mix&&panel_values[2]==ch)return;
    panel_values[0]=mode;panel_values[1]=mix;panel_values[2]=ch;
    cv_begin(240,40,C_BG);
    cv_text(8,4,&FONT_S,"Master Effects",C_WHITE);cv_rect(0,23,240,1,C_LINE);
    cv_text(8,27,&FONT_O,"ALGO",RS_PANEL_JADE);
    const char* name=rs_mfx_name(mode);cv_text(232-text_w(&FONT_S,name),26,&FONT_S,name,RS_PANEL_LILAC);
    cv_blit(0,0);le_prepare();
    cv_begin(240,77,C_BG);
    rs_knob_number(8,8,1,RS_PANEL_JADE);rs_knob_number(128,8,2,RS_PANEL_LILAC);
    rs_fit(4,3,110,"MIX",C_HI);rs_fit(124,3,110,mode==1?"VOWEL":"DEPTH",C_HI);
    rs_dial(60,38,20,mix,0,100,RS_PANEL_JADE,1);rs_dial(180,38,20,ch,0,100,RS_PANEL_LILAC,1);
    char b[16];fmt_int(b,mix);rs_fit(0,62,120,b,RS_PANEL_CHAMP);
    fmt_int(b,ch);rs_fit(120,62,120,b,RS_PANEL_CHAMP);
    cv_blit(0,40);le_prepare();
    lcd_fill(0,232,240,8,C_BG);
}
'''

def apply(root):
    e=root/'firmware/apps/locus/locus_engine.cc';h=root/'firmware/apps/locus/locus.h';a=root/'firmware/apps/locus/app.c'
    dsp=root/'third_party/eurorack/rings/dsp'
    # FX_DRY is deliberately a multiple of three like both formant modes:
    # no call to the unallocated vendor reverb Clear() on mode changes.
    replace(dsp/'string_synth_part.h','  FX_LAST','  FX_DRY,\n  FX_LAST')
    replace(e,'b->set_fx(t.v[LE_R2_FX] ? rings::FX_FORMANT_2 : rings::FX_FORMANT);','b->set_fx(t.v[LE_R2_FX] ? rings::FX_DRY : rings::FX_FORMANT_2);')
    replace(e,'struct R2Tick {',DSP+'\nstruct R2Tick {')
    replace(e,'  r2_init();','  r2_init();\n  master_fx.Init();')
    replace(h,'void le_r2_set(int index, int value);','void le_r2_set(int index, int value);\nvoid le_mfx_set(int index,int value);\nint le_mfx_get(int index);')
    replace(e,'void le_r2_set(int index, int value) {','''void le_mfx_set(int index,int value){
  if(index<0||index>2)return;
  master_fx.control[index]=(uint8_t)std::min(index?100:3,std::max(0,value));
}
int le_mfx_get(int index){return index>=0&&index<3?master_fx.control[index]:0;}
void le_r2_set(int index, int value) {''')
    replace(e,'    const uint32_t dsp_ticks = fw_ticks() - stamp;\n    for (int i = 0; i < kTick; ++i) {','''    const unsigned mfx_mode=master_fx.control[0];
    const float mfx_mix=master_fx.control[1]*.01f,mfx_shape=master_fx.control[2]*.01f;
    const uint32_t dsp_ticks = fw_ticks() - stamp;
    for (int i = 0; i < kTick; ++i) {''')
    replace(e,'      if (wet_r != 0.f) r += wet_r;','''      if (wet_r != 0.f) r += wet_r;
      if(mfx_mode||master_fx.active)master_fx.Process(l,r,mfx_mode,mfx_mix,mfx_shape);''')
    replace(a,'v?"FORMANT 2":"FORMANT 1"','v?"DRY":"FORMANT"')
    replace(a,'page = page==P_LOC_A ? P_LOC_B : page==P_LOC_B ? P_REVERB : P_LOC_A;','page = page==P_LOC_A ? P_LOC_B : page==P_LOC_B ? P_REVERB : page==P_REVERB ? P_REV_SENDS : P_LOC_A;')
    replace(a,'static void draw_page(void)',PANEL+'\nstatic void draw_page(void)')
    replace(a,'    if(page==P_ARP){rs_arp_page();shown_page=page;return;}','    if(page==P_REV_SENDS){rs_mfx_page();shown_page=page;return;}\n    if(page==P_ARP){rs_arp_page();shown_page=page;return;}')
    replace(a,'    }else if(page==P_RES2){\n        if(!changing_page)rs_r2_input(in);','''    }else if(page==P_REV_SENDS){
        if(!changing_page){
            le_mfx_set(0,le_mfx_get(0)+in->knob[FW_KNOB_ALGO]);
            le_mfx_set(1,le_mfx_get(1)+in->knob[FW_KNOB_1]);
            le_mfx_set(2,le_mfx_get(2)+in->knob[FW_KNOB_2]);
        }
    }else if(page==P_RES2){
        if(!changing_page)rs_r2_input(in);''')
    replace(a,'#define BANK_MAGIC 0x52535037u','#define BANK_MAGIC_V7 0x52535037u\n#define BANK_MAGIC 0x52535038u')
    replace(a,'p->r2_standard=0;memset(p->reserved,0,sizeof p->reserved);','p->r2_standard=0;p->reserved[0]=0;p->reserved[1]=p->reserved[2]=50;')
    replace(a,'p->r2_standard=rs_r2_standard;memset(p->reserved,0,sizeof p->reserved);','p->r2_standard=rs_r2_standard;for(unsigned i=0;i<3;i++)p->reserved[i]=(uint8_t)le_mfx_get(i);')
    replace(a,'rs_r2_standard=p->r2_standard&3u;','rs_r2_standard=p->r2_standard&3u;for(unsigned i=0;i<3;i++)le_mfx_set(i,p->reserved[i]);')
    replace(a,'bank.magic==BANK_MAGIC&&bank.size==sizeof bank','(bank.magic==BANK_MAGIC||bank.magic==BANK_MAGIC_V7)&&bank.size==sizeof bank')
    s=a.read_text();i=s.index('static void read_bank');j=s.index('bank.size==sizeof bank',i);k=s.index('{',j)+1
    s=s[:k]+'''
        if(bank.magic==BANK_MAGIC_V7){
            for(unsigned i=0;i<2;i++){
                bank.p[i].r2[LE_R2_FX]=0;
                bank.p[i].reserved[0]=0;bank.p[i].reserved[1]=bank.p[i].reserved[2]=50;
            }
            bank.magic=BANK_MAGIC;
        }
'''+s[k:];a.write_text(s)
    host=root/'host/sim.c'
    replace(host,'    if (str_eq(cmd, "routeui"))',r'''    if (str_eq(cmd, "mfxset")) le_mfx_set(atoi(a),atoi(b));
    if (str_eq(cmd, "mfxui")) printf("MFX %d %d %d %d\n",page==P_REV_SENDS,le_mfx_get(0),le_mfx_get(1),le_mfx_get(2));
    if (str_eq(cmd, "mfxstore")) {
        bank_t old={0};old.magic=BANK_MAGIC_V7;old.size=sizeof old;old.valid=3;
        for(unsigned i=0;i<2;i++){
            capture_core(&old.p[i].core);capture_extra(&old.p[i]);old.p[i].r2[LE_R2_FX]=i;
        }
        if(fw_store_save(0,&old,sizeof old))abort();read_bank(0);
        if(bank.magic!=BANK_MAGIC||bank.valid!=3)abort();
        for(unsigned i=0;i<2;i++){
            restore_project(&bank.p[i]);if(le_r2_get(LE_R2_FX)!=0||le_mfx_get(0)!=0||le_mfx_get(1)!=50||le_mfx_get(2)!=50)abort();
        }
        le_r2_set(LE_R2_FX,1);le_mfx_set(0,3);le_mfx_set(1,26);le_mfx_set(2,71);
        if(!project_save())abort();le_r2_set(LE_R2_FX,0);le_mfx_set(0,0);le_mfx_set(1,0);le_mfx_set(2,0);
        if(!project_load_slot()||le_r2_get(LE_R2_FX)!=1||le_mfx_get(0)!=3||le_mfx_get(1)!=26||le_mfx_get(2)!=71)abort();
        printf("MFX STORE PASS\n");
    }
    if (str_eq(cmd, "routeui"))''')

def main(root):
    prev=json.loads((root/'build/stage12e/panel.json').read_text());assert prev['app_sha256']=='ed548ad33ab4c0678954f8992cba843d152bc5d21806b358c24ebeb16e9c6ec7'
    work=root/'build/stage12f';work.mkdir(parents=True,exist_ok=True);script=work/'build.sim';script.write_text('frames 1\n')
    def build_host():subprocess.run([sys.executable,'tools/sim.py',str(script)],cwd=root,check=True)
    def tap(btn):return [f'btn {btn}','frames 1',f'btn {btn} up','frames 2']
    prefix=['master 800','frames 20'];notes=['key 7 down','frames 30','key 7 up','frames 80']
    r2=tap('HOME')
    def render(name,lines):
        w=work/(name+'.wav');r=subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(prefix+lines+[f'wav {w}','quit'])+'\n',text=True,capture_output=True)
        with wave.open(str(w),'rb') as f:return f.readframes(f.getnframes()),r.stdout
    build_host();r1,_=render('r1-before',notes);formant,_=render('formant-before',r2+['r2set 7 1']+notes)
    apply(root);build_host();after,_=render('r1-after',notes);assert r1==after,'R1 OFF changed audio'
    f,_=render('formant',r2+['r2set 7 0']+notes);assert f==formant,'Formant 2 changed'
    dry,_=render('dry',r2+['r2set 7 1']+notes);assert dry!=f and any(dry)
    samples=[]
    for mode in (1,2,3):
        v,_=render('effect-'+str(mode),[f'mfxset 0 {mode}','mfxset 1 70']+notes);assert v!=r1 and any(v);samples.append(v)
    assert len(set(samples))==3
    _,out=render('ui',tap('FX')*4+['mfxui','knob ALGO 1','knob K1 3','knob K2 -2','frames 3','mfxui',f'screen {work/"master.ppm"}','mfxstore'])
    print(out);assert 'MFX 1 0 50 50' in out and 'MFX 1 1 53 48' in out and 'MFX STORE PASS' in out
    from PIL import Image
    Image.open(work/'master.ppm').save(work/'master.png')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),r1_exact=True,formant2_exact=True,dry_distinct=True,master_modes_distinct=True,migration=True)
    (work/'effects.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
