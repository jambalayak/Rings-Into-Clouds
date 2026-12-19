// SPDX-License-Identifier: GPL-3.0-only
// Host-only experiment: rolling energy accounting for a circular float buffer.
#ifndef RINGS_INTO_CLOUDS_TEST_ROLLING_DELAY_ENERGY_H_
#define RINGS_INTO_CLOUDS_TEST_ROLLING_DELAY_ENERGY_H_

#include <cmath>
#include <stddef.h>
#include <stdint.h>
#include <vector>

class RollingDelayEnergy {
 public:
  explicit RollingDelayEnergy(size_t size)
      : samples_(size, 0.0f), energy_(0.0), write_ptr_(0) {}

  void Reset() {
    for (size_t i = 0; i < samples_.size(); ++i) samples_[i] = 0.0f;
    energy_ = 0.0;
    write_ptr_ = 0;
  }

  // Non-finite input is deliberately treated as silence in this experiment.
  void Write(float sample) {
    if (!std::isfinite(sample)) sample = 0.0f;
    const float old = samples_[write_ptr_];
    energy_ += static_cast<double>(sample) * sample -
               static_cast<double>(old) * old;
    samples_[write_ptr_] = sample;
    if (++write_ptr_ == samples_.size()) write_ptr_ = 0;
  }

  double energy() const { return energy_; }

  double FullScanEnergy() const {
    double sum = 0.0;
    for (size_t i = 0; i < samples_.size(); ++i) {
      sum += static_cast<double>(samples_[i]) * samples_[i];
    }
    return sum;
  }

  size_t write_ptr() const { return write_ptr_; }
  size_t size() const { return samples_.size(); }

 private:
  std::vector<float> samples_;
  double energy_;
  size_t write_ptr_;
};

#endif
