// SPDX-License-Identifier: GPL-3.0-only
// Compiled with distinct Rings namespaces for float and compact delay variants.
#include <stddef.h>
#include <stdint.h>
#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "stmlib/utils/random.h"

#ifndef RIC_VARIANT
#error RIC_VARIANT must identify this build's exported C API
#endif
#define RIC_JOIN_INNER(a, b) a##b
#define RIC_JOIN(a, b) RIC_JOIN_INNER(a, b)
#define RIC_API(name) RIC_JOIN(RIC_VARIANT, name)

#if defined(RIC_COMPACT)
namespace rings {
uint64_t qn_saturation_count = 0;
float qn_max_abs = 0.0f;
}
#elif defined(RIC_HALF)
namespace rings {
uint64_t half_saturation_count = 0;
float half_max_abs = 0.0f;
}
#elif defined(RIC_PACKED24)
namespace rings {
uint64_t packed24_nonfinite_count = 0;
float packed24_max_abs = 0.0f;
}
#endif

namespace {
rings::Part part;
rings::Patch patch;
rings::PerformanceState state;
}

extern "C" void RIC_API(_init)(int model, int polyphony,
                                float structure, float brightness,
                                float damping, float position,
                                float note, int external_exciter) {
  part.Init();
  part.set_model(static_cast<rings::ResonatorModel>(model));
  part.set_polyphony(polyphony);
  patch.structure = structure;
  patch.brightness = brightness;
  patch.damping = damping;
  patch.position = position;
  state = rings::PerformanceState();
  state.internal_exciter = external_exciter == 0;
  state.internal_strum = true;
  state.internal_note = true;
  state.tonic = 0.0f;
  state.note = note;
  state.fm = 0.0f;
  state.chord = 0;
}

extern "C" void RIC_API(_process)(const float* input, float* out, float* aux,
                                   size_t size, int strum, uint32_t seed) {
  state.strum = strum != 0;
  stmlib::Random::Seed(seed);
  part.Process(state, patch, input, out, aux, size);
}

extern "C" size_t RIC_API(_part_size)() { return sizeof(rings::Part); }

#if defined(RIC_COMPACT)
extern "C" void RIC_API(_reset_stats)() {
  rings::qn_saturation_count = 0;
  rings::qn_max_abs = 0.0f;
}
extern "C" uint64_t RIC_API(_saturations)() {
  return rings::qn_saturation_count;
}
extern "C" float RIC_API(_max_abs_delay)() { return rings::qn_max_abs; }
#elif defined(RIC_HALF)
extern "C" void RIC_API(_reset_stats)() {
  rings::half_saturation_count = 0;
  rings::half_max_abs = 0.0f;
}
extern "C" uint64_t RIC_API(_saturations)() {
  return rings::half_saturation_count;
}
extern "C" float RIC_API(_max_abs_delay)() { return rings::half_max_abs; }
#elif defined(RIC_PACKED24)
extern "C" void RIC_API(_reset_stats)() {
  rings::packed24_nonfinite_count = 0;
  rings::packed24_max_abs = 0.0f;
}
extern "C" uint64_t RIC_API(_saturations)() {
  return rings::packed24_nonfinite_count;
}
extern "C" float RIC_API(_max_abs_delay)() { return rings::packed24_max_abs; }
#endif
