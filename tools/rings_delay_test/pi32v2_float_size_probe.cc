// SPDX-License-Identifier: GPL-3.0-only
// Compile-time sizeof symbols for the five-model upstream float Rings overlay.
#include "rings/dsp/part.h"
#include "rings/dsp/string.h"
#include "rings/dsp/strummer.h"
static_assert(rings::RESONATOR_MODEL_LAST == 5,
              "RINGS INTO CLOUDS exposes exactly five Rings models");
extern "C" {
__attribute__((used)) unsigned char ric_float_rings_part_size[sizeof(rings::Part)];
__attribute__((used)) unsigned char ric_float_rings_string_size[sizeof(rings::String)];
__attribute__((used)) unsigned char ric_float_rings_strummer_size[sizeof(rings::Strummer)];
}
