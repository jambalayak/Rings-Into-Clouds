#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 11E: unattenuated explicit Orbiter CV routing; retire global MOD."""
import re
from orbiter_random_profile import RANDOM, CORE, GRAPH

PACK=r"""
/* Low two bits retain shared sequencer source. Zero is a legacy migration
 * sentinel, never a selectable route. All existing explicit IDs stay fixed. */
enum { ORB_LEGACY_ZERO, ORB_OFF, ORB_STRUM, ORB_SKY, ORB_ENV, ORB_CLOCK,
       ORB_RANDOM_DRUM, ORB_KICK };
static inline unsigned rs_orb_source(unsigned id) {
    return (unsigned)orb_param[id]&3u;
}
/* Panel order only: T1 T2 T3 Y X1 X2 X3. Storage/DSP IDs stay T1 T2 T3 X1 X2 X3 Y. */
static inline unsigned rs_orb_panel_output(unsigned slot) {
    return slot<3?slot:slot==3?6:slot-1;
}
static inline unsigned rs_orb_word(unsigned output) {
    return output<3?OP_STRUM:output<6?OP_PITCH:OP_DRUM;
}
static inline unsigned rs_orb_shift(unsigned output) {
    return 2u+4u*(output<3?output:output<6?output-3:0);
}
static inline unsigned rs_orb_default_dest(unsigned output) {
    return output==0?ORB_STRUM:output==1?ORB_CLOCK:output==3?2u:ORB_OFF;
}
static inline unsigned rs_orb_normalize_dest(unsigned output,unsigned dest) {
    if(!dest)return rs_orb_default_dest(output);
    return output<3&&dest==15?ORB_OFF:dest;
}
static inline unsigned rs_orb_dest(unsigned output) {
    unsigned d=((unsigned)orb_param[rs_orb_word(output)]>>rs_orb_shift(output))&15u;
    return rs_orb_normalize_dest(output,d);
}
static inline void rs_orb_set_dest(unsigned output,unsigned dest) {
    unsigned id=rs_orb_word(output),shift=rs_orb_shift(output);
    dest=rs_orb_normalize_dest(output,dest&15u);
    orb_param[id]=(int16_t)(((unsigned)orb_param[id]&~(15u<<shift))|(dest<<shift));
}
/* Secondary IDs use the unused high nibble of seven 0..1000 controls.
 * Legacy presets have zero high bits, meaning an unpatched second route.
 * All control reads and writes mask those bits; the project layout is unchanged. */
static inline unsigned rs_orb_second(unsigned output) {
    unsigned d=((unsigned)orb_param[OP_RATE+output]>>10)&15u;
    return !d||(output<3&&d==15)?ORB_OFF:d;
}
static inline unsigned rs_orb_control(unsigned id) {
    return (unsigned)orb_param[id]&1023u;
}
static inline void rs_orb_set_control(unsigned id,unsigned value) {
    orb_param[id]=(int16_t)(((unsigned)orb_param[id]&0x3c00u)|(value&1023u));
}

/* Factory scale voltage/weight data from Mutable Instruments Marbles
 * settings.cc and thresholds from random/quantizer.cc, pin f4cfa7697095a28d292bff758beb51deb49b5a86.
 * Copyright 2015 Emilie Gillet.
 * 
 * Author: Emilie Gillet (emilie.o.gillet@gmail.com)
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 * 
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 * 
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 * 
 * Integer cents and stateless nearest-degree lookup adapted for the FM-1
 * control-rate CV domain. No upstream UI or audio is copied.
 */
enum { RS_ORB_SCALE_COUNT=6 };
static const uint8_t rs_orb_scale_count[]={12,12,12,7,12,12};
static const uint16_t rs_orb_scale_cents[6][12]={
 {0,100,200,300,400,500,600,700,800,900,1000,1100},
 {0,100,200,300,400,500,600,700,800,900,1000,1100},
 {0,100,200,300,400,500,600,700,800,900,1000,1100},
 {0,153,315,552,706,848,1058},
 {0,90,204,316,386,498,590,702,792,906,1017,1088},
 {0,90,204,316,386,498,590,702,792,906,1017,1088}
};
static const uint8_t rs_orb_scale_weight[6][12]={
 {255,16,96,24,128,64,8,192,16,96,24,128},
 {255,16,96,128,8,64,4,192,96,16,128,16},
 {255,4,96,4,4,140,4,192,4,96,4,4},
 {255,128,32,8,192,64,16},
 {255,128,4,4,128,64,4,192,64,4,4,64},
 {255,4,128,64,4,128,4,192,4,64,128,4}
};
/* Drum source bits 0..1 and Y route bits 2..5 are unchanged.
 * Bits 6..8 hold scale+1; legacy zero means unquantized centre & Major. */
static inline unsigned rs_orb_scale(void){
    unsigned v=((unsigned)orb_param[OP_DRUM]>>6)&7u;
    return v>=1&&v<=6?v-1:0;
}
static inline void rs_orb_set_scale(unsigned v){
    if(v>=6)v=5;
    orb_param[OP_DRUM]=(int16_t)(((unsigned)orb_param[OP_DRUM]&63u)|((v+1u)<<6));
}
static inline void rs_orb_migrate_scale(void){
    unsigned v=((unsigned)orb_param[OP_DRUM]>>6)&7u;
    if(!v||v>6){rs_orb_set_scale(0);rs_orb_set_control(OP_STEPS,500);}
}
static inline unsigned rs_orb_steps_level(unsigned v){
    if(v<=500)return 0;
    if(v>1000)v=1000;
    return ((v-500)*7u+250u)/500u;
}
static inline unsigned rs_orb_scale_mask(unsigned scale,unsigned level){
    static const uint8_t thresholds[]={0,0,16,32,64,128,192,255};
    unsigned m=0;
    for(unsigned i=0;i<rs_orb_scale_count[scale];i++)
        if(rs_orb_scale_weight[scale][i]>=thresholds[level])m|=1u<<i;
    return m;
}
static inline int rs_orb_quantize_cents(int cents,unsigned scale,unsigned level){
    if(!level)return cents;
    int octave=cents/1200, f=cents%1200;
    if(f<0){f+=1200;--octave;}
    const unsigned mask=rs_orb_scale_mask(scale,level);
    int a=0,b=1200;
    for(unsigned i=0;i<rs_orb_scale_count[scale];i++)if(mask&(1u<<i)){
        int v=rs_orb_scale_cents[scale][i];
        if(v<=f)a=v;else{b=v;break;}
    }
    return octave*1200+(2*f<a+b?a:b);
}
static inline int rs_orb_round(int v,int divisor){return v<0?-((-v+divisor/2)/divisor):(v+divisor/2)/divisor;}
static inline unsigned rs_orb_cv_quant(unsigned v,unsigned scale,unsigned level){
    if(!level)return v;
    int x=64+rs_orb_round(rs_orb_quantize_cents(((int)v-64)*1200/64,scale,level)*64,1200);
    return x<0?0:x>127?127:(unsigned)x;
}

/* Nearest old continuous rate, with fixed anchors in the existing 0..1000
 * control field. Secondary route bits remain untouched. The original
 * 1/4 to 1/64 range is retained, with its triplet subdivisions. */
enum { RS_ORB_RATE_COUNT=9 };
static const uint16_t rs_orb_rate_anchor[RS_ORB_RATE_COUNT]={0,33,67,133,200,333,467,733,1000};
static const uint8_t rs_orb_rate_units[RS_ORB_RATE_COUNT]={48,32,24,16,12,8,6,4,3}; /* units/quarter */
static inline unsigned rs_orb_rate_index(unsigned v) {
    for(unsigned i=0;i+1<RS_ORB_RATE_COUNT;i++)
        if(v<=(unsigned)(rs_orb_rate_anchor[i]+rs_orb_rate_anchor[i+1])/2u)return i;
    return RS_ORB_RATE_COUNT-1;
}
static inline unsigned rs_orb_rate_step(unsigned v,int delta) {
    int i=(int)rs_orb_rate_index(v)+delta;
    if(i<0)i=0;
    if(i>=RS_ORB_RATE_COUNT)i=RS_ORB_RATE_COUNT-1;
    return rs_orb_rate_anchor[i];
}
static inline uint32_t rs_orb_rate_interval(unsigned v,unsigned bpm,unsigned ext) {
    const unsigned units=rs_orb_rate_units[rs_orb_rate_index(v)];
    /* External clock uses 1000 virtual samples per 24PPQN pulse. */
    return ext?500u*units:60000u*units/bpm;
}
static inline unsigned rs_orb_route(unsigned output,unsigned row) {
    return row?rs_orb_second(output):rs_orb_dest(output);
}
static inline void rs_orb_set_route(unsigned output,unsigned row,unsigned dest) {
    if(!row){rs_orb_set_dest(output,dest);return;}
    unsigned id=OP_RATE+output;
    if(dest==ORB_OFF||!dest||(output<3&&dest==15))dest=0;
    orb_param[id]=(int16_t)(rs_orb_control(id)|((dest&15u)<<10));
}
static inline unsigned rs_orb_has_dest(unsigned output,unsigned dest) {
    return rs_orb_dest(output)==dest||rs_orb_second(output)==dest;
}
static inline unsigned rs_orb_second_sig(unsigned first,unsigned count) {
    unsigned sig=0;
    for(unsigned j=0;j<count;j++)sig|=rs_orb_second(first+j)<<(4*j);
    return sig;
}
/* Materialize legacy zero routes after cold init or preset load; preserve source bits. */
static inline void rs_orb_migrate_destinations(void) {
    for(unsigned i=0;i<7;i++)rs_orb_set_dest(i,rs_orb_dest(i));
}
static inline void rs_orb_set_source(unsigned id,unsigned value) {
    orb_param[id]=(int16_t)(((unsigned)orb_param[id]&~3u)|(value&3u));
}
"""
PACK+=RANDOM
TRANSPORT=r"""
/* Only explicit routes fan out; identical destinations coalesce. */
static unsigned rs_orb_gate_count(const rs_orbiter_event_t *o,unsigned target) {
    if(!(o->t1||o->t2||o->t3))return 0;
    unsigned count=0;
    for(unsigned i=0;i<3;i++){
        unsigned gate=i==0?o->t1:i==1?o->t2:o->t3;
        count+=!!gate&&rs_orb_has_dest(i,target);
    }
    return count;
}
static uint8_t rs_orb_routed_drums(unsigned source,uint8_t standard,const rs_orbiter_event_t *o) {
    if(source!=RS_DRUM_ORBITER)return source==RS_DRUM_STANDARD?standard:0;
    if(!(o->t1||o->t2||o->t3))return 0;
    unsigned mask=0;
    for(unsigned i=0;i<3;i++){
        if(!(i==0?o->t1:i==1?o->t2:o->t3))continue;
        for(unsigned row=0;row<2;row++){
            unsigned d=rs_orb_route(i,row);
            if(d==ORB_RANDOM_DRUM)mask|=1u<<(o->x[i]&7u);
            else if(d>=ORB_KICK&&d<ORB_KICK+8)mask|=1u<<(d-ORB_KICK);
        }
    }
    return (uint8_t)mask;
}
static uint8_t rs_orb_routed_pitch(const rs_orbiter_event_t *o) {
    int sum=0,n=0,x=0;
    for(unsigned i=0;i<4;i++){
        if(rs_orb_has_dest(i+3,2)){sum+=(int)o->x[i]-64;++n;if(i<3)x=1;}
    }
    unsigned level=rs_orb_steps_level(rs_orb_control(OP_STEPS));
    if(n&&x&&level)return (uint8_t)(60+rs_orb_round(rs_orb_quantize_cents(sum*1200/(64*n),rs_orb_scale(),level),100));
    return (uint8_t)(60+(n?sum*12/(64*n):0));
}
static unsigned rs_orb_direct_active(void) {
    for(unsigned i=0;i<7;i++){
        for(unsigned row=0;row<2;row++){
            unsigned d=rs_orb_route(i,row);
            if(i<3?(d==ORB_SKY||d==ORB_ENV):d>=3)return 1;
        }
    }
    return 0;
}
"""
DIRECT=r"""
/* Direct output assignments use the existing full-depth CV domain.
 * OFF disconnects the route. Legacy OP_MOD is reserved for project ABI only.
 * No patchbay slot allocated; no per-destination heap or persistent buffer. */
static void rs_orb_direct_cv() {
  if(!ls_param[LS_PLAY])return;
  for(unsigned i=0;i<4;i++){
    const unsigned a=rs_orb_dest(i+3),b=rs_orb_second(i+3);
    const int32_t value=((int32_t)orb_view.x[i]-64)*51200;
    if(a>=3&&a-3<RS_CV_DESTINATIONS)rs_mod_sum[a-3]+=value;
    if(b!=a&&b>=3&&b-3<RS_CV_DESTINATIONS)rs_mod_sum[b-3]+=value;
  }
}
"""
OUTPUTS=r"""
/* User-approved menu order, independent of stored routing IDs.
 * OFF remains the unpatched first position. These tables live in flash. */
static unsigned rs_orb_menu_dest(unsigned output,unsigned position) {
    static const uint8_t t[]={1,2,3,7,8,10,11,12,9,14,13,6,4,5};
    static const uint8_t cv[]={1,2,3,4,5,6,7,10,13,11,15,8,9,14,12};
    return output<3?t[position]:cv[position];
}
static unsigned rs_orb_menu_step(unsigned output,unsigned current,int delta) {
    const unsigned count=output<3?14:15;
    unsigned pos=0;
    for(unsigned j=0;j<count;j++){
        if(rs_orb_menu_dest(output,j)==current){pos=j;break;}
    }
    int next=(int)pos+delta;
    if(next<0)next=0;
    if(next>=(int)count)next=(int)count-1;
    return rs_orb_menu_dest(output,(unsigned)next);
}
static const char* rs_orb_dest_name(unsigned i,unsigned d) {
    static const char* const t[]={"OFF","OFF","R STR","S TRG","ENV","CLK","D RND","D KCK","D SNR","D CLP","D HCL","D HOP","D TOM","D RIM","D BEL","OFF"};
    static const char* const cv[]={"OFF","OFF","R PIT","R FRQ","R STR","R BRI","R DMP","R POS","S POS","S SIZ","S PIT","S DNS","S TEX","S BLD","S SPR","S FDB"};
    return i<3?t[d]:cv[d];
}
static const char* rs_orb_dest_full(unsigned i,unsigned d) {
    static const char* const t[]={"OFF","OFF","RES STRUM","SKY GRAIN","ENV TRIG","CLOCK","RANDOM DRUM","KICK","SNARE","CLAP","CLOSED HAT","OPEN HAT","TOM","RIM","BELL","OFF"};
    static const char* const cv[]={"OFF","OFF","RES PITCH","RES FREQ","RES STRUCT","RES BRIGHT","RES DAMP","RES POS","SKY POS","SKY SIZE","SKY PITCH","SKY DENS","SKY TEXTURE","SKY BLEND","SKY SPREAD","SKY FDBK"};
    return i<3?t[d]:cv[d];
}
static void rs_orb_group(int x,int w,const char* name,uint16_t ink)
{
    int left=x+(w-text_w(&FONT_O,name)-1)/2;
    cv_text(left,1,&FONT_O,name,ink);
    cv_text(left+1,1,&FONT_O,name,ink);
}
static void rs_orb_outputs(void)
{
    static const char* const names[]={"T1","T2","T3","X1","X2","X3","Y"};
    cv_begin(240,55,C_BG);
    cv_rect(0,0,240,1,C_LINE);
    cv_rect(99,2,1,51,C_LINE);cv_rect(139,2,1,51,C_LINE);
    rs_orb_group(0,100,"TRIGGERS",RS_PANEL_JADE);
    rs_orb_group(100,40,"MOD",RS_PANEL_CHAMP);
    rs_orb_group(140,100,"PITCH / CV",RS_PANEL_LILAC);
    for(unsigned slot=0;slot<7;slot++){
        const unsigned i=rs_orb_panel_output(slot);
        int x=slot<3?(int)slot*33:slot==3?100:140+(int)(slot-4)*33;
        int w=slot==3?40:33;
        unsigned k=(panel_bank==3||panel_bank==5)&&slot<3?slot+1:(panel_bank==4||panel_bank==6)&&slot>=3?slot-2:0;
        const uint16_t ink=i<3?RS_PANEL_JADE:i<6?RS_PANEL_LILAC:RS_PANEL_CHAMP;
        cv_text(x+(w-text_w(&FONT_O,names[i]))/2,15,&FONT_O,names[i],sky_ink(C_WHITE,k));
        for(unsigned row=0;row<2;row++){
            const char* dest=rs_orb_dest_name(i,rs_orb_route(i,row));
            unsigned active=k&&row==(panel_bank>=5);
            cv_text(x+(w-text_w(&FONT_O,dest))/2,28+13*row,&FONT_O,dest,sky_ink(ink,active));
        }
        if(k)rs_knob_number(x+1,15,k,ink);
    }
    cv_blit(0,185);le_prepare();
}
"""
RATE_LABELS=r"""
static const char* rs_orb_rate_label(unsigned v){
    static const char* const names[]={"RATE 1/4","RATE 1/4T","RATE 1/8","RATE 1/8T","RATE 1/16","RATE 1/16T","RATE 1/32","RATE 1/32T","RATE 1/64"};
    return names[rs_orb_rate_index(v)];
}
"""
SLEW=r"""
/* Control-rate glide. A clock-period-relative raised smooth-step ramp
 * approximates the hardware voltage lag without changing gate timing.
 * The 12-byte state is kept in the audio pool, not the tight main RAM. */
static struct {uint8_t from[3],to[3];uint16_t elapsed,duration;} rs_orb_slew FW_POOL;
static void rs_orb_slew_tick(const rs_orbiter_event_t *o,unsigned bpm){
    unsigned steps=rs_orb_control(OP_STEPS);
    unsigned level=rs_orb_steps_level(steps),scale=rs_orb_scale();
    if(o->t2){
        orb_view.x[3]=o->x[3]; /* Y is independent of X STEPS. */
        rs_orb_slew.elapsed=0;
        rs_orb_slew.duration=steps<500?(uint16_t)((rs_orb_rate_interval(rs_orb_control(OP_RATE),bpm,0)/48u)*(500-steps)/500u):0;
        for(unsigned i=0;i<3;i++){
            rs_orb_slew.from[i]=orb_view.x[i];
            rs_orb_slew.to[i]=o->x[i];
            if(!rs_orb_slew.duration)orb_view.x[i]=(uint8_t)rs_orb_cv_quant(o->x[i],scale,level);
        }
    }
    if(steps>=500){rs_orb_slew.duration=0;return;}
    if(!rs_orb_slew.duration||rs_orb_slew.elapsed>=rs_orb_slew.duration)return;
    unsigned p=++rs_orb_slew.elapsed*256u/rs_orb_slew.duration;
    unsigned smooth=p*p*(768u-2u*p)>>16;
    for(unsigned i=0;i<3;i++)
        orb_view.x[i]=(uint8_t)((rs_orb_slew.from[i]*(256u-smooth)+rs_orb_slew.to[i]*smooth+128u)>>8);
}
"""
STEPS_UI=r"""
static const char* rs_orb_scale_name(unsigned s){
    static const char* const names[]={"MAJOR","MINOR","PENTATONIC","GAMELAN PELOG","RAAG BHAIRAV","RAAG SHREE"};
    return names[s];
}
/* Original STEPS dial remains at (153,146). The name lives beside
 * its label; the second encoder badge appears only in the STEPS bank. */
static void rs_orb_scale_label(void){
    cv_begin(70,24,C_BG);
    if(panel_bank==2)rs_knob_number(2,15,2,RS_PANEL_JADE);
    cv_text(2,5,&FONT_T,rs_orb_scale_name(rs_orb_scale()),C_WHITE);
    cv_blit(170,161);le_prepare();
}
/* Miniature waveform in the usual last-touched header value area.
 * For quantized mode use the same factory mask as the actual pitch path. */
static void rs_orb_steps_graph(unsigned steps,unsigned scale){
    unsigned level=rs_orb_steps_level(steps);
    int px=76,py=19;
    for(int i=0;i<=64;i++){
        int y;
        if(steps<500){
            unsigned span=6u+(500u-steps)*58u/500u;
            unsigned p=(unsigned)i>=span?256u:(unsigned)i*256u/span;
            y=19-(int)((p*p*(768u-2u*p)>>16)*15u/256u);
        }else{
            int cents=rs_orb_quantize_cents(i*1200/64,scale,level);
            y=19-cents*15/1200;
        }
        if(i){
            if(level){cv_line(px,py,76+i,py,RS_PANEL_CHAMP);cv_line(76+i,py,76+i,y,RS_PANEL_CHAMP);}
            else cv_line(px,py,76+i,y,RS_PANEL_CHAMP);
        }
        px=76+i;py=y;
    }
}
"""
CORNERS=r"""
/* Two 13px rows in each corner, clear of the generator tile canvases. */
static void rs_orb_transport_corners(void)
{
    char v[12];
    cv_begin(90,26,C_BG);
    cv_text(4,0,&FONT_O,"BPM",RS_PANEL_JADE);
    fmt_int(v,prm_get(S_BPM));
    cv_text(4+(text_w(&FONT_O,"BPM")-text_w(&FONT_O,v))/2,13,&FONT_O,v,C_WHITE);
    cv_blit(0,24);le_prepare();
    cv_begin(90,26,C_BG);
    const int width=text_w(&FONT_O,"TRANSPOSE");
    cv_text(86-width,0,&FONT_O,"TRANSPOSE",RS_PANEL_LILAC);
    unsigned n=(unsigned)(60+prm_get(S_TRANSPOSE)),pc=n%12u;
    static const char* const names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    const char* name=names[pc];v[0]=name[0];
    unsigned len=1;if(name[1])v[len++]=name[1];
    fmt_int(v+len,(int)(n/12u)-1);
    cv_text(86-width+(width-text_w(&FONT_O,v))/2,13,&FONT_O,v,C_WHITE);
    cv_blit(150,24);le_prepare();
}
"""
def apply(files,sky,rep,seq_path):
    a,h,q,e=(files[p] for p in (sky.APP,sky.HEADER,seq_path,sky.ENGINE))
    h=rep(h,"extern volatile int16_t orb_param[OP_COUNT];","extern volatile int16_t orb_param[OP_COUNT];\n"+PACK)
    # Mask only shared-source reads/writes. Save raw packed words; old records
    # contain only source values. Invalid negative words are reset safely.
    # Materialize defaults after both the cold generator init and preset load.
    q=rep(q,"orb_param[OP_RATE]=200;","for(unsigned i=0;i<7;i++)rs_orb_set_route(i,1,ORB_OFF);\n    rs_orb_migrate_destinations();\n    orb_param[OP_RATE]=200;")
    a=rep(a,"case B_ORB: return orb_param[p->idx];","case B_ORB: return p->idx<=OP_DRUM?rs_orb_source(p->idx):rs_orb_control(p->idx);")
    a=rep(a,"case B_ORB: orb_param[p->idx] = (int16_t)v; return;","case B_ORB: if(p->idx<=OP_DRUM)rs_orb_set_source(p->idx,v);else rs_orb_set_control(p->idx,v); return;")
    a=rep(a,"for(i=0;i<OP_COUNT;i++)orb_param[i]=project_clamp(p->orb[i],0,i==OP_STRUM||i==OP_PITCH?1:i==OP_DRUM?2:1000);",
        """for(i=0;i<OP_COUNT;i++){
        int v=p->orb[i];
        if(i<=OP_DRUM){
            unsigned u=v<0?0:(unsigned)v;
            unsigned mask=i==OP_DRUM?0x01fcu:0x3ffcu;
            orb_param[i]=(int16_t)((u&mask)|project_clamp(u&3u,0,i==OP_DRUM?2:1));
        }else{
            unsigned u=v<0?0:(unsigned)v;
            unsigned secondary=i>=OP_RATE&&i<OP_RATE+7?u&0x3c00u:0;
            orb_param[i]=(int16_t)(secondary|project_clamp(u&1023u,0,1000));
        }
    }
    rs_orb_migrate_destinations();\n    rs_orb_migrate_scale();""")
    # Replace the original embedded Marbles-style core only at this final
    # stage, preserving earlier overlays, storage, scheduler and MIDI adapter.
    start=q.index(b"#define MARBLES_SEQUENCE_MAX")
    end=q.index(b"#endif",start)
    q=q[:start]+CORE.encode()+q[end:]
    q=rep(q,"return 1u + marbles_control_scale_31(m->value[MARBLES_CLOCK_LENGTH]);",
        "return 1u+((uint32_t)m->value[MARBLES_CLOCK_LENGTH]*15u+32767u)/65535u;")
    q=rep(q,"o.t1=e.gate;","o.t1=e.gate;o.t3=!e.gate;")
    q=rep(q,"if(i==1)o.t3=e.gate;","")
    q=rep(q,"uint32_t lseq_tick(int32_t* note,uint8_t* drums){",TRANSPORT+SLEW+"\nuint32_t lseq_tick(int32_t* note,uint8_t* drums){")
    q=rep(q,"strum_src=orb_param[OP_STRUM],pitch_src=orb_param[OP_PITCH],drum_src=orb_param[OP_DRUM]","strum_src=rs_orb_source(OP_STRUM),pitch_src=rs_orb_source(OP_PITCH),drum_src=rs_orb_source(OP_DRUM)")
    q=rep(q,"|| le_mod_orbiter_active;","|| le_mod_orbiter_active || rs_orb_direct_active();")
    q,n=re.subn(rb"q16\(orb_param\[(OP_[A-Z]+)\]\)",rb"q16(rs_orb_control(\1))",q)
    assert n==8,n
    q=rep(q,"c.value[MARBLES_CLOCK_RATE]=q16(rs_orb_control(OP_RATE));","c.value[MARBLES_CLOCK_RATE]=13107u; /* unity: exact musical interval supplied below */")
    q=rep(q,"ext_mode?6000u:720000u/(unsigned)bpm","rs_orb_rate_interval(rs_orb_control(OP_RATE),(unsigned)bpm,ext_mode)")
    q=rep(q,"orb_param[OP_LENGTH]=1000;orb_param[OP_STEPS]=226;","orb_param[OP_LENGTH]=1000;rs_orb_set_control(OP_STEPS,500);rs_orb_set_scale(0);")
    q=rep(q,"c.value[MARBLES_CLOCK_STEPS]=q16(rs_orb_control(OP_STEPS));","c.value[MARBLES_CLOCK_STEPS]=c.value[MARBLES_CLOCK_LENGTH];")
    q=rep(q,"pitch_orbiter=rs_orbiter_pitch(&o);","pitch_orbiter=rs_orb_routed_pitch(&o);")
    q=rep(q,"if(orb_active&&play){","unsigned slew_pitch=0;\n    if(orb_active&&play){")
    q=rep(q,"if(o.t2){\n            for(unsigned i=0;i<4;i++)orb_view.x[i]=o.x[i];","rs_orb_slew_tick(&o,(unsigned)bpm);\n        if(o.t2){")
    q=rep(q,"++orb_view.t2;if(o.t1)++orb_view.t1;if(o.t3)++orb_view.t3;\n        }","++orb_view.t2;if(o.t1)++orb_view.t1;if(o.t3)++orb_view.t3;\n        }\n        if(rs_orb_control(OP_STEPS)<500&&(rs_orb_has_dest(3,2)||rs_orb_has_dest(4,2)||rs_orb_has_dest(5,2))){\n            rs_orbiter_event_t smooth={ {orb_view.x[0],orb_view.x[1],orb_view.x[2],orb_view.x[3]},0,0,0,0};\n            uint8_t next=rs_orb_routed_pitch(&smooth);slew_pitch=next!=pitch_orbiter;pitch_orbiter=next;\n        }")
    q=rep(q,"(pitch_src==RS_SRC_ORBITER&&o.t2)","(pitch_src==RS_SRC_ORBITER&&(o.t2||slew_pitch))")
    q=rep(q,"standard&LE_EV_STRUM,o.t1||o.t3,","standard&LE_EV_STRUM,rs_orb_gate_count(&o,ORB_ENV)!=0,")
    q=rep(q,"rs_drum_source(drum_src,standard_drums,&o)","rs_orb_routed_drums(drum_src,standard_drums,&o)")
    q=rep(q,"if(o.t1||o.t3){if(out|| (o.t1&&o.t3))pending_t3=1;out|=LE_EV_STRUM;}","""unsigned gates=rs_orb_gate_count(&o,ORB_STRUM);
        if(gates){unsigned remaining=gates+pending_t3;
            if(!out){out=LE_EV_STRUM;--remaining;}
            pending_t3=(uint8_t)(remaining>3?3:remaining);}
    """)
    q=rep(q,"if(pending_t3){out=LE_EV_STRUM;pending_t3=0;}","if(pending_t3){out=LE_EV_STRUM;--pending_t3;}")
    q=rep(q,"    if((pitch_src==RS_SRC_STANDARD","    if(play&&rs_orb_gate_count(&o,ORB_SKY))out|=LE_EV_GRAIN;\n    if((pitch_src==RS_SRC_STANDARD")
    # Delete the old implicit X3/Y modulation; explicit CV and patchbay remain.
    e=rep(e,"  // X3 and Y modulate only the Resonator, never drums or Sky.\n  if(ls_param[LS_PLAY] && (orb_param[OP_STRUM] || orb_param[OP_PITCH]) && orb_param[OP_MOD]) {\n    const float depth=orb_param[OP_MOD]*0.001f;\n    rt->patch.structure=std::min(0.9995f,clamp01(rt->patch.structure+depth*(orb_view.x[2]-64)*(1.f/64.f)));\n    rt->patch.brightness=clamp01(rt->patch.brightness+depth*(orb_view.x[3]-64)*(1.f/64.f));\n  }\n","")
    e=rep(e,"static void rs_mod_tick(unsigned model) {",DIRECT+"\nstatic void rs_mod_tick(unsigned model) {")
    # No patchbay routes: clear stale direct CV on transport stop or reroute.
    start=e.index(b"static void rs_mod_tick(unsigned model)")
    end=e.index(b"static float rs_mod_param",start)
    tick=e[start:end]
    tick=rep(tick,"    return;","    for(unsigned i=0;i<RS_CV_DESTINATIONS;i++)rs_mod_sum[i]=0;\n    rs_orb_direct_cv();\n    return;")
    tick=rep(tick,"rs_cv_sum(&rs_mod_routes,sources,model,rs_mod_sum);","rs_cv_sum(&rs_mod_routes,sources,model,rs_mod_sum);\n  rs_orb_direct_cv();")
    e=e[:start]+tick+e[end:]
    a=rep(a,"if(panel_is_orbiter(p))return 4;","if(panel_is_orbiter(p))return 7;")
    a=rep(a,'panel_bank==0?"T 1/4":panel_bank==1?"X 2/4":panel_bank==2?"ROUTE 3/4":"TEMPO 4/4"','panel_bank==0?"T 1/7":panel_bank==1?"X 2/7":panel_bank==2?"STEPS 3/7":panel_bank==3?"T A 4/7":panel_bank==4?"CV A 5/7":panel_bank==5?"T B 6/7":"CV B 7/7"')
    # Remove the same global control from Melody and Drum Seq routing pages.
    # Leave the persisted slot reserved so old records retain their layout.
    a=rep(a,"static const uint8_t rs_seq_route_ids[]={O_STRUM,O_PITCH,O_DRUM,O_MOD};","static const uint8_t rs_seq_route_ids[]={O_STRUM,O_PITCH,O_DRUM};")
    a=rep(a,'static const char* const rs_seq_route_names[]={"STRUM","V/OCT","DRUMS","ORB MOD"};','static const char* const rs_seq_route_names[]={"STRUM","V/OCT","DRUMS"};')
    a=rep(a,"for(unsigned k=0;k<4;k++){\n            const int d=in->knob[FW_KNOB_1+k];\n            const int id=rs_seq_route_ids[k];","for(unsigned k=0;k<3;k++){\n            const int d=in->knob[FW_KNOB_1+k];\n            const int id=rs_seq_route_ids[k];")
    a=rep(a,"for(unsigned k=0;k<4;k++){\n        const int id=rs_seq_route_ids[k],v=prm_get(id);","for(unsigned k=0;k<3;k++){\n        const int id=rs_seq_route_ids[k],v=prm_get(id);")
    start=a.index(b"static void rs_seq_routes(void)")
    end=a.index(b"\n}",start)+2
    routes=a[start:end]
    routes=rep(routes,"cv_blit(0,200);le_prepare();","cv_blit(0,200);le_prepare();\n        cv_begin(240,44,C_BG);cv_blit(0,156);le_prepare();")
    routes=rep(routes,"const uint16_t ink=k==3?RS_PANEL_LILAC:RS_PANEL_JADE;","const uint16_t ink=RS_PANEL_JADE;")
    routes=rep(routes,'char num[20];\n        const char* value=k==3?num:k==2?(v==0?"OFF":v==1?"STANDARD":"ORBITER"):(v==0?"STANDARD":"ORBITER");\n        if(k==3)prm_text(num,id,v);','const char* value=k==2?(v==0?"OFF":v==1?"STANDARD":"ORBITER"):(v==0?"STANDARD":"ORBITER");')
    a=a[:start]+routes+a[end:]
    # Routing banks do not highlight any generator knob.
    a=rep(a,"return bank<4?keys[bank][slot]:0;","return bank==2&&slot==7?1:bank<2&&slot!=7?keys[bank][slot]:0;")
    a=rep(a,"}else for(unsigned k=1;k<=4;k++){","""}else if(panel_is_orbiter(page)&&panel_bank>=2){
            for(unsigned k=0;k<4;k++){
                int d=in->knob[FW_KNOB_1+k];if(!d)continue;
                if(panel_bank==2){
                    if(k==0){prm_set(O_STEPS,prm_get(O_STEPS)+d*PRM[O_STEPS].step);touched=7;}
                    if(k==1){int next=(int)rs_orb_scale()+d;rs_orb_set_scale(next<0?0:next>5?5:next);if(!in->knob[FW_KNOB_1])touched=-1;}
                }else if((panel_bank==3||panel_bank==5)&&k==3){continue;}
                else {
                    unsigned row=panel_bank>=5,i=rs_orb_panel_output((panel_bank&1)?k:k+3);
                    rs_orb_set_route(i,row,rs_orb_menu_step(i,rs_orb_route(i,row),d));touched=8+i;
                }
                touched_ms=in->ms;
            }
        }else for(unsigned k=1;k<=4;k++){""")
    # The rate knob advances one subdivision per encoder click, no acceleration.
    old="prm_set(id,prm_get(id)+d*PRM[id].step*(d>2||d< -2?4:1));"
    at=a.index(b"}else for(unsigned k=1;k<=4;k++){")
    a=a[:at]+rep(a[at:],old,"if(id==O_RATE&&panel_is_orbiter(page))prm_set(id,rs_orb_rate_step(prm_get(id),d));else if(id==O_LENGTH&&panel_is_orbiter(page))prm_set(id,rs_orb_length_step(prm_get(id),d));else "+old)
    # Compact only the Orbiter generator tiles; preserve the existing bank/input map.
    a=rep(a,"    {90,24,60,54,13},   /* Deja Vu */\n    {28,48,62,64,18},   /* Rate */\n    {150,48,62,64,18},  /* Spread */\n    {90,78,60,58,13},   /* Length */\n    {0,112,54,56,13},   /* t Bias */\n    {186,112,54,56,13}, /* X Bias */\n    {54,136,66,56,13},  /* Jitter */\n    {120,136,66,56,13}  /* Steps */","    {90,24,60,50,11},   /* Deja Vu */\n    {28,50,62,55,15},   /* Rate */\n    {150,50,62,55,15},  /* Spread */\n    {90,74,60,54,11},   /* Length */\n    {0,105,54,54,11},   /* t Bias */\n    {186,105,54,54,11}, /* X Bias */\n    {54,131,66,54,11},  /* Jitter */\n    {120,131,66,54,11}  /* Steps */")
    a=rep(a,"rs_fit(0,h-16,w,orb_names[slot],label);",
        "cv_text((w-text_w(&FONT_O,orb_names[slot]))/2,h-14,&FONT_O,orb_names[slot],label);")
    a=rep(a,"static void orb_tile(int slot,int id,int32_t v)",RATE_LABELS+"\nstatic void orb_tile(int slot,int id,int32_t v)")
    a=rep(a,"sky_dial(w/2,r+4,r,v,&PRM[id],key);",
        "sky_dial(w/2,r+4,r,slot==1?(int32_t)(rs_orb_rate_index(v)*1000u/(RS_ORB_RATE_COUNT-1)):v,&PRM[id],key);")
    a=rep(a,"cv_text((w-text_w(&FONT_O,orb_names[slot]))/2,h-14,&FONT_O,orb_names[slot],label);",
        """const char* name=slot==1?rs_orb_rate_label(v):orb_names[slot];
        cv_text((w-text_w(&FONT_O,name))/2,slot>=4?h-21:h-14,&FONT_O,name,label);""")
    start=a.index(b"static void rs_orb_outputs(void)")
    end=a.index(b"static void draw_orbiter_panel(void)",start)
    a=a[:start]+OUTPUTS.encode()+b"\n"+a[end:]
    a=rep(a,"if(panel_bank==2)rs_seq_routes();\n        else if(panel_bank==3)rs_orb_tempo();\n        else draw_orbiter_panel();","draw_orbiter_panel();")
    start=a.index(b"static void rs_orb_tempo(void)")
    end=a.index(b"\n}\n",start)+3
    a=a[:start]+a[end:]
    a=rep(a,'"SEL -: X / +: TEMPO"','"SEL -: X / +: T"')
    a=rep(a,"if(force){lcd_fill(0,0,240,240,C_BG);rs_orb_outputs();}", """if(force)lcd_fill(0,0,240,240,C_BG);
    const int16_t second_t=rs_orb_second_sig(0,3),second_cv=rs_orb_second_sig(3,4);
    if(force||panel_values[8]!=orb_param[OP_STRUM]||panel_values[9]!=orb_param[OP_PITCH]||panel_values[10]!=orb_param[OP_DRUM]||panel_values[12]!=second_t||panel_values[13]!=second_cv){
        panel_values[12]=second_t;panel_values[13]=second_cv;
        panel_values[8]=orb_param[OP_STRUM];panel_values[9]=orb_param[OP_PITCH];panel_values[10]=orb_param[OP_DRUM];
        rs_orb_outputs();changed=1;
    }
    if(force||panel_values[11]!=prm_get(O_MOD)){panel_values[11]=prm_get(O_MOD);changed=1;}""")
    a=rep(a,"if(touched>=0&&touched<8&&panel_slot_key(page,panel_bank,touched)){","""if(panel_bank>=3&&panel_bank<=6&&touched>=8&&touched<15){
            unsigned i=touched-8;rs_fit(50,4,92,rs_orb_dest_full(i,rs_orb_route(i,panel_bank>=5)),RS_PANEL_CHAMP);
        }else if(touched>=0&&touched<8&&panel_slot_key(page,panel_bank,touched)){""")
    # Reuse the existing tap/hold state machine; no added mutable gesture state.
    a=rep(a,"prm_set(R_TUNE,prm_get(R_TUNE)+(res_oct_state==1?-step:step));\n        touched=2;touched_ms=in->ms;",
        """const int id=page==P_RES?R_TUNE:S_TRANSPOSE;
        prm_set(id,prm_get(id)+(res_oct_state==1?-step:step));
        if(page==P_RES){touched=2;touched_ms=in->ms;}""")
    a=rep(a,"if(page==P_RES)res_octave(in,prior_page!=P_RES);",
        "if(page==P_RES||panel_is_orbiter(page))res_octave(in,prior_page!=page);")
    a=rep(a,"const int count=(int)panel_bank_count(page);",
        """if(panel_is_orbiter(page)){
            const int algo=in->knob[FW_KNOB_ALGO];
            if(algo)prm_set(S_BPM,prm_get(S_BPM)+algo*PRM[S_BPM].step);
        }
        const int count=(int)panel_bank_count(page);""")
    # Existing shared cache: combine raw drum source/routes (6 bits) with BPM,
    # and a dedicated transpose cache. No extra RAM.
    a=rep(a,"const int16_t second_t=rs_orb_second_sig(0,3),second_cv=rs_orb_second_sig(3,4);",
        """const int16_t second_t=rs_orb_second_sig(0,3),second_cv=rs_orb_second_sig(3,4);
    const int16_t drum_bpm=(int16_t)(((unsigned)orb_param[OP_DRUM]&63u)|((unsigned)prm_get(S_BPM)<<6));
    const int16_t transpose=(int16_t)prm_get(S_TRANSPOSE);""")
    a=rep(a,"panel_values[10]!=orb_param[OP_DRUM]","((panel_values[10]^drum_bpm)&63)")
    a=rep(a,"panel_values[10]=orb_param[OP_DRUM];","")
    a=rep(a,"if(force||panel_values[11]!=prm_get(O_MOD)){panel_values[11]=prm_get(O_MOD);changed=1;}",
        """if(force||panel_values[10]!=drum_bpm||panel_values[11]!=transpose){
        panel_values[10]=drum_bpm;panel_values[11]=transpose;changed=1;
    }""")
    a=rep(a,"static void draw_orbiter_panel(void)",CORNERS+STEPS_UI+GRAPH+"\nstatic void draw_orbiter_panel(void)")
    start=a.index(b"static void draw_orbiter_panel(void)")
    end=a.index(b"\n}\n",start)+3
    panel=a[start:end]
    panel=rep(panel,"if(changed){\n        cv_begin(240,24,C_BG);","if(changed){\n        rs_orb_transport_corners();\n        cv_begin(240,24,C_BG);")
    a=a[:start]+panel+a[end:]
    # Pack scale in the upper bits of slot 7's display cache. Preserve the
    # raw dial value, and redraw the adjacent name even on scale-only edits.
    a=rep(a,"if(force||panel_values[slot]!=v){\n            orb_tile(slot,id,v);panel_values[slot]=(int16_t)v;le_prepare();changed=1;",
        """int16_t sig=(int16_t)(v|(slot==7?(rs_orb_scale()<<10):0));
        if(force||panel_values[slot]!=sig){
            orb_tile(slot,id,v);panel_values[slot]=sig;le_prepare();
            if(slot==7)rs_orb_scale_label();
            changed=1;""")
    a=rep(a,"}else if(touched>=0&&touched<8&&panel_slot_key(page,panel_bank,touched)){",
        """}else if(panel_bank==2&&touched==7){
            rs_orb_steps_graph(rs_orb_control(OP_STEPS),rs_orb_scale());
        }else if(panel_bank==1&&(touched==2||touched==5)){
            rs_orb_distribution_graph(rs_orb_control(OP_SPREAD),rs_orb_control(OP_BIAS));
        }else if(touched>=0&&touched<8&&panel_slot_key(page,panel_bank,touched)){""")
    a=rep(a,"char v[20];prm_text(v,panel_param(page,touched),panel_values[touched]);",
        """char v[20];
            if(touched==1)str_cpy(v,rs_orb_rate_label(panel_values[touched])+5,sizeof v);
            else if(touched==3)fmt_int(v,rs_orb_length(panel_values[touched]));
            else prm_text(v,panel_param(page,touched),panel_values[touched]);""")
    files[sky.APP],files[sky.HEADER],files[seq_path],files[sky.ENGINE]=a,h,q,e
