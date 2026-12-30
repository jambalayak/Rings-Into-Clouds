#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 11I: simplified keyboard arpeggiator and remaining patch routes."""
CORE=r"""/* Stage 11I: arpeggiator driven by the existing 48-frame audio tick.
 * Reuses four unused legacy chance settings and ls_view's retired fields.
 * No new audio engine, heap, preset bytes or static state. */
static unsigned rs_arp_tick(int32_t* note,unsigned bpm,unsigned ext,unsigned pulse,unsigned play,unsigned busy){
    const unsigned mode=(unsigned)ls_param[LS_CHANCE];
    const unsigned rate=(unsigned)ls_param[LS_RATE],oct=(unsigned)ls_param[LS_TARGET];
    const unsigned gate=(unsigned)ls_param[LS_SHAPE]-1000u;
    const unsigned config=mode|(rate<<3)|(oct<<6)|(ext<<9);
    uint32_t state=ls_view.arp_clock;
    unsigned remaining=state&4095u, hold=(state>>12)&4095u, cursor=state>>24;
    unsigned prior=ls_view.arp_raw>>16;
    ls_view.arp_raw=(ls_view.arp_raw&65535u)|(config<<16);
    if(mode==0||mode>4||rate>4||oct<1||oct>4||gate<1||gate>100||(ext&&!play)){
        ls_view.arp_clock=0;
        if(mode)ls_view.arp_gate&=~1u;
        return 0;
    }
    if(prior!=config||(le_lfo_clock_flags&LE_LFO_RESET)){remaining=hold=cursor=0;}
    uint32_t keys[4]={0};
    if(!ls_arp_collect(keys))return 0; /* producer busy: never consume torn keys */
    if(!(keys[0]|keys[1]|keys[2]|keys[3])){
        ls_view.arp_clock=0;ls_view.arp_gate&=~1u;return 0;
    }
    if(!ext||pulse){
        if(remaining)--remaining;
        if(hold)--hold;
    }
    if(!hold)ls_view.arp_gate&=~1u;
    if(!remaining&&!busy&&(!ext||pulse)){
        // Extend the unique pitch set; clamp to the existing sequencer range.
        uint32_t notes[4]={0};
        for(unsigned n=12;n<=120;n++)if(keys[n>>5]&(1u<<(n&31)))
            for(unsigned o=0;o<oct&&n+12u*o<=120;o++){
                unsigned p=n+12u*o;notes[p>>5]|=1u<<(p&31);
            }
        unsigned count=0;
        for(unsigned n=12;n<=120;n++)count+=!!(notes[n>>5]&(1u<<(n&31)));
        if(!count){ls_view.arp_clock=0;ls_view.arp_gate&=~1u;return 0;}
        unsigned span=mode==3&&count>1?2u*count-2u:count;
        unsigned idx=cursor%span;
        if(mode==2)idx=count-1u-idx;
        else if(mode==3&&idx>=count)idx=span-idx;
        else if(mode==4){
            uint32_t r=(ls_view.arp_gate>>1)+0x9e3779b9u;
            r^=r>>16;r*=0x7feb352du;r^=r>>15;r*=0x846ca68bu;r^=r>>16;
            idx=r%count;
        }
        for(unsigned n=12;n<=120;n++)if(notes[n>>5]&(1u<<(n&31))){
            if(!idx){*note=(int32_t)n;break;}--idx;
        }
        // Half, quarter, eighth, sixteenth, thirty-second, internal or 24 PPQN.
        remaining=ext?(48u>>rate):(120000u+(bpm<<rate)/2u)/(bpm<<rate);
        hold=(remaining*gate+99u)/100u;
        cursor=(cursor+1u)%span;
        ls_view.arp_gate=(ls_view.arp_gate+2u)|1u;
        ls_view.arp_clock=remaining|(hold<<12)|(cursor<<24);
        return 1;
    }
    ls_view.arp_clock=remaining|(hold<<12)|(cursor<<24);
    return 0;
}
/* Bridge raw KEY and ARP gate generations without spurious retriggers on mode switch.
 * Audio-owned state; raw onsets continue to be tracked by the existing producer. */
uint32_t ls_arp_key_snapshot(uint32_t raw){
    unsigned prev=ls_view.arp_raw&65535u;
    ls_view.arp_raw=(ls_view.arp_raw&0xffff0000u)|(raw&65535u);
    if(!ls_param[LS_CHANCE]){
        unsigned changed=(prev&65534u)!=(raw&65534u);
        ls_view.arp_gate=((ls_view.arp_gate+(changed?2u:0u))&~1u)|(raw&1u);
    }
    return ls_view.arp_gate;
}
"""
UI=r"""/* Compact Stage 11I ARP surface, four dedicated physical encoders. */
static const char* const rs_arp_modes[]={"OFF","UP","DOWN","UP/DOWN","RANDOM"};
static const char* const rs_arp_rates[]={"1/2","1/4","1/8","1/16","1/32"};
static void rs_arp_input(const fw_input_t* in){
    const int bpm=in->knob[FW_KNOB_ALGO];
    if(bpm)prm_set(S_BPM,prm_get(S_BPM)+bpm*PRM[S_BPM].step);
    static const uint8_t ids[]={LS_CHANCE,LS_RATE,LS_TARGET,LS_SHAPE};
    static const int16_t lo[]={0,0,1,1001},hi[]={4,4,4,1100};
    for(unsigned i=0;i<4;i++){
        int d=in->knob[FW_KNOB_1+i];
        if(d)ls_param[ids[i]]=project_clamp(ls_param[ids[i]]+d,lo[i],hi[i]);
    }
}
static void rs_arp_page(void){
    const int force=shown_page!=page;
    int16_t v[5]={ls_param[LS_CHANCE],ls_param[LS_RATE],ls_param[LS_TARGET],ls_param[LS_SHAPE]-1000,ls_param[LS_BPM]};
    if(force)lcd_fill(0,0,240,240,C_BG);
    if(force||panel_values[4]!=v[4]){
        cv_begin(240,24,C_BG);cv_text(4,4,&FONT_S,"Arpeggiator",C_WHITE);
        char b[15];fmt_int(b,v[4]);str_cpy(b+str_len(b)," BPM",sizeof b-str_len(b));
        rs_fit(165,4,73,b,RS_PANEL_JADE);cv_rect(0,23,240,1,C_LINE);
        cv_blit(0,0);le_prepare();panel_values[4]=v[4];
    }
    static const char* const labels[]={"MODE","RATE","OCTAVES","GATE"};
    static const int8_t lo[]={0,0,1,1},hi[]={4,4,4,100};
    for(unsigned i=0;i<4;i++){
        if(!force&&panel_values[i]==v[i])continue;
        panel_values[i]=v[i];cv_begin(120,96,C_BG);
        rs_fit(0,3,120,labels[i],C_HI);rs_knob_number(6,25,i+1,RS_PANEL_JADE);
        rs_dial(60,46,24,v[i],lo[i],hi[i],RS_PANEL_JADE,1);
        char b[15];fmt_int(b,v[i]);
        if(i==3)str_cpy(b+str_len(b),"%",sizeof b-str_len(b));
        rs_fit(0,77,120,i==0?rs_arp_modes[v[i]]:i==1?rs_arp_rates[v[i]]:b,C_WHITE);
        cv_blit((i&1u)*120,24+(i>>1)*96);le_prepare();
    }
    if(force||panel_values[5]!=v[0]){
        panel_values[5]=v[0];cv_begin(240,24,C_BG);cv_rect(0,0,240,1,C_LINE);
        rs_fit(0,5,240,v[0]?"RESONATOR / HOLD KEYS":"RESONATOR / ARP OFF",RS_PANEL_LILAC);
        cv_blit(0,216);le_prepare();
    }
}
"""
COLLECT=r"""/* Reuse the existing MIDI ownership set. The epoch protects all its words;
 * the physical-key mask plus octave is a single aligned publication. */
int ls_arp_collect(uint32_t mask[4]){
    unsigned epoch=ls_view.arp_epoch;
    if(epoch&1u)return 0;
    RING_PUBLISH();
    const volatile uint16_t* keys=midi_keys.key;
    for(unsigned j=0;j<RS_MIDI_KEYS_CAPACITY;j++){
        unsigned id=keys[j];
        if(id){unsigned n=(id-1u)&127u;if(n>=12&&n<=120)mask[n>>5]|=1u<<(n&31);}
    }
    uint32_t packed=ls_view.arp_keys;
    int octave=(int)(packed>>27)-2;
    for(unsigned k=0;k<FW_KEYS;k++)if(packed&FW_BIT(k)){
        int n=(int)(FW_KEY_BASE_NOTE+k)+12*octave;
        if(n>=12&&n<=120)mask[(unsigned)n>>5]|=1u<<((unsigned)n&31);
    }
    RING_PUBLISH();
    return epoch==ls_view.arp_epoch;
}
"""
def apply(files,sky,rep,seq_path):
    a,h,q,e=(files[p] for p in (sky.APP,sky.HEADER,seq_path,sky.ENGINE))
    # Consume only retired chance counters/visualizer fields and the old padding.
    start=h.index(b"    volatile uint8_t step;")
    end=h.index(b"} ls_view_t;",start)
    h=h[:start]+b"""    volatile uint8_t step,pattern;
    volatile uint16_t arp_epoch;
    volatile uint32_t steps;
    volatile uint32_t arp_keys,arp_gate,arp_clock,arp_raw;
"""+h[end:]
    h=rep(h,"extern ls_view_t ls_view;","""extern ls_view_t ls_view;
typedef char rs_arp_view_size[sizeof(ls_view_t)==24?1:-1];
int ls_arp_collect(uint32_t mask[4]);
uint32_t ls_arp_key_snapshot(uint32_t raw);""")
    q=rep(q,"    ls_param[LS_BPM]=110;","""    ls_param[LS_BPM]=110;
    ls_param[LS_CHANCE]=0;ls_param[LS_RATE]=3;ls_param[LS_TARGET]=1;ls_param[LS_SHAPE]=1050;""")
    q=rep(q,"uint32_t lseq_tick(int32_t* note,uint8_t* drums){",CORE+"\nuint32_t lseq_tick(int32_t* note,uint8_t* drums){")
    # Do not steal autonomous sequencer/Orbiter strums, nor modify drums or Sky.
    at=q.index(b"uint32_t lseq_tick(int32_t* note,uint8_t* drums){")
    q=q[:at]+rep(q[at:],"    return out;","""    if(rs_arp_tick(note,(unsigned)bpm,ext_mode,pulse,play,out&LE_EV_STRUM))
        out|=LE_EV_STRUM|LE_EV_PITCH;
    return out;""")
    e=rep(e,"{rs_mod_key_event,le_env_transport_snapshot","{ls_arp_key_snapshot(rs_mod_key_event),le_env_transport_snapshot")
    # Explicitly recognize marked new ARP settings; legacy chance values never enable ARP.
    a=rep(a,"    midi_ch=project_clamp(st->midi_ch,0,16);","""    int arp_valid=st->ls[LS_SHAPE]>=1001&&st->ls[LS_SHAPE]<=1100;
    ls_param[LS_CHANCE]=arp_valid?project_clamp(st->ls[LS_CHANCE],0,4):0;
    ls_param[LS_RATE]=arp_valid?project_clamp(st->ls[LS_RATE],0,4):3;
    ls_param[LS_TARGET]=arp_valid?project_clamp(st->ls[LS_TARGET],1,4):1;
    ls_param[LS_SHAPE]=arp_valid?st->ls[LS_SHAPE]:1050;
    midi_ch=project_clamp(st->midi_ch,0,16);""")
    a=rep(a,"P_HOME, P_COUNT","P_HOME, P_ARP, P_COUNT")
    a=rep(a,"    [P_HOME] = {-1,-1,-1,-1,-1,-1,-1},","    [P_HOME] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_ARP] = {-1,-1,-1,-1,-1,-1,-1},")
    a=rep(a,'"Patchbay", "LFO Sync", "Home" };','"Patchbay", "LFO Sync", "Home", "Arpeggiator" };')
    a=rep(a,"page = page == P_CHANCE ? P_ORB_MOD : P_PATCH;","page = P_ARP;")
    a=rep(a,"if(in->pressed&FW_BIT(FW_BTN_ENV))page=page==P_ENV?P_ENV_CFG:P_ENV;","if(in->pressed&FW_BIT(FW_BTN_ENV))page=page==P_ENV?P_ENV_CFG:page==P_ENV_CFG?P_PATCH:P_ENV;")
    a=rep(a,"fw_led_button(FW_BTN_ENV,page==P_ENV||page==P_ENV_CFG);","fw_led_button(FW_BTN_ENV,page==P_ENV||page==P_ENV_CFG||page==P_PATCH);")
    a=rep(a,"fw_led_button(FW_BTN_ARP, page == P_CHANCE || page == P_ORB_MOD || page==P_PATCH);","fw_led_button(FW_BTN_ARP,page==P_ARP||ls_param[LS_CHANCE]!=0);")
    a=rep(a,"static void draw_page(void)",UI+"\nstatic void draw_page(void)")
    a=rep(a,"    if(changing_page&&rs_lfo_page(page)){","""    if(changing_page&&page==P_PATCH){
        mod_src=8;unsigned i=rs_lfo_route_at(8,0);
        rs_lfo_choose(i<LE_MOD_ROUTES?mod_ui.route[i].destination:0);
    }
    if(changing_page&&rs_lfo_page(page)){""")
    a=rep(a,"    if(rs_lfo_page(page)){rs_lfo_dashboard();shown_page=page;return;}","    if(page==P_ARP){rs_arp_page();shown_page=page;return;}\n    if(rs_lfo_page(page)){rs_lfo_dashboard();shown_page=page;return;}")
    a=rep(a,"    }else if(rs_lfo_page(page)){\n        if(!changing_page)rs_lfo_input(in);","    }else if(page==P_ARP){\n        if(!changing_page)rs_arp_input(in);\n    }else if(rs_lfo_page(page)){\n        if(!changing_page)rs_lfo_input(in);")
    a=rep(a,"static void app_frame(const fw_input_t* in)",COLLECT+"\nstatic void app_frame(const fw_input_t* in)")
    a=rep(a,"    const unsigned midi_onset=midi_in();","""    ++ls_view.arp_epoch;RING_PUBLISH();
    const unsigned midi_onset=midi_in();
    RING_PUBLISH();++ls_view.arp_epoch;""")
    a=rep(a,"        if (type == 0x90u && m.d2)","        if (type == 0x90u && m.d2&&!ls_param[LS_CHANCE])")
    a=rep(a,"    le_mod_keys((musical_keys&&in->keys)||rs_midi_keys_gate(&midi_keys),","""    ls_view.arp_keys=(musical_keys?in->keys&0x07ffffffu:0u)|((uint32_t)(key_oct+2)<<27);
    le_mod_keys((musical_keys&&in->keys)||rs_midi_keys_gate(&midi_keys),""")
    a=rep(a,"            if (in->keys_pressed & FW_BIT(k))\n                play_key(k);","            if ((in->keys_pressed & FW_BIT(k))&&!ls_param[LS_CHANCE])\n                play_key(k);")
    files[sky.APP],files[sky.HEADER],files[seq_path],files[sky.ENGINE]=a,h,q,e
