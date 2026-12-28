#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define RGB(r,g,b) ((uint16_t)(((r)>>3)<<11|((g)>>2)<<5|((b)>>3)))
#define C_LINE RGB(31,53,59)
#define C_BG RGB(8,21,25)
#define C_WHITE RGB(255,255,255)
#define C_HI C_WHITE
#define C_GRAY RGB(128,128,128)
#define VIS_H 96
#define VIS_Y 144
enum {P_RES,P_LOC_A,P_LOC_B,P_DRUM,P_ONLY_K,P_HOME,P_VIS,P_CHANCE,P_ORB_MOD,P_COUNT};
enum {F_ENUM,F_NOTE,F_MIDI,F_PCT};
enum {D_SEND=1,L_POS=1,L_SIZE=1,L_PITCH=0,O_RES_LOC=1,L_DENS=1,L_TEX=1,L_BLEND=1,L_SPREAD=1,L_FB=1,L_MODE=2,L_QUALITY=2,O_DEJA=3,O_RATE,O_SPREAD,O_LENGTH,O_DENSITY,O_BIAS,O_JITTER,O_STEPS,O_STRUM,O_PITCH,O_DRUM,O_MOD,S_BPM,S_TRANSPOSE};
enum {LP_RES_STRUCT,LP_RES_POS,LP_RES_MODEL,LP_LOC_FREEZE,LP_LOC_MODE};
enum {LS_BPM,LS_PLAY};
typedef struct {int32_t lo,hi;int fmt;} prm_t;
static const prm_t PRM[]={{-24,24,F_PCT},{0,1000,F_PCT},{0,4,F_ENUM},{0,1000,F_PCT},{0,1000,F_PCT},{0,1000,F_PCT},{0,1000,F_PCT},{0,1000,F_PCT},{0,1000,F_PCT},{0,1000,F_PCT},{0,1000,F_PCT},{0,1,F_ENUM},{0,1,F_ENUM},{0,2,F_ENUM},{0,1000,F_PCT},{30,300,F_PCT},{-24,24,F_PCT}};
static const int8_t PAGE_PRM[P_COUNT][7]={
    {2,2,0,1,1,1,1},{2,0,2,1,1,1,1},{2,0,2,1,1,1,2},
    {2,1,1,-1,-1,-1,-1},{-1,-1,-1,1,1,2,-1},{-1,-1,-1,-1,-1,-1,-1},{-1,-1,-1,-1,-1,-1,-1}
};
static int page,touched=-1,shown_page=-1;static uint32_t fm1_ms,touched_ms;
static int le_param[5],le_drum_kit,le_drum_volume=800,le_sky_enabled,ls_param[2]={120,0};
static const char *N_MODEL[]={"MODAL","SYMPATHY","STRING","FM VOICE","CHORDS"};
static const char *N_DRUM_KIT[]={"STANDARD","80","PERC"};
static int W,H,sample_mode;static uint8_t le_visual_res_hit;static uint16_t le_visual_res_position;
static unsigned calls;
static const int FONT_S=0;
static unsigned str_len(const char *s){return (unsigned)strlen(s);}
static void str_cpy(char *dst,const char *src,unsigned n){snprintf(dst,n,"%s",src);}
static void fmt_int(char *dst,int n){snprintf(dst,16,"%d",n);}
static int text_w(const int *font,const char *s){(void)font;return (int)strlen(s)*8;}
static const char *prm_label(int id){(void)id;return "EXTREMELY LONG LABEL";}
static void prm_text(char *dst,int id,int32_t v){(void)id;fmt_int(dst,v);}
static void cv_begin(unsigned w,unsigned h,uint16_t c){(void)c;assert(w*h<=240u*124u);W=(int)w;H=(int)h;}
static void cv_rect(int x,int y,int w,int h,uint16_t c){(void)c;assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=W&&y+h<=H);calls++;}
static void cv_line(int x,int y,int x1,int y1,uint16_t c){cv_rect(x,y,1,1,c);cv_rect(x1,y1,1,1,c);}
static void cv_text(int x,int y,const int *font,const char *s,uint16_t c){cv_rect(x,y,text_w(font,s),16,c);}
static void cv_blit(unsigned x,unsigned y){assert(x+(unsigned)W<=240&&y+(unsigned)H<=240);}
static void le_prepare(void){}
static int32_t prm_get(int id){return PRM[id].lo;}
static void lcd_fill(int x,int y,int w,int h,uint16_t c){(void)c;assert(x>=0&&y>=0&&x+w<=240&&y+h<=240);}
#include "panel_banks.inc"
#include "banked_rotary.inc"
#include "resonator_view.inc"
#include "sky_panel.inc"
#include "orbiter_panel.inc"
enum { P_ENV=100,P_ENV_CFG,P_PATCH,P_LFO1,P_LFO2,P_LFO3,P_LFO4,P_LFO_SYNC };
enum {RD_WET};
static uint8_t le_visual_drum_hit[8],le_visual_cv_active;
static int16_t le_visual_cv[5],le_master_amount=1000,le_drum_send=1000,le_master_enabled=1;
static uint32_t le_rev_diag[1];
static struct { unsigned attack,decay,release,sustain,env_source,env_mode;
    struct {unsigned waveform,depth,offset,unipolar;} lfo[4];
} mod_ui;
static char const *N_ENV_INPUT[]={"KEY","SEQ","ORB"},*N_ENV_MODE[]={"GATE","SHOT","LOOP"};
static char const *N_PATCH_SRC[]={"X1","X2","X3","Y","LFO1","LFO2","LFO3","LFO4","ENV"};
static const char *mod_sky_dest[]={"POSITION"},*mod_res_dest[]={"STRUCTURE"};
static unsigned mod_src,mod_dest,mod_module,mod_full;
static int mod_route_amount(void){return 50;}
static unsigned mod_lfo_index(void){return 0;}
#include "visualizer_views.inc"
static unsigned frame_n;
#include "living_sky.inc"

int main(void){
    assert(panel_bank_count(P_RES)==2);
    assert(panel_slot_key(P_RES,1,0)==1&&panel_slot_key(P_RES,1,1)==2&&panel_slot_key(P_RES,1,2)==3);
    assert(panel_key_slot(P_RES,1,4)==-1);
    for(int pos=0;pos<=1000;pos+=1000){
        int x,y,prev_y=51;
        for(unsigned age=0;age<=1500;age++){
            rs_mallet_pose(pos,age,1,&x,&y);
            assert(x==55+pos*130/1000&&y<=prev_y&&prev_y-y<=1);
            if(age>=300)assert(y==35);
            prev_y=y;
        }
    }
    /* The actual observed strike survives page redraws and parameter edits. */
    page=P_RES;fm1_ms=1000;le_visual_res_position=800;++le_visual_res_hit;
    rs_resonator_observe();assert(rs_res_struck&&rs_res_strike_pos==800&&rs_res_age()==0);
    fm1_ms+=299;shown_page=-1;draw_resonator();
    assert(rs_res_strike_pos==800&&rs_res_age()==299);
    fm1_ms+=301;rs_resonator_observe();assert(!rs_res_active&&rs_res_age()==600);
    fm1_ms+=10000;le_param[LP_RES_POS]=0;draw_resonator();
    assert(rs_res_strike_pos==800&&rs_res_age()==600);
    for(page=P_RES;page<P_COUNT;page++){
        unsigned seen=0;
        for(panel_bank=0;panel_bank<panel_bank_count(page);panel_bank++){
            unsigned keys=0;assert(panel_bank_name());
            for(int slot=0;slot<panel_slot_count(page);slot++){
                unsigned k=panel_slot_key(page,panel_bank,slot);
                if(k){assert(k<=4&&!(keys&(1u<<k))&&!(seen&(1u<<slot)));keys|=1u<<k;seen|=1u<<slot;assert(panel_key_slot(page,panel_bank,k)==slot);}
                int id=panel_param(page,slot);
                if(panel_is_sky(page)){
                    sky_tile(slot,id,-100);sky_tile(slot,id,0);sky_tile(slot,id,1000);
                }else if(panel_is_orbiter(page)){
                    orb_tile(slot,id,PRM[id].lo);orb_tile(slot,id,PRM[id].hi);
                }else{draw_slot(slot,id,-100);draw_slot(slot,id,0);draw_slot(slot,id,1000);}
            }
        }
        for(int i=0;i<panel_slot_count(page);i++)assert(!!(seen&(1u<<i))==(panel_param(page,i)>=0&&!panel_dedicated_slot(page,i)));
    }
    page=P_LOC_A;for(panel_bank=0;panel_bank<3;panel_bank++){shown_page=-1;draw_sky_panel();}
    assert(sky_ink(RS_PANEL_CAP,1)==RS_PANEL_CAP);
    assert(sky_ink(RS_PANEL_CAP,0)==RGB(16,40,40));
    for(int i=0;i<5;i++)for(sample_mode=0;sample_mode<2;sample_mode++){
        if(sample_mode){++le_visual_res_hit;fm1_ms+=35;}else fm1_ms+=1000;shown_page=page;le_param[LP_RES_MODEL]=i;le_param[LP_RES_STRUCT]=0;le_param[LP_RES_POS]=0;draw_resonator();
        le_param[LP_RES_STRUCT]=1000;le_param[LP_RES_POS]=1000;draw_resonator();
    }
    for(home_track=0;home_track<2;home_track++)draw_home();
    page=P_DRUM;shown_page=page;
    draw_rs_drums();for(int j=0;j<8;j++)++le_visual_drum_hit[j];draw_rs_drums();
    page=P_CHANCE;
    assert(panel_bank_count(page)==4&&panel_slot_count(page)==14);
    assert(orb_tiles[1][4]==18&&orb_tiles[2][4]==18);
    for(int i=0;i<8;i++)for(int j=i+1;j<8;j++){
        const uint8_t *a=orb_tiles[i],*b=orb_tiles[j];
        assert(a[0]+a[2]<=b[0]||b[0]+b[2]<=a[0]||a[1]+a[3]<=b[1]||b[1]+b[3]<=a[1]);
    }
    for(panel_bank=0;panel_bank<4;panel_bank++){shown_page=-1;draw_orbiter_panel();}
    assert(panel_key_slot(page,0,1)==1&&panel_key_slot(page,0,2)==4&&panel_key_slot(page,0,3)==6&&panel_key_slot(page,0,4)==0);
    assert(panel_key_slot(page,1,1)==2&&panel_key_slot(page,1,4)==3);
    assert(panel_key_slot(page,3,3)==-1&&panel_key_slot(page,3,4)==-1);
    le_rev_diag[RD_WET]=32768;draw_rs_reverb();le_master_enabled=0;draw_rs_reverb();
    page=P_ENV;mod_ui.attack=10000;mod_ui.decay=10000;mod_ui.release=10000;
    mod_ui.sustain=65535;le_visual_cv_active=1;le_visual_cv[4]=32767;draw_rs_mod();
    mod_ui.attack=mod_ui.decay=mod_ui.release=mod_ui.sustain=0;draw_rs_mod();
    page=P_LFO1;
    for(unsigned w=0;w<5;w++){for(int j=0;j<4;j++){mod_ui.lfo[j].waveform=w;mod_ui.lfo[j].depth=32767;mod_ui.lfo[j].offset=0xffffffffu;mod_ui.lfo[j].unipolar=j&1;le_visual_cv[j]=j&1?32767:-32768;}draw_rs_mod();}
    page=P_PATCH;draw_rs_mod();mod_module=1;draw_rs_mod();
    page=P_VIS;shown_page=-1;le_sky_enabled=1;le_master_enabled=1;le_rev_diag[RD_WET]=32768;
    for(int mode=0;mode<4;mode++)for(int model=0;model<5;model++){
        le_param[LP_LOC_MODE]=mode;le_param[LP_RES_MODEL]=model;
        ++le_visual_res_hit;le_visual_res_position=1000;fm1_ms+=40;
        for(int j=0;j<8;j++)++le_visual_drum_hit[j];
        draw_living_sky();shown_page=P_VIS;
        fm1_ms+=35;draw_living_sky();
    }
    uint16_t phase=living_sky_phase;le_param[LP_LOC_FREEZE]=1;
    fm1_ms+=500;draw_living_sky();assert(living_sky_phase==phase);
    le_sky_enabled=0;draw_living_sky();
    assert(calls>3000);
    puts("PASS all module bounds, Living Sky strips, all five models/four modes, freeze phase, Home and mallet");
}

