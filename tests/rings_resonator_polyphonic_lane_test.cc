// SPDX-License-Identifier: GPL-3.0-only
// Four independent Modal Resonator lane primitives; not a Part integration test.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "rings/dsp/resonator.h"

namespace {
const size_t kBlock = rings::kMaxBlockSize;
const size_t kVoices = 4u;

void Require(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\\n", message);
    std::exit(1);
  }
}

void Init(rings::Resonator* resonator, float midi_note) {
  resonator->Init();
  resonator->set_frequency(
      std::pow(2.0f, (midi_note - 69.0f) / 12.0f) * 440.0f /
      rings::kSampleRate);
  resonator->set_structure(0.37f);
  resonator->set_brightness(0.68f);
  resonator->set_damping(0.31f);
  resonator->set_position(0.73f);
}

float Energy(const float* out, const float* aux, size_t begin, size_t end) {
  float energy = 0.0f;
  for (size_t i = begin; i < end; ++i)
    energy += std::fabs(out[i]) + std::fabs(aux[i]);
  return energy;
}

void CheckIndependentLaneEvents() {
  rings::Resonator voices[kVoices];
  rings::Resonator control[kVoices];
  float input[kVoices][kBlock] = {};
  float out[kVoices][kBlock] = {};
  float aux[kVoices][kBlock] = {};
  float control_out[kVoices][kBlock] = {};
  float control_aux[kVoices][kBlock] = {};
  const float notes[kVoices] = {48.0f, 55.0f, 64.0f, 72.0f};
  const size_t offsets[kVoices] = {0u, 1u, 17u, kBlock - 1u};

  for (size_t voice = 0; voice < kVoices; ++voice) {
    Init(&voices[voice], notes[voice]);
    Init(&control[voice], notes[voice]);
    input[voice][offsets[voice]] = 0.8f;
    const rings::Resonator::FrequencyEvent event = {
        std::pow(2.0f, (notes[voice] + 7.0f - 69.0f) / 12.0f) *
            440.0f / rings::kSampleRate,
        static_cast<uint16_t>(offsets[voice]), 0u};
    Require(voices[voice].ProcessWithFrequencyEvents(
                input[voice], out[voice], aux[voice], kBlock, &event, 1u),
            "valid independent lane frequency event rejected");
    control[voice].Process(input[voice], control_out[voice],
                           control_aux[voice], kBlock);
    for (size_t sample = 0; sample < kBlock; ++sample) {
      Require(std::isfinite(out[voice][sample]) &&
              std::isfinite(aux[voice][sample]),
              "independent lane produced non-finite output");
      if (sample < offsets[voice]) {
        Require(out[voice][sample] == control_out[voice][sample] &&
                aux[voice][sample] == control_aux[voice][sample],
                "lane pitch event changed output before its own offset");
      }
    }
    if (offsets[voice] + 1u < kBlock) {
      Require(Energy(out[voice], aux[voice], offsets[voice], kBlock) > 0.0f,
              "lane excitation produced no resonator response");
    }
  }

  // The event lane must retain its new pitch across the block boundary;
  // a no-event control rendered from the same excitation retains its old pitch.
  float zero[kBlock] = {};
  float reference_out[kBlock] = {}, reference_aux[kBlock] = {};
  float voice_out[kBlock] = {}, voice_aux[kBlock] = {};
  voices[0].Process(zero, voice_out, voice_aux, kBlock);
  control[0].Process(zero, reference_out, reference_aux, kBlock);
  bool changed = false;
  for (size_t sample = 0; sample < kBlock; ++sample) {
    changed = changed || voice_out[sample] != reference_out[sample] ||
              voice_aux[sample] != reference_aux[sample];
  }
  Require(changed, "lane frequency event did not persist into the next block");

  // A released note stops receiving excitation, but its resonator tail runs.
  float tail_out[kBlock] = {}, tail_aux[kBlock] = {};
  voices[1].Process(zero, tail_out, tail_aux, kBlock);
  Require(Energy(tail_out, tail_aux, 0u, kBlock) > 0.0f,
          "zero-input released lane did not preserve its resonator tail");
}
}  // namespace

int main() {
  CheckIndependentLaneEvents();
  std::puts("Four independent Modal Resonator lane primitive tests: PASS");
  return 0;
}
