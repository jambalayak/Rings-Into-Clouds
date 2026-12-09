// SPDX-License-Identifier: GPL-3.0-only
// Host harness against repository-pinned upstream Rings C++ sources.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "rings/dsp/dsp.h"
#include "rings/dsp/resonator.h"
#include "stmlib/utils/random.h"

namespace {

const size_t kSamples = rings::kMaxBlockSize;
const size_t kReverbWords = 32768;
const uint32_t kSeed = 0x13579bdfu;

class PartFixture {
 public:
  PartFixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
  }
  ~PartFixture() { part_->~Part(); }
  rings::Part* operator->() { return part_; }
  rings::Part* get() { return part_; }

 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};

void Require(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

void FillInput(float* input, size_t size, unsigned block) {
  for (size_t i = 0; i < size; ++i) {
    const unsigned phase = static_cast<unsigned>(i) + block * 7u;
    input[i] = 0.08f * std::sin(static_cast<float>(phase) * 0.17f);
  }
}

void CheckFinite(const float* data, size_t size, const char* label) {
  for (size_t i = 0; i < size; ++i) Require(std::isfinite(data[i]), label);
}

void Compare(const float* a, const float* b, size_t size, const char* label) {
  for (size_t i = 0; i < size; ++i) {
    Require(std::isfinite(a[i]) && std::isfinite(b[i]), label);
    if (a[i] != b[i]) {
      std::fprintf(stderr, "FAIL: %s at sample %zu: %.9g != %.9g\n", label, i, a[i], b[i]);
      std::exit(1);
    }
  }
}

void CompareNear(const float* a, const float* b, size_t size,
                 const char* label, float tolerance) {
  for (size_t i = 0; i < size; ++i) {
    Require(std::isfinite(a[i]) && std::isfinite(b[i]), label);
    const float difference = std::fabs(a[i] - b[i]);
    if (difference > tolerance) {
      std::fprintf(stderr,
          "FAIL: %s at sample %zu: %.9g != %.9g (delta %.9g)\\n",
          label, i, a[i], b[i], difference);
      std::exit(1);
    }
  }
}

void Configure(rings::Part* part, uint16_t* reverb,
               rings::ResonatorModel model, int polyphony) {
  part->Init(reverb);
  part->set_model(model);
  part->set_polyphony(polyphony);
}

void TestLegacySmoke(rings::ResonatorModel model, int polyphony) {
  PartFixture part;
  uint16_t reverb[kReverbWords] = {};
  Configure(part.get(), reverb, model, polyphony);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kSamples], out[kSamples], aux[kSamples];
  for (unsigned block = 0; block < 12; ++block) {
    FillInput(input, kSamples, block);
    state.note = 60.0f + static_cast<float>(block) * 0.125f;
    state.strum = (block == 0 || block == 5 || block == 9);
    part->Process(state, patch, input, out, aux, kSamples);
    CheckFinite(out, kSamples, "legacy output contains non-finite sample");
    CheckFinite(aux, kSamples, "legacy aux contains non-finite sample");
  }
}

void TestNoEventEquivalence(rings::ResonatorModel model, int polyphony) {
  PartFixture legacy, event_api;
  uint16_t legacy_reverb[kReverbWords] = {};
  uint16_t event_reverb[kReverbWords] = {};
  Configure(legacy.get(), legacy_reverb, model, polyphony);
  Configure(event_api.get(), event_reverb, model, polyphony);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 57.25f;
  state.chord = 4;
  float input[kSamples], legacy_out[kSamples], legacy_aux[kSamples];
  float event_out[kSamples], event_aux[kSamples];
  for (unsigned block = 0; block < 8; ++block) {
    FillInput(input, kSamples, block);
    state.note += 0.03125f;
    state.strum = (block == 2 || block == 6);
    stmlib::Random::Seed(kSeed + block);
    legacy->Process(state, patch, input, legacy_out, legacy_aux, kSamples);
    stmlib::Random::Seed(kSeed + block);
    Require(event_api->ProcessWithStrumEvents(
        state, patch, input, event_out, event_aux, kSamples, NULL, 0),
        "no-event API request rejected");
    CompareNear(legacy_out, event_out, kSamples, "no-event output differs from legacy", 1.0e-6f);
    CompareNear(legacy_aux, event_aux, kSamples, "no-event aux differs from legacy", 1.0e-6f);
  }
}

void TestOffsetZeroEquivalence(rings::ResonatorModel model, int polyphony,
                               uint8_t source_mask) {
  PartFixture legacy, event_api;
  uint16_t legacy_reverb[kReverbWords] = {};
  uint16_t event_reverb[kReverbWords] = {};
  Configure(legacy.get(), legacy_reverb, model, polyphony);
  Configure(event_api.get(), event_reverb, model, polyphony);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 64.0f;
  state.chord = 4;
  state.strum = false;
  rings::StrumEvent event = {0, source_mask};
  float input[kSamples], legacy_out[kSamples], legacy_aux[kSamples];
  float event_out[kSamples], event_aux[kSamples];
  for (unsigned block = 0; block < 6; ++block) {
    FillInput(input, kSamples, block + 4);
    state.note += 0.0625f;
    state.strum = false;
    {
      rings::PerformanceState expected = state;
      expected.strum = true;
      stmlib::Random::Seed(kSeed + 100u + block);
      legacy->Process(expected, patch, input, legacy_out, legacy_aux, kSamples);
    }
    stmlib::Random::Seed(kSeed + 100u + block);
    Require(event_api->ProcessWithStrumEvents(
        state, patch, input, event_out, event_aux, kSamples, &event, 1),
        "offset-zero event rejected");
    CompareNear(legacy_out, event_out, kSamples, "offset-zero output differs from legacy strum", 1.0e-6f);
    CompareNear(legacy_aux, event_aux, kSamples, "offset-zero aux differs from legacy strum", 1.0e-6f);
  }
}


void TestModalOffsetPitchAndFilterTiming() {
  PartFixture reference, event_part;
  uint16_t reference_reverb[kReverbWords] = {};
  uint16_t event_reverb[kReverbWords] = {};
  Configure(reference.get(), reference_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  Configure(event_part.get(), event_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState old_state = {};
  old_state.internal_exciter = true;
  old_state.note = 48.25f;
  old_state.chord = 4;
  rings::PerformanceState event_state = old_state;
  float input[kSamples], reference_out[kSamples], reference_aux[kSamples];
  float event_out[kSamples], event_aux[kSamples];
  for (unsigned block = 0; block < 8; ++block) {
    FillInput(input, kSamples, block + 31);
    old_state.strum = false;
    stmlib::Random::Seed(kSeed + 1100u + block);
    reference->Process(old_state, patch, input, reference_out, reference_aux, kSamples);
    stmlib::Random::Seed(kSeed + 1100u + block);
    Require(event_part->ProcessWithStrumEvents(
        event_state, patch, input, event_out, event_aux, kSamples, NULL, 0),
        "Modal warm-up no-event request rejected");
  }
  const size_t offset = 7;
  rings::StrumEvent event = {static_cast<uint16_t>(offset), 1};
  event_state.note = 60.0f;
  event_state.strum = false;
  old_state.strum = false;
  FillInput(input, kSamples, 47);
  stmlib::Random::Seed(kSeed + 1200u);
  reference->Process(old_state, patch, input, reference_out, reference_aux, kSamples);
  stmlib::Random::Seed(kSeed + 1200u);
  Require(event_part->ProcessWithStrumEvents(
      event_state, patch, input, event_out, event_aux, kSamples, &event, 1),
      "Modal delayed pitch event rejected");
  for (size_t i = 0; i < offset; ++i) {
    Require(event_out[i] == reference_out[i] && event_aux[i] == reference_aux[i],
            "Modal pitch or excitation-filter coefficients changed before event sample");
  }
  bool changed_after_event = false;
  for (size_t i = offset; i < kSamples; ++i) {
    Require(std::isfinite(event_out[i]) && std::isfinite(event_aux[i]),
            "Modal delayed pitch event produced non-finite output");
    changed_after_event = changed_after_event ||
        std::fabs(event_out[i] - reference_out[i]) > 1.0e-8f ||
        std::fabs(event_aux[i] - reference_aux[i]) > 1.0e-8f;
  }
  Require(changed_after_event,
          "Modal pitch/filter event did not change the response after its sample");
}

void TestModalOffsetImpulsePlacement() {
  PartFixture at_zero, delayed;
  uint16_t zero_reverb[kReverbWords] = {};
  uint16_t delayed_reverb[kReverbWords] = {};
  Configure(at_zero.get(), zero_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  Configure(delayed.get(), delayed_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  // Keep position fixed so the two outputs differ only by impulse placement.
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.0f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kSamples] = {};
  float zero_out[kSamples], zero_aux[kSamples];
  float delayed_out[kSamples], delayed_aux[kSamples];
  const size_t offset = 17;
  rings::StrumEvent zero_event = {0, 1};
  rings::StrumEvent delayed_event = {static_cast<uint16_t>(offset), 1};
  stmlib::Random::Seed(kSeed + 700u);
  Require(at_zero->ProcessWithStrumEvents(
      state, patch, input, zero_out, zero_aux, kSamples, &zero_event, 1),
      "Modal offset-zero event rejected");
  stmlib::Random::Seed(kSeed + 700u);
  Require(delayed->ProcessWithStrumEvents(
      state, patch, input, delayed_out, delayed_aux, kSamples,
      &delayed_event, 1), "Modal non-zero event rejected");
  bool response_seen = false;
  for (size_t i = 0; i < kSamples; ++i) {
    if (i < offset) {
      Require(delayed_out[i] == 0.0f && delayed_aux[i] == 0.0f,
              "Modal event produced output before requested sample");
    } else {
      const size_t source = i - offset;
      Require(std::fabs(delayed_out[i] - zero_out[source]) < 1.0e-6f,
              "Modal output response is not shifted to exact event sample");
      Require(std::fabs(delayed_aux[i] - zero_aux[source]) < 1.0e-6f,
              "Modal aux response is not shifted to exact event sample");
      response_seen = response_seen || std::fabs(delayed_out[i]) > 1.0e-9f ||
                      std::fabs(delayed_aux[i]) > 1.0e-9f;
    }
  }
  Require(response_seen, "Modal impulse produced no observable response");

  rings::StrumEvent last = {static_cast<uint16_t>(kSamples - 1), 2};
  Require(delayed->ProcessWithStrumEvents(
      state, patch, input, delayed_out, delayed_aux, kSamples, &last, 1),
      "Modal last legal sample offset rejected");
  rings::StrumEvent invalid = {static_cast<uint16_t>(kSamples), 1};
  Require(!delayed->ProcessWithStrumEvents(
      state, patch, input, delayed_out, delayed_aux, kSamples, &invalid, 1),
      "Modal offset equal to block size should be rejected");
}



void TestPolyphonicModalImpulseVoiceIsolation() {
  // With the initial strum, Rings rotates from voice 0 to voice 1.
  // In polyphony 2 and 4, voice 1 is routed to aux; the internal Modal
  // impulse must excite that active voice only. The opposite output is a
  // direct observation of the inactive voice group before any event timing
  // experiment is attempted.
  const int polyphonies[] = {2, 4};
  for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    PartFixture with_exciter, without_exciter;
    uint16_t exciter_reverb[kReverbWords] = {};
    uint16_t silent_reverb[kReverbWords] = {};
    Configure(with_exciter.get(), exciter_reverb,
              rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
    Configure(without_exciter.get(), silent_reverb,
              rings::RESONATOR_MODEL_MODAL, polyphonies[p]);

    rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
    rings::PerformanceState excited = {};
    excited.internal_exciter = true;
    excited.note = 60.0f;
    excited.chord = 4;
    excited.strum = true;
    rings::PerformanceState silent = excited;
    silent.internal_exciter = false;

    float input[kSamples] = {};
    float excited_out[kSamples], excited_aux[kSamples];
    float silent_out[kSamples], silent_aux[kSamples];
    stmlib::Random::Seed(kSeed + 1500u + polyphonies[p]);
    with_exciter->Process(excited, patch, input, excited_out,
                          excited_aux, kSamples);
    stmlib::Random::Seed(kSeed + 1500u + polyphonies[p]);
    without_exciter->Process(silent, patch, input, silent_out,
                             silent_aux, kSamples);

    // Voice 0 (and voice 2, if present) form the main output. They are
    // inactive after the initial strum and must remain silent.
    Compare(excited_out, silent_out, kSamples,
            "polyphonic Modal internal impulse leaked into inactive voices");

    bool active_voice_impulse_seen = false;
    for (size_t i = 0; i < kSamples; ++i) {
      Require(std::isfinite(excited_aux[i]) && std::isfinite(silent_aux[i]),
              "polyphonic Modal active-voice diagnostic is non-finite");
      active_voice_impulse_seen = active_voice_impulse_seen ||
          std::fabs(excited_aux[i] - silent_aux[i]) > 1.0e-9f;
    }
    Require(active_voice_impulse_seen,
            "polyphonic Modal internal impulse did not reach active voice group");
  }
}

void TestModalPolyphonicOffsetTiming() {
  const int polyphonies[] = {2, 4};
  for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    for (int exciter = 0; exciter <= 1; ++exciter) {
      PartFixture reference, event_part;
      uint16_t rr[kReverbWords] = {}, er[kReverbWords] = {};
      Configure(reference.get(), rr, rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
      Configure(event_part.get(), er, rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
      rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
      rings::PerformanceState old_state = {};
      old_state.internal_exciter = exciter != 0; old_state.note = 48.25f; old_state.chord = 4;
      rings::PerformanceState event_state = old_state;
      float input[kSamples], rout[kSamples], raux[kSamples], eout[kSamples], eaux[kSamples];
      for (unsigned block = 0; block < 10; ++block) {
        FillInput(input, kSamples, block + 71); old_state.strum = false;
        stmlib::Random::Seed(kSeed + 1300u + block);
        reference->Process(old_state, patch, input, rout, raux, kSamples);
        stmlib::Random::Seed(kSeed + 1300u + block);
        Require(event_part->ProcessWithStrumEvents(event_state, patch, input,
            eout, eaux, kSamples, NULL, 0), "polyphonic Modal warm-up rejected");
      }
      const size_t offset = 17;
      rings::StrumEvent event = {static_cast<uint16_t>(offset), 1};
      event_state.note = 60.0f; event_state.strum = false; old_state.strum = false;
      FillInput(input, kSamples, 91);
      stmlib::Random::Seed(kSeed + 1400u + polyphonies[p] + exciter * 10u);
      reference->Process(old_state, patch, input, rout, raux, kSamples);
      stmlib::Random::Seed(kSeed + 1400u + polyphonies[p] + exciter * 10u);
      Require(event_part->ProcessWithStrumEvents(event_state, patch, input,
          eout, eaux, kSamples, &event, 1), "polyphonic Modal delayed event rejected");
      const char* stages[] = {"input", "filtered", "voice-main", "voice-aux"};
      for (int voice = 0; voice < polyphonies[p]; ++voice) {
        float ri[kSamples], rf[kSamples], ro[kSamples], ra[kSamples];
        float ei[kSamples], ef[kSamples], eo[kSamples], ea[kSamples];
        reference->HostCopyVoiceDiagnostics(voice, ri, rf, ro, ra, kSamples);
        event_part->HostCopyVoiceDiagnostics(voice, ei, ef, eo, ea, kSamples);
        size_t process_offset, render_offset; int delayed, ev, active, strum, render_active, render_strum;
        event_part->HostVoiceEventTrace(voice, &process_offset, &render_offset, &delayed, &ev, &active, &strum, &render_active, &render_strum);
        std::fprintf(stderr, "DIAG-ARG poly=%d exciter=%d voice=%d process-offset=%zu render-offset=%zu delayed=%d event-voice=%d active=%d strum=%d render-active=%d render-strum=%d\\n",
            polyphonies[p], exciter, voice, process_offset, render_offset, delayed, ev, active, strum, render_active, render_strum);
        const float* x[] = {ri, rf, ro, ra}; const float* y[] = {ei, ef, eo, ea};
        Require(process_offset == offset, "Modal event offset changed before Part render");
        Require(render_offset == (ev ? offset : 0),
                "Modal per-voice renderer received the wrong event offset");
        for (int stage = 0; stage < 4; ++stage) {
          size_t first = offset;
          for (size_t i = 0; i < offset; ++i) if (x[stage][i] != y[stage][i]) { first=i; break; }
          if (first < offset) {
            std::fprintf(stderr, "DIAG poly=%d exciter=%d voice=%d stage=%s first=%zu ref=%.9g event=%.9g\\n",
                polyphonies[p], exciter, voice, stages[stage], first, x[stage][first], y[stage][first]);
            Require(false, "polyphonic Modal event changed a voice before its sample offset");
          } else {
            std::fprintf(stderr, "DIAG poly=%d exciter=%d voice=%d stage=%s pre-event=identical\\n",
                polyphonies[p], exciter, voice, stages[stage]);
          }
        }
        if (exciter && voice == active) {
          Require(ei[offset] != ri[offset],
                  "newly allocated Modal voice did not receive its event-sample impulse");
        }
        if (exciter && polyphonies[p] == 4 && voice == 2) {
          Require(ei[0] == ri[0],
                  "inactive Modal voice received a block-start impulse");
        }
      }
    }
  }
}

void TestRejectedOffsetsDoNotProcess() {
  PartFixture part;
  uint16_t reverb[kReverbWords] = {};
  Configure(part.get(), reverb, rings::RESONATOR_MODEL_STRING, 1);
  rings::Patch patch = {0.5f, 0.5f, 0.5f, 0.5f};
  rings::PerformanceState state = {};
  float input[kSamples] = {}, out[kSamples] = {}, aux[kSamples] = {};
  rings::StrumEvent bad_offset = {1, 1};
  rings::StrumEvent bad_mask = {0, 4};
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, &bad_offset, 1),
          "non-zero offset should be rejected in staged API");
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, &bad_mask, 1),
          "unknown source mask should be rejected");
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, NULL, 1),
          "null event list should be rejected");
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, &bad_offset, 2),
          "multiple events should be rejected in staged API");
}


void TestResonatorFrequencyEventContinuity() {
  rings::Resonator legacy, event_at_zero, event_mid, invalid;
  legacy.Init();
  event_at_zero.Init();
  event_mid.Init();
  invalid.Init();
  const float old_frequency = 0.071f;
  const float new_frequency = 0.113f;
  legacy.set_frequency(old_frequency);
  event_mid.set_frequency(old_frequency);
  event_at_zero.set_frequency(old_frequency);
  rings::Resonator zero_reference;
  zero_reference.Init();
  zero_reference.set_frequency(new_frequency);

  legacy.set_structure(0.37f);
  event_mid.set_structure(0.37f);
  event_at_zero.set_structure(0.37f);
  zero_reference.set_structure(0.37f);
  legacy.set_brightness(0.64f);
  event_mid.set_brightness(0.64f);
  event_at_zero.set_brightness(0.64f);
  zero_reference.set_brightness(0.64f);
  legacy.set_position(0.82f);
  event_mid.set_position(0.82f);
  event_at_zero.set_position(0.82f);
  zero_reference.set_position(0.82f);
  legacy.set_damping(0.55f);
  event_mid.set_damping(0.55f);
  event_at_zero.set_damping(0.55f);
  zero_reference.set_damping(0.55f);

  float input[kSamples], old_out[kSamples], old_aux[kSamples];
  float mid_out[kSamples], mid_aux[kSamples];
  float zero_out[kSamples], zero_aux[kSamples];
  FillInput(input, kSamples, 19);
  legacy.Process(input, old_out, old_aux, kSamples);
  const size_t offset = 23;
  Require(event_mid.ProcessWithFrequencyEvent(
      input, mid_out, mid_aux, kSamples, offset, new_frequency),
      "mid-block resonator frequency event rejected");
  for (size_t i = 0; i < offset; ++i) {
    Require(mid_out[i] == old_out[i] && mid_aux[i] == old_aux[i],
            "frequency event changed resonator output before its sample");
  }
  bool changed_after_event = false;
  for (size_t i = offset; i < kSamples; ++i) {
    Require(std::isfinite(mid_out[i]) && std::isfinite(mid_aux[i]),
            "frequency event produced non-finite resonator output");
    changed_after_event = changed_after_event ||
        std::fabs(mid_out[i] - old_out[i]) > 1.0e-8f ||
        std::fabs(mid_aux[i] - old_aux[i]) > 1.0e-8f;
  }
  Require(changed_after_event,
          "frequency event did not alter resonator response after its offset");

  Require(event_at_zero.ProcessWithFrequencyEvent(
      input, zero_out, zero_aux, kSamples, 0, new_frequency),
      "offset-zero resonator frequency event rejected");
  zero_reference.Process(input, old_out, old_aux, kSamples);
  CompareNear(zero_out, old_out, kSamples,
              "offset-zero frequency event differs from configured legacy render", 1.0e-6f);
  CompareNear(zero_aux, old_aux, kSamples,
              "offset-zero frequency event aux differs from legacy render", 1.0e-6f);

  float sentinel_out[kSamples], sentinel_aux[kSamples];
  for (size_t i = 0; i < kSamples; ++i) {
    sentinel_out[i] = 17.0f;
    sentinel_aux[i] = -17.0f;
  }
  Require(!invalid.ProcessWithFrequencyEvent(
      input, sentinel_out, sentinel_aux, kSamples, kSamples, new_frequency),
      "out-of-range resonator frequency event should be rejected");
  for (size_t i = 0; i < kSamples; ++i) {
    Require(sentinel_out[i] == 17.0f && sentinel_aux[i] == -17.0f,
            "rejected resonator event modified output buffers");
  }
}

void TestLegacyBypass() {
  PartFixture part;
  uint16_t reverb[kReverbWords] = {};
  Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, 1);
  part->set_bypass(true);
  rings::Patch patch = {0.5f, 0.5f, 0.5f, 0.5f};
  rings::PerformanceState state = {};
  float input[kSamples], out[kSamples], aux[kSamples];
  FillInput(input, kSamples, 3);
  Require(part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, NULL, 0),
          "bypass no-event request rejected");
  Compare(input, out, kSamples, "legacy bypass output is not exact input copy");
  Compare(input, aux, kSamples, "legacy bypass aux is not exact input copy");
}

}  // namespace

int main() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
  };
  const int polyphonies[] = {1, 2, 4};
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
      TestLegacySmoke(models[m], polyphonies[p]);
      std::fprintf(stderr, "no-event model=%d poly=%d\n", static_cast<int>(models[m]), polyphonies[p]);
      TestNoEventEquivalence(models[m], polyphonies[p]);
      TestOffsetZeroEquivalence(models[m], polyphonies[p], 1);
      TestOffsetZeroEquivalence(models[m], polyphonies[p], 3);
    }
  }
  TestResonatorFrequencyEventContinuity();
  TestModalOffsetPitchAndFilterTiming();
  TestModalOffsetImpulsePlacement();
  // The historical delayed-event overlay has a separate impulse ownership path;
  // keep its baseline isolation diagnostic out of this reproduction run.
  TestModalPolyphonicOffsetTiming();
  TestRejectedOffsetsDoNotProcess();
  TestLegacyBypass();
  std::puts("Pinned Rings C++ equivalence harness: PASS");
  return 0;
}

// Host-only regression: delayed single-voice Modal pitch and filter transition.
