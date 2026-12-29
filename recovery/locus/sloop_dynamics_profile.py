#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 10O: SLOOP-style held K2 dynamics, no new pattern fields."""
SEQ="firmware/apps/locus/locus_seq.c"

def apply(files,sky,rep):
    header,seq,app,engine=(files[p] for p in (sky.HEADER,SEQ,sky.APP,sky.ENGINE))
    header=rep(header,"#define LS_DRUM_RAT_SHIFT 5u","#define LS_DRUM_RAT_SHIFT 5u\n#define LS_DRUM_ACCENT 128u\n#define LE_EV_DRUM_ACCENT 16u /* standard drum hit only */")
    # A separate output bit is only emitted for actual Standard drum hits;
    # the shared melody accent and Orbiter's timing remain untouched.
    seq=rep(seq,"    if(out&(LE_EV_STRUM|LE_EV_PITCH)){",
        """    if(*drums&&drum_src==RS_DRUM_STANDARD&&step_i>=0&&
       (ls_pat[playing_pat].step[step_i].flags&LS_DRUM_ACCENT))
        out|=LE_EV_DRUM_ACCENT;
    if(out&(LE_EV_STRUM|LE_EV_PITCH)){""")
    engine=rep(engine,"if((drum_step & (1u<<j)) && !lt->drum_velocity[j]) lt->drum_velocity[j]=100;",
        "if((drum_step & (1u<<j)) && !lt->drum_velocity[j]) lt->drum_velocity[j]=(f&LE_EV_DRUM_ACCENT)?127:100;")
    app=rep(app,"ls_pat[i].step[j].flags&=LS_ON|LS_ACCENT|LS_GRAIN|LS_MELODY_RAT_MASK|LS_DRUM_RAT_MASK;",
        "ls_pat[i].step[j].flags&=LS_ON|LS_ACCENT|LS_GRAIN|LS_MELODY_RAT_MASK|LS_DRUM_RAT_MASK|LS_DRUM_ACCENT;")
    app=rep(app,"(LS_ON|LS_MELODY_RAT_MASK|LS_DRUM_RAT_MASK))","(LS_ON|LS_MELODY_RAT_MASK|LS_DRUM_RAT_MASK|LS_DRUM_ACCENT))")
    app=rep(app,"        if(k==2&&held){", """        if(k==1&&held){
            const unsigned mask=drums?LS_DRUM_ACCENT:LS_ACCENT;
            for(int j=0;j<16;j++)if(held&(1u<<j)){
                sel_step=step_page*16+j;
                if(d>0)p->step[sel_step].flags|=(uint8_t)mask;
                else p->step[sel_step].flags&=(uint8_t)~mask;
            }
        }else if(k==2&&held){""")
    app=rep(app,"if(!ls_drums[pat][i])p->step[i].flags&=(uint8_t)~LS_DRUM_RAT_MASK;",
        "if(!ls_drums[pat][i])p->step[i].flags&=(uint8_t)~(LS_DRUM_RAT_MASK|LS_DRUM_ACCENT);")
    app=rep(app,"~(LS_ON|LS_MELODY_RAT_MASK);","~(LS_ON|LS_MELODY_RAT_MASK|LS_ACCENT);")
    app=rep(app,"p->step[i].flags&LS_DRUM_RAT_MASK","p->step[i].flags&(LS_DRUM_RAT_MASK|LS_DRUM_ACCENT)")
    app=rep(app,"                if(i==playing)cv_rect", """                if(on&&drums&&(s->flags&LS_DRUM_ACCENT))
                    cv_rect(x+1,y+1,8,1,C_WHITE);
                if(i==playing)cv_rect""")
    app=rep(app,'"HOLD K1/K3"','"HOLD K1-3"')
    app=rep(app,"        const int32_t v = (s==5&&(page==P_SEQ||page==P_DRUM_SEQ)&&panel_values[13])?",
        """        const int32_t v = (s==4&&(page==P_SEQ||page==P_DRUM_SEQ)&&panel_values[13])?
            1001+!!(ed_pat()->step[sel_step].flags&(page==P_DRUM_SEQ?LS_DRUM_ACCENT:LS_ACCENT)):
            (s==5&&(page==P_SEQ||page==P_DRUM_SEQ)&&panel_values[13])?""")
    app=rep(app,"        const int rat=slot==5&&(page==P_SEQ||page==P_DRUM_SEQ)&&v>=1001;",
        """        const int dyn=slot==4&&(page==P_SEQ||page==P_DRUM_SEQ)&&v>=1001;
        const int rat=slot==5&&(page==P_SEQ||page==P_DRUM_SEQ)&&v>=1001;""")
    app=rep(app,"        if(rat){v-=1000;l=\"RATCH\";fmt_int(value,v);}",
        """        if(dyn){v-=1001;l=page==P_DRUM_SEQ?"LEVEL":"VEL";str_cpy(value,v?"ACCENT":"NORM",sizeof value);}
        else if(rat){v-=1000;l="RATCH";fmt_int(value,v);}""")
    app=rep(app,"rat?1:p->lo,rat?4:p->hi","dyn?0:rat?1:p->lo,dyn?1:rat?4:p->hi")
    files[sky.HEADER],files[SEQ],files[sky.APP],files[sky.ENGINE]=header,seq,app,engine
