# SPDX-License-Identifier: GPL-3.0-only
"""Stage 14C: Living Sky uses existing mixer levels, Sky Blend and Reverb Mix."""
import stage14b_living_sky as previous
startup_patch=previous.startup_patch
engine_patch=previous.engine_patch
header_patch=previous.header_patch

INPUT=r'''
static int rs_living_level(unsigned k){
    return k==0?prm_get(O_RES_OUT):k==1?le_r2_get(LE_R2_VOLUME):k==2?prm_get(D_VOLUME):prm_get(L_BLEND);
}
static void rs_living_input(const fw_input_t* in){
    for(unsigned k=0;k<4;k++){
        int d=in->knob[FW_KNOB_1+k];
        if(!d)continue;
        int v=rs_living_level(k)+d*10*(d>2||d< -2?4:1);
        if(k==1)le_r2_set(LE_R2_VOLUME,v);
        else prm_set(k==0?O_RES_OUT:k==2?D_VOLUME:L_BLEND,v);
    }
    int d=in->knob[FW_KNOB_ALGO];
    if(d)prm_set(G_MASTER_ENABLE,prm_get(G_MASTER_ENABLE)+d*PRM[G_MASTER_ENABLE].step*(d>2||d< -2?4:1));
}
'''
def patch(source):
    s=previous.patch(source)
    a=s.index('static const uint8_t living_controls[]=')
    b=s.index('static void living_background(int strip)',a)
    s=s[:a]+INPUT+s[b:]
    old='''            char bpm[16];fmt_int(bpm,prm_get(S_BPM));
            unsigned n=str_len(bpm);str_cpy(bpm+n," BPM",sizeof bpm-n);
            cv_text(238-text_w(&FONT_T,bpm),20,&FONT_T,bpm,RS_V_JADE);'''
    new='''            char rev[16]="REV ";fmt_int(rev+4,(prm_get(G_MASTER_ENABLE)+5)/10);
            unsigned n=str_len(rev);str_cpy(rev+n,"%",sizeof rev-n);
            cv_text(238-text_w(&FONT_T,rev),20,&FONT_T,rev,RS_V_GOLD);'''
    assert s.count(old)==1;s=s.replace(old,new)
    old='static const char* const labels[]={"SKY MIX","REVERB","DEJA VU","DRUMS"};'
    assert s.count(old)==1;s=s.replace(old,'static const char* const labels[]={"RESO 1","RESO 2","DRUMS","SKY BLEND"};')
    old='uint16_t ink=i==0?RS_V_LAV:i==2?RS_V_JADE:RS_V_GOLD;'
    assert s.count(old)==1;s=s.replace(old,'uint16_t ink=i==3?RS_V_LAV:RS_V_GOLD;')
    old='''                int raw=prm_get(living_controls[i]);
                if(i==2)rs_dv_readout(val,raw);
                else prm_text(val,living_controls[i],raw);'''
    assert s.count(old)==1;s=s.replace(old,'                fmt_int(val,(rs_living_level(i)+5)/10);')
    assert s.count('"Stage 14B",RS_PANEL_CHAMP')==1
    return s.replace('"Stage 14B",RS_PANEL_CHAMP','"Stage 14C",RS_PANEL_CHAMP')

COMMAND="stage14ccheck"
PASS_TAG="STAGE14C PASS"
HOST=previous.HOST.replace('"stage14bcheck"','"stage14ccheck"').replace("STAGE14B PASS","STAGE14C PASS")
a=HOST.index('        const int ids[]={L_BLEND,G_MASTER_ENABLE,O_DEJA,D_VOLUME};')
b=HOST.index('        // Visual performance edits are existing saved parameters',a)
HOST=HOST[:a]+r'''
        prm_set(O_RES_OUT,500);le_r2_set(LE_R2_VOLUME,500);
        prm_set(D_VOLUME,500);prm_set(L_BLEND,500);
        prm_set(G_MASTER_ENABLE,500);prm_set(S_BPM,120);
        const int mode=prm_get(L_MODE),deja=prm_get(O_DEJA);
        for(unsigned k=0;k<4;k++){
            in.knob[FW_KNOB_1+k]=1;app_frame(&in);in.knob[FW_KNOB_1+k]=0;
            for(unsigned j=0;j<4;j++)LCHECK(rs_living_level(j)==500+(j<=k?10:0));
            LCHECK(page==P_VIS&&prm_get(S_BPM)==120&&prm_get(L_MODE)==mode&&prm_get(O_DEJA)==deja&&prm_get(G_MASTER_ENABLE)==500);
        }
        in.knob[FW_KNOB_ALGO]=1;app_frame(&in);in.knob[FW_KNOB_ALGO]=0;
        LCHECK(prm_get(G_MASTER_ENABLE)==510&&prm_get(S_BPM)==120&&page==P_VIS);
        for(unsigned k=0;k<4;k++)LCHECK(rs_living_level(k)==510);
        // Verify exact lower/upper clamps on every control and Reverb.
        for(unsigned i=0;i<2;i++){
            for(unsigned k=0;k<4;k++)in.knob[FW_KNOB_1+k]=i?127:-127;
            in.knob[FW_KNOB_ALGO]=i?127:-127;app_frame(&in);
            for(unsigned k=0;k<4;k++){in.knob[FW_KNOB_1+k]=0;LCHECK(rs_living_level(k)==(i?1000:0));}
            in.knob[FW_KNOB_ALGO]=0;LCHECK(prm_get(G_MASTER_ENABLE)==(i?1000:0)&&prm_get(S_BPM)==120);
        }
        LCHECK(project_active==rs_category_slot(0)&&prm_get(O_DEJA)==deja);
''' + HOST[b:]
