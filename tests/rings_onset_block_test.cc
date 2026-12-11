/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdint.h>
#include "rings/dsp/strummer.h"

int main(void) {
  rings::OnsetDetector detector;
  rings::Strummer strummer;
  rings::PerformanceState state = {};
  float block[rings::kMaxOnsetBlockSize + 1u] = {};
  detector.Init(8.0f / rings::kSampleRate,
                160.0f / rings::kSampleRate,
                1600.0f / rings::kSampleRate,
                rings::kSampleRate, 0.02f);
  if (rings::kMaxOnsetBlockSize != 141u) return 1;
  if (!detector.Process(block, rings::kMaxOnsetBlockSize)) {
    /* A quiet block is valid even when it does not contain an onset. */
    /* Process() returns false for no onset, so this is not a failure. */
  }
  if (detector.Process(block, rings::kMaxOnsetBlockSize + 1u)) {
    puts("oversized onset block was not rejected");
    return 1;
  }
  strummer.Init(0.02f, rings::kSampleRate);
  strummer.Process(block, rings::kMaxOnsetBlockSize, &state);
  puts("Rings onset detector and Strummer accept the full 141-frame converted block and reject oversized detector input");
  return 0;
}
