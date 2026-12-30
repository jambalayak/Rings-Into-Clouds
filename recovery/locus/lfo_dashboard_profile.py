#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 11H: four LFOs, generator and direct routing on one dashboard."""
DASH=r"""
static int rs_lfo_page(int p){return (p>=P_LFO1&&p<=P_LFO4)||p==P_LFO_SYNC;}
static unsigned rs_lfo_routes(unsigned source){
    unsigned n=0;
    for(unsigned i=0;i<mod_ui.count;i++)n+=mod_ui.route[i].source==source;
    return n;
}
static unsigned rs_lfo_route_at(unsigned source,unsigned n){
    for(unsigned i=0;i<mod_ui.count;i++)if(mod_ui.route[i].source==source){
        if(!n)return i;--n;
    }
    return LE_MOD_ROUTES;
}
static void rs_lfo_choose(unsigned d){
    mod_module=d>=5;mod_dest=(uint8_t)(mod_module?d-5:d);mod_full=0;
}
static void rs_lfo_pick_first(void){
    mod_src=(uint8_t)(4+mod_lfo_index());
    unsigned i=rs_lfo_route_at(mod_src,0);
    rs_lfo_choose(i<LE_MOD_ROUTES?mod_ui.route[i].destination:0);
}
/* Browse existing connections; the last slot is an unused destination.
 * No route is created or erased until AMT is changed. */
static void rs_lfo_browse(int delta){
    unsigned n=rs_lfo_routes(mod_src),pos=n;
    if(!n)return;
    unsigned d=mod_dst_id();
    for(unsigned j=0;j<n;j++){
        unsigned i=rs_lfo_route_at(mod_src,j);
        if(mod_ui.route[i].destination==d){pos=j;break;}
    }
    unsigned count=n+(n<13);
    int next=((int)pos+delta)%(int)count;if(next<0)next+=count;
    if((unsigned)next<n){rs_lfo_choose(mod_ui.route[rs_lfo_route_at(mod_src,next)].destination);return;}
    for(unsigned k=0;k<13;k++){
        unsigned used=0;for(unsigned i=0;i<mod_ui.count;i++)
            used|=mod_ui.route[i].source==mod_src&&mod_ui.route[i].destination==k;
        if(!used){rs_lfo_choose(k);return;}
    }
}
static unsigned rs_lfo_mode(void){return page==P_LFO_SYNC?2u:panel_bank;}
static void rs_lfo_input(const fw_input_t* in){
    int d=in->knob[FW_KNOB_SELECT];
    if(d&&page!=P_LFO_SYNC){panel_bank^=1u;shown_page=-1;return;}
    const unsigned mode=rs_lfo_mode();
    if(mode==1){
        for(unsigned k=0;k<4;k++){
            d=in->knob[FW_KNOB_1+k];if(!d)continue;
            if(k==3){rs_lfo_browse(d);continue;}
            static const uint8_t ids[]={M_PMOD,M_PDEST,M_PAMT};
            const int id=ids[k];prm_set(id,prm_get(id)+d*PRM[id].step);
        }
        return;
    }
    for(unsigned k=0;k<(mode==2?3u:4u);k++){
        d=in->knob[FW_KNOB_1+k];if(!d)continue;
        int id=PAGE_PRM[page][k+3];
        if(id>=0)prm_set(id,prm_get(id)+d*PRM[id].step*(d>2||d< -2?4:1));
    }
}
static void rs_lfo_field(int x,int y,int w,const char* s,unsigned hot,unsigned k){
    uint16_t ink=hot?RS_PANEL_JADE:C_GRAY;
    if(k)rs_knob_number(x+1,y+1,k,ink);
    int left=x+(k?10:0),width=w-(k?10:0),tw=text_w(&FONT_O,s);
    cv_text(left+(width>tw?(width-tw)/2:0),y,&FONT_O,s,ink);
}
static void rs_lfo_number(char* v,const char* pre,int n,const char* suffix){
    str_cpy(v,pre,20);unsigned len=str_len(v);fmt_int(v+len,n);
    len=str_len(v);str_cpy(v+len,suffix,20-len);
}
static void rs_lfo_dashboard(void){
    const unsigned sel=mod_lfo_index(),mode=rs_lfo_mode();
    const int force=shown_page!=page;
    if(!force&&frame_n%3u)return;
    if(force)lcd_fill(0,0,240,240,C_BG);
    char v[20];
    cv_begin(240,24,C_BG);
    cv_text(4,4,&FONT_S,"LFO",C_WHITE);
    rs_lfo_number(v,"LFO ",sel+1,mode==0?" GEN":mode==1?" ROUTE":" SYNC");
    rs_fit(78,4,158,mod_full?"ROUTES FULL":v,RS_PANEL_LILAC);
    cv_rect(0,23,240,1,C_LINE);cv_blit(0,0);le_prepare();
    for(unsigned j=0;j<4;j++){
        const le_mod_lfo_t* l=&mod_ui.lfo[j];
        unsigned source=j+4,count=rs_lfo_routes(source),d=0,pos=0;int amount=0;
        if(j==sel){
            d=mod_dst_id();amount=mod_route_amount();
            for(unsigned n=0;n<count;n++)if(mod_ui.route[rs_lfo_route_at(source,n)].destination==d){pos=n+1;break;}
        }else if(count){
            unsigned i=rs_lfo_route_at(source,0);
            d=mod_ui.route[i].destination;amount=mod_ui.route[i].amount;pos=1;
        }
        // Compact redraw signature includes selected routing and live phase indicator.
        unsigned live=le_visual_cv_active?(unsigned)((int)le_visual_cv[j]+32768)>>12:16;
        uint32_t sig=(uint32_t)l->increment*16777619u;
        sig=(sig^l->offset)*16777619u;sig=(sig^l->depth)*16777619u;
        sig=(sig^((unsigned)l->waveform|((unsigned)l->unipolar<<8)))*16777619u;
        sig=(sig^(d|((unsigned)(amount+100)<<4)|(count<<12)|(pos<<17)|(live<<22)))*16777619u;
        sig^=j==sel?0xf0000000u|mode:0;
        if(!force&&(uint16_t)panel_values[2*j]==(uint16_t)sig&&(uint16_t)panel_values[2*j+1]==(uint16_t)(sig>>16))continue;
        panel_values[2*j]=(int16_t)sig;panel_values[2*j+1]=(int16_t)(sig>>16);
        const unsigned hot=j==sel,g=hot&&mode==0,r=hot&&mode==1,sy=hot&&mode==2;
        cv_begin(240,54,C_BG);
        rs_lfo_number(v,"LFO",j+1,"");cv_text(4,3,&FONT_O,v,hot?RS_PANEL_CHAMP:C_GRAY);
        uint16_t ink=hot?RS_PANEL_JADE:rs_tint(RS_PANEL_LILAC,45);
        cv_line(42,10,232,10,C_LINE);
        int px=42,py=10,depth=l->depth*8/32767;
        for(int i=0;i<=64;i++){
            int x=42+i*184/64,w=rs_lfo_shape(l->waveform,i+(l->offset>>26));
            if(l->unipolar&1u)w=(w+64)/2;
            int y=10-w*depth/64;if(i)cv_line(px,py,x,y,ink);px=x;py=y;
        }
        if(live<16)rs_disk(234,17-(int)live,2,RS_PANEL_CHAMP);
        if(sy){
            rs_lfo_field(0,21,80,N_LFO_SYNC[(l->unipolar>>1)&15u],1,1);
            rs_lfo_field(80,21,80,N_LFO_TRIG[(l->unipolar>>5)&3u],1,2);
            rs_lfo_field(160,21,80,N_LFO_POL[l->unipolar&1u],1,3);
        }else{
            rs_lfo_field(0,21,60,N_LFO_WAVE[l->waveform],g,g?1:0);
            fmt_fix(v,(l->increment+21475u)/42950u,2);
            rs_lfo_field(60,21,60,v,g,g?2:0);
            rs_lfo_number(v,"D ",(l->depth*100u+16383u)/32767u,"%");
            rs_lfo_field(120,21,60,v,g,g?3:0);
            rs_lfo_number(v,"PH ",(l->offset+5965232u)/11930464u,"");
            rs_lfo_field(180,21,60,v,g,g?4:0);
        }
        rs_lfo_field(0,37,53,(hot||count)?(d>=5?"SKY":"RES"):"OFF",r,r?1:0);
        rs_lfo_field(53,37,78,(hot||count)?(d>=5?mod_sky_dest[d-5]:mod_res_dest[d]):"--",r,r?2:0);
        rs_lfo_number(v,"",amount,"%");rs_lfo_field(131,37,60,v,r,r?3:0);
        rs_lfo_number(v,"",pos,"/");unsigned len=str_len(v);fmt_int(v+len,count);
        rs_lfo_field(191,37,49,v,r,r?4:0);
        cv_rect(0,53,240,1,C_LINE);cv_blit(0,24+j*54);le_prepare();
    }
}
"""
def apply(a,rep):
    a=rep(a,"static void draw_page(void)",DASH+"\nstatic void draw_page(void)")
    a=rep(a,"    if(rs_is_seq(page)&&(panel_bank&128u)){",
        """    if(rs_lfo_page(page)){rs_lfo_dashboard();shown_page=page;return;}
    if(rs_is_seq(page)&&(panel_bank&128u)){""")
    a=rep(a,"    int seq_edit_switched=0;",
        """    if(changing_page&&rs_lfo_page(page)){
        if(rs_lfo_page(prior_page)&&page!=P_LFO_SYNC&&prior_page!=P_LFO_SYNC)panel_bank=prior_bank&1u;
        rs_lfo_pick_first();
    }
    int seq_edit_switched=0;""")
    a=rep(a,"    }else if(page==P_HOME){\n        const int delta=in->knob[FW_KNOB_ALGO];",
        """    }else if(rs_lfo_page(page)){
        if(!changing_page)rs_lfo_input(in);
    }else if(page==P_HOME){
        const int delta=in->knob[FW_KNOB_ALGO];""")
    return a
