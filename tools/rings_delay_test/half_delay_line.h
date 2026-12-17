// SPDX-License-Identifier: GPL-3.0-only
// Host-only IEEE-754 binary16 Rings delay-line experiment.
#ifndef RIC_HOST_HALF_DELAY_LINE_H_
#define RIC_HOST_HALF_DELAY_LINE_H_
#include <stdint.h>
#include <stddef.h>
#include <cmath>
#include <algorithm>
#include <cstring>
#include "stmlib/stmlib.h"
#include "stmlib/dsp/dsp.h"

namespace rings {
extern uint64_t half_saturation_count;
extern float half_max_abs;

template<size_t N>
class HalfDelayLine {
 public:
  HalfDelayLine() : write_ptr_(0), delay_(1) {}
  void Init() { Reset(); }
  void Reset() {
    std::fill(line_, line_ + N, uint16_t(0));
    write_ptr_ = 0;
    delay_ = 1;
  }
  inline void set_delay(size_t delay) { delay_ = delay; }
  inline void Write(float sample) {
    const float magnitude = std::fabs(sample);
    if (magnitude > half_max_abs) half_max_abs = magnitude;
    if (!std::isfinite(sample)) {
      ++half_saturation_count;
      sample = 0.0f;
    } else if (magnitude > 65504.0f) {
      ++half_saturation_count;
      sample = std::copysign(65504.0f, sample);
    }
    line_[write_ptr_] = FloatToHalf(sample);
    write_ptr_ = (write_ptr_ - 1 + N) % N;
  }
  inline float Allpass(float sample, size_t delay, float coefficient) {
    const float read = Decode(line_[(write_ptr_ + delay) % N]);
    const float write = sample + coefficient * read;
    Write(write);
    // Match upstream stmlib: immediate output uses unquantised write;
    // only the persistent delay-memory sample is stored as binary16.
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
  static uint16_t FloatToHalf(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    const uint16_t sign = static_cast<uint16_t>((bits >> 16) & 0x8000u);
    const uint32_t exponent = (bits >> 23) & 0xffu;
    const uint32_t mantissa = bits & 0x7fffffu;
    if (exponent == 0xffu) {
      return static_cast<uint16_t>(sign | (mantissa ? 0x7e00u : 0x7c00u));
    }
    int32_t half_exponent = static_cast<int32_t>(exponent) - 127 + 15;
    if (half_exponent <= 0) {
      if (half_exponent < -10) return sign;
      const uint32_t significand = mantissa | 0x800000u;
      const uint32_t shift = static_cast<uint32_t>(14 - half_exponent);
      uint32_t half_mantissa = significand >> shift;
      const uint32_t remainder = significand & ((1u << shift) - 1u);
      const uint32_t halfway = 1u << (shift - 1u);
      if (remainder > halfway ||
          (remainder == halfway && (half_mantissa & 1u))) {
        ++half_mantissa;
      }
      return static_cast<uint16_t>(sign | half_mantissa);
    }
    if (half_exponent >= 31) return static_cast<uint16_t>(sign | 0x7c00u);
    uint32_t half_mantissa = mantissa >> 13;
    const uint32_t remainder = mantissa & 0x1fffu;
    if (remainder > 0x1000u ||
        (remainder == 0x1000u && (half_mantissa & 1u))) {
      ++half_mantissa;
      if (half_mantissa == 0x400u) {
        half_mantissa = 0;
        ++half_exponent;
        if (half_exponent >= 31) {
          return static_cast<uint16_t>(sign | 0x7c00u);
        }
      }
    }
    return static_cast<uint16_t>(sign |
        (static_cast<uint32_t>(half_exponent) << 10) | half_mantissa);
  }
  static float HalfToFloat(uint16_t half) {
    const uint32_t sign = static_cast<uint32_t>(half & 0x8000u) << 16;
    uint32_t exponent = (half >> 10) & 0x1fu;
    uint32_t mantissa = half & 0x03ffu;
    uint32_t bits;
    if (exponent == 0) {
      if (mantissa == 0) {
        bits = sign;
      } else {
        int32_t e = -14;
        while ((mantissa & 0x0400u) == 0) {
          mantissa <<= 1;
          --e;
        }
        mantissa &= 0x03ffu;
        bits = sign | (static_cast<uint32_t>(e + 127) << 23) |
               (mantissa << 13);
      }
    } else if (exponent == 31) {
      bits = sign | 0x7f800000u | (mantissa << 13);
    } else {
      exponent += 112u;
      bits = sign | (exponent << 23) | (mantissa << 13);
    }
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
  }
  static inline float Decode(uint16_t sample) { return HalfToFloat(sample); }
  size_t write_ptr_;
  size_t delay_;
  uint16_t line_[N];
};
}  // namespace rings
#endif
