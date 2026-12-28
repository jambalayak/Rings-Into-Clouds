#!/usr/bin/env python3
"""Stage 10H: frequency dial and Living Sky as the second HOME page."""
import argparse
from pathlib import Path
import visual_depth_stage10g as prev
sky=prev.sky
rep=sky.replace

def expected(root):
    files=prev.expected(root)
    app=files[sky.APP]
    # Full hint in a small 5x7 pixel face, in one line above the dial.
    # The normal 16px font would exceed the 120px tile width.
    app=rep(app,"static void draw_slot(int slot,int id,int32_t v)", """static void rs_oct_hint(uint16_t ink){
    /* OCT +/- (or hold), 17 glyphs, 5 pixels wide plus spacing. */
    static const uint8_t glyph[17][7]={
        {14,17,17,17,17,17,14}, {14,17,16,16,16,17,14}, {31,4,4,4,4,4,4},
        {0,0,0,0,0,0,0}, {0,4,4,31,4,4,0}, {1,1,2,4,8,16,16},
        {0,0,0,31,0,0,0}, {0,0,0,0,0,0,0}, {2,4,8,8,8,4,2},
        {0,0,14,17,17,17,14}, {0,0,22,25,16,16,16}, {0,0,0,0,0,0,0},
        {16,16,22,25,17,17,17}, {0,0,14,17,17,17,14}, {12,4,4,4,4,4,14},
        {1,1,13,19,17,19,13}, {8,4,2,2,2,4,8}
    };
    for(unsigned i=0;i<17;i++)for(unsigned y=0;y<7;y++)for(unsigned x=0;x<5;x++)
        if(glyph[i][y]&(16u>>x))cv_rect(9+(int)(6*i+x),1+(int)y,1,1,ink);
}
static void draw_slot(int slot,int id,int32_t v)""")
    app=rep(app,'''cv_text(1,4,&FONT_S,"OCT +/-",accent);
            rs_fit(57,4,w-59,"FREQ",text);
            rs_fit(1,27,w-2,value,hot?RS_PANEL_CHAMP:val);''',
        '''rs_oct_hint(accent);
            rs_dial(25,29,16,v,p->lo,p->hi,accent,1);
            rs_fit(53,11,w-55,"FREQ",text);
            rs_fit(53,31,w-55,value,hot?RS_PANEL_CHAMP:val);''')
    # HOME: instrument panel -> combined visualiser -> instrument panel.
    # HOME from elsewhere always returns to the instrument panel.
    app=rep(app,"/* HOME always opens the same Resonator screen. */\n                page=P_RES;",
        """/* HOME cycles Resonator and Living Sky, defaulting to Resonator from elsewhere. */
                if(page==P_RES){page=P_VIS;avis_start(in->ms);}
                else page=P_RES;""")
    app=rep(app,"""        if (page == P_VIS)
            page = P_GLOBAL;
        else if (page == P_GLOBAL)
            page = P_HOME;
        else if (page == P_HOME)
            page = page_back;
        else {
            page_back = page;
            page = P_VIS;
            avis_start(in->ms);
        }
    }
    if (page != P_VIS && page != P_GLOBAL && page != P_HOME)
        page_back = page;""",
        """        if (page == P_GLOBAL)
            page = P_HOME;
        else if (page == P_HOME)
            page = page_back;
        else {
            page_back = page;
            page = P_GLOBAL;
        }
    }
    if (page != P_GLOBAL && page != P_HOME)
        page_back = page;""")
    app=rep(app,"fw_led_button(FW_BTN_HOME, page == P_RES);","fw_led_button(FW_BTN_HOME, page == P_RES || page == P_VIS);")
    app=rep(app,"fw_led_button(FW_BTN_GLO, page == P_VIS || page == P_GLOBAL || page == P_HOME);","fw_led_button(FW_BTN_GLO, page == P_GLOBAL || page == P_HOME);")
    files[sky.APP]=app
    return files

def verify(root,apply=False):
    if apply:
        prev.prev.prev.prev.verify(root)
        for path,data in expected(root).items():(root/path).write_bytes(data)
    files=expected(root)
    for path,data in files.items():assert (root/path).read_bytes()==data,path
    baseline=prev.expected(root)
    assert set(files)==set(baseline)
    assert all(files[p]==baseline[p] for p in files if p!=sky.APP)
    git=sky.stage1.git;storage=sky.storage;logo=prev.prev.prev.prev.LOGO
    assert (root/storage.PATH).read_bytes()==git(root,"show",f"HEAD:{storage.PATH}").replace(storage.OLD,storage.NEW)
    tracked=set(git(root,"diff","--name-only","HEAD","--","firmware","third_party","tools","host").decode().splitlines())
    assert tracked==(set(files)-{logo})|{storage.PATH},tracked
    assert set(git(root,"ls-files","--others","--exclude-standard","--","firmware","third_party","tools","host").decode().splitlines())<={logo}

if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("root",type=Path);p.add_argument("--apply",action="store_true")
    a=p.parse_args();verify(a.root.resolve(),a.apply)
