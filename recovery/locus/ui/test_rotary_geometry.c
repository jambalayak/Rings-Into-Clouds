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
enum {P_RES,P_LOC_A,P_LOC_B,P_OTHER};
enum {F_ENUM,F_NOTE,F_MIDI,F_PCT};
enum {D_SEND=1};
typedef struct {int32_t lo,hi;int fmt;} prm_t;
static const prm_t PRM[]={{-24,24,F_PCT},{0,1000,F_PCT},{0,4,F_ENUM}};
static int page,touched=-1;static uint32_t fm1_ms,touched_ms;
static int W,H;
static unsigned calls;
static const int FONT_S=0;
static unsigned str_len(const char *s){return (unsigned)strlen(s);}
static void str_cpy(char *dst,const char *src,unsigned n){snprintf(dst,n,"%s",src);}
static void fmt_int(char *dst,int n){snprintf(dst,20,"%d",n);}
static int text_w(const int *font,const char *s){(void)font;return (int)strlen(s)*8;}
static const char *prm_label(int id){(void)id;return "EXTREMELY LONG LABEL";}
static void prm_text(char *dst,int id,int32_t v){(void)id;fmt_int(dst,v);}
static void cv_begin(unsigned w,unsigned h,uint16_t c){(void)c;assert(w*h<=240u*124u);W=(int)w;H=(int)h;}
static void cv_rect(int x,int y,int w,int h,uint16_t c){(void)c;assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=W&&y+h<=H);calls++;}
static void cv_line(int x,int y,int x1,int y1,uint16_t c){cv_rect(x,y,1,1,c);cv_rect(x1,y1,1,1,c);}
static void cv_text(int x,int y,const int *font,const char *s,uint16_t c){cv_rect(x,y,text_w(font,s),16,c);}
static void cv_blit(unsigned x,unsigned y){assert(x+(unsigned)W<=240&&y+(unsigned)H<=144);}
#include "rotary_panel.inc"
int main(void){
    for(page=P_RES;page<=P_OTHER;page++)
        for(int slot=0;slot<7;slot++)
            for(int id=-1;id<3;id++){
                draw_slot(slot,id,-100);
                draw_slot(slot,id,0);
                draw_slot(slot,id,1000);
            }
    assert(calls>1000);
    puts("PASS rotary primitive bounds and tile extents, clamped values and long labels");
}
