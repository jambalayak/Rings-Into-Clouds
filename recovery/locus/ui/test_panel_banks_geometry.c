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
enum {P_RES,P_LOC_A,P_LOC_B,P_DRUM,P_ONLY_K,P_HOME,P_COUNT};
enum {F_ENUM,F_NOTE,F_MIDI,F_PCT};
enum {D_SEND=1,L_POS=1,L_SIZE=1,L_PITCH=0,O_RES_LOC=1,L_DENS=1,L_TEX=1,L_BLEND=1,L_SPREAD=1,L_FB=1,L_MODE=2,L_QUALITY=2};
enum {LP_RES_STRUCT,LP_RES_POS,LP_RES_MODEL,LP_LOC_FREEZE};
enum {LS_BPM,LS_PLAY};
typedef struct {int32_t lo,hi;int fmt;} prm_t;
static const prm_t PRM[]={{-24,24,F_PCT},{0,1000,F_PCT},{0,4,F_ENUM}};
static const int8_t PAGE_PRM[P_COUNT][7]={
    {2,2,0,1,1,1,1},{2,0,2,1,1,1,1},{2,0,2,1,1,1,2},
    {2,1,1,-1,-1,-1,-1},{-1,-1,-1,1,1,2,-1},{-1,-1,-1,-1,-1,-1,-1}
};
static int page,touched=-1,shown_page=-1;static uint32_t fm1_ms,touched_ms;
static int le_param[4],le_drum_kit,le_drum_volume=800,le_sky_enabled,ls_param[2]={120,0};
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
int main(void){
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
    assert(calls>1000);
    puts("PASS bank bijection, dial and model primitive bounds at silence/full scale, Home");
}
