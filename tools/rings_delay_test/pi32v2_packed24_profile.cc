// SPDX-License-Identifier: GPL-3.0-only
// Compile-only target probe: force packed-24 read/write paths into assembly.
#include "pi32v2_packed24_delay_line.h"
namespace {
RicPackedFloat24DelayLine<4096> line;
}
extern "C" __attribute__((noinline, used))
void ric_packed24_write_probe(float value) { line.Write(value); }
extern "C" __attribute__((noinline, used))
float ric_packed24_hermite_probe(float delay) { return line.ReadHermite(delay); }
extern "C" __attribute__((noinline, used))
float ric_packed24_allpass_probe(float input, size_t delay, float coefficient) {
  return line.Allpass(input, delay, coefficient);
}
extern "C" __attribute__((noinline, used))
size_t ric_packed24_line_size_probe() { return sizeof(line); }
