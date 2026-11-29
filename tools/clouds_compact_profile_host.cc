// SPDX-License-Identifier: GPL-3.0-only
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
#include <limits>
#include <cmath>
#include <new>
#include <stdexcept>

#include "clouds/dsp/granular_processor.h"
#include "clouds/dsp/parameters.h"
#include "clouds/dsp/frame.h"
#include "clouds/resources.h"
#include "clouds/cv_scaler_endpoint.h"
#include "stmlib/utils/random.h"

using clouds::GranularProcessor;
using clouds::PlaybackMode;
using clouds::Parameters;
using clouds::ShortFrame;

class GuardedBuffer {
 public:
  explicit GuardedBuffer(size_t size) : size_(size), raw_(NULL), data_(NULL) {
    if (posix_memalign(&raw_, 16, size_ + 128) != 0) {
      throw std::bad_alloc();
    }
    data_ = static_cast<uint8_t*>(raw_) + 64;
    memset(raw_, 0xA7, 64);
    memset(data_, 0, size_);
    memset(data_ + size_, 0x5C, 64);
  }
  ~GuardedBuffer() { free(raw_); }
  void* data() { return data_; }
  bool intact() const {
    const uint8_t* p = static_cast<const uint8_t*>(raw_);
    for (size_t i = 0; i < 64; ++i) if (p[i] != 0xA7) return false;
    for (size_t i = 0; i < 64; ++i) if (data_[size_ + i] != 0x5C) return false;
    return true;
  }
 private:
  size_t size_;
  void* raw_;
  uint8_t* data_;
  GuardedBuffer(const GuardedBuffer&);
  GuardedBuffer& operator=(const GuardedBuffer&);
};

static void SetParameters(Parameters* p) {
  memset(p, 0, sizeof(*p));
  p->position = 0.5f;
  p->size = 0.5f;
  p->pitch = 0.0f;
  p->density = 0.5f;
  p->texture = 0.5f;
  p->dry_wet = 0.99f;
  p->stereo_spread = 0.5f;
  p->feedback = 0.15f;
  p->reverb = 0.2f;
  p->freeze = false;
  p->trigger = false;
  p->gate = false;
  p->granular.overlap = 0.0f;
  p->granular.window_shape = 0.5f;
  p->granular.stereo_spread = 0.5f;
  p->granular.use_deterministic_seed = true;
  p->spectral.quantization = 0.5f;
  p->spectral.refresh_rate = 0.5f;
  p->spectral.phase_randomization = 0.0f;
  p->spectral.warp = 0.5f;
}

static bool ProcessorReady(GranularProcessor* p) {
#ifdef RIC_COMPACT_PROFILE
  return p->buffers_ready();
#else
  (void)p;
  return true;
#endif
}

static void FillInput(ShortFrame* in, size_t count, uint64_t offset) {
  const double pi = 3.14159265358979323846;
  for (size_t i = 0; i < count; ++i) {
    const double t = static_cast<double>(offset + i) / 32000.0;
    in[i].l = static_cast<int16_t>(12000.0 * sin(2.0 * pi * 173.0 * t));
    in[i].r = static_cast<int16_t>(9000.0 * sin(2.0 * pi * 311.0 * t + 0.31));
  }
}

static bool ProcessBlocks(GranularProcessor* p, int blocks, bool exercise_limits) {
  ShortFrame in[clouds::kMaxBlockSize];
  ShortFrame out[clouds::kMaxBlockSize];
  uint64_t offset = 0;
  for (int b = 0; b < blocks; ++b) {
    Parameters* params = p->mutable_parameters();
    if (exercise_limits) {
      params->position = (b & 1) ? 0.0f : 1.0f;
      params->size = (b & 2) ? 0.0f : 1.0f;
    }
    if ((b % 17) == 0) p->set_freeze(true);
    if ((b % 17) == 8) p->set_freeze(false);
    FillInput(in, clouds::kMaxBlockSize, offset);
    p->Process(in, out, clouds::kMaxBlockSize);
    for (size_t i = 0; i < clouds::kMaxBlockSize; ++i) {
      if (!std::isfinite(static_cast<float>(out[i].l)) ||
          !std::isfinite(static_cast<float>(out[i].r))) return false;
    }
    offset += clouds::kMaxBlockSize;
    p->Prepare();
  }
  return true;
}


static bool RunRecordingFreezePlaybackAndSwitchTest(int quality) {
  GuardedBuffer large(94320);
  GuardedBuffer small(40944);
  alignas(16) uint8_t storage[sizeof(GranularProcessor)];
  memset(storage, 0, sizeof(storage));
  GranularProcessor* p = new (storage) GranularProcessor();
  p->Init(large.data(), 94320, small.data(), 40944);
  p->set_quality(quality);
  p->set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
  SetParameters(p->mutable_parameters());
  Parameters* params = p->mutable_parameters();
  params->dry_wet = 0.99f;
  params->feedback = 0.0f;
  params->reverb = 0.0f;
  params->density = 0.90f;  // schedule grains from the recorded buffer.
  // Keep the stock LUT envelope below its exact-1.0 interpolation edge.
  params->texture = 0.20f;
  p->Prepare();
  if (!ProcessorReady(p)) {
    std::cerr << "recording test Prepare failed quality=" << quality << "\\n";
    p->~GranularProcessor();
    return false;
  }

  ShortFrame in[clouds::kMaxBlockSize], out[clouds::kMaxBlockSize];
  uint64_t offset = 0;
  int record_output_peak = 0;
  // 2.6 seconds fills and wraps the 40,944-byte ring in every quality:
  // full fidelity needs ~0.640 s; low fidelity needs ~2.559 s.
  // Process() downsamples each 32-frame block to 16 frames in low fidelity.
  for (int b = 0; b < 2600; ++b) {
    FillInput(in, clouds::kMaxBlockSize, offset);
    p->Process(in, out, clouds::kMaxBlockSize);
    for (size_t i = 0; i < clouds::kMaxBlockSize; ++i) {
      record_output_peak = std::max(record_output_peak,
          std::max(abs(static_cast<int>(out[i].l)),
                   abs(static_cast<int>(out[i].r))));
    }
    offset += clouds::kMaxBlockSize;
  }
  if (record_output_peak == 0) {
    std::cerr << "No live input output during recording quality=" << quality << "\\n";
    p->~GranularProcessor();
    return false;
  }

  const size_t record_bytes = 40944;
  const size_t channels = (quality & 1) ? 1 : 2;
  const uint8_t* ch0 = static_cast<const uint8_t*>(large.data());
  const uint8_t* ch1 = static_cast<const uint8_t*>(small.data());
  bool recorded = false;
  for (size_t i = 0; i < record_bytes; ++i) {
    if (ch0[i] != 0) { recorded = true; break; }
  }
  if (!recorded || (channels == 2 &&
      memcmp(ch0, ch1, record_bytes) == 0)) {
    std::cerr << "recording buffer did not capture expected channel data quality="
              << quality << "\\n";
    p->~GranularProcessor();
    return false;
  }

  std::vector<uint8_t> saved0(ch0, ch0 + record_bytes);
  std::vector<uint8_t> saved1;
  if (channels == 2) saved1.assign(ch1, ch1 + record_bytes);
  p->set_freeze(true);
  for (int b = 0; b < 24; ++b) {
    FillInput(in, clouds::kMaxBlockSize, offset + b * clouds::kMaxBlockSize);
    p->Process(in, out, clouds::kMaxBlockSize);
  }
  if (!p->frozen() || memcmp(ch0, saved0.data(), record_bytes) != 0 ||
      (channels == 2 && memcmp(ch1, saved1.data(), record_bytes) != 0)) {
    std::cerr << "Freeze failed to hold recorded bytes quality=" << quality << "\\n";
    p->~GranularProcessor();
    return false;
  }

  // Stop input and verify the granular player can still read audible material.
  memset(in, 0, sizeof(in));
  int peak = 0;
  params->trigger = true;  // deterministic first grain from the captured buffer.
  for (int b = 0; b < 512; ++b) {
    p->Process(in, out, clouds::kMaxBlockSize);
    params->trigger = false;
    for (size_t i = 0; i < clouds::kMaxBlockSize; ++i) {
      peak = std::max(peak, std::max(abs(static_cast<int>(out[i].l)),
                                    abs(static_cast<int>(out[i].r))));
    }
  }
  if (peak == 0) {
    std::cerr << "No playback output from full frozen recording quality="
              << quality << "\\n";
    p->~GranularProcessor();
    return false;
  }

  const PlaybackMode modes[] = {
    clouds::PLAYBACK_MODE_GRANULAR,
    clouds::PLAYBACK_MODE_STRETCH,
    clouds::PLAYBACK_MODE_LOOPING_DELAY,
    clouds::PLAYBACK_MODE_SPECTRAL
  };
  for (int m = 0; m < 4; ++m) {
    p->set_playback_mode(modes[m]);
    p->Prepare();
    if (!ProcessorReady(p)) {
      std::cerr << "recording-to-mode switch failed quality=" << quality
                << " mode=" << m << "\\n";
      p->~GranularProcessor();
      return false;
    }
    for (int b = 0; b < 24; ++b) {
      p->Process(in, out, clouds::kMaxBlockSize);
    }
  }

  const bool guards_ok = large.intact() && small.intact();
  p->~GranularProcessor();
  if (!guards_ok) {
    std::cerr << "recording/mode-switch guard damage quality=" << quality << "\\n";
    return false;
  }
  std::cout << "PASS recording boundary, live processing, Freeze hold, "
            << "4-mode switching quality=" << quality
            << " frozen-playback-peak=" << peak << "\\n";
  return true;
}

static bool RenderInterpolationEndpointCase(float endpoint,
                                                   std::vector<int16_t>* rendered) {
  GuardedBuffer large(94320);
  GuardedBuffer small(40944);
  alignas(16) uint8_t storage[sizeof(GranularProcessor)];
  memset(storage, 0, sizeof(storage));
  GranularProcessor* p = new (storage) GranularProcessor();
  p->Init(large.data(), 94320, small.data(), 40944);
  stmlib::Random::Seed(0x12345678u);  // identical grain-pan sequence for A/B.
  p->set_quality(0);  // stereo full fidelity exercises the LUT envelope path.
  p->set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
  SetParameters(p->mutable_parameters());
  Parameters* params = p->mutable_parameters();
  params->dry_wet = endpoint;
  params->size = endpoint;
  params->texture = 1.0f;  // selects the stock window LUT at its peak.
  params->density = 0.90f;
  params->feedback = 0.0f;
  params->reverb = 0.0f;
  params->granular.use_deterministic_seed = true;
  p->Prepare();
  if (!ProcessorReady(p)) {
    std::cerr << "endpoint test Prepare failed endpoint=" << endpoint << "\\n";
    p->~GranularProcessor();
    return false;
  }

  ShortFrame in[clouds::kMaxBlockSize], out[clouds::kMaxBlockSize];
  uint64_t offset = 0;
  // Fill and wrap the recording ring before testing frozen playback.
  for (int b = 0; b < 2600; ++b) {
    FillInput(in, clouds::kMaxBlockSize, offset);
    p->Process(in, out, clouds::kMaxBlockSize);
    offset += clouds::kMaxBlockSize;
  }
  p->set_freeze(true);
  memset(in, 0, sizeof(in));
  params->trigger = true;
  rendered->clear();
  rendered->reserve(1024 * clouds::kMaxBlockSize * 2);
  for (int b = 0; b < 1024; ++b) {
    p->Process(in, out, clouds::kMaxBlockSize);
    params->trigger = false;
    for (size_t i = 0; i < clouds::kMaxBlockSize; ++i) {
      rendered->push_back(out[i].l);
      rendered->push_back(out[i].r);
    }
  }
  const bool guards_ok = large.intact() && small.intact();
  p->~GranularProcessor();
  if (!guards_ok) {
    std::cerr << "interpolation endpoint damaged recording guards endpoint="
              << endpoint << "\\n";
    return false;
  }
  int peak = 0;
  for (size_t i = 0; i < rendered->size(); ++i) {
    peak = std::max(peak, abs(static_cast<int>((*rendered)[i])));
  }
  if (peak == 0) {
    std::cerr << "endpoint test rendered silence endpoint=" << endpoint << "\\n";
    return false;
  }
  std::cout << "PASS endpoint render endpoint=" << endpoint
            << " peak=" << peak << "\\n";
  return true;
}

static bool RunInterpolationEndpointComparison() {
  const float cv_pitch_below = clouds::InterpolatePitchCvSafe(0.99999994f);
  const float cv_pitch_exact = clouds::InterpolatePitchCvSafe(1.0f);
  if (cv_pitch_below != cv_pitch_exact) {
    std::cerr << "CV pitch endpoint did not clamp to the preceding float\\n";
    return false;
  }
  std::cout << "PASS CV pitch exact endpoint vs immediately-below lookup\\n";
  std::vector<int16_t> below;
  std::vector<int16_t> exact;
  const float immediately_below_one = 0.99999994f;
  if (!RenderInterpolationEndpointCase(immediately_below_one, &below) ||
      !RenderInterpolationEndpointCase(1.0f, &exact)) {
    return false;
  }
  if (below.size() != exact.size()) return false;
  int max_delta = 0;
  uint64_t sum_delta = 0;
  for (size_t i = 0; i < below.size(); ++i) {
    const int delta = abs(static_cast<int>(below[i]) - static_cast<int>(exact[i]));
    max_delta = std::max(max_delta, delta);
    sum_delta += static_cast<uint64_t>(delta);
  }
  const double mean_delta = static_cast<double>(sum_delta) /
      static_cast<double>(std::max<size_t>(1, below.size()));
  std::cout << "Clouds endpoint audio comparison: max_delta=" << max_delta
            << " mean_abs_delta=" << mean_delta << "\\n";
  if (max_delta > 2) {
    std::cerr << "endpoint clamp changed audio beyond 2 int16 counts\\n";
    return false;
  }
  std::cout << "PASS exact 1.0 vs immediately-below endpoint audio comparison\\n";
  return true;
}

static bool RunCompactMatrix() {
#ifndef RIC_COMPACT_PROFILE
  std::cerr << "matrix must run against compact profile build\n";
  return false;
#else
  if (!RunInterpolationEndpointComparison()) return false;
  for (int q = 0; q < 4; ++q) {
    if (!RunRecordingFreezePlaybackAndSwitchTest(q)) return false;
  }
  const PlaybackMode modes[] = {
    clouds::PLAYBACK_MODE_GRANULAR,
    clouds::PLAYBACK_MODE_STRETCH,
    clouds::PLAYBACK_MODE_LOOPING_DELAY,
    clouds::PLAYBACK_MODE_SPECTRAL
  };
  for (int quality = 0; quality < 4; ++quality) {
    for (int mode = 0; mode < 4; ++mode) {
      GuardedBuffer large(86144);
      GuardedBuffer small(32768);
      alignas(16) uint8_t storage[sizeof(GranularProcessor)];
      memset(storage, 0, sizeof(storage));
      GranularProcessor* p = new (storage) GranularProcessor();
      p->Init(large.data(), 86144, small.data(), 32768);
      p->set_quality(quality);
      p->set_playback_mode(modes[mode]);
      SetParameters(p->mutable_parameters());
      p->Prepare();
      if (!ProcessorReady(p)) {
        std::cerr << "Prepare rejected supported quality=" << quality
                  << " mode=" << mode << "\n";
        p->~GranularProcessor();
        return false;
      }
      if (!ProcessBlocks(p, 48, true)) {
        std::cerr << "non-finite output quality=" << quality << " mode=" << mode << "\n";
        p->~GranularProcessor();
        return false;
      }
      if (!large.intact() || !small.intact()) {
        std::cerr << "buffer guard damaged quality=" << quality << " mode=" << mode << "\n";
        p->~GranularProcessor();
        return false;
      }
      p->~GranularProcessor();
      std::cout << "PASS matrix quality=" << quality << " mode=" << mode << "\n";
    }
  }

  // Exercise live changes across all modes and both quality bits in one instance.
  {
    GuardedBuffer large(86144);
    GuardedBuffer small(32768);
    alignas(16) uint8_t storage[sizeof(GranularProcessor)];
    memset(storage, 0, sizeof(storage));
    GranularProcessor* p = new (storage) GranularProcessor();
    p->Init(large.data(), 86144, small.data(), 32768);
    SetParameters(p->mutable_parameters());
    for (int q = 0; q < 4; ++q) {
      p->set_quality(q);
      for (int m = 0; m < 4; ++m) {
        p->set_playback_mode(modes[m]);
        p->Prepare();
        if (!ProcessorReady(p) || !ProcessBlocks(p, 24, true)) {
          std::cerr << "switch failure quality=" << q << " mode=" << m << "\n";
          p->~GranularProcessor();
          return false;
        }
      }
    }
    if (!large.intact() || !small.intact()) {
      std::cerr << "switch sequence damaged buffer guard\n";
      p->~GranularProcessor();
      return false;
    }
    p->~GranularProcessor();
  }

  // Too-small storage must fail closed and produce silence rather than enter DSP.
  {
    GuardedBuffer large(86143);
    GuardedBuffer small(32768);
    alignas(16) uint8_t storage[sizeof(GranularProcessor)];
    memset(storage, 0, sizeof(storage));
    GranularProcessor* p = new (storage) GranularProcessor();
    p->Init(large.data(), 86143, small.data(), 32768);
    p->set_quality(0);
    p->set_playback_mode(clouds::PLAYBACK_MODE_SPECTRAL);
    SetParameters(p->mutable_parameters());
    p->Prepare();
    if (ProcessorReady(p)) {
      std::cerr << "undersized buffer was incorrectly accepted\n";
      p->~GranularProcessor();
      return false;
    }
    ShortFrame in[clouds::kMaxBlockSize], out[clouds::kMaxBlockSize];
    FillInput(in, clouds::kMaxBlockSize, 0);
    for (size_t i = 0; i < clouds::kMaxBlockSize; ++i) out[i].l = out[i].r = 1234;
    p->Process(in, out, clouds::kMaxBlockSize);
    for (size_t i = 0; i < clouds::kMaxBlockSize; ++i) {
      if (out[i].l != 0 || out[i].r != 0) {
        std::cerr << "failed Prepare did not block processing\n";
        p->~GranularProcessor();
        return false;
      }
    }
    if (!large.intact() || !small.intact()) {
      std::cerr << "undersized profile damaged guard\n";
      p->~GranularProcessor();
      return false;
    }
    p->~GranularProcessor();
  }
  // Explicitly reject the tempting 40,960-byte stereo-4096 base allocation:
  // it has no room for even one texture, let alone two magnitude textures + phase.
  {
    GuardedBuffer channel0(40960);
    GuardedBuffer channel1(40960);
    void* buffers[2] = { channel0.data(), channel1.data() };
    size_t sizes[2] = { 40960, 40960 };
    clouds::PhaseVocoder vocoder;
    if (vocoder.Init(buffers, sizes, clouds::lut_sine_window_4096,
                     4096, 2, 16, 32000.0f)) {
      std::cerr << "unsafe 40,960-byte stereo 4096 profile was accepted\\n";
      return false;
    }
    if (!channel0.intact() || !channel1.intact()) {
      std::cerr << "40,960-byte rejection damaged a buffer guard\\n";
      return false;
    }
  }
  std::cout << "PASS compact profile: 16 mode/quality cases, switching, freeze, limits, guards, fail-closed, 40,960-byte rejection\\n";
  return true;
#endif
}

static void WriteU16(std::ofstream& f, uint16_t v) {
  char b[2] = { static_cast<char>(v), static_cast<char>(v >> 8) };
  f.write(b, 2);
}
static void WriteU32(std::ofstream& f, uint32_t v) {
  char b[4] = { static_cast<char>(v), static_cast<char>(v >> 8),
                static_cast<char>(v >> 16), static_cast<char>(v >> 24) };
  f.write(b, 4);
}

static bool RenderWav(const std::string& path) {
#ifdef RIC_COMPACT_PROFILE
  const size_t large_size = 86144, small_size = 32768;
#else
  const size_t large_size = 118784, small_size = 65408;
#endif
  GuardedBuffer large(large_size), small(small_size);
  alignas(16) uint8_t storage[sizeof(GranularProcessor)];
  memset(storage, 0, sizeof(storage));
  GranularProcessor* p = new (storage) GranularProcessor();
  p->Init(large.data(), large_size, small.data(), small_size);
  p->set_quality(0);  // stereo, full 32 kHz / 16-bit quality
  p->set_playback_mode(clouds::PLAYBACK_MODE_SPECTRAL);
  SetParameters(p->mutable_parameters());
  Parameters* params = p->mutable_parameters();
  params->position = 0.5f;
  params->size = 0.5f;
  params->pitch = 0.0f;
  params->density = 0.4949495f;  // refresh_rate=0.5, deterministic phase history
  params->texture = 0.5f;
  params->dry_wet = 0.99f;
  params->feedback = 0.0f;
  params->reverb = 0.0f;
  p->Prepare();
#ifdef RIC_COMPACT_PROFILE
  if (!ProcessorReady(p)) {
    std::cerr << "compact stereo Spectral 2048 did not prepare\n";
    p->~GranularProcessor();
    return false;
  }
#endif

  const uint32_t sample_rate = 32000;
  const uint32_t frames = sample_rate * 4;
  std::vector<int16_t> samples(static_cast<size_t>(frames) * 2);
  ShortFrame in[clouds::kMaxBlockSize], out[clouds::kMaxBlockSize];
  uint64_t offset = 0;
  for (uint32_t done = 0; done < frames; done += clouds::kMaxBlockSize) {
    FillInput(in, clouds::kMaxBlockSize, offset);
    p->Process(in, out, clouds::kMaxBlockSize);
    for (size_t i = 0; i < clouds::kMaxBlockSize; ++i) {
      samples[(static_cast<size_t>(done) + i) * 2] = out[i].l;
      samples[(static_cast<size_t>(done) + i) * 2 + 1] = out[i].r;
    }
    offset += clouds::kMaxBlockSize;
    p->Prepare();
  }

  std::ofstream f(path.c_str(), std::ios::binary);
  if (!f) {
    p->~GranularProcessor();
    return false;
  }
  const uint32_t data_bytes = frames * 2 * 2;
  f.write("RIFF", 4); WriteU32(f, 36 + data_bytes); f.write("WAVE", 4);
  f.write("fmt ", 4); WriteU32(f, 16); WriteU16(f, 1); WriteU16(f, 2);
  WriteU32(f, sample_rate); WriteU32(f, sample_rate * 4);
  WriteU16(f, 4); WriteU16(f, 16);
  f.write("data", 4); WriteU32(f, data_bytes);
  for (size_t i = 0; i < samples.size(); ++i) WriteU16(f, static_cast<uint16_t>(samples[i]));
  f.close();
  const bool ok = large.intact() && small.intact();
  p->~GranularProcessor();
  return ok && f.good();
}

int main(int argc, char** argv) {
  if (argc == 3 && std::string(argv[1]) == "--render") {
    if (!RenderWav(argv[2])) return 2;
    std::cout << "WAV written at same fixed gain: " << argv[2] << "\n";
    return 0;
  }
  if (argc == 2 && std::string(argv[1]) == "--self-test") {
    return RunCompactMatrix() ? 0 : 1;
  }
  std::cerr << "usage: clouds_host_test --self-test | --render output.wav\n";
  return 2;
}
