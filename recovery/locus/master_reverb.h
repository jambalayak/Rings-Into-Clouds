#pragma once
#include <stdint.h>
// Independent stereo feedback delay network, 48 kHz. Caller owns state.
// Four mutually prime-ish delay lengths; 8192 bytes of delay storage.
struct MasterReverb {
  int16_t delay[4][1024];
  unsigned pos[4];
  float damp[4];
  float send;
  void Process(float l, float r, float amount, float decay, float* out_l, float* out_r) {
    const unsigned lengths[4] = { 683, 797, 911, 1019 };
    if (!(amount >= 0.f)) amount = 0.f;
    if (amount > 1.f) amount = 1.f;
    if (!(decay >= 0.f)) decay = 0.f;
    if (decay > 1.f) decay = 1.f;
    send += (amount - send) * (1.f / 240.f);
    if (amount == 0.f && send < 0.000001f) send = 0.f;
    float v[4];
    for (unsigned i=0;i<4;++i) {
      v[i] = delay[i][pos[i]] * (1.f / 32768.f);
      damp[i] += 0.35f * (v[i] - damp[i]);
    }
    const float a=damp[0], b=damp[1], c=damp[2], d=damp[3];
    const float h[4]={a+b+c+d,a-b+c-d,a+b-c-d,a-b-c+d};
    const float mid=0.5f*(l+r), side=0.5f*(l-r);
    const float input[4]={mid,mid,side,-side};
    const float feedback=0.72f+0.275f*decay;
    for(unsigned i=0;i<4;++i) {
      float x=0.45f*send*input[i]+0.5f*feedback*h[i];
      if(x>0.999969f)x=0.999969f;
      if(x< -1.f)x=-1.f;
      delay[i][pos[i]]=static_cast<int16_t>(x*32768.f);
      if(++pos[i]==lengths[i])pos[i]=0;
    }
    *out_l=0.325f*(v[0]+v[1]+v[2]-v[3]);
    *out_r=0.325f*(v[0]-v[1]+v[2]+v[3]);
  }
};
