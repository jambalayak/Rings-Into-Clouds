// TEST-only generated-copy NoteFilter/Limiter state accessor smoke test.
#include <cmath>
#include <cstdio>
#include "rings/dsp/note_filter.h"
#include "rings/dsp/limiter.h"

int main() {
  rings::NoteFilter note;
  note.Init(48000.0f / 64.0f, 0.001f, 0.010f, 0.050f, 0.004f);
  for (int i = 0; i < 32; ++i) note.Process(69.0f + (i < 4 ? 2.0f : 0.0f), false);
  if (!std::isfinite(note.HostStateSumSquares()) ||
      !std::isfinite(note.HostCurrentNote()) ||
      !std::isfinite(note.HostStableNote())) {
    std::fprintf(stderr, "FAIL: NoteFilter TEST-only state accessor returned non-finite data\\n");
    return 1;
  }

  rings::Limiter limiter;
  limiter.Init();
  float left[64] = {};
  float right[64] = {};
  left[0] = 8.0f;
  right[0] = -8.0f;
  limiter.Process(left, right, 64, 1.0f);
  const float peak_after_transient = limiter.HostPeak();
  for (int block = 0; block < 8; ++block) {
    for (int i = 0; i < 64; ++i) left[i] = right[i] = 0.0f;
    limiter.Process(left, right, 64, 1.0f);
  }
  const float peak_after_silence = limiter.HostPeak();
  if (!std::isfinite(peak_after_transient) || !std::isfinite(peak_after_silence) ||
      peak_after_transient <= 0.5f || peak_after_silence >= peak_after_transient) {
    std::fprintf(stderr, "FAIL: limiter peak did not remain finite and recover (%.8g -> %.8g)\\n",
                 peak_after_transient, peak_after_silence);
    return 1;
  }
  std::printf("PASS: NoteFilter state finite; limiter peak recovered %.8g -> %.8g\\n",
              peak_after_transient, peak_after_silence);
  return 0;
}
