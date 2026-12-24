// Regression: delayed polyphonic Modal events must remain sample-exact at block end.
// Regression: the second in-block Modal event must affect the rendered signal.
// Regression coverage for the additive single-voice Modal two-event overlay.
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
#include "rings/dsp/strummer.h"
#include "../firmware/src/rings_block_scheduler.h"
#include "../firmware/src/rings_rate_adapter.h"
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
  (void)reverb;  // Product source overlay intentionally has no Reverb allocation.
  part->Init();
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


// Exercise the complete Part event dispatch—not just the isolated FMVoice and
// Plucker cursors—for every retained non-Modal model. A delayed strum must not
// excite the model before its requested sample and must produce a finite response
// afterwards. These models currently support this cursor API at one voice.
void TestSingleVoiceSampleOffsetCursorModels() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
  };
  const size_t offset = 17u;
  const rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    PartFixture no_event, delayed;
    uint16_t no_event_reverb[kReverbWords] = {};
    uint16_t delayed_reverb[kReverbWords] = {};
    Configure(no_event.get(), no_event_reverb, models[m], 1);
    Configure(delayed.get(), delayed_reverb, models[m], 1);
    rings::PerformanceState state = {};
    state.internal_exciter = true;
    state.note = 60.0f;
    state.chord = 4;
    float input[kSamples] = {};
    float quiet_out[kSamples], quiet_aux[kSamples];
    float event_out[kSamples], event_aux[kSamples];
    rings::StrumEvent event = {static_cast<uint16_t>(offset), 1u};
    stmlib::Random::Seed(kSeed + 8100u + static_cast<uint32_t>(m));
    Require(no_event->ProcessWithStrumEvents(
        state, patch, input, quiet_out, quiet_aux, kSamples, NULL, 0u),
        "single-voice cursor no-event request rejected");
    stmlib::Random::Seed(kSeed + 8100u + static_cast<uint32_t>(m));
    Require(delayed->ProcessWithStrumEvents(
        state, patch, input, event_out, event_aux, kSamples, &event, 1u),
        "single-voice delayed model event rejected");
    bool response_seen = false;
    for (size_t sample = 0; sample < kSamples; ++sample) {
      Require(std::isfinite(event_out[sample]) && std::isfinite(event_aux[sample]),
              "single-voice delayed model event produced non-finite output");
      if (sample < offset) {
        Require(event_out[sample] == quiet_out[sample] &&
                    event_aux[sample] == quiet_aux[sample],
                "single-voice model was excited before its event sample");
      } else {
        response_seen = response_seen ||
            std::fabs(event_out[sample] - quiet_out[sample]) > 1.0e-9f ||
            std::fabs(event_aux[sample] - quiet_aux[sample]) > 1.0e-9f;
      }
    }
    Require(response_seen,
            "single-voice delayed model event produced no post-event response");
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

void TestModalTimelineInputOwnership() {
  const int polyphonies[] = {1, 2, 3, 4};
  const size_t offsets[] = {0u, 17u, kSamples - 1u};
  for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    for (size_t o = 0; o < sizeof(offsets) / sizeof(offsets[0]); ++o) {
      PartFixture part;
      uint16_t reverb[kReverbWords] = {};
      Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
      rings::PerformanceState state = {};
      state.note = 60.0f;
      state.chord = 4;
      state.internal_exciter = false;
      rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
      float input[kSamples], out[kSamples], aux[kSamples];
      FillInput(input, kSamples, 410u + static_cast<unsigned>(p * 10u + o));
      rings::StrumEvent event = {static_cast<uint16_t>(offsets[o]), 1u};
      Require(part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                           kSamples, &event, 1u),
              "Modal span-ownership event was rejected");
      const int previous = part->HostPreviousActiveVoice(0);
      const int incoming = part->HostAfterScheduleActiveVoice(0);
      Require(previous >= 0 && previous < polyphonies[p] &&
                  incoming >= 0 && incoming < polyphonies[p],
              "Modal span-ownership voice IDs are invalid");
      for (int voice = 0; voice < polyphonies[p]; ++voice) {
        float actual[kSamples], filtered[kSamples], voice_out[kSamples], voice_aux[kSamples];
        part->HostCopyVoiceDiagnostics(voice, actual, filtered, voice_out,
                                        voice_aux, kSamples);
        for (size_t sample = 0; sample < kSamples; ++sample) {
          const int owner = sample < offsets[o] ? previous : incoming;
          const float expected = voice == owner ? input[sample] : 0.0f;
          if (actual[sample] != expected) {
            std::fprintf(stderr,
                "FAIL: Modal input span mismatch poly=%d offset=%zu voice=%d sample=%zu expected=%.9g actual=%.9g\\n",
                polyphonies[p], offsets[o], voice, sample, expected, actual[sample]);
            std::exit(1);
          }
        }
      }
    }
  }

  // Two legal single-voice retriggers create three adjacent spans, but the
  // same voice owns the entire input block with no gaps or duplicated data.
  PartFixture part;
  uint16_t reverb[kReverbWords] = {};
  Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, 1);
  rings::PerformanceState state = {};
  state.note = 60.0f;
  state.chord = 4;
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[kSamples], out[kSamples], aux[kSamples];
  FillInput(input, kSamples, 499u);
  rings::StrumEvent events[2] = {
      {7u, 1u}, {17u, 2u}};
  Require(part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                       kSamples, events, 2u),
          "two-event single-voice Modal span ownership was rejected");
  float actual[kSamples], filtered[kSamples], voice_out[kSamples], voice_aux[kSamples];
  part->HostCopyVoiceDiagnostics(0, actual, filtered, voice_out, voice_aux, kSamples);
  for (size_t sample = 0; sample < kSamples; ++sample) {
    Require(actual[sample] == input[sample],
            "single-voice Modal span ownership lost or duplicated input");
  }
}

void TestModalPolyphonicOffsetTiming() {
  const int polyphonies[] = {2, 3, 4};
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
        size_t process_offset, render_offset; int ev, active;
        event_part->HostVoiceEventTrace(voice, &process_offset, &render_offset, &ev, &active);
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
          }
        }
        if (exciter && voice == active) {
          Require(ei[offset] != ri[offset],
                  "newly allocated Modal voice did not receive its event-sample impulse");
        }
        if (exciter && polyphonies[p] >= 3 && voice == 2) {
          Require(ei[0] == ri[0],
                  "inactive Modal voice received a block-start impulse");
        }
      }
    }
  }
}

void TestPolyphonicModalLastSampleEventTiming() {
  const int polyphonies[] = {2, 3, 4};
  for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    for (int exciter = 0; exciter <= 1; ++exciter) {
      PartFixture reference, event_part;
      uint16_t rr[kReverbWords] = {}, er[kReverbWords] = {};
      Configure(reference.get(), rr, rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
      Configure(event_part.get(), er, rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
      rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
      rings::PerformanceState state = {};
      state.internal_exciter = exciter != 0;
      state.note = 48.25f;
      state.chord = 4;
      float input[kSamples], rout[kSamples], raux[kSamples];
      float eout[kSamples], eaux[kSamples];
      for (unsigned block = 0; block < 6; ++block) {
        FillInput(input, kSamples, block + 181);
        state.strum = false;
        stmlib::Random::Seed(kSeed + 2300u + block);
        reference->Process(state, patch, input, rout, raux, kSamples);
        stmlib::Random::Seed(kSeed + 2300u + block);
        Require(event_part->ProcessWithStrumEvents(
            state, patch, input, eout, eaux, kSamples, NULL, 0),
            "polyphonic Modal last-sample warm-up rejected");
      }
      const size_t offset = kSamples - 1;
      rings::StrumEvent event = {static_cast<uint16_t>(offset), 1};
      // Before the event sample, the reference must retain the previous
      // pitch. The event fixture receives the new pitch for the event itself.
      rings::PerformanceState reference_state = state;
      state.note = 60.0f;
      FillInput(input, kSamples, 199);
      stmlib::Random::Seed(kSeed + 2390u + polyphonies[p] + exciter * 10u);
      reference->Process(reference_state, patch, input, rout, raux, kSamples);
      stmlib::Random::Seed(kSeed + 2390u + polyphonies[p] + exciter * 10u);
      Require(event_part->ProcessWithStrumEvents(
          state, patch, input, eout, eaux, kSamples, &event, 1),
          "polyphonic Modal event at final sample was rejected");

      // Warm-up leaves voice 0 active; the event must rotate to voice 1.
      const int expected_event_voice = 1;
      const int expected_previous_voice = 0;
      bool exact_excitation_seen = !exciter;
      bool new_voice_received_event = false;
      bool old_voice_stopped_at_event = false;
      for (int voice = 0; voice < polyphonies[p]; ++voice) {
        float ri[kSamples], rf[kSamples], ro[kSamples], ra[kSamples];
        float ei[kSamples], ef[kSamples], eo[kSamples], ea[kSamples];
        reference->HostCopyVoiceDiagnostics(voice, ri, rf, ro, ra, kSamples);
        event_part->HostCopyVoiceDiagnostics(voice, ei, ef, eo, ea, kSamples);
        const char* stages[] = {"input", "filtered", "voice-main", "voice-aux"};
        const float* reference_stages[] = {ri, rf, ro, ra};
        const float* event_stages[] = {ei, ef, eo, ea};
        for (int stage = 0; stage < 4; ++stage) {
          for (size_t sample = 0; sample < offset; ++sample) {
            if (reference_stages[stage][sample] != event_stages[stage][sample]) {
              std::fprintf(stderr,
                  "FINAL-DIAG poly=%d exciter=%d voice=%d stage=%s sample=%zu ref=%.9g event=%.9g\\n",
                  polyphonies[p], exciter, voice, stages[stage], sample,
                  reference_stages[stage][sample], event_stages[stage][sample]);
              Require(false,
                  "polyphonic Modal final-sample event changed a voice early");
            }
          }
        }
        if (voice == expected_event_voice) {
          new_voice_received_event = ei[offset] != ri[offset];
          if (exciter) {
            exact_excitation_seen = ei[offset] > 0.0f && ri[offset] == 0.0f;
          }
        } else if (voice == expected_previous_voice) {
          old_voice_stopped_at_event = ei[offset] == 0.0f;
        } else {
          Require(ei[offset] == ri[offset],
                  "final-sample event changed an unrelated Modal voice");
        }
      }
      Require(new_voice_received_event,
              "final-sample event was not assigned to the next Modal voice");
      Require(old_voice_stopped_at_event,
              "previous Modal voice continued receiving input at the event sample");
      Require(exact_excitation_seen,
              "polyphonic Modal final-sample excitation missed its exact offset");
      for (size_t sample = 0; sample < kSamples; ++sample) {
        Require(std::isfinite(eout[sample]) && std::isfinite(eaux[sample]),
                "polyphonic Modal final-sample event produced non-finite output");
      }
    }
  }
}


void TestPolyphonicModalDelayedVoiceRotation() {
  const int polyphonies[] = {2, 3, 4};
  for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    const int polyphony = polyphonies[p];
    PartFixture part;
    uint16_t reverb[kReverbWords] = {};
    Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, polyphony);
    rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
    rings::PerformanceState state = {};
    state.internal_exciter = true;
    state.note = 48.0f;
    state.chord = 4;
    float input[kSamples] = {};
    float out[kSamples], aux[kSamples];
    // Match the established Rings state used by the single-event regression:
    // let the no-strum renderer settle before checking its allocation cycle.
    for (unsigned warmup = 0; warmup < 6; ++warmup) {
      state.strum = false;
      state.note = 48.0f;
      stmlib::Random::Seed(kSeed + 2450u + warmup);
      Require(part->ProcessWithStrumEvents(
          state, patch, input, out, aux, kSamples, NULL, 0),
          "polyphonic Modal voice-rotation warm-up was rejected");
    }
    const int event_count = polyphony == 2 ? 4 : (polyphony == 3 ? 6 : 5);
    const int expected_three_voice_sequence[] = {1, 0, 2, 1, 0, 2};
    for (int event_index = 0; event_index < event_count; ++event_index) {
      int expected_voice = -1;
      const size_t offset = kSamples - 1;
      rings::StrumEvent event = {static_cast<uint16_t>(offset), 1};
      state.note = 48.0f + static_cast<float>(event_index) * 2.0f;
      state.strum = false;
      stmlib::Random::Seed(kSeed + 2500u +
          static_cast<unsigned>(polyphony * 10 + event_index));
      Require(part->ProcessWithStrumEvents(
          state, patch, input, out, aux, kSamples, &event, 1),
          "polyphonic Modal voice-rotation event was rejected");
      // The upstream allocator uses round-robin for 2/4 voices and its
      // fixed ping pattern {1, 0, 2, 1, 0, 2, ...} for 3 voices.
      // Read the actual destination selected by this event.
      size_t trace_process_offset = 0, trace_render_offset = 0;
      int trace_event_voice = 0, trace_active_voice = 0;
      part->HostVoiceEventTrace(0, &trace_process_offset,
          &trace_render_offset, &trace_event_voice, &trace_active_voice);
      expected_voice = trace_active_voice;
      Require(expected_voice >= 0 && expected_voice < polyphony,
              "Modal allocator reported an invalid destination voice");
      if (polyphony == 3) {
        Require(expected_voice == expected_three_voice_sequence[event_index],
                "three-voice Modal allocation diverged from upstream ping pattern");
      }
      for (int voice = 0; voice < polyphony; ++voice) {
        float voice_input[kSamples], filtered[kSamples];
        float voice_out[kSamples], voice_aux[kSamples];
        part->HostCopyVoiceDiagnostics(voice, voice_input, filtered,
                                       voice_out, voice_aux, kSamples);
        if (voice == expected_voice) {
          if (!(voice_input[offset] > 0.0f)) {
            size_t process_offset = 0, render_offset = 0;
            int event_voice = 0, active_voice = 0;
            part->HostVoiceEventTrace(voice, &process_offset, &render_offset,
                &event_voice, &active_voice);
            const int previous_active = part->HostPreviousActiveVoice(voice);
            std::fprintf(stderr,
                "ROTATION-DIAG poly=%d event=%d voice=%d expected=%d input=%.9g previous=%d event-voice=%d active=%d process-offset=%zu render-offset=%zu\\n",
                polyphony, event_index, voice, expected_voice,
                voice_input[offset], previous_active, event_voice,
                active_voice, process_offset, render_offset);
          }
          Require(voice_input[offset] > 0.0f,
                  "Modal delayed event did not excite the next allocated voice");
        } else {
          Require(voice_input[offset] == 0.0f,
                  "Modal delayed event excited a voice outside the allocation rotation");
        }
        for (size_t sample = 0; sample < kSamples; ++sample) {
          Require(std::isfinite(voice_out[sample]) &&
                      std::isfinite(voice_aux[sample]),
                  "Modal voice-rotation render produced non-finite voice output");
        }
      }
      for (size_t sample = 0; sample < kSamples; ++sample) {
        Require(std::isfinite(out[sample]) && std::isfinite(aux[sample]),
                "Modal voice-rotation render produced non-finite output");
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
  Require(part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                     kSamples, &bad_offset, 1),
          "single-voice String delayed event should be accepted");
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, &bad_mask, 1),
          "unknown source mask should be rejected");
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, NULL, 1),
          "null event list should be rejected");
  rings::StrumEvent too_many[] = {{0, 1}, {1, 1}, {2, 1}};
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, too_many, 3),
          "more than two events should be rejected");
}


void TestDistinctEventsAreRejectedWithoutMutation() {
  const int polyphonies[] = {2, 4};
  for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    PartFixture candidate, control;
    uint16_t candidate_reverb[kReverbWords] = {};
    uint16_t control_reverb[kReverbWords] = {};
    Configure(candidate.get(), candidate_reverb,
              rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
    Configure(control.get(), control_reverb,
              rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
    rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
    rings::PerformanceState state = {};
    state.internal_exciter = true;
    state.note = 60.0f;
    state.chord = 4;
    rings::StrumEvent distinct[2] = {{7, 1}, {17, 2}};
    float input[kSamples], candidate_out[kSamples], candidate_aux[kSamples];
    float control_out[kSamples], control_aux[kSamples];
    FillInput(input, kSamples, 113u + static_cast<unsigned>(p));
    for (size_t i = 0; i < kSamples; ++i) {
      candidate_out[i] = 123.0f;
      candidate_aux[i] = -123.0f;
    }
    Require(!candidate->ProcessWithStrumEvents(
        state, patch, input, candidate_out, candidate_aux, kSamples,
        distinct, 2),
        "two distinct events must remain rejected for polyphonic Modal");
    for (size_t i = 0; i < kSamples; ++i) {
      Require(candidate_out[i] == 123.0f && candidate_aux[i] == -123.0f,
              "rejected multi-event request modified output buffers");
    }

    // A rejected request must not advance any DSP state. Compare the next
    // valid single event against a fresh, identically configured Part.
    rings::StrumEvent single = {17, 2};
    stmlib::Random::Seed(kSeed + 2201u + static_cast<unsigned>(p));
    Require(candidate->ProcessWithStrumEvents(
        state, patch, input, candidate_out, candidate_aux, kSamples, &single, 1),
        "single event after rejected multi-event request was rejected");
    stmlib::Random::Seed(kSeed + 2201u + static_cast<unsigned>(p));
    Require(control->ProcessWithStrumEvents(
        state, patch, input, control_out, control_aux, kSamples, &single, 1),
        "control single event was rejected");
    Compare(candidate_out, control_out, kSamples,
            "rejected multi-event request changed subsequent main DSP state");
    Compare(candidate_aux, control_aux, kSamples,
            "rejected multi-event request changed subsequent aux DSP state");
  }
}


void CheckRejectedRequestPreservesState(
    rings::ResonatorModel model, int polyphony,
    const rings::StrumEvent* rejected_events, size_t rejected_count,
    const char* label) {
  PartFixture candidate, control;
  uint16_t candidate_reverb[kReverbWords] = {};
  uint16_t control_reverb[kReverbWords] = {};
  Configure(candidate.get(), candidate_reverb, model, polyphony);
  Configure(control.get(), control_reverb, model, polyphony);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kSamples], candidate_out[kSamples], candidate_aux[kSamples];
  float control_out[kSamples], control_aux[kSamples];
  FillInput(input, kSamples, 131u + static_cast<unsigned>(polyphony));
  for (size_t i = 0; i < kSamples; ++i) {
    candidate_out[i] = 321.0f;
    candidate_aux[i] = -321.0f;
  }
  Require(!candidate->ProcessWithStrumEvents(
      state, patch, input, candidate_out, candidate_aux, kSamples,
      rejected_events, rejected_count), label);
  for (size_t i = 0; i < kSamples; ++i) {
    Require(candidate_out[i] == 321.0f && candidate_aux[i] == -321.0f,
            "rejected model/polyphony request modified output buffers");
  }

  // A subsequent valid block must match a fresh Part, proving that the
  // rejected request did not advance allocator, filter, resonator or RNG state.
  rings::StrumEvent valid_event = {0, 1};
  stmlib::Random::Seed(kSeed + 2301u);
  Require(candidate->ProcessWithStrumEvents(
      state, patch, input, candidate_out, candidate_aux, kSamples,
      &valid_event, 1), "valid event after rejection was rejected");
  stmlib::Random::Seed(kSeed + 2301u);
  Require(control->ProcessWithStrumEvents(
      state, patch, input, control_out, control_aux, kSamples,
      &valid_event, 1), "fresh control event was rejected");
  Compare(candidate_out, control_out, kSamples,
          "rejected request changed subsequent main DSP state");
  Compare(candidate_aux, control_aux, kSamples,
          "rejected request changed subsequent aux DSP state");
}

void TestUnsupportedModelPolyphonyRejectionMatrix() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
  };
  const int polyphonies[] = {1, 2, 3, 4};
  rings::StrumEvent delayed = {17, 1};
  rings::StrumEvent distinct[2] = {{7, 1}, {17, 2}};
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
      const bool modal = models[m] == rings::RESONATOR_MODEL_MODAL;
      const bool single_voice_cursor_model = polyphonies[p] == 1 &&
          (models[m] == rings::RESONATOR_MODEL_STRING ||
           models[m] == rings::RESONATOR_MODEL_SYMPATHETIC_STRING ||
           models[m] == rings::RESONATOR_MODEL_FM_VOICE ||
           models[m] == rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED);
      const bool two_event_supported =
          (modal && polyphonies[p] == 1) || single_voice_cursor_model;
      if (!modal && !single_voice_cursor_model) {
        CheckRejectedRequestPreservesState(
            models[m], polyphonies[p], &delayed, 1,
            "non-Modal multi-voice delayed event should be rejected");
      }
      if (!two_event_supported) {
        CheckRejectedRequestPreservesState(
            models[m], polyphonies[p], distinct, 2,
            "two distinct events outside single-voice Modal should be rejected");
      }
    }
  }
}

void TestTwoDistinctModalEventsAtExactOffsets() {
  PartFixture one_event, two_events;
  uint16_t one_reverb[kReverbWords] = {};
  uint16_t two_reverb[kReverbWords] = {};
  Configure(one_event.get(), one_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  Configure(two_events.get(), two_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.0f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  const size_t first = 7;
  const size_t second = 17;
  rings::StrumEvent first_event = {static_cast<uint16_t>(first), 1};
  rings::StrumEvent events[2] = {
    {static_cast<uint16_t>(first), 1},
    {static_cast<uint16_t>(second), 2}
  };
  float input[kSamples] = {};
  float one_out[kSamples], one_aux[kSamples];
  float two_out[kSamples], two_aux[kSamples];
  stmlib::Random::Seed(kSeed + 2217u);
  Require(one_event->ProcessWithStrumEvents(
      state, patch, input, one_out, one_aux, kSamples, &first_event, 1),
      "single reference Modal event was rejected");
  stmlib::Random::Seed(kSeed + 2217u);
  Require(two_events->ProcessWithStrumEvents(
      state, patch, input, two_out, two_aux, kSamples, events, 2),
      "two distinct Modal events should be accepted for single voice");

  float voice_input[kSamples], filtered[kSamples], voice_out[kSamples], voice_aux[kSamples];
  two_events->HostCopyVoiceDiagnostics(
      0, voice_input, filtered, voice_out, voice_aux, kSamples);
  bool second_event_changed_response = false;
  for (size_t i = 0; i < kSamples; ++i) {
    if (i == first || i == second) {
      Require(voice_input[i] > 0.0f,
              "Modal event impulse missing at requested sample offset");
    } else {
      Require(voice_input[i] == 0.0f,
              "Modal event impulse appeared outside requested sample offsets");
    }
    Require(std::isfinite(two_out[i]) && std::isfinite(two_aux[i]),
            "two-event Modal render produced non-finite output");
    if (i < second) {
      Require(two_out[i] == one_out[i] && two_aux[i] == one_aux[i],
              "second Modal event changed output before its sample offset");
    } else {
      second_event_changed_response = second_event_changed_response ||
          std::fabs(two_out[i] - one_out[i]) > 1.0e-8f ||
          std::fabs(two_aux[i] - one_aux[i]) > 1.0e-8f;
    }
  }
  Require(second_event_changed_response,
          "second Modal event was placed in the input but did not affect rendered output");
}

void TestTwoDistinctModalEventsAtBlockBoundaries() {
  PartFixture part;
  uint16_t reverb[kReverbWords] = {};
  Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, 1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.0f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  const size_t last = kSamples - 1;
  rings::StrumEvent events[2] = {
    {0, 1},
    {static_cast<uint16_t>(last), 2}
  };
  float input[kSamples] = {};
  float out[kSamples], aux[kSamples];
  Require(part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                      kSamples, events, 2),
          "two-event Modal request at offsets 0 and size-1 was rejected");
  float voice_input[kSamples], filtered[kSamples], voice_out[kSamples], voice_aux[kSamples];
  part->HostCopyVoiceDiagnostics(0, voice_input, filtered, voice_out, voice_aux, kSamples);
  for (size_t i = 0; i < kSamples; ++i) {
    if (i == 0 || i == last) {
      Require(voice_input[i] > 0.0f,
              "boundary Modal impulse missing at exact endpoint sample");
    } else {
      Require(voice_input[i] == 0.0f,
              "boundary Modal impulse appeared between requested offsets");
    }
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "boundary two-event Modal render produced non-finite output");
  }
}

void TestAdjacentBlockBoundaryModalEvents() {
  const int polyphonies[] = {1, 2, 4};
  for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    for (int exciter = 0; exciter <= 1; ++exciter) {
      PartFixture adjacent, first_only;
      uint16_t adjacent_reverb[kReverbWords] = {};
      uint16_t first_only_reverb[kReverbWords] = {};
      Configure(adjacent.get(), adjacent_reverb,
                rings::RESONATOR_MODEL_MODAL, polyphonies[p]);
      Configure(first_only.get(), first_only_reverb,
                rings::RESONATOR_MODEL_MODAL, polyphonies[p]);

      rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
      rings::PerformanceState state = {};
      state.internal_exciter = exciter != 0;
      state.note = 48.25f;
      state.chord = 4;
      float input[kSamples], adjacent_out[kSamples], adjacent_aux[kSamples];
      float reference_out[kSamples], reference_aux[kSamples];

      for (unsigned block = 0; block < 6; ++block) {
        FillInput(input, kSamples, 271u + block);
        state.strum = false;
        stmlib::Random::Seed(kSeed + 2700u + block);
        adjacent->Process(state, patch, input, adjacent_out,
                          adjacent_aux, kSamples);
        stmlib::Random::Seed(kSeed + 2700u + block);
        first_only->Process(state, patch, input, reference_out,
                            reference_aux, kSamples);
        CompareNear(adjacent_out, reference_out, kSamples,
                    "adjacent-boundary warm-up main mismatch", 1.0e-6f);
        CompareNear(adjacent_aux, reference_aux, kSamples,
                    "adjacent-boundary warm-up aux mismatch", 1.0e-6f);
      }

      // The first event is exactly the final sample of this block.
      const rings::StrumEvent final_sample = {
          static_cast<uint16_t>(kSamples - 1), 1};
      state.note = 60.0f;
      state.strum = false;
      FillInput(input, kSamples, 281u);
      stmlib::Random::Seed(kSeed + 2710u + polyphonies[p] + exciter * 10u);
      Require(adjacent->ProcessWithStrumEvents(
          state, patch, input, adjacent_out, adjacent_aux, kSamples,
          &final_sample, 1),
          "final-sample event before block boundary was rejected");
      stmlib::Random::Seed(kSeed + 2710u + polyphonies[p] + exciter * 10u);
      Require(first_only->ProcessWithStrumEvents(
          state, patch, input, reference_out, reference_aux, kSamples,
          &final_sample, 1),
          "reference final-sample event before block boundary was rejected");
      Compare(adjacent_out, reference_out, kSamples,
              "first boundary event main output mismatch");
      Compare(adjacent_aux, reference_aux, kSamples,
              "first boundary event aux output mismatch");

      // The next event is at sample zero of the immediately following block.
      // At offset zero, the event-aware path must remain equivalent to the
      // legacy block-level strum path, including allocator state carried from
      // the final-sample event in the preceding block.
      rings::StrumEvent next_block_zero = {0, 2};
      state.note = 67.0f;
      state.strum = false;
      FillInput(input, kSamples, 282u);
      stmlib::Random::Seed(kSeed + 2720u + polyphonies[p] + exciter * 10u);
      Require(adjacent->ProcessWithStrumEvents(
          state, patch, input, adjacent_out, adjacent_aux, kSamples,
          &next_block_zero, 1),
          "sample-zero event after block boundary was rejected");
      rings::PerformanceState legacy_strum_state = state;
      legacy_strum_state.strum = true;
      stmlib::Random::Seed(kSeed + 2720u + polyphonies[p] + exciter * 10u);
      first_only->Process(legacy_strum_state, patch, input,
                          reference_out, reference_aux, kSamples);
      CompareNear(adjacent_out, reference_out, kSamples,
                  "sample-zero boundary event differs from legacy main strum", 1.0e-6f);
      CompareNear(adjacent_aux, reference_aux, kSamples,
                  "sample-zero boundary event differs from legacy aux strum", 1.0e-6f);
    }
  }
}

void TestLongAlternatingModalEventSequence() {
  const int polyphonies[] = {1, 2, 4};
  for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
    const int polyphony = polyphonies[p];
    for (int exciter = 0; exciter <= 1; ++exciter) {
      PartFixture part;
      uint16_t reverb[kReverbWords] = {};
      Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, polyphony);
      rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
      rings::PerformanceState state = {};
      state.internal_exciter = exciter != 0;
      state.note = 48.0f;
      state.chord = 4;
      float input[kSamples] = {};
      float out[kSamples], aux[kSamples];
      const int event_count = 16;

      for (int event_index = 0; event_index < event_count; ++event_index) {
        const size_t offset = (event_index & 1) ? 0 : kSamples - 1;
        const rings::StrumEvent event = {
            static_cast<uint16_t>(offset),
            static_cast<uint8_t>((event_index & 1) ? 2 : 1)};
        state.note = 48.0f + static_cast<float>((event_index * 7) % 24);
        state.strum = false;
        stmlib::Random::Seed(kSeed + 2800u +
            static_cast<unsigned>(polyphony * 100 + exciter * 20 + event_index));
        Require(part->ProcessWithStrumEvents(
            state, patch, input, out, aux, kSamples, &event, 1),
            "long alternating Modal event sequence was rejected");
        size_t process_offset = 0, render_offset = 0;
        int event_voice = -1, active_voice = -1;
        part->HostVoiceEventTrace(0, &process_offset, &render_offset,
                                  &event_voice, &active_voice);
        const int expected_previous_voice =
            polyphony == 1 ? 0 : event_index % polyphony;
        const int expected_active_voice =
            polyphony == 1 ? 0 : (event_index + 1) % polyphony;
        Require(part->HostPreviousActiveVoice(0) == expected_previous_voice,
                "long sequence entered event with an unexpected previous voice");
        Require(active_voice == expected_active_voice,
                "long sequence did not follow Rings allocator rotation order");
        Require(active_voice >= 0 && active_voice < polyphony,
                "long sequence allocator selected an invalid voice");
        size_t allocated_process_offset = 0, allocated_render_offset = 0;
        int allocated_event_voice = 0, allocated_active_voice = -1;
        part->HostVoiceEventTrace(expected_active_voice,
            &allocated_process_offset, &allocated_render_offset,
            &allocated_event_voice, &allocated_active_voice);
        const int expected_event_voice_flag = offset > 0 ? 1 : 0;
        Require(allocated_event_voice == expected_event_voice_flag &&
                    allocated_render_offset == offset &&
                    allocated_process_offset == offset &&
                    allocated_active_voice == expected_active_voice,
                "long sequence event was not rendered on the allocated voice at its exact sample offset");

        for (int voice = 0; voice < polyphony; ++voice) {
          float voice_input[kSamples], filtered[kSamples];
          float voice_out[kSamples], voice_aux[kSamples];
          part->HostCopyVoiceDiagnostics(voice, voice_input, filtered,
                                         voice_out, voice_aux, kSamples);
          for (size_t sample = 0; sample < kSamples; ++sample) {
            Require(std::isfinite(voice_out[sample]) &&
                        std::isfinite(voice_aux[sample]),
                    "long sequence produced non-finite per-voice audio");
          }
          if (exciter) {
            if (voice == active_voice) {
              Require(voice_input[offset] > 0.0f,
                      "long sequence excitation missed allocated voice or offset");
            } else {
              if (voice_input[offset] != 0.0f) {
                size_t voice_process_offset = 0, voice_render_offset = 0;
                int voice_event_flag = -1, voice_active = -1;
                part->HostVoiceEventTrace(voice, &voice_process_offset,
                    &voice_render_offset, &voice_event_flag, &voice_active);
                const int previous_active = part->HostPreviousActiveVoice(voice);
                const int pre_configure_active = part->HostPreConfigureActiveVoice(voice);
                const int loop_start_active = part->HostLoopStartActiveVoice(voice);
                const int strum_flag = part->HostVoiceStrumFlag(voice);
                const int render_active = part->HostVoiceRenderActiveVoice(voice);
                const int renderer_is_active = part->HostModalRendererIsActive(voice);
                std::fprintf(stderr,
                    "LONG-DIAG poly=%d exciter=%d event=%d offset=%zu "
                    "allocated=%d impulse_voice=%d impulse=%.9g "
                    "pre_configure=%d previous=%d loop_start=%d process_offset=%zu render_offset=%zu "
                    "event_voice=%d strum=%d render_active=%d "
                    "renderer_is_active=%d active=%d\\n",
                    polyphony, exciter, event_index, offset, active_voice,
                    voice, voice_input[offset], pre_configure_active, previous_active, loop_start_active,
                    voice_process_offset, voice_render_offset,
                    voice_event_flag, strum_flag, render_active,
                    renderer_is_active, voice_active);
              }
              Require(voice_input[offset] == 0.0f,
                      "long sequence excited a voice outside allocator destination");
            }
          } else {
            Require(voice_input[offset] == 0.0f,
                    "external-input-only sequence unexpectedly generated an internal impulse");
          }
        }
        for (size_t sample = 0; sample < kSamples; ++sample) {
          Require(std::isfinite(out[sample]) && std::isfinite(aux[sample]),
                  "long sequence produced non-finite mixed audio");
        }
      }

    }
  }
}

void TestInvalidTwoEventOffsetsAreRejected() {
  PartFixture part;
  uint16_t reverb[kReverbWords] = {};
  Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, 1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.0f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kSamples] = {};
  float out[kSamples], aux[kSamples];
  for (size_t i = 0; i < kSamples; ++i) {
    out[i] = 17.0f;
    aux[i] = -17.0f;
  }
  const rings::StrumEvent out_of_range[2] = {
    {3, 1}, {static_cast<uint16_t>(kSamples), 2}
  };
  const rings::StrumEvent reversed[2] = {{9, 1}, {4, 2}};
  const rings::StrumEvent duplicate[2] = {{9, 1}, {9, 2}};
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                        kSamples, out_of_range, 2),
          "two-event offset equal to block size should be rejected");
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                        kSamples, reversed, 2),
          "reversed two-event offsets should be rejected");
  Require(!part->ProcessWithStrumEvents(state, patch, input, out, aux,
                                        kSamples, duplicate, 2),
          "duplicate two-event offsets should be rejected");
  for (size_t i = 0; i < kSamples; ++i) {
    Require(out[i] == 17.0f && aux[i] == -17.0f,
            "invalid two-event request modified output buffers");
  }
}

void TestCoincidentT1T3IsOneExcitation() {
  PartFixture t1, t2, both;
  uint16_t t1_reverb[kReverbWords] = {};
  uint16_t t2_reverb[kReverbWords] = {};
  uint16_t both_reverb[kReverbWords] = {};
  Configure(t1.get(), t1_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  Configure(t2.get(), t2_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  Configure(both.get(), both_reverb, rings::RESONATOR_MODEL_MODAL, 1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  const size_t offset = 19;
  rings::StrumEvent event_t1 = {static_cast<uint16_t>(offset), 1};
  rings::StrumEvent event_t2 = {static_cast<uint16_t>(offset), 2};
  rings::StrumEvent event_both = {static_cast<uint16_t>(offset), 3};
  float input[kSamples], t1_out[kSamples], t1_aux[kSamples];
  float t2_out[kSamples], t2_aux[kSamples], both_out[kSamples], both_aux[kSamples];
  FillInput(input, kSamples, 127);

  stmlib::Random::Seed(kSeed + 2202u);
  Require(t1->ProcessWithStrumEvents(
      state, patch, input, t1_out, t1_aux, kSamples, &event_t1, 1),
      "T1 event was rejected");
  stmlib::Random::Seed(kSeed + 2202u);
  Require(t2->ProcessWithStrumEvents(
      state, patch, input, t2_out, t2_aux, kSamples, &event_t2, 1),
      "T3 event was rejected");
  stmlib::Random::Seed(kSeed + 2202u);
  Require(both->ProcessWithStrumEvents(
      state, patch, input, both_out, both_aux, kSamples, &event_both, 1),
      "coincident T1|T3 event was rejected");

  Compare(t1_out, t2_out, kSamples,
          "T1 and T3 should have the same single-source Rings response");
  Compare(t1_aux, t2_aux, kSamples,
          "T1 and T3 should have the same single-source Rings aux response");
  Compare(t1_out, both_out, kSamples,
          "coincident T1|T3 caused more than one physical main excitation");
  Compare(t1_aux, both_aux, kSamples,
          "coincident T1|T3 caused more than one physical aux excitation");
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

  // A second frequency change must occur in the same full-block pass. The
  // two-event result must remain identical to the first-event result before
  // the second boundary, then diverge after that exact sample.
  rings::Resonator one_change, two_changes;
  one_change.Init();
  two_changes.Init();
  rings::Resonator* frequency_parts[] = {&one_change, &two_changes};
  for (size_t i = 0; i < 2; ++i) {
    frequency_parts[i]->set_frequency(old_frequency);
    frequency_parts[i]->set_structure(0.37f);
    frequency_parts[i]->set_brightness(0.64f);
    frequency_parts[i]->set_position(0.82f);
    frequency_parts[i]->set_damping(0.55f);
  }
  const rings::Resonator::FrequencyEvent frequency_events[2] = {
      {new_frequency, static_cast<uint16_t>(offset - 8u), 0u},
      {0.157f, static_cast<uint16_t>(offset - 3u), 0u}
  };
  Require(one_change.ProcessWithFrequencyEvent(
      input, old_out, old_aux, kSamples,
      frequency_events[0].sample_offset, new_frequency),
      "single-change reference render rejected");
  Require(two_changes.ProcessWithFrequencyEvents(
      input, mid_out, mid_aux, kSamples, frequency_events, 2),
      "two-change resonator timeline rejected");
  bool second_change_seen = false;
  for (size_t i = 0; i < kSamples; ++i) {
    if (i < frequency_events[1].sample_offset) {
      Require(mid_out[i] == old_out[i] && mid_aux[i] == old_aux[i],
              "second frequency change altered output before its boundary");
    } else {
      second_change_seen = second_change_seen ||
          std::fabs(mid_out[i] - old_out[i]) > 1.0e-8f ||
          std::fabs(mid_aux[i] - old_aux[i]) > 1.0e-8f;
    }
  }
  Require(second_change_seen,
          "second frequency change did not alter the resonator response");

  float sentinel_out[kSamples], sentinel_aux[kSamples];

  rings::Resonator invalid_timeline;
  invalid_timeline.Init();
  invalid_timeline.set_frequency(old_frequency);
  const rings::Resonator::FrequencyEvent unordered[2] = {
      {new_frequency, 17u, 0u}, {0.157f, 16u, 0u}
  };
  for (size_t i = 0; i < kSamples; ++i) {
    sentinel_out[i] = 17.0f;
    sentinel_aux[i] = -17.0f;
  }
  Require(!invalid_timeline.ProcessWithFrequencyEvents(
      input, sentinel_out, sentinel_aux, kSamples, unordered, 2),
      "unordered resonator frequency events should be rejected");
  for (size_t i = 0; i < kSamples; ++i) {
    Require(sentinel_out[i] == 17.0f && sentinel_aux[i] == -17.0f,
            "rejected frequency timeline modified output buffers");
  }

  Require(event_at_zero.ProcessWithFrequencyEvent(
      input, zero_out, zero_aux, kSamples, 0, new_frequency),
      "offset-zero resonator frequency event rejected");
  zero_reference.Process(input, old_out, old_aux, kSamples);
  CompareNear(zero_out, old_out, kSamples,
              "offset-zero frequency event differs from configured legacy render", 1.0e-6f);
  CompareNear(zero_aux, old_aux, kSamples,
              "offset-zero frequency event aux differs from legacy render", 1.0e-6f);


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


void TestBypassWithValidEventsDoesNotAdvanceRingsState() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
  };
  const int polyphonies[] = {1, 2, 4};
  rings::StrumEvent at_zero = {0, 1};
  rings::StrumEvent delayed = {17, 2};
  rings::StrumEvent two_events[2] = {{0, 1}, {kSamples - 1, 2}};

  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
      PartFixture bypassed, control;
      uint16_t bypassed_reverb[kReverbWords] = {};
      uint16_t control_reverb[kReverbWords] = {};
      Configure(bypassed.get(), bypassed_reverb, models[m], polyphonies[p]);
      Configure(control.get(), control_reverb, models[m], polyphonies[p]);
      bypassed->set_bypass(true);

      rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
      rings::PerformanceState state = {};
      state.internal_exciter = true;
      state.note = 60.0f;
      state.chord = 4;
      float input[kSamples], bypass_out[kSamples], bypass_aux[kSamples];
      float actual_out[kSamples], actual_aux[kSamples];
      float expected_out[kSamples], expected_aux[kSamples];
      FillInput(input, kSamples, 149u + static_cast<unsigned>(m * 3 + p));

      Require(bypassed->ProcessWithStrumEvents(
          state, patch, input, bypass_out, bypass_aux, kSamples, &at_zero, 1),
          "bypass rejected a valid offset-zero event");
      Compare(input, bypass_out, kSamples,
              "bypass event did not copy input to main output exactly");
      Compare(input, bypass_aux, kSamples,
              "bypass event did not copy input to aux output exactly");

      if (models[m] == rings::RESONATOR_MODEL_MODAL) {
        Require(bypassed->ProcessWithStrumEvents(
            state, patch, input, bypass_out, bypass_aux, kSamples,
            &delayed, 1), "bypass rejected a valid delayed Modal event");
        Compare(input, bypass_out, kSamples,
                "delayed Modal bypass changed main output");
        Compare(input, bypass_aux, kSamples,
                "delayed Modal bypass changed aux output");
      }
      if (models[m] == rings::RESONATOR_MODEL_MODAL && polyphonies[p] == 1) {
        Require(bypassed->ProcessWithStrumEvents(
            state, patch, input, bypass_out, bypass_aux, kSamples,
            two_events, 2), "bypass rejected valid two-event Modal request");
        Compare(input, bypass_out, kSamples,
                "two-event Modal bypass changed main output");
        Compare(input, bypass_aux, kSamples,
                "two-event Modal bypass changed aux output");
      }

      // Leaving bypass and rendering the same event must match a fresh Part:
      // bypass must not advance NoteFilter, voice allocation, resonators or RNG.
      bypassed->set_bypass(false);
      stmlib::Random::Seed(kSeed + 2401u);
      Require(bypassed->ProcessWithStrumEvents(
          state, patch, input, actual_out, actual_aux, kSamples, &at_zero, 1),
          "event after bypass was rejected");
      stmlib::Random::Seed(kSeed + 2401u);
      Require(control->ProcessWithStrumEvents(
          state, patch, input, expected_out, expected_aux, kSamples, &at_zero, 1),
          "fresh control event was rejected");
      Compare(actual_out, expected_out, kSamples,
              "bypass event advanced subsequent main DSP state");
      Compare(actual_aux, expected_aux, kSamples,
              "bypass event advanced subsequent aux DSP state");
    }
  }
}


float MaxAbsDifference(const float* a, const float* b,
                       size_t begin, size_t end) {
  float maximum = 0.0f;
  for (size_t i = begin; i < end; ++i) {
    Require(std::isfinite(a[i]) && std::isfinite(b[i]),
            "parameter continuity comparison produced non-finite audio");
    maximum = std::max(maximum, std::fabs(a[i] - b[i]));
  }
  return maximum;
}

void TestModalPatchParameterContinuityAcrossDelayedEvent() {
  const size_t event_offset = 23;
  rings::StrumEvent event = {
      static_cast<uint16_t>(event_offset), 1};
  const rings::Patch baseline = {0.31f, 0.42f, 0.57f, 0.68f};
  const rings::Patch variants[] = {
      {0.79f, baseline.brightness, baseline.damping, baseline.position},
      {baseline.structure, 0.83f, baseline.damping, baseline.position},
      {baseline.structure, baseline.brightness, 0.91f, baseline.position},
      {baseline.structure, baseline.brightness, baseline.damping, 0.12f},
  };
  const char* names[] = {
      "structure", "brightness", "damping", "position"};
  rings::PerformanceState state = {};
  state.note = 60.0f;
  state.tonic = 0.0f;
  state.fm = 0.0f;
  state.internal_exciter = false;
  float input[kSamples], baseline_out[kSamples], baseline_aux[kSamples];
  float variant_out[kSamples], variant_aux[kSamples];
  FillInput(input, kSamples, 211u);

  for (size_t parameter = 0; parameter < 4; ++parameter) {
    PartFixture baseline_part, variant_part;
    uint16_t baseline_reverb[kReverbWords] = {};
    uint16_t variant_reverb[kReverbWords] = {};
    Configure(baseline_part.get(), baseline_reverb,
              rings::RESONATOR_MODEL_MODAL, 1);
    Configure(variant_part.get(), variant_reverb,
              rings::RESONATOR_MODEL_MODAL, 1);
    stmlib::Random::Seed(kSeed + 2501u);
    Require(baseline_part->ProcessWithStrumEvents(
        state, baseline, input, baseline_out, baseline_aux, kSamples,
        &event, 1), "baseline parameter event was rejected");
    stmlib::Random::Seed(kSeed + 2501u);
    Require(variant_part->ProcessWithStrumEvents(
        state, variants[parameter], input, variant_out, variant_aux, kSamples,
        &event, 1), "variant parameter event was rejected");

    const float before_main = MaxAbsDifference(
        baseline_out, variant_out, 0, event_offset);
    const float after_main = MaxAbsDifference(
        baseline_out, variant_out, event_offset, kSamples);
    const float before_aux = MaxAbsDifference(
        baseline_aux, variant_aux, 0, event_offset);
    const float after_aux = MaxAbsDifference(
        baseline_aux, variant_aux, event_offset, kSamples);
    if (before_main < 1.0e-7f || after_main < 1.0e-7f ||
        before_aux < 1.0e-7f || after_aux < 1.0e-7f) {
      std::fprintf(stderr,
          "FAIL: Modal %s parameter did not remain effective across event "
          "(main %.9g/%.9g, aux %.9g/%.9g)\\n",
          names[parameter], before_main, after_main,
          before_aux, after_aux);
      std::exit(1);
    }
  }
}

void TestActualStrummerPartBlockOrchestration() {
  PartFixture part;
  uint16_t reverb[kReverbWords] = {};
  Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, 1);
  rings::Strummer strummer;
  strummer.Init(0.02f, rings::kSampleRate);
  rings::PerformanceState state = {};
  state.internal_strum = true;
  state.internal_note = false;
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  state.strum = false;
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};

  // Convert one exact 125-frame FM-1 block into 136 Rings-rate samples.
  float fm_input[125] = {};
  for (uint32_t i = 0u; i < 125u; ++i) {
    fm_input[i] = 0.12f * std::sin(
        2.0f * 3.14159265358979323846f * 997.0f * i / 44117.6470588f);
  }
  float fm_right[125] = {};
  float converted_input[RIC_RATE_MAX_OUTPUT_BLOCK] = {};
  float converted_right[RIC_RATE_MAX_OUTPUT_BLOCK] = {};
  ric_rate_converter_t up;
  ric_rate_converter_init(&up, 0u);
  const int32_t rings_frames = ric_rate_convert_block(
      &up, fm_input, fm_right, 125u, converted_input, converted_right,
      RIC_RATE_MAX_OUTPUT_BLOCK);
  Require(rings_frames == 136,
          "FM-1 to Rings converter did not produce the exact 136-frame block");
  CheckFinite(converted_input, 136u,
              "FM-1 to Rings conversion produced non-finite input");

  // One Strummer invocation for the entire converted block.
  strummer.Process(converted_input, static_cast<size_t>(rings_frames), &state);
  Require(state.strum, "actual Strummer did not report the external note edge");

  ric_rings_event_scheduler_t events;
  ric_rings_block_scheduler_t block = {};
  ric_rings_event_scheduler_init(&events, 0u);
  Require(ric_rings_event_schedule(&events, 7u, MARBLES_TRIGGER_MASK_T1),
          "actual Part orchestration rejected T1 event");
  Require(ric_rings_event_schedule(&events, 31u, MARBLES_TRIGGER_MASK_T3),
          "actual Part orchestration rejected T3 event");
  Require(ric_rings_block_begin(&block, &events, (uint32_t)rings_frames,
                                state.strum ? 1u : 0u),
          "actual Part orchestration rejected converted block");
  state.strum = false;

  float rings_left[RIC_RATE_MAX_OUTPUT_BLOCK] = {};
  float rings_right[RIC_RATE_MAX_OUTPUT_BLOCK] = {};
  uint32_t offset = 0u, chunk_count = 0u, chunk_frames;
  uint32_t strum_offsets[4] = {};
  uint8_t strum_sources[4] = {};
  uint8_t do_strum, sources;
  while (ric_rings_block_next(&block, &chunk_frames, &do_strum, &sources) == 1) {
    Require(chunk_frames > 0u && chunk_frames <= rings::kMaxBlockSize,
            "planner exceeded the actual Rings Part block limit");
    if (do_strum) {
      Require(chunk_count < 4u, "unexpected extra Strummer/Marbles trigger");
      strum_offsets[chunk_count] = offset;
      strum_sources[chunk_count] = sources;
    }
    state.strum = do_strum != 0u;
    stmlib::Random::Seed(kSeed + 5000u + chunk_count);
    part->Process(state, patch, converted_input + offset,
                  rings_left + offset, rings_right + offset, chunk_frames);
    state.strum = false;
    Require(ric_rings_block_commit(&block, chunk_frames),
            "actual Part chunk failed scheduler commit");
    offset += chunk_frames;
    ++chunk_count;
  }
  Require(offset == 136u, "actual Part orchestration did not render all Rings samples");
  Require(chunk_count == 7u, "unexpected actual Part chunk count");
  Require(strum_offsets[0] == 0u && strum_sources[0] == 0u,
          "external Strummer edge was not applied at block start");
  Require(strum_offsets[1] == 7u &&
              strum_sources[1] == MARBLES_TRIGGER_MASK_T1,
          "T1 was not applied at its exact converted sample");
  Require(strum_offsets[2] == 31u &&
              strum_sources[2] == MARBLES_TRIGGER_MASK_T3,
          "T3 was not applied at its exact converted sample");
  Require(events.count == 0u && events.cursor == 136u,
          "actual Part orchestration left an event or wrong frame cursor");
  CheckFinite(rings_left, 136u, "Rings main output contains non-finite samples");
  CheckFinite(rings_right, 136u, "Rings aux output contains non-finite samples");

  // Convert the stereo Rings result back to the exact 125-frame FM-1 block.
  ric_rate_converter_t down;
  ric_rate_converter_init(&down, 1u);
  float fm_out_left[125] = {}, fm_out_right[125] = {};
  const int32_t first_frames = ric_rate_convert_block(
      &down, rings_left, rings_right, 128u,
      fm_out_left, fm_out_right, 125u);
  Require(first_frames >= 0 && first_frames <= 125,
          "Rings to FM-1 first output chunk exceeded capacity");
  const int32_t second_frames = ric_rate_convert_block(
      &down, rings_left + 128u, rings_right + 128u, 8u,
      fm_out_left + first_frames, fm_out_right + first_frames,
      125u - (uint32_t)first_frames);
  Require(second_frames >= 0 && first_frames + second_frames == 125,
          "Rings to FM-1 converter did not return exactly 125 frames");
  CheckFinite(fm_out_left, 125u, "FM-1 main output contains non-finite samples");
  CheckFinite(fm_out_right, 125u, "FM-1 aux output contains non-finite samples");

  // A second Strummer call at the same note must respect its inhibit timer.
  strummer.Process(converted_input, 24u, &state);
  Require(!state.strum, "Strummer repeated a held note during its inhibit interval");
}


void TestContinuousMultiBlockStreaming() {
  PartFixture part;
  uint16_t reverb[kReverbWords] = {};
  Configure(part.get(), reverb, rings::RESONATOR_MODEL_MODAL, 1);
  rings::Strummer strummer;
  strummer.Init(0.02f, rings::kSampleRate);
  rings::PerformanceState state = {};
  state.internal_strum = true;
  state.internal_note = false;
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  state.strum = false;
  const rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};

  ric_rate_converter_t up, down;
  ric_rate_converter_init(&up, 0u);
  ric_rate_converter_init(&down, 1u);
  ric_rings_event_scheduler_t events;
  ric_rings_event_scheduler_init(&events, 0u);
  ric_rings_block_scheduler_t block = {};
  const uint64_t event_frames[] = {7u, 167u, 277u, 543u};
  const uint8_t event_masks[] = {
      MARBLES_TRIGGER_MASK_T1, MARBLES_TRIGGER_MASK_T3,
      MARBLES_TRIGGER_MASK_T1, MARBLES_TRIGGER_MASK_T3};
  uint64_t observed_event_frames[4] = {};
  uint8_t observed_event_masks[4] = {};
  uint32_t observed_events = 0u;
  uint32_t total_fm_output = 0u;
  uint32_t strummer_calls = 0u;
  float fm_input[125], fm_silence[125] = {};
  float rings_input[RIC_RATE_MAX_OUTPUT_BLOCK];
  float rings_unused[RIC_RATE_MAX_OUTPUT_BLOCK];
  float rings_left[RIC_RATE_MAX_OUTPUT_BLOCK];
  float rings_right[RIC_RATE_MAX_OUTPUT_BLOCK];
  float fm_output_left[125], fm_output_right[125];

  stmlib::Random::Seed(kSeed + 9000u);
  for (uint32_t audio_block = 0u; audio_block < 4u; ++audio_block) {
    for (uint32_t i = 0u; i < 125u; ++i) {
      const uint32_t absolute = audio_block * 125u + i;
      fm_input[i] = 0.12f * std::sin(
          2.0f * 3.14159265358979323846f * 997.0f *
          absolute / 44117.6470588f);
    }
    const int32_t converted = ric_rate_convert_block(
        &up, fm_input, fm_silence, 125u, rings_input, rings_unused,
        RIC_RATE_MAX_OUTPUT_BLOCK);
    Require(converted == 136,
            "continuous FM-1 to Rings conversion lost block phase or frame count");
    CheckFinite(rings_input, 136u,
                "continuous rate conversion produced non-finite input");

    const uint64_t block_start = static_cast<uint64_t>(audio_block) * 136u;
    for (uint32_t i = 0u; i < 4u; ++i) {
      if (event_frames[i] >= block_start && event_frames[i] < block_start + 136u) {
        Require(ric_rings_event_schedule(&events, event_frames[i], event_masks[i]),
                "continuous scheduler rejected an absolute-frame Marbles event");
      }
    }

    state.strum = false;
    strummer.Process(rings_input, static_cast<size_t>(converted), &state);
    ++strummer_calls;
    const uint8_t external_strum = state.strum ? 1u : 0u;
    Require(ric_rings_block_begin(&block, &events, 136u, external_strum),
            "continuous block planner rejected converted audio block");
    state.strum = false;

    uint32_t offset = 0u, chunk_frames = 0u;
    uint8_t do_strum = 0u, sources = 0u;
    int32_t plan;
    while ((plan = ric_rings_block_next(
                &block, &chunk_frames, &do_strum, &sources)) == 1) {
      Require(chunk_frames > 0u && chunk_frames <= rings::kMaxBlockSize,
              "continuous planner exceeded Rings Part block size");
      if (sources) {
        Require(observed_events < 4u,
                "continuous scheduler produced an unexpected extra event");
        observed_event_frames[observed_events] = events.cursor;
        observed_event_masks[observed_events] = sources;
        ++observed_events;
      }
      state.strum = do_strum != 0u;
      part->Process(state, patch, rings_input + offset,
                    rings_left + offset, rings_right + offset, chunk_frames);
      state.strum = false;
      Require(ric_rings_block_commit(&block, chunk_frames),
              "continuous Part chunk failed transactional scheduler commit");
      offset += chunk_frames;
    }
    Require(plan == 0 && offset == 136u,
            "continuous planner did not finish exactly one converted block");
    Require(events.cursor == block_start + 136u,
            "absolute event cursor did not continue across audio blocks");

    const int32_t first = ric_rate_convert_block(
        &down, rings_left, rings_right, 128u, fm_output_left,
        fm_output_right, 125u);
    Require(first == 118,
            "continuous Rings-to-FM conversion first partition had wrong count");
    const int32_t second = ric_rate_convert_block(
        &down, rings_left + 128u, rings_right + 128u, 8u,
        fm_output_left + first, fm_output_right + first, 125u - (uint32_t)first);
    Require(second == 7,
            "continuous Rings-to-FM conversion second partition had wrong count");
    total_fm_output += static_cast<uint32_t>(first + second);
    CheckFinite(fm_output_left, 125u,
                "continuous FM-1 main output contains non-finite samples");
    CheckFinite(fm_output_right, 125u,
                "continuous FM-1 aux output contains non-finite samples");
  }

  Require(strummer_calls == 4u,
          "Strummer was not called exactly once for each complete converted block");
  Require(observed_events == 4u,
          "not all cross-block Marbles events reached Rings Part");
  for (uint32_t i = 0u; i < 4u; ++i) {
    Require(observed_event_frames[i] == event_frames[i] &&
                observed_event_masks[i] == event_masks[i],
            "Marbles event moved or changed source across a block boundary");
  }
  Require(events.count == 0u && events.cursor == 544u,
          "continuous scheduler did not drain at the final absolute frame");
  Require(total_fm_output == 500u,
          "continuous audio round trip did not return the exact FM-1 frame count");
  Require(up.input_frames == 500u && up.output_frames == 544u,
          "up-converter stream counters lost continuity");
  Require(down.input_frames == 544u && down.output_frames == 500u,
          "down-converter stream counters lost continuity");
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


void MeasureRingsOutputLevels() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
  };
  const char* names[] = {"MODAL", "SYMP", "STRING", "FM", "Q-SYMP"};
  const int polyphonies[] = {1, 2, 4};
  const unsigned warmup_blocks = 32u;
  const unsigned measure_blocks = 128u;
  const double sample_rate = static_cast<double>(rings::kSampleRate);
  std::puts("RINGS_OUT_AUX_LEVELS_V1");
  std::puts("model,voices,out_peak,out_rms,aux_peak,aux_rms,combined_peak");
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
      PartFixture part;
      uint16_t reverb[kReverbWords] = {};
      Configure(part.get(), reverb, models[m], polyphonies[p]);
      rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
      rings::PerformanceState state = {};
      state.internal_exciter = true;
      state.note = 60.0f;
      state.chord = 4;
      float input[kSamples], out[kSamples], aux[kSamples];
      double out_energy = 0.0, aux_energy = 0.0;
      double out_peak = 0.0, aux_peak = 0.0, combined_peak = 0.0;
      uint64_t measured = 0u;
      for (unsigned block = 0; block < warmup_blocks + measure_blocks; ++block) {
        for (size_t i = 0; i < kSamples; ++i) {
          const double phase = 2.0 * 3.14159265358979323846 *
              997.0 * static_cast<double>(block * kSamples + i) / sample_rate;
          input[i] = static_cast<float>(0.08 * std::sin(phase));
        }
        state.strum = (block == 0u || block == 16u || block == 32u ||
                       block == 64u || block == 96u);
        state.note = 48.0f + static_cast<float>((block / 16u) % 25u);
        stmlib::Random::Seed(kSeed + 0x5100u +
            static_cast<uint32_t>(m * 1000u + p * 200u + block));
        part->Process(state, patch, input, out, aux, kSamples);
        if (block < warmup_blocks) continue;
        for (size_t i = 0; i < kSamples; ++i) {
          Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
                  "level measurement encountered non-finite Rings output");
          const double a = std::fabs(static_cast<double>(out[i]));
          const double b = std::fabs(static_cast<double>(aux[i]));
          const double c = std::fabs(static_cast<double>(out[i]) +
                                     static_cast<double>(aux[i]));
          out_peak = std::max(out_peak, a);
          aux_peak = std::max(aux_peak, b);
          combined_peak = std::max(combined_peak, c);
          out_energy += static_cast<double>(out[i]) * out[i];
          aux_energy += static_cast<double>(aux[i]) * aux[i];
          ++measured;
        }
      }
      Require(measured != 0u, "level measurement captured no samples");
      const double out_rms = std::sqrt(out_energy / measured);
      const double aux_rms = std::sqrt(aux_energy / measured);
      Require(out_peak > 0.0 || aux_peak > 0.0,
              "level measurement produced silence for a model/polyphony case");
      std::printf("%s,%d,%.9g,%.9g,%.9g,%.9g,%.9g\n",
          names[m], polyphonies[p], out_peak, out_rms, aux_peak,
          aux_rms, combined_peak);
    }
  }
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
  TestSingleVoiceSampleOffsetCursorModels();
  TestModalOffsetPitchAndFilterTiming();
  TestModalOffsetImpulsePlacement();
  // The historical delayed-event overlay has a separate impulse ownership path;
  // keep its baseline isolation diagnostic out of this reproduction run.
  TestModalTimelineInputOwnership();
  TestModalPolyphonicOffsetTiming();
  TestPolyphonicModalLastSampleEventTiming();
  TestPolyphonicModalDelayedVoiceRotation();
  TestRejectedOffsetsDoNotProcess();
  TestDistinctEventsAreRejectedWithoutMutation();
  TestUnsupportedModelPolyphonyRejectionMatrix();
  TestTwoDistinctModalEventsAtExactOffsets();
  TestTwoDistinctModalEventsAtBlockBoundaries();
  TestAdjacentBlockBoundaryModalEvents();
  TestLongAlternatingModalEventSequence();
  TestInvalidTwoEventOffsetsAreRejected();
  TestCoincidentT1T3IsOneExcitation();
  TestActualStrummerPartBlockOrchestration();
  TestContinuousMultiBlockStreaming();
  TestLegacyBypass();
  MeasureRingsOutputLevels();
  TestBypassWithValidEventsDoesNotAdvanceRingsState();
  TestModalPatchParameterContinuityAcrossDelayedEvent();
  std::puts("Pinned Rings C++ equivalence harness: PASS");
  return 0;
}

// Host-only regression: delayed single-voice Modal pitch and filter transition.
