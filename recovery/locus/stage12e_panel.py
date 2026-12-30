#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 12E: common Resonator panel geometry with independently addressed engines."""
import argparse, hashlib, importlib.util, json, subprocess, sys, wave
from pathlib import Path
from stage12b_memory import replace

R2_PANEL=r'''
static void rs_r2_page(void){
    const int force=shown_page!=page;
    if(force){
        lcd_fill(0,0,240,240,C_BG);
        cv_begin(240,24,C_BG);
        cv_text(8,4,&FONT_S,"Resonator 2",C_WHITE);
        const char* title="STRING MACHINE";
        cv_text(232-text_w(&FONT_S,title),4,&FONT_S,title,RS_PANEL_LILAC);
        cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    }
    /* The same tile function as R1; only the addressed control values differ. */
    static const uint8_t ids[]={LE_R2_FX,LE_R2_POLY,LE_R2_TUNE,LE_R2_STRUCTURE,
        LE_R2_BRIGHTNESS,LE_R2_DAMPING,LE_R2_POSITION};
    static const uint8_t prm[]={R_MODEL,R_POLY,R_TUNE,R_STRUCT,R_BRIGHT,R_DAMP,R_POS};
    int hot=(touched>=0&&touched<7&&fm1_ms-touched_ms<1500u)?touched:-1;
    int oldhot=panel_values[8];
    for(unsigned i=0;i<7;i++){
        int v=le_r2_get(ids[i]);
        if(force||panel_values[i]!=v||(int)i==hot||(int)i==oldhot){
            if(force||panel_values[i]!=v||hot!=oldhot){
                panel_values[i]=(int16_t)v;
                draw_slot(i,prm[i],v);le_prepare();
            }
        }
    }
    panel_values[8]=(int16_t)hot;
    const int meter=le_r2_meter(),level=meter>1000?1000:meter;
    const int bright=le_r2_get(LE_R2_BRIGHTNESS),pos=le_r2_get(LE_R2_POSITION);
    const int volume=le_r2_get(LE_R2_VOLUME),sig=level/50;
    if(!force&&frame_n%3u)return;
    if(!force&&!sig&&!panel_values[9]&&panel_values[10]==bright&&panel_values[11]==pos&&panel_values[12]==volume)return;
    panel_values[9]=(int16_t)sig;panel_values[10]=(int16_t)bright;
    panel_values[11]=(int16_t)pos;panel_values[12]=(int16_t)volume;
    cv_begin(240,77,C_BG);
    /* Match R1's visualizer bounds while retaining R2's harmonic strings. */
    for(int j=0;j<9;j++){
        int x=22+j*24,base=60,shape=9-((j*125-bright)<0?-(j*125-bright):j*125-bright)/125;
        if(shape<1)shape=1;
        int h=16+shape*4,amp=level*(shape+2)/1800;
        uint16_t color=rs_tint(j&1?RS_PANEL_JADE:RS_PANEL_LILAC,(unsigned)(36+shape*5));
        cv_line(x,base-h,x,base,color);
        cv_line(x-6,base,x+6,base,rs_tint(color,65));
        int px=x,py=base-h;
        for(int t=1;t<=12;t++){
            int y=base-h+t*h/12;
            int wave=rs_sin(t*(2+j%4)+(int)(fm1_ms/19u%64u)+j*7+pos/32);
            int nx=x+wave*amp*rs_sin(t*32/12)/(64*64);
            cv_line(px,py,nx,y,color);px=nx;py=y;
        }
        if(sig)rs_disk(x,base-h,1,RS_PANEL_CHAMP);
    }
    /* R2's independent PRESET volume remains visible without moving knobs. */
    char b[16]="VOL ";
    fmt_int(b+str_len(b),(volume+5)/10);
    cv_text(4,64,&FONT_O,b,RS_PANEL_CHAMP);
    cv_blit(0,163);le_prepare();
}
'''

def apply(root):
    app=root/"firmware/apps/locus/app.c"
    s=app.read_text()
    # Reuse the actual R1 tile geometry, knob radii, fonts, labels, palette
    # and value formatting. No param writes through the R1 parameter IDs.
    a=s.index("static void draw_slot(int slot,int id,int32_t v)")
    b=s.index("\n}",a)+2
    tile=s[a:b]
    assert "page==P_RES" in tile and "prm_text(value,id,v);" in tile
    tile=tile.replace("page==P_RES","res_panel")
    tile=tile.replace("const int knob=slot>=3;","const int res_panel=page==P_RES||page==P_RES2;\n    const int knob=slot>=3;")
    tile=tile.replace("const unsigned key=panel_slot_key(page,panel_bank,slot);","const unsigned key=page==P_RES2?(slot>=3?(unsigned)slot-2u:0):panel_slot_key(page,panel_bank,slot);")
    tile=tile.replace("prm_text(value,id,v);","prm_text(value,id,v);\n        if(page==P_RES2&&slot==0)str_cpy(value,v?\"FORMANT 2\":\"FORMANT 1\",sizeof value);")
    assert "const int res_panel=" in tile and "const unsigned key=page==P_RES2" in tile
    s=s[:a]+tile+s[b:]
    # Keep R1's existing status logic; only supply its missing engine name.
    a=s.index("static void draw_header(void)")
    b=s.index("static void draw_slot(",a)
    header=s[a:b]
    old='else if (page == P_RES)\n        str_cpy(s,panel_bank_name(),sizeof s);'
    assert old in header
    header=header.replace(old,'else if (page == P_RES)\n        str_cpy(s,"PHYSICAL MODELLER",sizeof s);')
    # The title is not transport state. Keep other pages/alerts untouched.
    old="playing ? C_WARM : C_GRAY"
    assert old in header
    header=header.replace(old,'page==P_RES&&str_eq(s,"PHYSICAL MODELLER")?RGB(178,162,226):playing ? C_WARM : C_GRAY')
    if "    if (playing)\n        cv_rect(222 - text_w" in header:
        header=header.replace("    if (playing)\n        cv_rect(222 - text_w","    if (playing&&page!=P_RES)\n        cv_rect(222 - text_w")
    s=s[:a]+header+s[b:]
    # Retain controls and R2-specific audio visualizer, not its old row layout.
    a=s.index("static void rs_r2_pct(")
    b=s.index("\nstatic void draw_page(void)",a)
    s=s[:a]+R2_PANEL+s[b:]
    app.write_text(s)
    replace(app,"if(d)le_r2_set(ids[k],le_r2_get(ids[k])+d*10*(d>2||d< -2?4:1));",
        "if(d){le_r2_set(ids[k],le_r2_get(ids[k])+d*10*(d>2||d< -2?4:1));touched=k+3;touched_ms=in->ms;}")
    replace(app,"if(d)le_r2_set(LE_R2_FX,le_r2_get(LE_R2_FX)+d);",
        "if(d){le_r2_set(LE_R2_FX,le_r2_get(LE_R2_FX)+d);touched=0;touched_ms=in->ms;}")
    replace(app,"if(d)le_r2_set(LE_R2_POLY,le_r2_get(LE_R2_POLY)+d);",
        "if(d){le_r2_set(LE_R2_POLY,le_r2_get(LE_R2_POLY)+d);touched=1;touched_ms=in->ms;}")
    replace(app,"if(page==P_RES2)le_r2_set(LE_R2_TUNE,le_r2_get(LE_R2_TUNE)+offset);",
        "if(page==P_RES2){le_r2_set(LE_R2_TUNE,le_r2_get(LE_R2_TUNE)+offset);touched=2;touched_ms=in->ms;}")

def main(root):
    previous=json.loads((root/"build/stage12d/routing.json").read_text())
    assert previous["app_sha256"]=="91f259b3358f67c27a1080a60efc749c4c7aa16eed65a6628d32304760ebffd9"
    work=root/"build/stage12e";work.mkdir(parents=True,exist_ok=True)
    script=work/"build.sim";script.write_text("frames 1\n")
    def build_host():subprocess.run([sys.executable,"tools/sim.py",str(script)],cwd=root,check=True)
    def tap(btn):return [f"btn {btn}","frames 1",f"btn {btn} up","frames 2"]
    def screen(name):return [f"screen {work/(name+'.ppm')}"]
    def run(name,lines):
        w=work/(name+".wav")
        r=subprocess.run([str(root/"build/host/sim")],cwd=root,check=True,input="\n".join(lines+[f"wav {w}","quit"])+"\n",text=True,capture_output=True)
        with wave.open(str(w),"rb") as f:
            return f.readframes(f.getnframes()),[list(map(int,s.split()[1:])) for s in r.stdout.splitlines() if s.startswith("R2UI ")]
    prefix=["master 800","frames 20"]
    notes=["key 7 down","frames 20","key 7 up","frames 80"]
    build_host()
    r1before,_=run("r1-before",prefix+notes)
    r2before,_=run("r2-before",prefix+tap("HOME")+notes)
    apply(root);build_host()
    r1after,_=run("r1-after",prefix+notes)
    r2after,_=run("r2-after",prefix+tap("HOME")+notes)
    assert r1before==r1after and r2before==r2after,"audio changed by panel update"
    _,rows=run("panels",prefix+["r2ui"]+screen("R1")+tap("HOME")+["r2ui"]+screen("R2")+
        ["r2set 4 300","r2set 3 600","r2set 2 500","frames 3"]+screen("R2-matched")+
        ["key 7 down","frames 20"]+screen("R2-playing")+["key 7 up"]+tap("HOME")+["r2ui"]+tap("HOME")+["r2ui"])
    assert [r[:3] for r in rows]==[[1,0,0],[0,1,0],[0,0,1],[1,0,0]],rows
    _,controls=run("controls",prefix+tap("HOME")+["r2ui","knob ALGO 1","knob SELECT 1","knob PRESET 2","knob K1 1","knob K2 -1","knob K3 2","knob K4 -2","frames 2","r2ui"]+screen("R2-controls")+tap("OCT+")+["r2ui"])
    assert controls[0][3:11]==[500,400,600,650,500,0,0,0],controls
    assert controls[1][3:11]==[520,410,590,670,480,0,1,1] and controls[2][8]==1,controls
    assert len({r[-1] for r in controls})==1,controls
    from PIL import Image
    imgs={}
    for name in ("R1","R2","R2-matched","R2-playing","R2-controls"):
        im=Image.open(work/(name+".ppm")).convert("RGB");assert im.size==(240,240)
        imgs[name]=im;im.save(work/(name+".png"))
    # With equal controls the entire five-dial region must be pixel-identical.
    assert imgs["R1"].crop((0,44,240,163)).tobytes()==imgs["R2-matched"].crop((0,44,240,163)).tobytes(),"R1/R2 geometry mismatch"
    assert imgs["R2"].crop((0,163,240,240)).tobytes()!=imgs["R2-playing"].crop((0,163,240,240)).tobytes()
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
    report=dict(ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),r1_exact=True,r2_exact=True,shared_dials_pixel_exact=True)
    (work/"panel.json").write_text(json.dumps(report,indent=2)+"\n");print(json.dumps(report,indent=2))
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("reference",type=Path);main(p.parse_args().reference.resolve())
