// SPDX-License-Identifier: GPL-3.0-only
// PI32v2 compile-only packed float-like 24-bit Rings delay line.
// Diagnostic overlay only: not included by the production firmware build.
#ifndef RIC_PI32V2_PACKED_FLOAT24_DELAY_LINE_H_
#define RIC_PI32V2_PACKED_FLOAT24_DELAY_LINE_H_
#include <stddef.h>
#include <stdint.h>
#include "stmlib/dsp/dsp.h"

template<size_t max_delay>
class RicPackedFloat24DelayLine {
 public:
  RicPackedFloat24DelayLine() : write_ptr_(0), delay_(1) {}
  void Init() { Reset(); }
  void Reset() {
    for (size_t i = 0; i < max_delay * 3u; ++i) line_[i] = 0u;
    write_ptr_ = 0;
    delay_ = 1;
  }
  inline void set_delay(size_t delay) { delay_ = delay; }
  inline void Write(float sample) {
    const uint32_t packed = FloatToPacked24(sample);
    const size_t offset = write_ptr_ * 3u;
    line_[offset] = static_cast<uint8_t>(packed);
    line_[offset + 1u] = static_cast<uint8_t>(packed >> 8);
    line_[offset + 2u] = static_cast<uint8_t>(packed >> 16);
    write_ptr_ = (write_ptr_ - 1u + max_delay) % max_delay;
  }
  inline float Allpass(float sample, size_t delay, float coefficient) {
    const float read = Decode(ReadPacked((write_ptr_ + delay) % max_delay));
    const float write = sample + coefficient * read;
    Write(write);
    return -write * coefficient + read;
  }
  inline float WriteRead(float sample, float delay) {
    Write(sample);
    return Read(delay);
  }
  inline float Read() const {
    return Decode(ReadPacked((write_ptr_ + delay_) % max_delay));
  }
  inline float Read(size_t delay) const {
    return Decode(ReadPacked((write_ptr_ + delay) % max_delay));
  }
  inline float Read(float delay) const {
    MAKE_INTEGRAL_FRACTIONAL(delay)
    const float a = Decode(ReadPacked((write_ptr_ + delay_integral) % max_delay));
    const float b = Decode(ReadPacked((write_ptr_ + delay_integral + 1u) % max_delay));
    return a + (b - a) * delay_fractional;
  }
  inline float ReadHermite(float delay) const {
    MAKE_INTEGRAL_FRACTIONAL(delay)
    const int32_t t = static_cast<int32_t>(write_ptr_ + delay_integral + max_delay);
    const float xm1 = Decode(ReadPacked((t - 1) % max_delay));
    const float x0 = Decode(ReadPacked(t % max_delay));
    const float x1 = Decode(ReadPacked((t + 1) % max_delay));
    const float x2 = Decode(ReadPacked((t + 2) % max_delay));
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float b_neg = w + a;
    const float f = delay_fractional;
    return (((a * f) - b_neg) * f + c) * f + x0;
  }
 private:
  static uint32_t FloatToPacked24(float value) {
    union FloatBits { float f; uint32_t u; } bits;
    bits.f = value;
    const uint32_t rounded = bits.u + 0x7fu + ((bits.u >> 8) & 1u);
    return rounded >> 8;
  }
  inline uint32_t ReadPacked(size_t index) const {
    const size_t offset = index * 3u;
    return static_cast<uint32_t>(line_[offset]) |
           (static_cast<uint32_t>(line_[offset + 1u]) << 8) |
           (static_cast<uint32_t>(line_[offset + 2u]) << 16);
  }
  static inline float Decode(uint32_t packed) {
    union FloatBits { float f; uint32_t u; } bits;
    bits.u = packed << 8;
    return bits.f;
  }
  size_t write_ptr_;
  size_t delay_;
  uint8_t line_[max_delay * 3u];
};
#endif
