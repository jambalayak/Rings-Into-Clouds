#pragma once
#include <stdint.h>
// Four-line orthonormal FDN at 48 kHz with unequal lengths, stereo input
// diffusion and damped feedback. Fixed taps need no fractional interpolation.
// State lives in POOL; no allocation or large temporary stack objects.
struct MasterReverb {
  int16_t delay[4096];
  float diffuser[256];
  unsigned pos[4], ap_pos[4];
  float damp[4], hp[2], previous[2];
  float send, decay_smooth;
  void Reset() {
    for (unsigned i=0;i<4096;++i) delay[i]=0;
    for (unsigned i=0;i<256;++i) diffuser[i]=0.f;
    for (unsigned i=0;i<4;++i) { pos[i]=ap_pos[i]=0; damp[i]=0.f; }
    hp[0]=hp[1]=previous[0]=previous[1]=0.f;
    send=0.f; decay_smooth=0.5f;
  }
  static float Abs(float x) { return x<0.f?-x:x; }
  float Allpass(float x,unsigned j,unsigned offset,unsigned length,float g) {
    float& z=diffuser[offset+ap_pos[j]];
    const float y=z-g*x;
    const float next=x+g*y;
    z=Abs(next)<1.e-12f?0.f:next;
    if(++ap_pos[j]==length) ap_pos[j]=0;
    return y;
  }
  // Linear in the normal operating range; a continuously differentiable
  // safety knee only for exceptional feedback peaks, never hard clipping.
  static float Guard(float x) {
    const float a=Abs(x);
    if(a<=0.78f) return x;
    const float d=a-0.78f;
    const float y=0.78f+0.21f*d/(0.21f+d);
    return x<0.f?-y:y;
  }
  // Piecewise-linear companding: fourfold finer resolution below -18 dBFS.
  // High-level range retains headroom; truncation toward zero drains tails.
  static int16_t Encode(float x) {
    const float a=Abs(x);
    const float code=a<=0.125f ? a*131072.f : 16384.f+(a-0.125f)*(16383.f/0.875f);
    return static_cast<int16_t>(x<0.f?-code:code);
  }
  static float Decode(int16_t x) {
    const int a=x<0?-static_cast<int>(x):x;
    const float v=a<=16384 ? a*(1.f/131072.f) : 0.125f+(a-16384)*(0.875f/16383.f);
    return x<0?-v:v;
  }
  void Process(float l,float r,float amount,float decay,float* out_l,float* out_r) {
    const unsigned lengths[4]={557,859,1193,1487};
    const unsigned offsets[4]={0,557,1416,2609};
    if(!(amount>=0.f)) amount=0.f;
    if(amount>1.f) amount=1.f;
    if(!(decay>=0.f)) decay=0.f;
    if(decay>1.f) decay=1.f;
    send+=(amount-send)*(1.f/240.f);
    if(amount==0.f && send<0.000001f) send=0.f;
    decay_smooth+=(decay-decay_smooth)*(1.f/960.f);
    const float in[2]={l*send,r*send};
    for(unsigned j=0;j<2;++j) {
      const float v=in[j]-previous[j]+0.997f*hp[j];
      previous[j]=in[j];
      hp[j]=Abs(v)<1.e-12f?0.f:v;
    }
    const float dl=Allpass(Allpass(hp[0],0,0,43,0.58f),1,43,71,0.58f);
    const float dr=Allpass(Allpass(hp[1],2,114,53,0.58f),3,167,89,0.58f);
    float v[4];
    for(unsigned i=0;i<4;++i) {
      v[i]=Decode(delay[offsets[i]+pos[i]]);
      damp[i]+=0.30f*(v[i]-damp[i]);
      if(Abs(damp[i])<1.e-12f) damp[i]=0.f;
    }
    const float a=damp[0],b=damp[1],c=damp[2],d=damp[3];
    const float h[4]={a+b+c+d,a-b+c-d,a+b-c-d,a-b-c+d};
    const float mid=0.5f*(dl+dr),side=0.5f*(dl-dr);
    const float input[4]={mid,side,mid,-side};
    const float feedback=0.70f+0.285f*decay_smooth;
    for(unsigned i=0;i<4;++i) {
      const float x=Guard(0.18f*input[i]+0.5f*feedback*h[i]);
      delay[offsets[i]+pos[i]]=Encode(x);
      if(++pos[i]==lengths[i]) pos[i]=0;
    }
    *out_l=0.85f*(v[0]+v[1]-v[2]+v[3]);
    *out_r=0.85f*(v[0]-v[1]+v[2]+v[3]);
  }
};
