// SPDX-License-Identifier: GPL-3.0-only
// Measure final post-limiter stereo OUT/AUX peaks from the production owner renderer.
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "rings_lane_command_dispatch.h"
#include "rings_lane_command_cursor.h"

namespace {
const size_t kSamples = rings::kMaxBlockSize;
using ric::rings_event::LaneCommandSchedule;
using ric::rings_event::VoiceCommand;

void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

class Fixture {
 public:
  Fixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
    part_->Init();
  }
  ~Fixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};

void TestPeak(rings::ResonatorModel model, const char* model_name,
              uint8_t polyphony, const rings::Patch& patch,
              const char* patch_name) {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_polyphony(polyphony);
  part->set_model(model);

  VoiceCommand commands[4] = {};
  for (uint8_t voice = 0; voice < polyphony; ++voice) {
    commands[voice].sample_offset = static_cast<uint16_t>(voice * 2u);
    commands[voice].owner_id = static_cast<uint16_t>(100u + voice);
    commands[voice].kind = ric::rings_event::kVoiceCommandNoteOn;
    commands[voice].source = RIC_RINGS_NOTE_SOURCE_MIDI;
    commands[voice].voice = voice;
    commands[voice].note = static_cast<uint8_t>(12u + voice * 7u);
    commands[voice].velocity = 110u;
    commands[voice].batch_index = 0u;
    commands[voice].batch_count = 1u;
    commands[voice].batch_kind = ric::rings_event::kVoiceBatchNoteGroup;
  }

  LaneCommandSchedule note_schedule = {};
  LaneCommandSchedule empty_schedule = {};
  Require(ric::rings_event::BuildLaneCommandSchedule(
              polyphony, commands, polyphony, &note_schedule),
          "valid peak-measurement owner schedule rejected");
  Require(ric::rings_event::BuildLaneCommandSchedule(
              polyphony, nullptr, 0u, &empty_schedule),
          "empty peak-measurement owner schedule rejected");

  rings::PerformanceState performance = {};
  performance.internal_exciter = true;
  performance.tonic = 48.0f;
  performance.chord = 4;
  float input[kSamples], out[kSamples], aux[kSamples];
  for (size_t i = 0; i < kSamples; ++i)
    input[i] = 0.035f * std::sin(static_cast<float>(i) * 0.137f);

  using Clock = std::chrono::steady_clock;
  uint64_t held_ns = 0, held_peak_ns = 0;
  float max_out = 0.0f, max_aux = 0.0f;
  // Keep all owners held and render 64 consecutive blocks so resonators reach
  // their sustained response; capture final output only after the Part limiter.
  for (size_t block = 0; block < 64u; ++block) {
    std::memset(out, 0, sizeof(out));
    std::memset(aux, 0, sizeof(aux));
    const LaneCommandSchedule& schedule =
        block == 0u ? note_schedule : empty_schedule;
    const auto begin = Clock::now();
    const bool ok = part->ProcessWithVoiceCommands(
                performance, patch, input, out, aux, kSamples, schedule);
    const auto end = Clock::now();
    Require(ok, "owner renderer rejected valid peak-measurement block");
    const uint64_t ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
    for (uint8_t v = 0; v < polyphony; ++v) {
      Require(!part->VoiceTailDrained(v), "held owner cannot drain");
      Require(part->VoiceTailDrained(v) == part->HostVoiceTailDrainedReference(v),
              "held tail decision differs from complete energy query");
    }
    // Exclude attack block from held-state timing, keep all existing peak checks.
    if (block) {
      held_ns += ns;
      if (ns > held_peak_ns) held_peak_ns = ns;
    }

    float actual_out = 0.0f, actual_aux = 0.0f;
    for (size_t i = 0; i < kSamples; ++i) {
      Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
              "owner renderer returned non-finite stereo sample");
      const float a = out[i] < 0.0f ? -out[i] : out[i];
      const float b = aux[i] < 0.0f ? -aux[i] : aux[i];
      if (a > actual_out) actual_out = a;
      if (b > actual_aux) actual_aux = b;
    }

    Require(std::fabs(part->HostOutputPeakOut() - actual_out) < 1.0e-7f,
            "OUT diagnostic is not the final post-limiter channel peak");
    Require(std::fabs(part->HostOutputPeakAux() - actual_aux) < 1.0e-7f,
            "AUX diagnostic is not the final post-limiter channel peak");
    if (actual_out > max_out) max_out = actual_out;
    if (actual_aux > max_aux) max_aux = actual_aux;
  }

  Require(max_out > 1.0e-9f || max_aux > 1.0e-9f,
          "test stimulus produced no measurable Rings stereo output");
  std::printf("PEAK %s poly=%u patch=%s OUT=%.9g AUX=%.9g\n",
              model_name, static_cast<unsigned>(polyphony), patch_name,
              static_cast<double>(max_out), static_cast<double>(max_aux));

  // Use exactly the same owner identities and patch; release with zero input.
  // This measures the first 64 release blocks, not the end of every tail.
  LaneCommandSchedule release_schedule = {};
  for (uint8_t voice = 0; voice < polyphony; ++voice) {
    commands[voice].kind = ric::rings_event::kVoiceCommandNoteOff;
    commands[voice].velocity = 0;
  }
  Require(ric::rings_event::BuildLaneCommandSchedule(
              polyphony, commands, polyphony, &release_schedule),
          "valid release measurement schedule rejected");
  std::memset(input, 0, sizeof(input));
  uint64_t release_ns = 0, release_peak_ns = 0;
  uint64_t fast_ns = 0, ref_ns = 0;
  uint32_t queries = 0, drained = 0;
  Require(!part->VoiceTailDrained(-1) && !part->VoiceTailDrained(polyphony),
          "invalid lane drained");
  for (size_t block = 0; block < 64u; ++block) {
    const auto begin = Clock::now();
    const bool ok = part->ProcessWithVoiceCommands(performance, patch,
        input, out, aux, kSamples, block ? empty_schedule : release_schedule);
    const auto end = Clock::now();
    Require(ok, "release measurement rejected");
    const uint64_t ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin).count();
    if (block) {
      release_ns += ns;
      if (ns > release_peak_ns) release_peak_ns = ns;
    }
    for (size_t i = 0; i < kSamples; ++i)
      Require(std::isfinite(out[i]) && std::isfinite(aux[i]), "non-finite release sample");
    for (uint8_t v = 0; v < polyphony; ++v) {
      const auto a = Clock::now();
      const bool fast = part->VoiceTailDrained(v);
      const auto b = Clock::now();
      const bool ref = part->HostVoiceTailDrainedReference(v);
      const auto c = Clock::now();
      Require(fast == ref, "release tail decision differs from complete energy query");
      fast_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count();
      ref_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(c - b).count();
      ++queries;
      drained += fast;
    }
  }
  std::printf("HOST PART PERF model=%s poly=%u patch=%s frames=%zu held_mean_ns=%llu held_peak_ns=%llu release_mean_ns=%llu release_peak_ns=%llu\n",
      model_name, static_cast<unsigned>(polyphony), patch_name, kSamples,
      static_cast<unsigned long long>(held_ns / 63u), static_cast<unsigned long long>(held_peak_ns),
      static_cast<unsigned long long>(release_ns / 63u), static_cast<unsigned long long>(release_peak_ns));
  std::printf("HOST TAIL PERF model=%s poly=%u patch=%s queries=%u drained=%u fast_mean_ns=%llu ref_mean_ns=%llu\n",
      model_name, static_cast<unsigned>(polyphony), patch_name, queries, drained,
      static_cast<unsigned long long>(fast_ns / queries), static_cast<unsigned long long>(ref_ns / queries));
  // Long release, including extremely quiet states, compare the same oracle.
  for (size_t b = 0; b < 512u; ++b) {
    Require(part->ProcessWithVoiceCommands(performance, patch, input, out, aux,
        kSamples, empty_schedule), "long release failed");
    for (uint8_t v = 0; v < polyphony; ++v)
      Require(part->VoiceTailDrained(v) == part->HostVoiceTailDrainedReference(v),
              "long-tail decision differs from reference");
  }
}
}  // namespace

int main() {
  const uint8_t polyphonies[] = {1u, 2u, 4u};
  const rings::Patch patches[] = {
    {0.43f, 0.61f, 0.72f, 0.28f},
    {0.95f, 1.0f, 0.05f, 0.85f}
  };
  const char* patch_names[] = {"moderate", "bright-low-damping"};
  for (uint8_t polyphony : polyphonies) {
    for (size_t patch = 0; patch < 2u; ++patch) {
      TestPeak(rings::RESONATOR_MODEL_MODAL, "Modal", polyphony,
               patches[patch], patch_names[patch]);
      TestPeak(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice", polyphony,
               patches[patch], patch_names[patch]);
      TestPeak(rings::RESONATOR_MODEL_STRING, "Inharmonic String", polyphony,
               patches[patch], patch_names[patch]);
      TestPeak(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
               "Sympathetic String", polyphony, patches[patch],
               patch_names[patch]);
      TestPeak(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
               "Quantized Sympathetic Strings", polyphony, patches[patch],
               patch_names[patch]);
    }
  }
  return 0;
}
