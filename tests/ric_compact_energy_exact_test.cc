// SPDX-License-Identifier: GPL-3.0-only
// The generated production CompactDelayLine must retain its exact integer
// rolling energy while doing its per-write square arithmetic in 32 bits.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <compact_delay_line.h>

int main() {
  const unsigned N = 512;
  CompactDelayLine<N, 8192> line;
  line.Init();
  int16_t oracle[N] = {};
  unsigned pos = 0;
  uint32_t rng = 14893;
  for (unsigned i = 0; i < 200000; ++i) {
    rng = rng * 1664525u + 1013904223u;
    int32_t q = static_cast<int32_t>(rng >> 16) - 32768;
    if (i % 5 == 0) q = 32767;
    if (i % 5 == 1) q = -32768;
    if (i % 5 == 2) q = 0;
    line.Write(static_cast<float>(q) / 8192.0f);
    oracle[pos] = static_cast<int16_t>(q);
    pos = (pos + N - 1) % N;
    uint64_t sum = 0;
    for (unsigned j = 0; j < N; ++j) {
      const int64_t v = oracle[j];
      sum += static_cast<uint64_t>(v * v);
    }
    assert(line.Energy() == static_cast<double>(sum) / (8192.0 * 8192.0));
  }
  line.Reset();
  assert(line.Energy() == 0.0);
  line.Write(10.0f);
  line.Write(-10.0f);
  const double expected = (32767.0 * 32767.0 + 32768.0 * 32768.0) / (8192.0 * 8192.0);
  assert(line.Energy() == expected && line.saturation_count() == 2);
  for (unsigned i = 0; i < N; ++i) line.Write(0.0f);
  assert(line.Energy() == 0.0);
  std::puts("PASS: 200000 exact compact delay energy writes, extrema, wrap, reset and saturation");
}
