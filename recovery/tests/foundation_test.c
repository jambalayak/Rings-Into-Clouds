/* SPDX-License-Identifier: MPL-2.0 */
/* Host unity fixture: exact app.c, pinned plat.h/fastmath.h, mocked device I/O. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "plat.h"
static uint32_t now, keys, buttons, midi[64], midi_at, midi_end, leds_calls, draw_calls, lock_depth;
static int enc[NE];
#define RGB(r,g,b) ((uint16_t)(((r)>>3)<<11 | ((g)>>2)<<5 | ((b)>>3)))
static int FONT_XS, FONT_B;
static void cv_begin(int w,int h,uint16_t c) {(void)c;assert(w==240&&h==40);assert(!lock_depth);}
static void cv_text(int x,int y,const int *f,const char *s,uint16_t c){(void)f;(void)c;assert(x>=0&&y>=0&&s);}
static void cv_blit(int x,int y){assert(x==0&&y>=0&&y<=200);++draw_calls;}
static void lcd_fill(int x,int y,int w,int h,uint16_t c){(void)x;(void)y;(void)c;assert(w==240&&h==240);}
uint32_t plat_ms(void){return now;}
uint32_t plat_keys(void){return keys;}
uint32_t plat_buttons(void){return buttons;}
int32_t plat_enc(int r){int v=enc[r];enc[r]=0;return v;}
int plat_midi_in(uint32_t *p,int *port){if(midi_at==midi_end)return 0;*p=midi[midi_at++];*port=0;return 1;}
uint32_t plat_lock(void){return lock_depth++;}
void plat_unlock(uint32_t f){assert(lock_depth==f+1);--lock_depth;}
void plat_leds(uint32_t b,uint32_t k){(void)b;(void)k;assert(!lock_depth);++leds_calls;}
#include "../foundation/app.c"
static int32_t lr[2*APP_BLOCK];
static unsigned render(unsigned gain){
    app_render(lr,APP_BLOCK,gain);
    unsigned peak=0;
    for(unsigned i=0;i<APP_BLOCK;i++){
        #if !SKY_RINGS
        assert(lr[2*i]==lr[2*i+1]);
#endif
        assert(lr[2*i]>=-2000000&&lr[2*i]<=2000000);
        assert(lr[2*i+1]>=-2000000&&lr[2*i+1]<=2000000);
        for(unsigned ch=0;ch<2;ch++){unsigned a=lr[2*i+ch]<0?-lr[2*i+ch]:lr[2*i+ch];if(a>peak)peak=a;}
    }
    return peak;
}
static void reset(void){memset(&sky,0,sizeof sky);keys=buttons=midi_at=midi_end=0;app_init();}
int main(void){
    reset();assert(render(4096)==0);assert(sky.blocks==1);
    keys=1;
#if SKY_RINGS
    unsigned p=0;for(int i=0;i<8;i++){unsigned q=render(4096);if(q>p)p=q;}assert(p>1000);
#else
    assert(render(4096)>1000);
#endif
    assert(sky.note==53&&sky.notes==1);
    for(int i=0;i<10;i++)render(4096);
    assert(sky.notes==1);keys=0;
#if SKY_RINGS
    p=0;for(int i=0;i<30;i++){unsigned q=render(4096);if(q>p)p=q;}assert(p>100);
#else
    for(int i=0;i<30;i++)render(4096);
    assert(sky.peak<10);
#endif
    buttons=1u<<B_PLAY;assert(render(4096)>1000);assert(sky.presses==1);
    render(4096);assert(sky.presses==1);
    buttons=0;for(int i=0;i<30;i++)render(0);assert(sky.peak<=1);
    buttons=1u<<B_OCTUP;render(4096);keys=2;render(4096);assert(sky.note==66);
    buttons=0;keys=0;render(4096);
    midi[midi_end++]=0x00643c90u << 8 | 9u; /* status 90, note 60, velocity 100 */
    render(4096);assert(sky.note==60&&sky.held);
    midi[midi_end++]=0x003c81u<<8|8u;render(4096);assert(sky.held); /* wrong channel */
    midi[midi_end++]=0x003c80u<<8|8u;render(4096);assert(!sky.held);
    for(int i=0;i<32;i++)midi[midi_end++]=0xf8u<<8;
    unsigned before=midi_at;render(4096);assert(midi_at-before==16);render(4096);assert(midi_at==midi_end);
    app_ui_init();unsigned led=leds_calls;app_input_only();assert(leds_calls==led);
    enc[EN_K1]=-3;app_input_only();assert(sky_knob_turns==3);
    for(int i=0;i<6;i++){unsigned d=draw_calls;app_frame();assert(draw_calls-d<=1);}
    unsigned d=draw_calls;app_frame();assert(draw_calls==d);
    now+=250;app_frame();assert(draw_calls-d<=1);
    keys=8;render(4096);app_input_only();assert(leds_calls==led+1);
    app_panic();assert(render(4096)==0);
    puts("foundation callback: silence, note/PLAY, release, octave, MIDI ownership/flood, LED edges, knobs, display budget, panic PASS");
}
