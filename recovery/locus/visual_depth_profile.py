#!/usr/bin/env python3
"""Stage 10I: open DIN-family typography across the on-device interface."""
import argparse
import base64
import hashlib
import re
from pathlib import Path
import visual_depth_stage10h as prev
import sloop_sequence_ui as seq_ui
import sloop_ratchet_profile as ratchet
import sloop_dynamics_profile as dynamics
import sloop_routing_profile as routing
import orbiter_routing_page as orb_pages
import orbiter_output_profile as orb_outputs
import sequencer_edit_profile as seq_edit
import lfo_dashboard_profile as lfo_dash
import arpeggiator_profile as arp
sky=prev.sky
rep=sky.replace
FONT_GEN="tools/gen_font.py"
FONT="assets/fonts/D-DIN.ttf"
OFL="assets/fonts/D-DIN-OFL.txt"
FONTLOG="assets/fonts/D-DIN-FONTLOG.txt"
ASSETS={FONT,OFL,FONTLOG}
FONT_SHA="705bece88e33c8f86d0ace0c7d93ee143b745cba7a99643753a4f91c3c22e204"

def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    # Only page titles are recased. Acronyms stay uppercase; parameter
    # labels, enum values, mode names and units retain their earlier case.
    a=app.index(b"static const char* const PAGE_TITLE[P_COUNT]")
    b=app.index(b"};",a)+2
    block=app[a:b]
    def title(m):
        value=m.group(1).decode()
        return ('"'+ ' '.join(w if w in ("ENV","LFO","MIDI","FX") else w.capitalize() for w in value.split(" "))+'"').encode()
    app=app[:a]+re.sub(rb'"([^"]*)"',title,block)+app[b:]
    app=rep(app,'"SKY: GRANULAR AUDIO PROCESSOR"','"Sky: Granular Audio Processor"')
    app=rep(app,'cv_text(4,4,&FONT_S,"ORBITER",C_WHITE);','cv_text(4,4,&FONT_S,"Orbiter",C_WHITE);')
    app=rep(app,'cv_text(6,4,&FONT_S,"OVERVIEW",C_WHITE);','cv_text(6,4,&FONT_S,"Overview",C_WHITE);')
    # The last hand-drawn text (tiny encoder numbers and octave hint) uses
    # the same DIN family as the other screen text. Keep badge geometry.
    a=app.index(b"static void rs_knob_number(")
    b=app.index(b"static void draw_slot(",a)
    app=app[:a]+b'''static void rs_knob_number(int x,int y,unsigned k,uint16_t color)
{
    char n[2]={(char)('0'+k),0};
    cv_text(x,y,&FONT_T,n,color);
}
static void rs_oct_hint(uint16_t ink){
    const char* hint="OCT +/- (or hold)";
    cv_text((120-text_w(&FONT_T,hint))/2,0,&FONT_T,hint,ink);
}
'''+app[b:]
    # Stage 10J: scale only the Resonator view and expand control rows.
    app=rep(app,"if(strip<0)cv_line(x0,y0,x1,y1,c);","if(strip<0)cv_line(24+x0*4/5,y0*4/5,24+x1*4/5,y1*4/5,c);")
    app=rep(app,"if(strip<0)rs_ellipse(x,y,rx,ry,c);","if(strip<0)rs_ellipse(24+x*4/5,y*4/5,rx*4/5,ry*4/5,c);")
    app=rep(app,"if(strip<0)rs_membrane(120,51,rx,ry,","if(strip<0)rs_membrane(120,51*4/5,rx*4/5,ry*4/5,")
    app=rep(app,"if(strip<0)rs_disk(sx,sy,2,RS_V_GOLD);","if(strip<0)rs_disk(24+sx*4/5,sy*4/5,2,RS_V_GOLD);")
    app=rep(app,"cv_begin(240,VIS_H,C_BG);\n    rs_reactive_resonator(-1,rs_res_age());\n    cv_blit(0,VIS_Y);","cv_begin(240,77,C_BG);\n    rs_reactive_resonator(-1,rs_res_age());\n    cv_blit(0,163);")
    app=rep(app,"else if(slot<4){x=(slot-2)*120;y=44;w=120;h=50;}\n        else{x=(slot-4)*80;y=94;w=80;h=50;}","else if(slot<4){x=(slot-2)*120;y=44;w=120;h=60;}\n        else{x=(slot-4)*80;y=104;w=80;h=59;}")
    app=rep(app,"cv_text((120-text_w(&FONT_T,hint))/2,0,&FONT_T,hint,ink);","cv_text((120-text_w(&FONT_S,hint))/2,0,&FONT_S,hint,C_WHITE);\n    (void)ink;")
    app=rep(app,"rs_dial(25,29,16,v,p->lo,p->hi,accent,1);\n            rs_fit(53,11,w-55,\"FREQ\",text);\n            rs_fit(53,31,w-55,value,hot?RS_PANEL_CHAMP:val);","rs_dial(25,37,16,v,p->lo,p->hi,accent,1);\n            rs_fit(53,19,w-55,\"FREQ\",text);\n            rs_fit(53,39,w-55,value,hot?RS_PANEL_CHAMP:val);")
    app=rep(app,"int cx=slot<4?27:15, cy=25;","int cx=slot<4?27:15, cy=slot==3?37:31;")
    app=rep(app,"rs_fit(tx,4,w-tx-2,l,text);\n            rs_fit(tx,27,w-tx-2,value,val);","rs_fit(tx,slot==3?19:8,w-tx-2,l,text);\n            rs_fit(tx,slot==3?39:34,w-tx-2,value,val);")
    # Stage 10L: the reverb tile is a function of quantized wet energy,
    # send meters and active flag only. Avoid continuous LCD DMA for an
    # unchanged tile (especially at idle or a low send). Page re-entry
    # always redraws; the normal draw_page/le_prepare cadence is retained.
    a=app.index(b"static void draw_rs_reverb(void)")
    b=app.index(b"\n}",a)+2
    tile=app[a:b]
    tile=rep(tile,"    cv_begin(240,VIS_H,C_BG);\n","")
    tile=rep(tile,"    const int rev_active=le_master_amount||le_drum_send||wet;",
        """    const int res=le_master_amount, drum=le_drum_send;
    const int rev_active=res||drum||wet;
    const int a=res*60/1000,b=drum*60/1000;
    const uint32_t signature=(uint32_t)e|((uint32_t)rev_active<<5)|
        ((uint32_t)a<<6)|((uint32_t)b<<12);
    /* Sky/Orbiter panel cache is unused on this page and invalidated
     * on page changes; share two entries rather than allocate RAM. */
    if(shown_page==page && panel_values[0]==(int16_t)(signature&4095u) &&
        panel_values[1]==(int16_t)(signature>>12))return;
    panel_values[0]=(int16_t)(signature&4095u);
    panel_values[1]=(int16_t)(signature>>12);
    cv_begin(240,VIS_H,C_BG);""")
    tile=rep(tile,"    int a=le_master_amount*60/1000,b=le_drum_send*60/1000;\n","")
    app=app[:a]+tile+app[b:]
    app=seq_ui.apply(app,rep)
    files[sky.APP]=app
    ratchet.apply(files,sky,rep)
    dynamics.apply(files,sky,rep)
    files[sky.APP]=routing.apply(files[sky.APP],rep)
    files[sky.APP]=orb_pages.apply(files[sky.APP],rep)
    orb_outputs.apply(files,sky,rep,ratchet.SEQ)
    files[sky.APP]=seq_edit.apply(files[sky.APP],rep)
    files[sky.APP]=lfo_dash.apply(files[sky.APP],rep)
    arp.apply(files,sky,rep,ratchet.SEQ)
    fontdir=Path(__file__).parent/"fonts"
    data=base64.b64decode("".join((fontdir/"D-DIN.ttf.b64").read_text().split()),validate=True)
    assert hashlib.sha256(data).hexdigest()==FONT_SHA
    files[FONT]=data
    files[OFL]=(fontdir/"D-DIN-OFL.txt").read_bytes()
    files[FONTLOG]=(fontdir/"D-DIN-FONTLOG.txt").read_bytes()
    git=sky.stage1.git
    gen=git(root,"show",f"HEAD:{FONT_GEN}")
    gen=rep(gen,'SIZES = [("S", "ter-u16n.bdf", 16, 1, True, 32, 255),   # Latin-1 (Hügelton needs the umlaut)\n         ("L", "ter-u16n.bdf", 16, 2, True, 32, 95)]   # values / titles: digits, signs, capitals',
        '''# D-DIN original font from Datto/Monotype, SIL OFL 1.1.
# S retains the old 16px row height; L shares its 2x raster; T is compact UI text.
SIZES = [("S", "D-DIN.ttf", 15, 1, False, 32, 255),
         ("L", "D-DIN.ttf", 15, 2, False, 32, 95),
         ("T", "D-DIN.ttf", 9, 1, False, 32, 126),
         ("O", "D-DIN.ttf", 12, 1, False, 32, 90)]''')
    gen=rep(gen,'font = ImageFont.truetype(str(FONTS / ttf), px)\n    feats = None if pixel else ["tnum"]',
        'font = ImageFont.truetype(str(FONTS / ttf), px, layout_engine=ImageFont.Layout.BASIC)\n    feats = None')
    gen=rep(gen,'    glyphs = []\n    for c in range(first, last + 1):\n        ch = chr(c)\n        adv = int(round(font.getlength(ch, features=feats)))\n        bw = adv + 2 * PAD',
        '''    glyphs = []
    # D-DIN's figures are proportional even when tnum is requested.
    # Allocate equal-width advances so rapidly changing values do not jitter.
    digit_adv = max(int(round(font.getlength(d, features=feats))) for d in "0123456789")
    for c in range(first, last + 1):
        ch = "?" if 127 <= c <= 159 else chr(c)
        # Compact face is only for the four badge digits and octave hint.
        # Keep the lookup indices stable, but omit glyphs never used by FONT_T.
        if px == 9 and ch not in "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ :+/-()orhld?":
            glyphs.append((0, 0, []))
            continue
        # Shared 12px Orbiter face for compact generator labels, headings and both destination rows.
        if px == 12 and ch not in "0123456789 ABCDEFGHIJKLMNOPQRSTUVWXYZ:/+-#().%&":
            glyphs.append((0, 0, []))
            continue
        natural_adv = int(round(font.getlength(ch, features=feats)))
        adv = 1 if px == 12 and ch == " " else digit_adv if ch in "0123456789" else natural_adv
        bw = adv + 2 * PAD''')
    gen=rep(gen,'ImageDraw.Draw(img).text((PAD, 0), ch, font=font, fill=255, features=feats)',
        'ImageDraw.Draw(img).text((PAD+(adv-natural_adv)//2, 0), ch, font=font, fill=255, features=feats)')
    gen=rep(gen,'if scale > 1 and pixel and base is not None:', 'if scale > 1 and base is not None:')
    files[FONT_GEN]=gen
    return files

def verify(root,apply=False):
    if apply:
        prev.prev.prev.prev.prev.verify(root)
        for path,data in expected(root).items():
            (root/path).parent.mkdir(parents=True,exist_ok=True)
            (root/path).write_bytes(data)
    files=expected(root)
    for path,data in files.items():assert (root/path).read_bytes()==data,path
    baseline=prev.expected(root)
    assert set(files)==set(baseline)|ASSETS|{FONT_GEN}
    assert all(files[p]==baseline[p] for p in baseline if p not in {sky.APP,sky.HEADER,ratchet.SEQ,sky.ENGINE})
    git=sky.stage1.git;storage=sky.storage;logo=prev.prev.prev.prev.prev.LOGO
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    tracked=set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host","assets").decode().splitlines())
    assert tracked==(set(files)-{logo}-ASSETS)|{storage.PATH},tracked
    untracked=set(git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host","assets").decode().splitlines())
    assert untracked<={logo}|ASSETS,untracked

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true")
    a=p.parse_args();verify(a.root.resolve(),a.apply)
