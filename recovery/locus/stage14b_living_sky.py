# SPDX-License-Identifier: GPL-3.0-only
"""Living Sky performance screen, with a sampled independent Sky return meter."""
import stage14a_manual_geometry as previous
startup_patch=previous.startup_patch
SCENE=r'''
/* Three splash-inspired orbs with actual instrument signal state. */
static void living_full_ring(int strip,int x,int y,int r,uint16_t c){
    living_ellipse(strip,x,y,r,r,rs_tint(c,38));
    living_ellipse(strip,x,y,r-2,r-2,rs_tint(c,72));
}
static const uint8_t living_controls[]={L_BLEND,G_MASTER_ENABLE,O_DEJA,D_VOLUME};
static void rs_living_input(const fw_input_t* in){
    for(unsigned k=0;k<4;k++){
        int id=living_controls[k],d=in->knob[FW_KNOB_1+k];
        if(d)prm_set(id,prm_get(id)+d*PRM[id].step*(d>2||d< -2?4:1));
    }
    int bpm=in->knob[FW_KNOB_ALGO];
    if(bpm)prm_set(S_BPM,prm_get(S_BPM)+bpm);
}
static void living_background(int strip){
    const int t=living_sky_phase&63;
    const int energy=rs_v_energy();
    const int r2=le_r2_meter();
    const unsigned p=le_rev_diag[RD_OUT];
    const unsigned pulse=p>24576u?18u:p/1366u;
    const int mode=le_param[LP_LOC_MODE];
    unsigned sky_peak=(uint32_t)le_visual_sky_peak*(uint32_t)ab_gain_target>>15;
    unsigned sky_pulse=0;while(sky_peak>1&&sky_pulse<15){sky_peak>>=1;sky_pulse++;}
    /* The source level is the actual gated Sky return, not the master mix. */
    /* Tiny stars are static, with intensity from the current output. */
    for(int j=0;j<42;j++){
        int x=9+(j*71+17)%222,y=36+(j*53+11)%153;
        living_line(strip,x,y,x+(j%7==0),y,rs_tint(j%3?RS_V_LAV:RS_V_ICE,10+pulse+(j%5)*3));
    }
    for(int j=0;j<48;j++){
        int x=120+rs_sin(j*64/48+16)*89/64,y=115+rs_sin(j*64/48)*78/64;
        living_line(strip,x,y,x,y,rs_tint(RS_V_JADE,32+pulse));
    }
    living_full_ring(strip,120,76,38,RS_V_JADE);
    living_full_ring(strip,76,137,46,RS_V_GOLD);
    living_full_ring(strip,164,137,46,RS_V_LAV);
    /* Orbiter: use true t event counters / x values, not an audio oscillator. */
    if(strip==0)for(int j=0;j<3;j++){
        unsigned phase=j==0?orb_view.t1:j==1?orb_view.t2:orb_view.t3;
        int a=(int)(phase*7u+orb_view.x[j]/4u+j*21u)&63;
        int px=120,py=76;
        for(int k=0;k<=32;k++){
            int q=k*2,x=120+rs_sin(q+16)*31/64,y=76+rs_sin(q)*10/64;
            int dx=x-120,dy=y-76,rot=j*11;
            x=120+(dx*rs_sin(rot+16)-dy*rs_sin(rot))/64;
            y=76+(dx*rs_sin(rot)+dy*rs_sin(rot+16))/64;
            if(k)living_line(strip,px,py,x,y,rs_tint(RS_V_JADE,41+j*11));
            px=x;py=y;
        }
        int dx=rs_sin(a+16)*31/64,dy=rs_sin(a)*10/64,rot=j*11;
        int x=120+(dx*rs_sin(rot+16)-dy*rs_sin(rot))/64;
        int y=76+(dx*rs_sin(rot)+dy*rs_sin(rot+16))/64;
        living_line(strip,x-1,y,x+1,y,RS_V_ICE);living_line(strip,x,y-1,x,y+1,RS_V_ICE);
    }
    /* Resonator 2's own meter moves the harmonic strings below R1. */
    int level=r2>1000?1000:r2;
    if(strip==120)for(int j=0;j<7;j++){
        int x=52+j*8,h=5+(j<4?j:6-j)*2,amp=level/250;
        int px=x,py=161-h;
        for(int k=1;k<=8;k++){
            int nx=x+rs_sin(k*7+j*9+(int)(fm1_ms/19u&63u))*amp/64,y=161-h+k*(h+8)/8;
            living_line(strip,px,py,nx,y,rs_tint(RS_V_GOLD,28+level/22));px=nx;py=y;
        }
    }
    if(le_sky_enabled){
        int amount=24+(int)sky_pulse*4;
        if(mode==0){
            for(int j=0;j<58;j++){
                int r=5+j%29,a=j*9+t, x=164+rs_sin(a+16)*r/64,y=137+rs_sin(a)*r/64;
                living_line(strip,x,y,x+(j%7==0),y,rs_tint(j%3?RS_V_LAV:RS_V_ICE,amount+j%16));
            }
        }else if(mode==1){
            for(int j=0;j<6;j++){
                int px=132,py=119+j*7;
                for(int k=1;k<=20;k++){
                    int x=132+k*64/20,y=119+j*7+rs_sin(k*5+t+j*7)*(4+(int)sky_pulse/3)/64;
                    living_line(strip,px,py,x,y,rs_tint(j%2?RS_V_LAV:RS_V_ICE,amount));px=x;py=y;
                }
            }
        }else if(mode==2){
            for(int j=1;j<=4;j++)living_ellipse(strip,164,137,j*9,j*7,rs_tint(j%2?RS_V_LAV:RS_V_ICE,amount));
        }else{
            for(int j=0;j<17;j++){
                int x=132+j*4,h=4+(rs_sin(j*11+t)+64)*(18+(int)sky_pulse)/128;
                living_line(strip,x,137-h,x,137+h,rs_tint(j%2?RS_V_LAV:RS_V_ICE,amount));
            }
        }
    }
    /* Real wet level glows on the outer arcs; drums pulse at the edges. */
    unsigned wet=le_rev_diag[RD_WET]/400u;if(wet>40u)wet=40;
    if(wet)living_ellipse(strip,120,136,97,55,rs_tint(RS_V_LAV,15+wet));
    if(strip==120)for(int j=0;j<5;j++){
        int px=5,py=193+rs_sin(j*4+t)*(5+energy+(int)pulse/3)/64+j*3;
        for(int k=1;k<=32;k++){
            int x=5+k*230/32,y=193+rs_sin(k*4+j*4+t)*(5+energy+(int)pulse/3)/64+j*3;
            living_line(strip,px,py,x,y,rs_tint(j<2?RS_V_JADE:RS_V_LAV,20+pulse+j*5));px=x;py=y;
        }
    }
}
'''
def patch(source):
    s=previous.patch(source)
    s=s.replace('static int rs_v_y(int y){return 54+y*132/96;}','static int rs_v_y(int y){return 108+y*47/96;}\nstatic int rs_v_x(int x){return 32+x*88/240;}')
    s=s.replace('else living_line(strip,x0,rs_v_y(y0),x1,rs_v_y(y1),c);','else living_line(strip,rs_v_x(x0),rs_v_y(y0),rs_v_x(x1),rs_v_y(y1),c);')
    s=s.replace('else living_ellipse(strip,x,rs_v_y(y),rx,ry*132/96,c);','else living_ellipse(strip,rs_v_x(x),rs_v_y(y),rx*88/240,ry*47/96,c);')
    i=s.index('static void living_background(int strip)');j=s.index('static void living_resonator',i)
    s=s[:i]+SCENE+s[j:]
    s=s.replace('        if(le_rev_diag[RD_WET]){\n            unsigned level=le_rev_diag[RD_WET]/400u;if(level>40u)level=40;\n            for(int j=0;j<3;j++)living_ellipse(strip,120,120,91+j*8,74+j*12,rs_tint(j==1?RS_V_JADE:RS_V_LAV,16+level));\n        }','')
    s=s.replace('            int x=j<4?18:222,y=35+(j%4)*55,r=12-living_drum_glow[j];','            int x=j<4?17:223,y=72+(j%4)*29,r=12-living_drum_glow[j];')
    a='        cv_blit(0,(unsigned)strip);\n        le_prepare();\n    }\n}\n\n/* Same parameters as Orbiter route bank.'
    b='''        if(strip==0){
            cv_text((240-text_w(&FONT_S,"R E S O N A N T"))/2,2,&FONT_S,"R E S O N A N T",RS_V_ICE);
            cv_text((240-text_w(&FONT_O,"S K Y"))/2,20,&FONT_O,"S K Y",RS_V_JADE);
            cv_line(48,27,91,27,rs_tint(RS_V_JADE,65));
            cv_line(149,27,184,27,rs_tint(RS_V_JADE,65));
            char bpm[16];fmt_int(bpm,prm_get(S_BPM));
            unsigned n=str_len(bpm);str_cpy(bpm+n," BPM",sizeof bpm-n);
            cv_text(238-text_w(&FONT_T,bpm),20,&FONT_T,bpm,RS_V_JADE);
        }else{
            cv_rect(0,94,240,26,C_BG);
            cv_rect(0,94,240,1,C_LINE);
            static const char* const labels[]={"SKY MIX","REVERB","DEJA VU","DRUMS"};
            for(unsigned i=0;i<4;i++){
                const int x=30+60*(int)i;
                uint16_t ink=i==0?RS_V_LAV:i==2?RS_V_JADE:RS_V_GOLD;
                cv_text(x-text_w(&FONT_T,labels[i])/2,96,&FONT_T,labels[i],ink);
                char val[20];
                int raw=prm_get(living_controls[i]);
                if(i==2)rs_dv_readout(val,raw);
                else prm_text(val,living_controls[i],raw);
                cv_text(x-text_w(&FONT_O,val)/2,106,&FONT_O,val,C_WHITE);
            }
        }
        cv_blit(0,(unsigned)strip);
        le_prepare();
    }
}

/* Same parameters as Orbiter route bank.'''
    assert s.count(a)==1
    s=s.replace(a,b)
    anchor="    if(page==P_MIXER){\n        if(!changing_page)rs_mixer_input(in);"
    assert s.count(anchor)==1
    s=s.replace(anchor,"    if(page==P_VIS){\n        if(!changing_page)rs_living_input(in);\n    }else "+anchor.lstrip())
    assert s.count('"Stage 14A",RS_PANEL_CHAMP')==1
    return s.replace('"Stage 14A",RS_PANEL_CHAMP','"Stage 14B",RS_PANEL_CHAMP')

def engine_patch(s):
    a='volatile uint16_t le_visual_res_position, le_visual_res_peak;'
    assert s.count(a)==1
    s=s.replace(a,a+'\nvolatile uint16_t le_visual_sky_peak;')
    a='    float peak_in = 0.f, peak_wet = 0.f;'
    assert s.count(a)==1
    s=s.replace(a,a+'\n    float visual_sky_peak = 0.f;')
    a='      peak_in = std::max(peak_in, std::max(fabsf(rev_io[0][i]), fabsf(rev_io[1][i])));'
    assert s.count(a)==1
    s=s.replace(a,a+'''
      // Decimated read-only meter of the gated Sky return before master FX.
      // Six sample pairs per 48-frame tick; no buffer or DSP-state writes.
      if ((i & 7) == 0 && wet_gain != 0.f) {
        visual_sky_peak = std::max(visual_sky_peak,
          std::max(fabsf(wet_gain * loc_l[i]), fabsf(wet_gain * loc_r[i])));
      }''')
    a='    le_rev_diag[RD_MIX_TICKS] = fw_ticks() - mix_start;'
    assert s.count(a)==1
    s=s.replace(a,'''    const uint16_t sky_measured = visual_sky_peak >= 1.f ? 32767u :
        static_cast<uint16_t>(visual_sky_peak * 32767.f);
    const uint16_t sky_held = le_visual_sky_peak;
    const uint16_t sky_fall = sky_held - ((sky_held + 63u) >> 6);
    le_visual_sky_peak = std::max(sky_measured, sky_fall);
'''+a)
    a='  le_sky_enabled = 0;'
    assert s.count(a)==1
    return s.replace(a,a+'\n  le_visual_sky_peak = 0;')

def header_patch(s):
    a='extern volatile uint16_t le_visual_res_position, le_visual_res_peak;'
    assert s.count(a)==1
    return s.replace(a,a+'\nextern volatile uint16_t le_visual_sky_peak;')

COMMAND="stage14bcheck"
PASS_TAG="STAGE14B PASS"
HOST=previous.HOST.replace('"stage14acheck"','"stage14bcheck"').replace("STAGE14A PASS","STAGE14A PASS")
HOST+=r'''
    if(str_eq(cmd,"stage14bcheck")){
        #define LCHECK(c) do{if(!(c)){fprintf(stderr,"living sky test line %d page=%d sky=%u\n",__LINE__,page,le_visual_sky_peak);abort();}}while(0)
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        project_slot=rs_category_slot(0);LCHECK(project_load_slot());
        page=P_VIS;shown_page=-1;rs_banner_active=0;app_frame(&in);
        const int ids[]={L_BLEND,G_MASTER_ENABLE,O_DEJA,D_VOLUME};
        int initial[4];
        for(unsigned k=0;k<4;k++){
            prm_set(ids[k],500);initial[k]=prm_get(ids[k]);
        }
        prm_set(S_BPM,120);
        int initial_bpm=prm_get(S_BPM),mode=prm_get(L_MODE);
        for(unsigned k=0;k<4;k++){
            in.knob[FW_KNOB_1+k]=1;app_frame(&in);in.knob[FW_KNOB_1+k]=0;
            for(unsigned j=0;j<4;j++)LCHECK(prm_get(ids[j])==initial[j]+(j<=k?10:0));
            LCHECK(page==P_VIS&&prm_get(S_BPM)==initial_bpm&&prm_get(L_MODE)==mode);
        }
        in.knob[FW_KNOB_ALGO]=5;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
        LCHECK(prm_get(S_BPM)==125&&page==P_VIS&&project_active==rs_category_slot(0));
        // Visual performance edits are existing saved parameters, not new state.
        in.knob[FW_KNOB_PRESET]=1;ls_param[LS_PLAY]=1;app_frame(&in);in.knob[FW_KNOB_PRESET]=0;
        LCHECK(page==P_VIS&&project_active==rs_category_slot(1)&&!ls_param[LS_PLAY]);
        project_slot=rs_category_slot(0);LCHECK(project_load_slot());rs_banner_active=0;
        // Real Sky return meter, including bypass decay, with a routed live note.
        prm_set(L_VERB,1);prm_set(L_MODE,0);prm_set(L_BLEND,0);
        prm_set(O_RES_LOC,1000);prm_set(O_LOC_OUT,1000);
        host_frames(20);
        le_event(LE_EV_STRUM,60);host_frames(15);
        unsigned peak=le_visual_sky_peak;
        for(unsigned j=0;j<20;j++){host_frames(1);if(le_visual_sky_peak>peak)peak=le_visual_sky_peak;}
        LCHECK(peak>0);
        prm_set(L_VERB,0);host_frames(120);LCHECK(le_visual_sky_peak==0);
        // Render all four mode visuals with real playback, not fake values.
        project_slot=rs_category_slot(0);LCHECK(project_load_slot());
        rs_banner_active=0;prm_set(L_VERB,1);prm_set(O_RES_LOC,1000);prm_set(O_LOC_OUT,1000);
        ls_param[LS_PLAY]=1;
        const char* screens[]={"build/host/living-granular.ppm","build/host/living-stretch.ppm","build/host/living-loop.ppm","build/host/living-spectral.ppm"};
        for(unsigned m=0;m<4;m++){
            prm_set(L_MODE,m);host_frames(50);le_event(LE_EV_STRUM,60);host_frames(10);
            LCHECK(page==P_VIS);host_write_ppm(screens[m]);
        }
        ls_param[LS_PLAY]=0;
        printf("STAGE14B PASS live controls, global recall, actual Sky return peak %u, bypass meter decay, four live visual modes\n",peak);
        #undef LCHECK
    }
'''
