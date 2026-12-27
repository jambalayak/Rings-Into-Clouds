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
  bool cold; // provably zero-filled buffers are translation invariant
  uint8_t idle_probe;
  void Reset() {
    for (unsigned i=0;i<4096;++i) delay[i]=0;
    for (unsigned i=0;i<256;++i) diffuser[i]=0.f;
    for (unsigned i=0;i<4;++i) { pos[i]=ap_pos[i]=0; damp[i]=0.f; }
    hp[0]=hp[1]=previous[0]=previous[1]=0.f;
    send=0.f; decay_smooth=0.5f; cold=true; idle_probe=0;
  }
  // Called once per 48-frame render block, never cuts off a nonzero tail.
  // Probe at most every 64 bypassed blocks; exact zero is required everywhere.
  void MaybeSleep() {
    if(cold || send!=0.f) { idle_probe=0; return; }
    if(++idle_probe<64) return;
    idle_probe=0;
    for(unsigned j=0;j<2;++j) if(hp[j]!=0.f || previous[j]!=0.f) return;
    for(unsigned j=0;j<4;++j) if(damp[j]!=0.f) return;
    for(unsigned j=0;j<256;++j) if(diffuser[j]!=0.f) return;
    for(unsigned j=0;j<4096;++j) if(delay[j]!=0) return;
    cold=true;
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
    if(x>0.125f) return static_cast<int16_t>(16384.f+(x-0.125f)*(16383.f/0.875f));
    if(x< -0.125f) return static_cast<int16_t>(-16384.f+(x+0.125f)*(16383.f/0.875f));
    return static_cast<int16_t>(x*131072.f);
  }
  static float Decode(int16_t x) {
    if(x>16384) return 0.125f+(x-16384)*(0.875f/16383.f);
    if(x< -16384) return -0.125f+(x+16384)*(0.875f/16383.f);
    return x*(1.f/131072.f);
  }
  template<unsigned I,unsigned Offset>
  float Read() {
    const float v=Decode(delay[Offset+pos[I]]);
    damp[I]+=0.30f*(v-damp[I]);
    if(Abs(damp[I])<1.e-12f) damp[I]=0.f;
    return v;
  }
  template<unsigned I,unsigned Offset,unsigned Length>
  void Write(float input,float h,float feedback) {
    const float x=Guard(0.18f*input+0.5f*feedback*h);
    delay[Offset+pos[I]]=Encode(x);
    if(++pos[I]==Length) pos[I]=0;
  }
  void Process(float l,float r,float amount,float decay,float* out_l,float* out_r) {
    if(!(amount>=0.f)) amount=0.f;
    if(amount>1.f) amount=1.f;
    if(!(decay>=0.f)) decay=0.f;
    if(decay>1.f) decay=1.f;
    send+=(amount-send)*(1.f/240.f);
    if(amount==0.f && send<0.000001f) send=0.f;
    decay_smooth+=(decay-decay_smooth)*(1.f/960.f);
    // At cold bypass no state can contain a tail, so skip the FDN and
    // allpasses. Decay automation still advances exactly once per sample.
    if(cold && send==0.f) { *out_l=0.f; *out_r=0.f; return; }
    cold=false;
    const float in[2]={l*send,r*send};
    for(unsigned j=0;j<2;++j) {
      const float v=in[j]-previous[j]+0.997f*hp[j];
      previous[j]=in[j];
      hp[j]=Abs(v)<1.e-12f?0.f:v;
    }
    const float dl=Allpass(Allpass(hp[0],0,0,43,0.58f),1,43,71,0.58f);
    const float dr=Allpass(Allpass(hp[1],2,114,53,0.58f),3,167,89,0.58f);
    const float v[4]={Read<0,0>(),Read<1,557>(),Read<2,1416>(),Read<3,2609>()};
    const float a=damp[0],b=damp[1],c=damp[2],d=damp[3];
    const float h[4]={a+b+c+d,a-b+c-d,a+b-c-d,a-b-c+d};
    const float mid=0.5f*(dl+dr),side=0.5f*(dl-dr);
    const float feedback=0.70f+0.285f*decay_smooth;
    Write<0,0,557>(mid,h[0],feedback);
    Write<1,557,859>(side,h[1],feedback);
    Write<2,1416,1193>(mid,h[2],feedback);
    Write<3,2609,1487>(-side,h[3],feedback);
    *out_l=0.85f*(v[0]+v[1]-v[2]+v[3]);
    *out_r=0.85f*(v[0]-v[1]+v[2]+v[3]);
  }
};
