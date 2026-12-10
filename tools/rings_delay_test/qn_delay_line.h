// SPDX-License-Identifier: GPL-3.0-only
// Host-only signed-16 Rings delay-line experiment. Never included by firmware builds.
#ifndef RIC_HOST_QN_DELAY_LINE_H_
#define RIC_HOST_QN_DELAY_LINE_H_
#include <stdint.h>
#include <stddef.h>
#include <cmath>
#include <algorithm>
#include "stmlib/stmlib.h"
#include "stmlib/dsp/dsp.h"

namespace rings {
extern uint64_t qn_saturation_count;
extern float qn_max_abs;

template<size_t N, int32_t Scale>
class QNDelayLine {
 public:
  QNDelayLine() : write_ptr_(0), delay_(1) {}
  void Init() { Reset(); }
  void Reset() {
    std::fill(line_, line_ + N, int16_t(0));
    write_ptr_ = 0;
    delay_ = 1;
  }
  inline void set_delay(size_t delay) { delay_ = delay; }
  inline void Write(float sample) {
    const float magnitude = std::fabs(sample);
    if (magnitude > qn_max_abs) qn_max_abs = magnitude;
    const float scaled = sample * static_cast<float>(Scale);
    int32_t q;
    if (!std::isfinite(scaled)) {
      q = 0;
    } else if (scaled > 32767.0f) {
      q = 32767;
      ++qn_saturation_count;
    } else if (scaled < -32768.0f) {
      q = -32768;
      ++qn_saturation_count;
    } else {
      q = static_cast<int32_t>(std::lrintf(scaled));
    }
    line_[write_ptr_] = static_cast<int16_t>(q);
    write_ptr_ = (write_ptr_ - 1 + N) % N;
  }
  inline float Allpass(float sample, size_t delay, float coefficient) {
    const float read = Decode(line_[(write_ptr_ + delay) % N]);
    const float write = sample + coefficient * read;
    Write(write);
    // Match upstream stmlib: the immediate allpass output uses the unquantised
    // local write value; only the persistent delay-memory copy is quantised.
    return -write * coefficient + read;
  }
  inline float WriteRead(float sample, float delay) {
    Write(sample);
    return Read(delay);
  }
  inline float Read() const {
    return Decode(line_[(write_ptr_ + delay_) % N]);
  }
  inline float Read(size_t delay) const {
    return Decode(line_[(write_ptr_ + delay) % N]);
  }
  inline float Read(float delay) const {
    MAKE_INTEGRAL_FRACTIONAL(delay)
    const float a = Decode(line_[(write_ptr_ + delay_integral) % N]);
    const float b = Decode(line_[(write_ptr_ + delay_integral + 1) % N]);
    return a + (b - a) * delay_fractional;
  }
  inline float ReadHermite(float delay) const {
    MAKE_INTEGRAL_FRACTIONAL(delay)
    const int32_t t = static_cast<int32_t>(write_ptr_ + delay_integral + N);
    const float xm1 = Decode(line_[(t - 1) % N]);
    const float x0 = Decode(line_[t % N]);
    const float x1 = Decode(line_[(t + 1) % N]);
    const float x2 = Decode(line_[(t + 2) % N]);
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float b_neg = w + a;
    const float f = delay_fractional;
    return (((a * f) - b_neg) * f + c) * f + x0;
  }
 private:
  static inline float Decode(int16_t sample) {
    return static_cast<float>(sample) / static_cast<float>(Scale);
  }
  size_t write_ptr_;
  size_t delay_;
  int16_t line_[N];
};
}  // namespace rings
#endif
