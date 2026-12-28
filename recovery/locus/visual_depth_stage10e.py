#!/usr/bin/env python3
"""Stage 10E: all Resonator shape controls drive shared live geometry."""
import argparse
from pathlib import Path
import boot_identity_profile as prev
sky=prev.sky
rep=sky.replace

def section(app,name,changes):
    a=app.index(("static void "+name+"(").encode())
    b=app.index(b"\n}\n",a)+3
    part=app[a:b]
    for old,new in changes:part=rep(part,old,new)
    return app[:a]+part+app[b:]

def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    # The splash's palette is independent of the existing knob/tile palette.
    app=rep(app,"static const int8_t rs_wave[64]",'''/* Splash-inspired visual-only ink, all RGB565. */
#define RS_V_JADE RGB(115,231,224)
#define RS_V_LAV RGB(188,165,247)
#define RS_V_GOLD RGB(245,211,146)
#define RS_V_ICE RGB(220,250,246)
static const int8_t rs_wave[64]''')
    app=section(app,"rs_ellipse",[
        ("int px=cx+rx,py=cy;","int px=cx+rx,py=cy;\n    uint16_t back=rs_tint(c,52),side=rs_tint(c,78);"),
        ("cv_line(px,py,x,y,c);","cv_line(px,py,x,y,i<20?back:i<40?side:c);")])
    # Scanline shading, not nested fills; max opacity remains 20 percent.
    app=section(app,"rs_membrane",[
        ("cv_rect(cx-x,cy+y,2*x+1,1,c);\n        if(y)cv_rect(cx-x,cy-y,2*x+1,1,c);",
         "cv_rect(cx-x,cy+y,2*x+1,1,rs_tint(c,85-y*45/ry));\n        if(y)cv_rect(cx-x,cy-y,2*x+1,1,rs_tint(c,85+y*15/ry));")])
    app=section(app,"draw_resonator",[
        ("rs_tint(RS_PANEL_JADE,20)","rs_tint(RS_V_JADE,20)"),
        ("int px=0,py=0;\n            for(int a=0;a<=64;a+=2){","int px=0,py=0;\n            uint16_t ink=rs_tint(j<3?RS_V_GOLD:j<6?RS_V_LAV:RS_V_JADE,j==8?94:58+j*4);\n            uint16_t back=rs_tint(ink,62);\n            for(int a=0;a<=64;a+=2){"),
        ("rs_tint(RS_PANEL_JADE,j==8?85:44+j*4)","a<=32?back:ink"),
        ("uint16_t c=rs_tint(model==1?RS_PANEL_JADE:RS_PANEL_LILAC,j==3?90:50+j*4);","uint16_t c=rs_tint(model==1?(j==3?RS_V_GOLD:RS_V_JADE):(j==3?RS_V_ICE:RS_V_LAV),j==3?98:57+j*4);\n            uint16_t faint=rs_tint(c,62);"),
        ("cv_line(px,py,x,y,c);px=x;py=y;","cv_line(px,py,x,y,a<5||a>20?faint:c);px=x;py=y;"),
        ("rs_tint(j&1?RS_PANEL_LILAC:RS_PANEL_JADE,38+j*10)","rs_tint(j==5?RS_V_GOLD:j&1?RS_V_LAV:RS_V_JADE,45+j*10)"),
        ("rs_tint(RS_PANEL_LILAC,62)","rs_tint(RS_V_LAV,62)"),
        ("rs_tint(j==pos*6/1000?RS_PANEL_CHAMP:RS_PANEL_JADE,65+e*3)","rs_tint(j==pos*6/1000?RS_V_GOLD:j&1?RS_V_LAV:RS_V_JADE,65+e*3)"),
        ("rs_tint(RS_PANEL_JADE,30)","rs_tint(RS_V_JADE,30)"),
        ("rs_tint(RS_PANEL_CHAMP,20+e*7)","rs_tint(RS_V_GOLD,20+e*7)"),
        ("cv_line(120,5,sx,sy,RS_PANEL_CHAMP);\n        rs_disk(sx,sy,2,RS_PANEL_CHAMP);","cv_line(120,5,sx,sy,RS_V_GOLD);\n        rs_disk(sx,sy,2,RS_V_GOLD);")])
    app=section(app,"draw_rs_drums",[
        ("rs_tint(j&1?RS_PANEL_CHAMP:RS_PANEL_JADE,60+e*4)","rs_tint(j<3?RS_V_GOLD:j<5?RS_V_LAV:RS_V_JADE,60+e*4)")])
    app=section(app,"draw_rs_reverb",[
        ("rs_tint(RS_PANEL_JADE,rev_active?45+e*3:23)","rs_tint(RS_V_JADE,rev_active?49+e*3:25)"),
        ("rs_tint(RS_PANEL_LILAC,rev_active?45+e*3:23)","rs_tint(RS_V_LAV,rev_active?48+e*3:24)"),
        ("rs_ellipse(120,39,78-j*9,9+j*5,j&1?jade:lilac);\n        rs_ellipse(120,39,12+j*8,33-j*3,j&1?lilac:jade);",
         "rs_ellipse(120,39,80-j*10,8+j*6,j==0?rs_tint(RS_V_ICE,rev_active?72+e:32):j&1?jade:lilac);\n        rs_ellipse(120,39,14+j*9,32-j*3,j==4?rs_tint(RS_V_GOLD,rev_active?54+e*2:25):j&1?lilac:jade);"),
        ("rs_tint(RS_PANEL_JADE,30+e*3)","rs_tint(RS_V_JADE,30+e*3)")])
    # Preserve all envelope/LFO/patch state and labels; only visual ink.
    a=app.index(b"static void draw_rs_mod(");b=app.index(b"\n}\n",a)+3
    app=app[:a]+app[a:b].replace(b"RS_PANEL_JADE",b"RS_V_JADE").replace(b"RS_PANEL_LILAC",b"RS_V_LAV").replace(b"RS_PANEL_CHAMP",b"RS_V_GOLD")+app[b:]
    app=section(app,"living_ellipse",[
        ("int px=cx+rx,py=cy;","int px=cx+rx,py=cy;\n    uint16_t back=rs_tint(c,56),side=rs_tint(c,80);"),
        ("living_line(strip,px,py,x,y,c);","living_line(strip,px,py,x,y,i<20?back:i<40?side:c);")])
    app=section(app,"living_background",[
        ("uint16_t jade=rs_tint(RS_PANEL_JADE,24),lilac=rs_tint(RS_PANEL_LILAC,24);",
         "uint16_t jade=rs_tint(RS_V_JADE,33),lilac=rs_tint(RS_V_LAV,39);"),
        ("int x=5+(j*71+t*(1+j%3))%230,y=6+(j*53+t/2+j%7)%228;\n            living_line(strip,x,y,x+2+(j%3),y,j&1?jade:lilac);",
         """int u=j%40,arm=j/40;
            int r=12+u*2+(j%3)*3,a=t+u*3+arm*32;
            int x=120+rs_sin(a+16)*r/64,y=120+rs_sin(a)*r/80;
            uint16_t c=rs_tint(j%7==0?RS_V_GOLD:j%3==0?RS_V_JADE:RS_V_LAV,28+(j%5)*9);
            living_line(strip,x,y,x+(j%3),y,c);"""),
        ("living_line(strip,px,py,x,y,j&1?jade:lilac);","living_line(strip,px,py,x,y,j==4?rs_tint(RS_V_GOLD,42):j&1?jade:lilac);"),
        ("living_line(strip,x-2,y,x+2,y,RS_PANEL_LILAC);","living_line(strip,x-2,y,x+2,y,RS_V_LAV);")])
    app=section(app,"living_resonator",[
        ("int px=0,py=0;\n            for(int a=0;a<=64;a+=2){","int px=0,py=0;\n            uint16_t ink=rs_tint(j<3?RS_V_GOLD:j<6?RS_V_LAV:RS_V_JADE,j==8?96:62+j*4),back=rs_tint(ink,62);\n            for(int a=0;a<=64;a+=2){"),
        ("rs_tint(RS_PANEL_JADE,j==8?90:54+j*4)","a<=32?back:ink"),
        ("rs_tint(RS_PANEL_CHAMP,20+e*7)","rs_tint(RS_V_GOLD,20+e*7)"),
        ("rs_tint(model==1?RS_PANEL_JADE:RS_PANEL_LILAC,55+j*5)","rs_tint(model==1?(j==3?RS_V_GOLD:RS_V_JADE):(j==3?RS_V_ICE:RS_V_LAV),55+j*5)"),
        ("rs_tint(j&1?RS_PANEL_LILAC:RS_PANEL_JADE,42+j*9)","rs_tint(j==5?RS_V_GOLD:j&1?RS_V_LAV:RS_V_JADE,49+j*9)")])
    app=section(app,"draw_living_sky",[
        ("rs_tint(RS_PANEL_LILAC,12+level)","rs_tint(j==1?RS_V_JADE:RS_V_LAV,16+level)"),
        ("rs_tint(RS_PANEL_CHAMP,20+living_drum_glow[j]*9)","rs_tint(RS_V_GOLD,20+living_drum_glow[j]*9)")])
    # Stage 10D: soft pastel ink, while keeping active/inactive control contrast.
    for old,new in (
        ("RGB(115,231,224)","RGB(146,199,194)"),
        ("RGB(188,165,247)","RGB(183,169,213)"),
        ("RGB(245,211,146)","RGB(219,200,169)"),
        ("RGB(220,250,246)","RGB(207,223,225)"),
    ):app=rep(app,old,new)
    # Keep the strike ripple at the actual impact point, but move the mallet
    # horizontally with the live panel knob even while recoiling/settled.
    app=section(app,"draw_resonator",[
        ("rs_mallet_pose(rs_res_struck?(int)rs_res_strike_pos:pos,age,rs_res_struck,&sx,&sy);",
         "rs_mallet_pose(pos,age,rs_res_struck,&sx,&sy);"),
        ("if(e)rs_ellipse(sx,51,","if(e)rs_ellipse(55+rs_res_strike_pos*130/1000,51,"),
        # FM drawing: 32 segments per loop rather than 64, same endpoints.
        ("for(int a=0;a<=64;a++){","for(int a=0;a<=64;a+=2){")])
    app=section(app,"living_resonator",[
        ("rs_mallet_pose(rs_res_struck?(int)rs_res_strike_pos:le_param[LP_RES_POS],age,rs_res_struck,&sx,&sy);",
         "rs_mallet_pose(le_param[LP_RES_POS],age,rs_res_struck,&sx,&sy);"),
        ("if(e)living_ellipse(strip,sx,120,","if(e)living_ellipse(strip,55+rs_res_strike_pos*130/1000,120,"),
        ("living_line(strip,120,74,sx,69+sy,RS_PANEL_CHAMP);","living_line(strip,120,74,sx,69+sy,RS_V_GOLD);"),
        ("living_line(strip,sx-2,69+sy,sx+2,69+sy,RS_PANEL_CHAMP);","living_line(strip,sx-2,69+sy,sx+2,69+sy,RS_V_GOLD);"),
        ("int cy=70+j*16,px=27,py=cy;","int cy=70+j*16,px=27,py=cy;\n            uint16_t ink=rs_tint(model==1?(j==3?RS_V_GOLD:RS_V_JADE):(j==3?RS_V_ICE:RS_V_LAV),55+j*5);"),
        ("living_line(strip,px,py,x,y,rs_tint(model==1?(j==3?RS_V_GOLD:RS_V_JADE):(j==3?RS_V_ICE:RS_V_LAV),55+j*5));","living_line(strip,px,py,x,y,ink);"),
        ("int px=0,py=0;\n            for(int a=0;a<=64;a++){","int px=0,py=0;\n            uint16_t ink=rs_tint(j==5?RS_V_GOLD:j&1?RS_V_LAV:RS_V_JADE,49+j*9);\n            for(int a=0;a<=64;a+=2){"),
        ("living_line(strip,px,py,x,y,rs_tint(j==5?RS_V_GOLD:j&1?RS_V_LAV:RS_V_JADE,49+j*9));","living_line(strip,px,py,x,y,ink);"),
        ("rs_tint(RS_PANEL_LILAC,68)","rs_tint(RS_V_LAV,68)"),
        ("living_ellipse(strip,x+sway,y,6,13,RS_PANEL_JADE);","living_ellipse(strip,x+sway,y,6,13,RS_V_JADE);"),
        ("rs_tint(RS_PANEL_JADE,35)","rs_tint(RS_V_JADE,35)")])
    app=section(app,"living_background",[
        ("int px=8,py=30+j*22;","int px=8,py=30+j*22;\n            uint16_t ink=j==4?rs_tint(RS_V_GOLD,42):j&1?jade:lilac;"),
        ("living_line(strip,px,py,x,y,j==4?rs_tint(RS_V_GOLD,42):j&1?jade:lilac);","living_line(strip,px,py,x,y,ink);")])
    # Replace only the foreground model renderer; both Home and Living Sky
    # use the same bounded shape/brightness/damping/position mapping.
    a=app.index(b"static void draw_resonator(void)")
    b=app.index(b"\n}\n",a)+3
    app=app[:a]+(Path(__file__).parent/"ui/reactive_resonator.inc").read_bytes()+app[b:]
    a=app.index(b"static void living_resonator(")
    b=app.index(b"\n}\n",a)+3
    app=app[:a]+b"static void living_resonator(int strip,unsigned age)\n{\n    rs_reactive_resonator(strip,age);\n}\n"+app[b:]
    files[sky.APP]=app
    return files

def verify(root,apply=False):
    if apply:
        prev.verify(root)
        for path,data in expected(root).items():(root/path).write_bytes(data)
    files=expected(root)
    for path,data in files.items():assert (root/path).read_bytes()==data,path
    baseline=prev.expected(root)
    assert set(files)==set(baseline)
    assert all(files[p]==baseline[p] for p in files if p!=sky.APP)
    git=sky.stage1.git;storage=sky.storage
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    tracked=set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines())
    assert tracked==(set(files)-{prev.LOGO})|{storage.PATH},tracked
    assert set(git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host").decode().splitlines())<={prev.LOGO}

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true")
    a=p.parse_args();verify(a.root.resolve(),a.apply)

