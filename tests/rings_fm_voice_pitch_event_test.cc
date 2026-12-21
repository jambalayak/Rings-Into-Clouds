// SPDX-License-Identifier: GPL-3.0-only
// Direct pinned-FMVoice tests for sample-positioned pitch retargeting.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "rings/dsp/fm_voice.h"
#include "stmlib/utils/random.h"
namespace {
const size_t kBlock = 24;
void InitVoice(rings::FMVoice* voice) {
  // Upstream FMVoice::Init() leaves previous_sample_ untouched. Clear the
  // object first so independent test voices begin from identical DSP state.
  std::memset(voice, 0, sizeof(*voice));
  voice->Init();
}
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
  rings::FMVoice legacy, cursor;
  InitVoice(&legacy); InitVoice(&cursor);
  legacy.set_frequency(0.011f); cursor.set_frequency(0.011f);
  legacy.TriggerInternalEnvelope(); cursor.TriggerInternalEnvelope();
  float in[kBlock], a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  legacy.Process(in, a, aa, kBlock);
  Require(cursor.ProcessWithPitchEvents(in, b, ba, kBlock, NULL, 0),
          "no-event pitch request rejected");
  Compare(a, b, 0, kBlock, "no-event FM output differs from upstream");
  Compare(aa, ba, 0, kBlock, "no-event FM aux differs from upstream");
}
void TestOffset(size_t offset) {
  std::fprintf(stderr, "Testing pitch event offset %zu\n", offset);
  rings::FMVoice reference, changed;
  InitVoice(&reference); InitVoice(&changed);
  reference.set_frequency(0.009f); changed.set_frequency(0.009f);
  reference.set_ratio(0.63f); changed.set_ratio(0.63f);
  reference.TriggerInternalEnvelope(); changed.TriggerInternalEnvelope();
  float in[kBlock], a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  // Init() intentionally leaves previous_sample_ untouched. Warm both voices
  // with identical input so the comparison starts from deterministic state.
  float warm_out_a[kBlock], warm_aux_a[kBlock];
  float warm_out_b[kBlock], warm_aux_b[kBlock];
  reference.Process(in, warm_out_a, warm_aux_a, kBlock);
  changed.Process(in, warm_out_b, warm_aux_b, kBlock);
  reference.Process(in, a, aa, kBlock);
  rings::FMVoicePitchEvent event = {static_cast<uint16_t>(offset), 0.027f};
  Require(changed.ProcessWithPitchEvents(in, b, ba, kBlock, &event, 1),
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
  rings::FMVoice reference, cursor;
  InitVoice(&reference); InitVoice(&cursor);
  reference.set_frequency(0.009f); cursor.set_frequency(0.009f);
  reference.set_ratio(0.63f); cursor.set_ratio(0.63f);
  reference.TriggerInternalEnvelope(); cursor.TriggerInternalEnvelope();
  float in[kBlock], warm_a[kBlock], warm_aa[kBlock], warm_b[kBlock], warm_ba[kBlock];
  float a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  reference.Process(in, warm_a, warm_aa, kBlock);
  cursor.Process(in, warm_b, warm_ba, kBlock);
  reference.Process(in, a, aa, kBlock);
  rings::FMVoicePitchEvent noop = {1, 0.009f};
  Require(cursor.ProcessWithPitchEvents(in, b, ba, kBlock, &noop, 1),
          "no-op FM pitch event rejected");
  Compare(a, b, 0, 1, "no-op event changed pre-offset main output");
  Compare(aa, ba, 0, 1, "no-op event changed pre-offset aux output");
}
void TestFuturePitchDoesNotLeakBeforeOffset() {
  rings::FMVoice noop, future;
  InitVoice(&noop); InitVoice(&future);
  noop.set_frequency(0.009f); future.set_frequency(0.009f);
  noop.set_ratio(0.63f); future.set_ratio(0.63f);
  noop.TriggerInternalEnvelope(); future.TriggerInternalEnvelope();
  float in[kBlock], warm_a[kBlock], warm_aa[kBlock], warm_b[kBlock], warm_ba[kBlock];
  float a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  noop.Process(in, warm_a, warm_aa, kBlock);
  future.Process(in, warm_b, warm_ba, kBlock);
  rings::FMVoicePitchEvent same = {1, 0.009f};
  rings::FMVoicePitchEvent changed = {1, 0.027f};
  Require(noop.ProcessWithPitchEvents(in, a, aa, kBlock, &same, 1),
          "no-op event render rejected");
  Require(future.ProcessWithPitchEvents(in, b, ba, kBlock, &changed, 1),
          "future-pitch event render rejected");
  Compare(a, b, 0, 1, "future pitch leaked into pre-offset main output");
  Compare(aa, ba, 0, 1, "future pitch leaked into pre-offset aux output");
}
void TestInvalidTimelineIsAtomic() {
  rings::FMVoice rejected, control;
  InitVoice(&rejected); InitVoice(&control);
  rejected.set_frequency(0.012f); control.set_frequency(0.012f);
  rejected.TriggerInternalEnvelope(); control.TriggerInternalEnvelope();
  float in[kBlock], a[kBlock], aa[kBlock], b[kBlock], ba[kBlock];
  Fill(in);
  rings::FMVoicePitchEvent bad[2] = {{7, 0.02f}, {7, 0.03f}};
  Require(!rejected.ProcessWithPitchEvents(in, a, aa, kBlock, bad, 2),
          "duplicate-offset FM pitch timeline accepted");
  rejected.Process(in, a, aa, kBlock);
  control.Process(in, b, ba, kBlock);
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
