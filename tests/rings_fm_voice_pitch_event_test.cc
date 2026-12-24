// SPDX-License-Identifier: GPL-3.0-only
// Direct pinned-FMVoice tests for sample-positioned pitch retargeting.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>
#include <cstdlib>
#include "rings/dsp/fm_voice.h"
#include "stmlib/utils/random.h"
namespace {
const size_t kBlock = 24;
#define ZEROED_FMVOICE(name) \
  alignas(rings::FMVoice) unsigned char name##_storage[sizeof(rings::FMVoice)] = {}; \
  rings::FMVoice* name = new (name##_storage) rings::FMVoice(); \
  name->Init()
void Require(bool ok, const char* message) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
void Fill(float* in) {
  for (size_t i = 0; i < kBlock; ++i)
    in[i] = 0.03f * std::sin(static_cast<float>(i) * 0.31f);
}
void Compare(const float* a, const float* b, size_t begin, size_t end,
             const char* message) {
  for (size_t i = begin; i < end; ++i) {
    Require(std::isfinite(a[i]) && std::isfinite(b[i]), message);
    if (a[i] != b[i]) { std::fprintf(stderr, "%s at sample %zu: %.9g != %.9g\n", message, i, a[i], b[i]); std::exit(1); }
  }
}
void TestNoEventIsExact() {
  ZEROED_FMVOICE(legacy); ZEROED_FMVOICE(cursor);
   
  legacy->set_frequency(0.011f); cursor->set_frequency(0.011f);
  legacy->TriggerInternalEnvelope(); cursor->TriggerInternalEnvelope();
  float in[kBlock], a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  legacy->Process(in, a, aa, kBlock);
  Require(cursor->ProcessWithPitchEvents(in, b, ba, kBlock, NULL, 0),
          "no-event pitch request rejected");
  Compare(a, b, 0, kBlock, "no-event FM output differs from upstream");
  Compare(aa, ba, 0, kBlock, "no-event FM aux differs from upstream");
}
void TestOffset(size_t offset) {
  std::fprintf(stderr, "Testing pitch event offset %zu\n", offset);
  ZEROED_FMVOICE(reference); ZEROED_FMVOICE(changed);
   
  reference->set_frequency(0.009f); changed->set_frequency(0.009f);
  reference->set_ratio(0.63f); changed->set_ratio(0.63f);
  reference->TriggerInternalEnvelope(); changed->TriggerInternalEnvelope();
  const char* initial_difference = reference->DebugStateDifference(*changed);
  if (initial_difference) {
    std::fprintf(stderr, "FM initial state differs: %s\n", initial_difference);
    std::exit(1);
  }
  float in[kBlock], a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  // Verify both independently initialized voices produce identical warm-up
  // output before comparing the legacy and event render paths.
  float warm_out_a[kBlock], warm_aux_a[kBlock];
  float warm_out_b[kBlock], warm_aux_b[kBlock];
  reference->Process(in, warm_out_a, warm_aux_a, kBlock);
  changed->Process(in, warm_out_b, warm_aux_b, kBlock);
  Compare(warm_out_a, warm_out_b, 0, kBlock,
          "FM voices differ during identical warm-up (main)");
  Compare(warm_aux_a, warm_aux_b, 0, kBlock,
          "FM voices differ during identical warm-up (aux)");
  const char* warm_difference = reference->DebugStateDifference(*changed);
  if (warm_difference) {
    std::fprintf(stderr, "FM warm-up state differs: %s\n", warm_difference);
    std::exit(1);
  }
  reference->Process(in, a, aa, kBlock);
  rings::FMVoicePitchEvent event = {0.027f, static_cast<uint16_t>(offset), 0u, 0u};
  Require(changed->ProcessWithPitchEvents(in, b, ba, kBlock, &event, 1),
          "valid FM pitch event rejected");
  Compare(a, b, 0, offset, "FM pitch changed audio before its offset");
  bool changed_after = false;
  for (size_t i = offset; i < kBlock; ++i) {
    Require(std::isfinite(b[i]) && std::isfinite(ba[i]),
            "FM pitch event produced non-finite output");
    changed_after = changed_after || std::fabs(a[i] - b[i]) > 1.0e-9f ||
        std::fabs(aa[i] - ba[i]) > 1.0e-9f;
  }
  Require(changed_after, "FM pitch event did not change post-offset output");
}
void TestNoOpEventBaseline() {
  ZEROED_FMVOICE(reference); ZEROED_FMVOICE(cursor);
   
  reference->set_frequency(0.009f); cursor->set_frequency(0.009f);
  reference->set_ratio(0.63f); cursor->set_ratio(0.63f);
  reference->TriggerInternalEnvelope(); cursor->TriggerInternalEnvelope();
  float in[kBlock], warm_a[kBlock], warm_aa[kBlock], warm_b[kBlock], warm_ba[kBlock];
  float a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  reference->Process(in, warm_a, warm_aa, kBlock);
  cursor->Process(in, warm_b, warm_ba, kBlock);
  reference->Process(in, a, aa, kBlock);
  rings::FMVoicePitchEvent noop = {0.009f, 1u, 0u, 0u};
  Require(cursor->ProcessWithPitchEvents(in, b, ba, kBlock, &noop, 1),
          "no-op FM pitch event rejected");
  Compare(a, b, 0, 1, "no-op event changed pre-offset main output");
  Compare(aa, ba, 0, 1, "no-op event changed pre-offset aux output");
}
void TestFuturePitchDoesNotLeakBeforeOffset() {
  ZEROED_FMVOICE(noop); ZEROED_FMVOICE(future);
   
  noop->set_frequency(0.009f); future->set_frequency(0.009f);
  noop->set_ratio(0.63f); future->set_ratio(0.63f);
  noop->TriggerInternalEnvelope(); future->TriggerInternalEnvelope();
  float in[kBlock], warm_a[kBlock], warm_aa[kBlock], warm_b[kBlock], warm_ba[kBlock];
  float a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  noop->Process(in, warm_a, warm_aa, kBlock);
  future->Process(in, warm_b, warm_ba, kBlock);
  rings::FMVoicePitchEvent same = {0.009f, 1u, 0u, 0u};
  rings::FMVoicePitchEvent changed = {0.027f, 1u, 0u, 0u};
  Require(noop->ProcessWithPitchEvents(in, a, aa, kBlock, &same, 1),
          "no-op event render rejected");
  Require(future->ProcessWithPitchEvents(in, b, ba, kBlock, &changed, 1),
          "future-pitch event render rejected");
  Compare(a, b, 0, 1, "future pitch leaked into pre-offset main output");
  Compare(aa, ba, 0, 1, "future pitch leaked into pre-offset aux output");
}
void TestInvalidTimelineIsAtomic() {
  ZEROED_FMVOICE(rejected); ZEROED_FMVOICE(control);
   
  rejected->set_frequency(0.012f); control->set_frequency(0.012f);
  rejected->TriggerInternalEnvelope(); control->TriggerInternalEnvelope();
  float in[kBlock], a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  rings::FMVoicePitchEvent bad[2] = {{0.02f, 7u, 0u, 0u}, {0.03f, 7u, 0u, 0u}};
  Require(!rejected->ProcessWithPitchEvents(in, a, aa, kBlock, bad, 2),
          "duplicate-offset FM pitch timeline accepted");
  rejected->Process(in, a, aa, kBlock);
  control->Process(in, b, ba, kBlock);
  Compare(a, b, 0, kBlock, "invalid FM timeline mutated voice state");
  Compare(aa, ba, 0, kBlock, "invalid FM timeline mutated aux state");
}
}
int main() {
  TestNoEventIsExact();
  TestNoOpEventBaseline();
  TestFuturePitchDoesNotLeakBeforeOffset();
  TestOffset(0); TestOffset(1); TestOffset(11); TestOffset(kBlock - 1);
  TestInvalidTimelineIsAtomic();
  std::puts("FMVoice sample-positioned pitch-event tests: PASS");
  return 0;
}
