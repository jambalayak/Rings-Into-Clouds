// SPDX-License-Identifier: GPL-3.0-only
// Measure final post-limiter stereo OUT/AUX peaks from the production owner renderer.
#include <cmath>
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
              uint8_t polyphony) {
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

  LaneCommandSchedule schedule = {};
  Require(ric::rings_event::BuildLaneCommandSchedule(
              polyphony, commands, polyphony, &schedule),
          "valid peak-measurement owner schedule rejected");

  rings::PerformanceState performance = {};
  performance.internal_exciter = true;
  performance.tonic = 48.0f;
  performance.chord = 4;
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[kSamples], out[kSamples] = {}, aux[kSamples] = {};
  for (size_t i = 0; i < kSamples; ++i)
    input[i] = 0.035f * std::sin(static_cast<float>(i) * 0.137f);

  Require(part->ProcessWithVoiceCommands(
              performance, patch, input, out, aux, kSamples, schedule),
          "owner renderer rejected valid peak-measurement block");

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
  Require(actual_out > 1.0e-9f || actual_aux > 1.0e-9f,
          "test stimulus produced no measurable Rings stereo output");

  std::printf("PEAK %s poly=%u OUT=%.9g AUX=%.9g\n",
              model_name, static_cast<unsigned>(polyphony),
              static_cast<double>(actual_out), static_cast<double>(actual_aux));
}
}  // namespace

int main() {
  const uint8_t polyphonies[] = {1u, 2u, 4u};
  for (uint8_t polyphony : polyphonies) {
    TestPeak(rings::RESONATOR_MODEL_MODAL, "Modal", polyphony);
    TestPeak(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice", polyphony);
    TestPeak(rings::RESONATOR_MODEL_STRING, "Inharmonic String", polyphony);
    TestPeak(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
             "Sympathetic String", polyphony);
    TestPeak(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
             "Quantized Sympathetic Strings", polyphony);
  }
  return 0;
}
