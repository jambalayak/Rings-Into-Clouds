// SPDX-License-Identifier: GPL-3.0-only
// PI32v2 baseline profile using the original upstream float delay line.
#include "stmlib/dsp/delay_line.h"
namespace {
stmlib::DelayLine<float, 4096> line;
}
extern "C" __attribute__((noinline, used))
void ric_float_write_probe(float value) { line.Write(value); }
extern "C" __attribute__((noinline, used))
float ric_float_hermite_probe(float delay) { return line.ReadHermite(delay); }
extern "C" __attribute__((noinline, used))
float ric_float_allpass_probe(float input, size_t delay, float coefficient) {
  return line.Allpass(input, delay, coefficient);
}
extern "C" __attribute__((noinline, used))
size_t ric_float_line_size_probe() { return sizeof(line); }
