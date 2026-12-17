#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "rings/dsp/fm_voice.h"
namespace {
const size_t N = 64;
void req(bool v, const char* s) { if (!v) { std::fprintf(stderr, "FAIL: %s\n", s); std::exit(1); } }
void cmp(const float* a, const float* b, size_t lo, size_t hi, const char* s) {
  for (size_t i=lo;i<hi;++i) if (std::fabs(a[i]-b[i])>1.0e-7f) {
    std::fprintf(stderr,"FAIL: %s at %lu\n",s,(unsigned long)i); std::exit(1);
  }
}
void run() {
  float in[N],a[N],b[N],ax[N],bx[N];
  for(size_t i=0;i<N;++i) in[i]=0.01f*std::sin(i*0.17f);
  rings::FMVoice old,empty; old.Init(); empty.Init();
  req(empty.ProcessWithTriggerEvents(in,b,bx,N,NULL,0),"empty events rejected");
  old.Process(in,a,ax,N); cmp(a,b,0,N,"no-event main changed"); cmp(ax,bx,0,N,"no-event aux changed");
  rings::FMVoice zero,immediate; zero.Init(); immediate.Init(); immediate.TriggerInternalEnvelope();
  rings::FMVoiceTriggerEvent e0={0};
  req(zero.ProcessWithTriggerEvents(in,b,bx,N,&e0,1),"zero event rejected");
  immediate.Process(in,a,ax,N); cmp(a,b,0,N,"zero event differs from immediate trigger");
  rings::FMVoice delayed,control; delayed.Init(); control.Init();
  rings::FMVoiceTriggerEvent e17={17};
  req(delayed.ProcessWithTriggerEvents(in,b,bx,N,&e17,1),"delayed event rejected");
  control.Process(in,a,ax,N); cmp(a,b,0,17,"event affected samples before offset");
  bool changed=false; for(size_t i=17;i<N;++i) changed |= std::fabs(a[i]-b[i])>1.0e-7f;
  req(changed,"delayed event had no effect");
  rings::FMVoiceTriggerEvent invalid={64};
  req(!delayed.ProcessWithTriggerEvents(in,b,bx,N,&invalid,1),"out-of-range event accepted");
  rings::FMVoiceTriggerEvent unordered[]={{20},{19}};
  req(!delayed.ProcessWithTriggerEvents(in,b,bx,N,unordered,2),"unordered events accepted");
}
}
int main(){run();std::puts("Rings FMVoice sample-event cursor tests: PASS");return 0;}
