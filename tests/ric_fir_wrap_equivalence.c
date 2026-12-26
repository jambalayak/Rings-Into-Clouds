/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/src/rings_rate_adapter.h"
static uint32_t reference(ric_rate_converter_t *s,float l,float r,float *ol,float *orr){
 uint32_t n=0,taps=ric_rate_taps(s),L=s->direction?RIC_RATE_DOWN_L:RIC_RATE_UP_L,M=s->direction?RIC_RATE_DOWN_M:RIC_RATE_UP_M;
 s->history[0][s->write]=l;s->history[1][s->write]=r;
 s->write=(s->write+1u)%RIC_RATE_HISTORY_TAPS;
 uint32_t start=(s->write+RIC_RATE_HISTORY_TAPS-taps)%RIC_RATE_HISTORY_TAPS;
 while(s->phase<L&&n<2u){
 float a=0,b=0;
 for(uint32_t t=0;t<taps;++t){
 uint32_t at=(start+t)%RIC_RATE_HISTORY_TAPS;
 float c=(float)ric_rate_coefficient(s,s->phase,t)*(1.0f/1073741824.0f);
 a+=c*s->history[0][at];b+=c*s->history[1][at];
 }
 ol[n]=a;orr[n++]=b;s->phase+=M;
 }
 s->phase-=L;++s->input_frames;s->output_frames+=n;return n;
}
int main(void){
 uint32_t rng=1;
#if RIC_RATE_FIR_PRECOMPUTED
 /* Exhaustively check every stored coefficient, not just a sample stream. */
 for(uint32_t row=0;row<RIC_RATE_UP_PHASES;++row)
  for(uint32_t t=0;t<RIC_RATE_UP_TAPS;++t){
   float v=(float)ric_rate_up_fir[row][t]*(1.0f/1073741824.0f);
   assert(!memcmp(&v,&ric_rate_up_fir_float[row][t],sizeof v));
  }
 for(uint32_t row=0;row<RIC_RATE_DOWN_PHASES;++row)
  for(uint32_t t=0;t<RIC_RATE_DOWN_TAPS;++t){
   float v=(float)ric_rate_down_fir[row][t]*(1.0f/1073741824.0f);
   assert(!memcmp(&v,&ric_rate_down_fir_float[row][t],sizeof v));
  }
#endif
 for(uint8_t d=0;d<2;++d){
 ric_rate_converter_t a={0},b={0};ric_rate_converter_init(&a,d);ric_rate_converter_init(&b,d);
 for(unsigned i=0;i<20000;++i){
 rng=rng*1664525u+1013904223u;float l=(float)(rng>>16)/32768.0f-1.0f;
 rng=rng*1664525u+1013904223u;float r=(float)(rng>>16)/32768.0f-1.0f;
 if(i%1000>=800)l=r=0;
 float x[2],y[2],u[2],v[2];uint32_t n=ric_rate_converter_push(&a,l,r,x,y),m=reference(&b,l,r,u,v);
 assert(n==m);assert(!memcmp(x,u,n*sizeof(float)));assert(!memcmp(y,v,n*sizeof(float)));
 assert(a.write==b.write&&a.phase==b.phase&&a.input_frames==b.input_frames&&a.output_frames==b.output_frames);
 }
 }
 for(uint8_t d=0;d<2;++d){
 ric_rate_mono_converter_t a={0};ric_rate_converter_t b={0};
 ric_rate_mono_up_converter_t up={0};
 ric_rate_mono_converter_init(&a,d);ric_rate_converter_init(&b,d);ric_rate_mono_up_converter_init(&up);
 for(unsigned i=0;i<20000;++i){
 rng=rng*1664525u+1013904223u;float l=(float)(rng>>16)/32768.0f-1.0f;
 if(i%1000>=800)l=0;
 float x[2],u[2],v[2],z[2];
 uint32_t n=ric_rate_mono_converter_push(&a,l,x),m=reference(&b,l,l,u,v);
 assert(n==m);assert(!memcmp(x,u,n*sizeof(float)));assert(a.write==b.write&&a.phase==b.phase);
 if(!d){
 uint32_t k=ric_rate_mono_up_converter_push(&up,l,z);
 assert(k==m);assert(!memcmp(z,u,k*sizeof(float)));assert(up.phase==b.phase);
 }
 }
 }
 puts("FIR stereo and mono wrap equivalence: PASS");return 0;
}
