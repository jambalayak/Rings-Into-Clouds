// SPDX-License-Identifier: GPL-3.0-only
// Host-only packed 24-bit float-like Rings delay-line experiment.
#ifndef RIC_HOST_PACKED_FLOAT24_DELAY_LINE_H_
#define RIC_HOST_PACKED_FLOAT24_DELAY_LINE_H_
#include <stdint.h>
#include <stddef.h>
#include <cmath>
#include <algorithm>
#include <cstring>
#include "stmlib/stmlib.h"
#include "stmlib/dsp/dsp.h"

namespace rings {
extern uint64_t packed24_nonfinite_count;
extern float packed24_max_abs;

template<size_t N>
class PackedFloat24DelayLine {
 public:
  PackedFloat24DelayLine() : write_ptr_(0), delay_(1) {}
  void Init() { Reset(); }
  void Reset() {
    std::fill(line_, line_ + N * 3, uint8_t(0));
    write_ptr_ = 0;
    delay_ = 1;
  }
  inline void set_delay(size_t delay) { delay_ = delay; }
  inline void Write(float sample) {
    const float magnitude = std::fabs(sample);
    if (magnitude > packed24_max_abs) packed24_max_abs = magnitude;
    if (!std::isfinite(sample)) ++packed24_nonfinite_count;
    const uint32_t packed = FloatToPacked24(sample);
    const size_t index = write_ptr_ * 3;
    line_[index] = static_cast<uint8_t>(packed);
    line_[index + 1] = static_cast<uint8_t>(packed >> 8);
    line_[index + 2] = static_cast<uint8_t>(packed >> 16);
    write_ptr_ = (write_ptr_ - 1 + N) % N;
  }
  inline float Allpass(float sample, size_t delay, float coefficient) {
    const float read = Decode(ReadPacked((write_ptr_ + delay) % N));
    const float write = sample + coefficient * read;
    Write(write);
    // Match upstream stmlib: immediate output uses unquantised write;
    // only the persistent delay-memory sample is quantised.
    return -write * coefficient + read;
  }
  inline float WriteRead(float sample, float delay) {
    Write(sample);
    return Read(delay);
  }
  inline float Read() const {
    return Decode(ReadPacked((write_ptr_ + delay_) % N));
  }
  inline float Read(size_t delay) const {
    return Decode(ReadPacked((write_ptr_ + delay) % N));
  }
  inline float Read(float delay) const {
    MAKE_INTEGRAL_FRACTIONAL(delay)
    const float a = Decode(ReadPacked((write_ptr_ + delay_integral) % N));
    const float b = Decode(ReadPacked((write_ptr_ + delay_integral + 1) % N));
    return a + (b - a) * delay_fractional;
  }
  inline float ReadHermite(float delay) const {
    MAKE_INTEGRAL_FRACTIONAL(delay)
    const int32_t t = static_cast<int32_t>(write_ptr_ + delay_integral + N);
    const float xm1 = Decode(ReadPacked((t - 1) % N));
    const float x0 = Decode(ReadPacked(t % N));
    const float x1 = Decode(ReadPacked((t + 1) % N));
    const float x2 = Decode(ReadPacked((t + 2) % N));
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
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    // Round-to-nearest, ties-to-even before dropping the lowest 8 bits.
    const uint32_t rounded = bits + 0x7fu + ((bits >> 8) & 1u);
    return rounded >> 8;
  }
  inline uint32_t ReadPacked(size_t index) const {
    const size_t offset = index * 3;
    return static_cast<uint32_t>(line_[offset]) |
           (static_cast<uint32_t>(line_[offset + 1]) << 8) |
           (static_cast<uint32_t>(line_[offset + 2]) << 16);
  }
  static inline float Decode(uint32_t packed) {
    const uint32_t bits = packed << 8;
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
  }
  size_t write_ptr_;
  size_t delay_;
  uint8_t line_[N * 3];
};
}  // namespace rings
#endif
