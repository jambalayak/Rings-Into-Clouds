#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12C: R2 HOME page, independent keyboard/control path, reactive organ display."""
import argparse, hashlib, importlib.util, json, math, struct, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

UI=r'''
/* R2 has its own full panel; no framebuffer or app BSS is added.
 * Retain the R1 panel/cache and reuse the shared canvas and panel_values. */
static void rs_r2_input(const fw_input_t* in){
    static const uint8_t ids[4]={LE_R2_STRUCTURE,LE_R2_BRIGHTNESS,LE_R2_DAMPING,LE_R2_POSITION};
    for(unsigned k=0;k<4;k++){
        int d=in->knob[FW_KNOB_1+k];
        if(d)le_r2_set(ids[k],le_r2_get(ids[k])+d*10*(d>2||d< -2?4:1));
    }
    int d=in->knob[FW_KNOB_ALGO];
    if(d)le_r2_set(LE_R2_FX,le_r2_get(LE_R2_FX)+d);
    d=in->knob[FW_KNOB_SELECT];
    if(d)le_r2_set(LE_R2_POLY,le_r2_get(LE_R2_POLY)+d);
    d=in->knob[FW_KNOB_PRESET];
    if(d)le_r2_set(LE_R2_VOLUME,le_r2_get(LE_R2_VOLUME)+d*10*(d>2||d< -2?4:1));
}
static void rs_r2_pct(char* b,int v){
    fmt_int(b,(v+5)/10);str_cpy(b+str_len(b),"%",16-str_len(b));
}
static void rs_r2_page(void){
    const int force=shown_page!=page;
    if(force)lcd_fill(0,0,240,240,C_BG);
    int16_t v[LE_R2_COUNT];for(unsigned i=0;i<LE_R2_COUNT;i++)v[i]=(int16_t)le_r2_get(i);
    char b[16];
    if(force){
        cv_begin(240,24,C_BG);cv_text(4,4,&FONT_S,"Resonator 2",C_WHITE);
        rs_fit(110,4,126,"STRING MACHINE",RS_PANEL_LILAC);cv_rect(0,23,240,1,C_LINE);
        cv_blit(0,0);le_prepare();
    }
    if(force||panel_values[0]!=v[LE_R2_FX]||panel_values[1]!=v[LE_R2_POLY]||panel_values[2]!=v[LE_R2_VOLUME]){
        panel_values[0]=v[LE_R2_FX];panel_values[1]=v[LE_R2_POLY];panel_values[2]=v[LE_R2_VOLUME];
        cv_begin(240,42,C_BG);
        rs_fit(0,1,80,"ALGO / FX",C_HI);rs_fit(80,1,80,"SEL / VOICES",C_HI);rs_fit(160,1,80,"PRST / VOL",C_HI);
        rs_fit(0,22,80,v[LE_R2_FX]?"FORMANT 2":"FORMANT 1",RS_PANEL_LILAC);
        fmt_int(b,1<<v[LE_R2_POLY]);rs_fit(80,22,80,b,RS_PANEL_LILAC);
        rs_r2_pct(b,v[LE_R2_VOLUME]);rs_fit(160,22,80,b,RS_PANEL_CHAMP);
        cv_rect(0,41,240,1,C_LINE);cv_rect(79,0,1,40,C_LINE);cv_rect(159,0,1,40,C_LINE);
        cv_blit(0,24);le_prepare();
    }
    static const char* const labels[]={"CHORD","TIMBRE","SHAPE","VOWEL"};
    static const uint8_t ids[]={LE_R2_STRUCTURE,LE_R2_BRIGHTNESS,LE_R2_DAMPING,LE_R2_POSITION};
    for(unsigned i=0;i<4;i++){
        int val=v[ids[i]];
        if(!force&&panel_values[3+i]==val)continue;
        panel_values[3+i]=(int16_t)val;
        cv_begin(60,79,C_BG);rs_fit(0,2,60,labels[i],C_HI);
        rs_knob_number(4,20,i+1,RS_PANEL_JADE);
        rs_dial(30,39,17,val,0,1000,RS_PANEL_JADE,1);
        rs_r2_pct(b,val);
        rs_fit(0,63,60,b,C_WHITE);cv_blit(i*60,66);le_prepare();
    }
    if(force||panel_values[7]!=v[LE_R2_TUNE]){
        panel_values[7]=v[LE_R2_TUNE];
        cv_begin(240,24,C_BG);cv_rect(0,0,240,1,C_LINE);
        rs_fit(2,5,103,"KEYS: R2",RS_PANEL_JADE);
        note_name(b,60+v[LE_R2_TUNE]);rs_fit(106,5,49,b,C_WHITE);
        rs_fit(158,5,80,"OCT +/-",RS_PANEL_LILAC);
        cv_blit(0,216);le_prepare();
    }
    /* A bank of harmonic strings. Actual R2 output peak governs the
     * movement; register and vowel determine the distribution. */
    const int meter=le_r2_meter();
    const int level=meter>1000?1000:meter;
    if(!force && frame_n%3u)return;
    int sig=level/50;
    if(!force&&!sig&&!panel_values[8]&&panel_values[9]==v[LE_R2_BRIGHTNESS]&&panel_values[10]==v[LE_R2_POSITION])return;
    panel_values[8]=(int16_t)sig;panel_values[9]=v[LE_R2_BRIGHTNESS];panel_values[10]=v[LE_R2_POSITION];
    cv_begin(240,71,C_BG);cv_rect(0,0,240,1,C_LINE);
    for(int j=0;j<9;j++){
        int x=22+j*24,base=60,shape=9-((j*125-v[LE_R2_BRIGHTNESS])<0?-(j*125-v[LE_R2_BRIGHTNESS]):j*125-v[LE_R2_BRIGHTNESS])/125;
        if(shape<1)shape=1;
        int h=16+shape*4,amp=level*(shape+2)/1800;
        uint16_t color=rs_tint(j&1?RS_PANEL_JADE:RS_PANEL_LILAC,(unsigned)(36+shape*5));
        cv_line(x,base-h,x,base,color);
        cv_line(x-6,base,x+6,base,rs_tint(color,65));
        int px=x,py=base-h;
        for(int t=1;t<=12;t++){
            int y=base-h+t*h/12;
            int wave=rs_sin(t*(2+j%4)+(int)(fm1_ms/19u%64u)+j*7+v[LE_R2_POSITION]/32);
            int nx=x+wave*amp*rs_sin(t*32/12)/(64*64);
            cv_line(px,py,nx,y,color);px=nx;py=y;
        }
        if(sig)rs_disk(x,base-h,1,RS_PANEL_CHAMP);
    }
    cv_blit(0,145);le_prepare();
}
'''

def apply(root):
    app=root/"firmware/apps/locus/app.c";eng=root/"firmware/apps/locus/locus_engine.cc"
    header=root/"firmware/apps/locus/locus.h";host=root/"host/sim.c"
    replace(header,"void le_r2_set(int index, int value);","void le_r2_set(int index, int value);\nint le_r2_get(int index);\nint le_r2_meter(void);")
    replace(eng,"  uint8_t note, sounding;","  uint8_t note, sounding;\n  volatile uint16_t meter;")
    replace(eng,"void le_r2_set(int index, int value) {","""int le_r2_get(int index) {
  return index>=0 && index<LE_R2_COUNT ? r2_control.v[index] : 0;
}
int le_r2_meter(void) { return r2_control.meter; }
void le_r2_set(int index, int value) {""")
    replace(eng,"  if(gain!=0.f)for(int i=0;i<kRingsBlock;++i) {\n    left[i]+=gain*r2_left[i];right[i]+=gain*r2_right[i];\n  }",
        """  float peak=0.f;
  if(gain!=0.f)for(int i=0;i<kRingsBlock;++i) {
    const float l=gain*r2_left[i], r=gain*r2_right[i];
    left[i]+=l;right[i]+=r;
    const float al=l<0.f?-l:l, ar=r<0.f?-r:r;
    if(al>peak)peak=al;if(ar>peak)peak=ar;
  }
  r2_control.meter=static_cast<uint16_t>(std::min(peak,1.f)*1000.f);""")
    replace(app,"P_HOME, P_ARP, P_COUNT","P_HOME, P_ARP, P_RES2, P_COUNT")
    replace(app,"    [P_ARP] = {-1,-1,-1,-1,-1,-1,-1},","    [P_ARP] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_RES2] = {-1,-1,-1,-1,-1,-1,-1},")
    replace(app,'"Patchbay", "LFO Sync", "Home", "Arpeggiator" };','"Patchbay", "LFO Sync", "Home", "Arpeggiator", "Resonator 2" };')
    # R1 title only; the existing controls and rendering stay untouched.
    s=app.read_text();start=s.index("static const char* const PAGE_TITLE[P_COUNT]");end=s.index("};",start)
    part=s[start:end];assert part.count('"Resonator"')==1
    app.write_text(s[:start]+part.replace('"Resonator"','"Resonator 1"')+s[end:])
    replace(app,"/* HOME cycles Resonator and Living Sky, defaulting to Resonator from elsewhere. */\n                if(page==P_RES){page=P_VIS;shown_page=-1;}\n                else page=P_RES;",
        """/* R1 -> R2 -> Living Sky, preserving the existing R1 controls. */
                if(page==P_RES)page=P_RES2;
                else if(page==P_RES2)page=P_VIS;
                else page=P_RES;""")
    replace(app,"fw_led_button(FW_BTN_HOME, page == P_RES || page == P_VIS);","fw_led_button(FW_BTN_HOME, page == P_RES || page == P_RES2 || page == P_VIS);")
    replace(app,"static void draw_page(void)",UI+"\nstatic void draw_page(void)")
    replace(app,"    if(page==P_ARP){rs_arp_page();shown_page=page;return;}","    if(page==P_RES2){rs_r2_page();shown_page=page;return;}\n    if(page==P_ARP){rs_arp_page();shown_page=page;return;}")
    replace(app,"    }else if(page==P_ARP){\n        if(!changing_page)rs_arp_input(in);","    }else if(page==P_RES2){\n        if(!changing_page)rs_r2_input(in);\n    }else if(page==P_ARP){\n        if(!changing_page)rs_arp_input(in);")
    replace(app,"if(page==P_RES||panel_is_orbiter(page))res_octave(in,prior_page!=page);","if(page==P_RES||page==P_RES2||panel_is_orbiter(page))res_octave(in,prior_page!=page);")
    replace(app,"const int id=page==P_RES?R_TUNE:S_TRANSPOSE;\n        prm_set(id,prm_get(id)+(res_oct_state==1?-step:step));",
        """const int offset=res_oct_state==1?-step:step;
        if(page==P_RES2)le_r2_set(LE_R2_TUNE,le_r2_get(LE_R2_TUNE)+offset);
        else{
            const int id=page==P_RES?R_TUNE:S_TRANSPOSE;
            prm_set(id,prm_get(id)+offset);
        }""")
    replace(app,"const unsigned musical_keys=page!=P_PROJECT","const unsigned musical_keys=page!=P_RES2&&page!=P_PROJECT")
    replace(app,"    le_event(LE_EV_STRUM | (keys_grain ? LE_EV_GRAIN : 0u), n < 0 ? 0 : n > 127 ? 127 : n);",
        """    if(page==P_RES2){le_r2_event(n<0?0:n>127?127:n,1);return;}
    le_event(LE_EV_STRUM | (keys_grain ? LE_EV_GRAIN : 0u), n < 0 ? 0 : n > 127 ? 127 : n);""")
    replace(app,"if ((in->keys_pressed & FW_BIT(k))&&!ls_param[LS_CHANCE])","if ((in->keys_pressed & FW_BIT(k))&&(!ls_param[LS_CHANCE]||page==P_RES2))")
    # Host-only inspection; no extra native debug state.
    replace(host,'    if (str_eq(cmd, "r2set"))','''    if (str_eq(cmd, "r2ui")) {
        printf("R2UI %d %d %d",page==P_RES,page==P_RES2,page==P_VIS);
        for(int i=0;i<LE_R2_COUNT;i++)printf(" %d",le_r2_get(i));
        printf(" %d\\n",prm_get(R_TUNE));
    }
    if (str_eq(cmd, "r2set"))''')

def main(root):
    base=json.loads((root/"build/stage12b/dual.json").read_text())
    assert base["app_sha256"]=="7f67ecf16a3edc897aa7945765f5963815451f13b35f3cdf8467a5c6b2d5ab97"
    work=root/"build/stage12c";work.mkdir(parents=True,exist_ok=True)
    script=work/"build.sim";script.write_text("frames 1\n")
    def build_host():subprocess.run([sys.executable,"tools/sim.py",str(script)],cwd=root,check=True)
    def render(name,lines):
        w=work/(name+".wav")
        r=subprocess.run([str(root/"build/host/sim")],cwd=root,check=True,input="\n".join(lines+[f"wav {w}","quit"])+"\n",text=True,capture_output=True)
        with wave.open(str(w),"rb") as f:
            return f.readframes(f.getnframes()),[list(map(int,s.split()[1:])) for s in r.stdout.splitlines() if s.startswith("R2UI ")]
    def tap(btn):return [f"btn {btn}","frames 1",f"btn {btn} up","frames 2"]
    prefix=["master 800","frames 20"]
    notes=["key 7 down","frames 20","key 7 up","frames 80"]
    build_host()
    old,_=render("r1-before",prefix+notes)
    apply(root);build_host()
    r1,_=render("r1-after",prefix+notes)
    assert old==r1,"R1 panel audio changed"
    from PIL import Image
    def shot(name):return [f"screen {work/(name+'.ppm')}"]
    seq=prefix+["r2ui"]+shot("R1")+tap("HOME")+["r2ui"]+shot("R2")+tap("HOME")+["r2ui"]+shot("Living-Sky")+tap("HOME")+["r2ui"]
    _,rows=render("navigation",seq)
    assert [r[:3] for r in rows]==[[1,0,0],[0,1,0],[0,0,1],[1,0,0]],rows
    # Each physical control updates just its own R2 parameter.
    keys=prefix+tap("HOME")+["r2ui","knob ALGO 1","knob SELECT 1","knob PRESET 2","knob K1 1","knob K2 -1","knob K3 2","knob K4 -2","frames 2","r2ui"]
    _,rows=render("controls",keys)
    assert len(rows)==2 and rows[0][3:11]==[500,400,600,650,500,0,0,0],rows
    assert rows[1][3:11]==[520,410,590,670,480,0,1,1] and rows[0][-1]==rows[1][-1],rows
    _,tune=render("octaves",prefix+tap("HOME")+["r2ui"]+tap("OCT+")+["r2ui","btn OCT+","frames 40","btn OCT+ up","frames 3","r2ui"]+tap("OCT-")+["r2ui"])
    assert [r[8] for r in tune]==[0,1,13,12] and len({r[-1] for r in tune})==1,tune
    r2,_=render("r2-keys",prefix+tap("HOME")+["key 7 down","frames 20"]+shot("R2-Playing")+["key 7 up","frames 80"])
    silent,_=render("r2-muted",prefix+tap("HOME")+["r2set 0 0"]+notes)
    def rms(x):return math.sqrt(sum(n[0]*n[0] for n in struct.iter_unpack("<h",x))/max(1,len(x)//2))
    assert rms(r2)>1 and rms(silent)<1,(rms(r2),rms(silent))
    assert r2!=r1
    for name in ("R1","R2","R2-Playing","Living-Sky"):
        im=Image.open(work/(name+".ppm")).convert("RGB");assert im.size==(240,240),im.size
        assert len(im.getcolors(65536))>12
        im.save(work/(name+".png"))
    assert (work/"R2.png").read_bytes()!=(work/"R2-Playing.png").read_bytes()
    print("PASS R1 exact audio, physical R2 controls, HOME cycle, R2-only keyboard and mute",rms(r2))
    subprocess.run([sys.executable,"tools/sim.py","--test"],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location("build",root/"tools/build.py")
    build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app("locus");build.set_fs("48");build.PRODUCT="FM-1_902";build.VERSION="0.2";build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app()
    errors,notes=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,"_bss_end")-0x01C08000)
    pool=344064-(symbol(syms,"_pool_end")-symbol(syms,"_pool_start"))
    assert ram>=4096 and pool>=8192,(ram,pool)
    assert not list(build.OUT.rglob("*.fwsc"))
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),r1_exact=True,r2_keyboard_rms=rms(r2),limitations="R2 sequencer routing, persistence and Harbor timing pending.")
    (work/"ui.json").write_text(json.dumps(report,indent=2)+"\n");print(json.dumps(report,indent=2))
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("reference",type=Path);main(p.parse_args().reference.resolve())
