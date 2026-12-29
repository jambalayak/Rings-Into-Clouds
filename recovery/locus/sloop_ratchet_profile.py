#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 10N: independent standard melody/drum step ratchets, no new storage."""
SEQ="firmware/apps/locus/locus_seq.c"

def apply(files,sky,rep):
    header,seq,app=(files[p] for p in (sky.HEADER,SEQ,sky.APP))
    header=rep(header,"extern volatile uint8_t ls_drums[LS_PATTERNS][LS_STEPS];", """extern volatile uint8_t ls_drums[LS_PATTERNS][LS_STEPS];
/* Existing three note bits plus two independent two-bit counts (stored n-1). */
#define LS_MELODY_RAT_SHIFT 3u
#define LS_DRUM_RAT_SHIFT 5u
#define LS_MELODY_RAT_MASK (3u<<LS_MELODY_RAT_SHIFT)
#define LS_DRUM_RAT_MASK (3u<<LS_DRUM_RAT_SHIFT)
#define LS_RAT_COUNT(f,shift) (1u+(((unsigned)(f)>>(shift))&3u))""")
    seq=rep(seq,"        if(!ext_mode)step_phase+=steps_per_s*TICK_S/dur;", """        const float prior_phase=step_phase;
        if(!ext_mode)step_phase+=steps_per_s*TICK_S/dur;""")
    seq=rep(seq,"            ls_view.step=(uint8_t)step_i;ls_view.pattern=(uint8_t)playing_pat;ls_view.steps++;\n        }", """            ls_view.step=(uint8_t)step_i;ls_view.pattern=(uint8_t)playing_pat;ls_view.steps++;
        }else if(step_i>=0&&(!ext_mode||pulse)){
            const ls_step_t* s=&ls_pat[playing_pat].step[step_i];
            const unsigned mn=LS_RAT_COUNT(s->flags,LS_MELODY_RAT_SHIFT);
            const unsigned dn=LS_RAT_COUNT(s->flags,LS_DRUM_RAT_SHIFT);
            /* External ratchets quantize to the six MIDI clocks per step. */
            const unsigned tick=(ext_sub+5u)%6u;
            if(mn>1u&&(s->flags&LS_ON)&&
               (ext_mode?(tick*mn/6u>(tick-1u)*mn/6u):
               ((unsigned)(step_phase*mn)>(unsigned)(prior_phase*mn)))){
                standard=LE_EV_STRUM;pitch_standard=s->note;
                if(s->flags&LS_ACCENT)standard|=LE_EV_ACCENT;
                if(s->flags&LS_GRAIN)standard|=LE_EV_GRAIN;
                env_step_due=1;
            }
            if(dn>1u&&(ext_mode?(tick*dn/6u>(tick-1u)*dn/6u):
               ((unsigned)(step_phase*dn)>(unsigned)(prior_phase*dn))))
                standard_drums=ls_drums[playing_pat][step_i];
        }""")
    app=rep(app,"ls_pat[i].step[j].flags&=LS_ON|LS_ACCENT|LS_GRAIN;",
        "ls_pat[i].step[j].flags&=LS_ON|LS_ACCENT|LS_GRAIN|LS_MELODY_RAT_MASK|LS_DRUM_RAT_MASK;")
    app=rep(app,"s->flags = (uint8_t)((s->flags & LS_ON) | (uint32_t)v << 1);",
        "s->flags = (uint8_t)((s->flags & (LS_ON|LS_MELODY_RAT_MASK|LS_DRUM_RAT_MASK)) | (uint32_t)v << 1);")
    app=rep(app,"        if(k==0&&held){", """        if(k==2&&held){
            const unsigned shift=drums?LS_DRUM_RAT_SHIFT:LS_MELODY_RAT_SHIFT;
            for(int j=0;j<16;j++)if(held&(1u<<j)){
                sel_step=step_page*16+j;
                ls_step_t* s=&p->step[sel_step];
                int n=(int)LS_RAT_COUNT(s->flags,shift)+d;
                n=n<1?1:n>4?4:n;
                s->flags=(uint8_t)((s->flags&~(3u<<shift))|((unsigned)(n-1)<<shift));
            }
        }else if(k==0&&held){""")
    app=rep(app,"            if(drums)ls_drums[pat][i]&=(uint8_t)~(1u<<drum_lane);\n            else p->step[i].flags&=(uint8_t)~LS_ON;",
        """            if(drums){ls_drums[pat][i]&=(uint8_t)~(1u<<drum_lane);
                if(!ls_drums[pat][i])p->step[i].flags&=(uint8_t)~LS_DRUM_RAT_MASK;
            }else p->step[i].flags&=(uint8_t)~(LS_ON|LS_MELODY_RAT_MASK);""")
    app=rep(app,"const unsigned v=drums?ls_drums[pat][i]:", "const unsigned v=drums?((unsigned)ls_drums[pat][i]|((unsigned)(p->step[i].flags&LS_DRUM_RAT_MASK)<<8)):")
    app=rep(app,"                if(i==playing)cv_rect", """                if(on){
                    unsigned n=LS_RAT_COUNT(s->flags,drums?LS_DRUM_RAT_SHIFT:LS_MELODY_RAT_SHIFT);
                    for(unsigned r=1;r<n;r++)cv_rect(x+1+(int)(8u*r/n),y+2,1,h-4,C_BG);
                }
                if(i==playing)cv_rect""")
    app=rep(app,'            cv_text(158,76,&FONT_S,"HOLD: K1",C_GRAY);', """            cv_text(118,76,&FONT_S,"x",C_GRAY);
            fmt_int(num,LS_RAT_COUNT(p->step[pick].flags,drums?LS_DRUM_RAT_SHIFT:LS_MELODY_RAT_SHIFT));
            cv_text(126,76,&FONT_S,num,RS_PANEL_CHAMP);
            rs_fit(143,76,96,"HOLD K1/K3",C_GRAY);""")
    # The grid has its own dirty signature; update it on the same frame as
    # the encoder readout rather than waiting for the visualizer cadence.
    app=rep(app,"    if (shown_page != page || frame_n % 3u == 0u) {",
        "    if (shown_page != page || page==P_SEQ || page==P_DRUM_SEQ || frame_n % 3u == 0u) {")
    # Contextual knob display. Match sentinel exclusively to sequencer K3.
    app=rep(app,"        const int32_t v = id >= 0 ? prm_get(id) : 0;",
        """        const int32_t v = (s==5&&(page==P_SEQ||page==P_DRUM_SEQ)&&panel_values[13])?
            1000+(int32_t)LS_RAT_COUNT(ed_pat()->step[sel_step].flags,page==P_DRUM_SEQ?LS_DRUM_RAT_SHIFT:LS_MELODY_RAT_SHIFT):
            id >= 0 ? prm_get(id) : 0;""")
    app=rep(app,"        prm_text(value,id,v);", """        const int rat=slot==5&&(page==P_SEQ||page==P_DRUM_SEQ)&&v>=1001;
        if(rat){v-=1000;l="RATCH";fmt_int(value,v);}
        else prm_text(value,id,v);""")
    # K3 dial range is 1..4 when a step is held, ordinary swing otherwise.
    app=rep(app,"rs_dial(w/2,30,10,v,p->lo,p->hi,accent,key!=0);","rs_dial(w/2,30,10,v,rat?1:p->lo,rat?4:p->hi,accent,key!=0);")
    files[sky.HEADER],files[SEQ],files[sky.APP]=header,seq,app
