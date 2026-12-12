#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "rings/dsp/plucker.h"
#include "stmlib/utils/random.h"
namespace {
void require(bool ok, const char* why) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}
void same(const float* a, const float* b, size_t first, size_t last,
          const char* why) {
  for (size_t i=first; i<last; ++i)
    if (std::fabs(a[i]-b[i]) > 1.0e-7f) {
      std::fprintf(stderr, "FAIL: %s at %lu\n", why,
                   static_cast<unsigned long>(i)); std::exit(1);
    }
}
void run() {
  const size_t n=64;
  float aout[n]={}, bout[n]={};
  rings::Plucker a,b; a.Init(); b.Init();
  stmlib::Random::Seed(0x12345678u); a.Trigger(220.0f,0.12f,0.35f);
  a.Process(aout,n);
  stmlib::Random::Seed(0x12345678u); b.Trigger(220.0f,0.12f,0.35f);
  require(b.ProcessWithTriggerEvents(bout,n,NULL,0),"empty list rejected");
  same(aout,bout,0,n,"no-event output changed");

  rings::Plucker delayed, control; delayed.Init(); control.Init();
  rings::PluckerTriggerEvent e={17,330.0f,0.28f,0.62f};
  stmlib::Random::Seed(0x87654321u); delayed.Trigger(220.0f,0.12f,0.35f);
  stmlib::Random::Seed(0x87654321u); control.Trigger(220.0f,0.12f,0.35f);
  stmlib::Random::Seed(0x87654321u);
  require(delayed.ProcessWithTriggerEvents(bout,n,&e,1),"valid event rejected");
  stmlib::Random::Seed(0x87654321u); control.Process(aout,n);
  same(aout,bout,0,17,"event changed preceding samples");
  bool changed=false;
  for(size_t i=17;i<n;++i) changed |= std::fabs(aout[i]-bout[i])>1.0e-7f;
  require(changed,"delayed event had no effect");

  rings::Plucker invalid; invalid.Init();
  rings::PluckerTriggerEvent bad={64,220.0f,0.1f,0.5f};
  require(!invalid.ProcessWithTriggerEvents(bout,n,&bad,1),"bad offset accepted");
  bad.sample_offset=2; bad.frequency=-1.0f;
  require(!invalid.ProcessWithTriggerEvents(bout,n,&bad,1),"bad frequency accepted");
  rings::PluckerTriggerEvent unordered[]={{20,220.0f,0.1f,0.5f},{19,330.0f,0.2f,0.6f}};
  require(!invalid.ProcessWithTriggerEvents(bout,n,unordered,2),"unordered events accepted");
}
}
int main(){run();std::puts("Rings Plucker sample-event cursor tests: PASS");return 0;}
