#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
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
  stmlib::Random::Seed(0x12345678u); a.Trigger(0.02f,0.12f,0.35f);
  a.Process(aout,n);
  stmlib::Random::Seed(0x12345678u); b.Trigger(0.02f,0.12f,0.35f);
  require(b.ProcessWithTriggerEvents(bout,n,NULL,0,0.5f),"empty list rejected");
  same(aout,bout,0,n,"no-event output changed");

  rings::Plucker delayed, control; delayed.Init(); control.Init();
  rings::PluckerTriggerEvent e={0.01f,0.28f,17u,0u};
  stmlib::Random::Seed(0x87654321u); delayed.Trigger(0.02f,0.12f,0.35f);
  stmlib::Random::Seed(0x87654321u); control.Trigger(0.02f,0.12f,0.35f);
  stmlib::Random::Seed(0x87654321u);
  require(delayed.ProcessWithTriggerEvents(bout,n,&e,1,0.62f),"valid event rejected");
  stmlib::Random::Seed(0x87654321u); control.Process(aout,n);
  same(aout,bout,0,17,"event changed preceding samples");
  bool changed=false;
  for(size_t i=17;i<n;++i) changed |= std::fabs(aout[i]-bout[i])>1.0e-7f;
  require(changed,"delayed event had no effect");

  // A delayed event must be identical to the legacy renderer split at the
  // event boundary, with Trigger() applied between the two original Process()
  // spans. This checks the comb-filter, noise cursor and SVF state—not merely
  // that the event changes some later sample.
  const size_t offsets[] = {0u, 17u, n - 1u};
  for (size_t oi = 0; oi < sizeof(offsets) / sizeof(offsets[0]); ++oi) {
    rings::Plucker event_path, split_reference;
    event_path.Init(); split_reference.Init();
    stmlib::Random::Seed(0x31415926u);
    event_path.Trigger(0.02f,0.12f,0.35f);
    stmlib::Random::Seed(0x31415926u);
    split_reference.Trigger(0.02f,0.12f,0.35f);
    rings::PluckerTriggerEvent cursor = {
      0.014f, 0.27f, static_cast<uint16_t>(offsets[oi]), 0u
    };
    stmlib::Random::Seed(0x27182818u);
    require(event_path.ProcessWithTriggerEvents(
        bout,n,&cursor,1,0.58f),"segmented-equivalence event rejected");
    stmlib::Random::Seed(0x27182818u);
    if (offsets[oi] == 0u) {
      split_reference.Trigger(cursor.frequency,cursor.cutoff,0.58f);
      split_reference.Process(aout,n);
    } else {
      split_reference.Process(aout,offsets[oi]);
      split_reference.Trigger(cursor.frequency,cursor.cutoff,0.58f);
      split_reference.Process(aout+offsets[oi],n-offsets[oi]);
    }
    same(aout,bout,0,n,
         "event cursor differs from legacy Process/Trigger split at exact offset");
  }

  // An event at offset zero must behave exactly like a trigger before the block.
  rings::Plucker at_zero, pretriggered; at_zero.Init(); pretriggered.Init();
  rings::PluckerTriggerEvent zero={0.015f,0.22f,0u,0u};
  stmlib::Random::Seed(0x10203040u);
  require(at_zero.ProcessWithTriggerEvents(aout,n,&zero,1,0.48f),
          "offset-zero event rejected");
  stmlib::Random::Seed(0x10203040u);
  pretriggered.Trigger(zero.frequency,zero.cutoff,0.48f);
  pretriggered.Process(bout,n);
  same(aout,bout,0,n,"offset-zero event differs from pre-block trigger");

  // Equal-offset events are applied in input order; the last trigger wins.
  rings::Plucker same_offset, last_only;
  same_offset.Init(); last_only.Init();
  rings::PluckerTriggerEvent simultaneous[] = {
    {0.025f,0.10f,0u,0u}, {0.0125f,0.31f,0u,0u}
  };
  rings::PluckerTriggerEvent last={0.0125f,0.31f,0u,0u};
  stmlib::Random::Seed(0x55667788u);
  require(same_offset.ProcessWithTriggerEvents(aout,n,simultaneous,2,0.70f),
          "same-offset events rejected");
  stmlib::Random::Seed(0x55667788u);
  require(last_only.ProcessWithTriggerEvents(bout,n,&last,1,0.70f),
          "last same-offset event rejected");
  same(aout,bout,0,n,"same-offset event order is not deterministic");

  rings::Plucker invalid; invalid.Init();
  rings::PluckerTriggerEvent bad={0.02f,0.1f,64u,0u};
  require(!invalid.ProcessWithTriggerEvents(bout,n,&bad,1,0.5f),"bad offset accepted");
  bad.sample_offset=2; bad.frequency=-1.0f;
  require(!invalid.ProcessWithTriggerEvents(bout,n,&bad,1,0.5f),"bad frequency accepted");
  bad.frequency=0.02f; bad.cutoff=std::numeric_limits<float>::quiet_NaN();
  require(!invalid.ProcessWithTriggerEvents(bout,n,&bad,1,0.5f),"NaN cutoff accepted");
  bad.cutoff=0.1f;
  require(!invalid.ProcessWithTriggerEvents(bout,n,&bad,1,1.1f),"bad position accepted");
  bad.cutoff=-0.1f;
  require(!invalid.ProcessWithTriggerEvents(bout,n,&bad,1,0.5f),"negative cutoff accepted");
  require(!invalid.ProcessWithTriggerEvents(bout,n,NULL,1,0.5f),
          "null event array accepted");
  rings::PluckerTriggerEvent unordered[] = {
    {0.02f,0.1f,20u,0u}, {0.03f,0.2f,19u,0u}
  };
  require(!invalid.ProcessWithTriggerEvents(bout,n,unordered,2,0.5f),
          "unordered events accepted");
}
}
int main(){run();std::puts("Rings Plucker sample-event cursor tests: PASS");return 0;}
