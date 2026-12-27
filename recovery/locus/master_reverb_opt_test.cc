// V4 reference header is an exact snapshot from 5e6567bf, never linked in target.
#define MasterReverb ReferenceReverb
#include "master_reverb_v4_reference.h"
#undef MasterReverb
#include "master_reverb.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <algorithm>
static ReferenceReverb ref;
static MasterReverb subject;
static volatile float sink;
static float input[4096];
static bool same(float a,float b) { return std::memcmp(&a,&b,sizeof(float))==0; }
template<class R> double bench(R& r,bool active) {
  r.Reset(); float l=0,v=0; double acc=0;
  auto start=std::chrono::steady_clock::now();
  for(unsigned i=0;i<2400000;++i) {
    r.Process(input[i&4095],input[(i+301)&4095],active?1.f:0.f,.99f,&l,&v);
    acc+=l+v;
  }
  sink=static_cast<float>(acc)+r.decay_smooth;
  return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/2400000;
}
int main() {
  for(int i=-32768;i<=32767;++i) assert(same(ref.Decode(static_cast<int16_t>(i)),subject.Decode(static_cast<int16_t>(i))));
  for(int i=-130000;i<=130000;++i) {
    float x=i*(1.f/131072.f);
    assert(ref.Encode(x)==subject.Encode(x));
  }
  ref.Reset();subject.Reset();
  uint32_t rng=42; unsigned nonzero=0;
  for(unsigned i=0;i<960000;++i) {
    rng=rng*1664525u+1013904223u;
    float l=(static_cast<int32_t>(rng>>16)-32768)*(1.f/32768.f);
    rng=rng*1664525u+1013904223u;
    float r=(static_cast<int32_t>(rng>>16)-32768)*(1.f/32768.f);
    float a=i<12345?0.f:(i<192000?1.f:(i<480000?0.f:((i/721)%11)*.1f));
    if(i>=192000&&i<480000)l=r=0.f;
    float d=((i/1111)%17)*(1.f/16.f),al,ar,bl,br;
    ref.Process(l,r,a,d,&al,&ar);subject.Process(l,r,a,d,&bl,&br);
    assert(same(al,bl)&&same(ar,br)&&same(ref.send,subject.send)&&same(ref.decay_smooth,subject.decay_smooth));
    nonzero+=al!=0.f||ar!=0.f;
    if(i%48==47) subject.MaybeSleep();
  }
  assert(nonzero>100000);
  // Explicit warm bypass drain, then wake with decay automation retained.
  for(unsigned i=0;i<960000;++i) {
    float a,b,c,d;
    ref.Process(0,0,0,.95f,&a,&b);subject.Process(0,0,0,.95f,&c,&d);
    assert(same(a,c)&&same(b,d));
    if(i%48==47) subject.MaybeSleep();
  }
  assert(subject.cold);
  for(unsigned i=0;i<96000;++i) {
    float a,b,c,d; float x=i<1000?.5f:0.f;
    ref.Process(x,x,1,.8f,&a,&b);subject.Process(x,x,1,.8f,&c,&d);
    assert(same(a,c)&&same(b,d));
  }
  std::printf("PASS: warm tail drains to exact zero, then wakes with exact V4 output\\n");
  std::printf("PASS: exact V4 PCM float output across 960000 frames; %u nonzero; all 65536 decode codes and 260001 encode probes exact\n",nonzero);
  for(unsigned i=0;i<4096;++i) input[i]=.4f*std::sin(i*.02)+.2f*std::sin(i*.073);
  for(bool active:{false,true}) {
    double a[5],b[5];
    for(unsigned i=0;i<5;++i) {
      if(i%2){b[i]=bench(subject,active);a[i]=bench(ref,active);}
      else {a[i]=bench(ref,active);b[i]=bench(subject,active);}
    }
    std::sort(a,a+5);std::sort(b,b+5);
    std::printf("V4 %s median host ns/sample: reference %.3f optimized %.3f (ratio %.3f)\n",active?"active":"cold-bypass",a[2],b[2],b[2]/a[2]);
  }
}
