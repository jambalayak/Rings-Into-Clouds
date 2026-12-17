// SPDX-License-Identifier: GPL-3.0-only
// Five-model x three-polyphony comparison of two 16-bit delay formats to float Rings.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>

extern "C" {
void ric_float_init(int, int, float, float, float, float, float, int);
void ric_compact_init(int, int, float, float, float, float, float, int);
void ric_half_init(int, int, float, float, float, float, float, int);
void ric_float_process(const float*, float*, float*, size_t, int, uint32_t);
void ric_compact_process(const float*, float*, float*, size_t, int, uint32_t);
void ric_half_process(const float*, float*, float*, size_t, int, uint32_t);
size_t ric_float_part_size();
size_t ric_compact_part_size();
size_t ric_half_part_size();
void ric_compact_reset_stats();
uint64_t ric_compact_saturations();
float ric_compact_max_abs_delay();
void ric_half_reset_stats();
uint64_t ric_half_saturations();
float ric_half_max_abs_delay();
}

namespace {
const size_t kBlock = 24;
const double kRate = 24000000.0 / 544.0;
struct Profile {
  const char* name;
  float structure, brightness, damping, position;
  double seconds;
  bool external;
};
const Profile kProfiles[] = {
  {"neutral", 0.50f, 0.50f, 0.50f, 0.50f, 1.25, false},
  {"dark", 0.18f, 0.12f, 0.72f, 0.10f, 1.25, false},
  {"bright", 0.86f, 0.96f, 0.30f, 0.90f, 1.25, false},
  {"long_decay", 0.55f, 0.78f, 0.995f, 0.55f, 6.0, false},
  {"loud_external", 0.70f, 0.92f, 0.55f, 0.45f, 1.25, true}
};
const int kNotes[] = {36, 60, 84};
const int kPolyphony[] = {1, 2, 4};

struct Metrics {
  double error_energy, reference_energy, compact_energy;
  float max_error, reference_peak, compact_peak;
  uint64_t samples, compact_over_1;
  Metrics() : error_energy(0.0), reference_energy(0.0),
      compact_energy(0.0), max_error(0.0f), reference_peak(0.0f),
      compact_peak(0.0f), samples(0), compact_over_1(0) {}
  void Add(float reference, float compact) {
    if (!std::isfinite(reference) || !std::isfinite(compact)) {
      std::fprintf(stderr, "FAIL: non-finite sample in delay comparison\n");
      std::exit(1);
    }
    const float error = reference - compact;
    error_energy += static_cast<double>(error) * error;
    reference_energy += static_cast<double>(reference) * reference;
    compact_energy += static_cast<double>(compact) * compact;
    max_error = std::max(max_error, std::fabs(error));
    reference_peak = std::max(reference_peak, std::fabs(reference));
    compact_peak = std::max(compact_peak, std::fabs(compact));
    if (std::fabs(compact) > 1.0f) ++compact_over_1;
    ++samples;
  }
  double Snr() const {
    return 10.0 * std::log10(reference_energy / (error_energy + 1.0e-30));
  }
  double RmsRatio() const {
    return std::sqrt(compact_energy / (reference_energy + 1.0e-30));
  }
  double RmsError() const {
    return std::sqrt(error_energy / static_cast<double>(samples));
  }
};
}

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  FILE* csv = std::fopen(argv[1], "w");
  if (!csv) return 3;
  std::fprintf(csv,
      "model,polyphony,note,profile,seconds,"
      "qn_snr_db,qn_rms_ratio,qn_rms_error,qn_max_error,qn_saturations,qn_max_abs_delay,"
      "half_snr_db,half_rms_ratio,half_rms_error,half_max_error,half_saturations,half_max_abs_delay,"
      "reference_peak,qn_peak,half_peak,qn_over_1,half_over_1,samples\n");
  std::printf("Host sizeof(rings::Part): float=%lu QN=%lu binary16=%lu bytes\n",
      static_cast<unsigned long>(ric_float_part_size()),
      static_cast<unsigned long>(ric_compact_part_size()),
      static_cast<unsigned long>(ric_half_part_size()));
  if (!(ric_compact_part_size() < ric_float_part_size() &&
        ric_half_part_size() < ric_float_part_size())) {
    std::fprintf(stderr, "FAIL: compact Parts are not smaller than float reference\n");
    return 1;
  }

  uint64_t total_qn_saturations = 0;
  uint64_t total_half_saturations = 0;
  for (int model = 0; model < 5; ++model) {
    for (size_t pi = 0; pi < sizeof(kPolyphony) / sizeof(kPolyphony[0]); ++pi) {
      const int poly = kPolyphony[pi];
      for (size_t ni = 0; ni < sizeof(kNotes) / sizeof(kNotes[0]); ++ni) {
        for (size_t ci = 0; ci < sizeof(kProfiles) / sizeof(kProfiles[0]); ++ci) {
          const Profile& profile = kProfiles[ci];
          const int note = kNotes[ni];
          ric_float_init(model, poly, profile.structure, profile.brightness,
                         profile.damping, profile.position,
                         static_cast<float>(note), profile.external ? 1 : 0);
          ric_compact_init(model, poly, profile.structure, profile.brightness,
                           profile.damping, profile.position,
                           static_cast<float>(note), profile.external ? 1 : 0);
          ric_half_init(model, poly, profile.structure, profile.brightness,
                        profile.damping, profile.position,
                        static_cast<float>(note), profile.external ? 1 : 0);
          ric_compact_reset_stats();
          ric_half_reset_stats();

          const uint64_t frames = static_cast<uint64_t>(profile.seconds * kRate);
          Metrics qn, half;
          const uint32_t seed_base = 0x51A7C0DEu + static_cast<uint32_t>(
              model * 1009 + poly * 131 + ni * 37 + ci * 11);

          for (uint64_t offset = 0, block = 0; offset < frames;
               offset += kBlock, ++block) {
            const size_t n = static_cast<size_t>(
                std::min<uint64_t>(kBlock, frames - offset));
            float input[kBlock] = {};
            float reference_out[kBlock] = {}, reference_aux[kBlock] = {};
            float qn_out[kBlock] = {}, qn_aux[kBlock] = {};
            float half_out[kBlock] = {}, half_aux[kBlock] = {};
            if (profile.external) {
              for (size_t i = 0; i < n; ++i) {
                const double t = static_cast<double>(offset + i) / kRate;
                input[i] = 0.92f * std::sin(static_cast<float>(
                    2.0 * 3.14159265358979323846 * 173.0 * t));
              }
            }
            const int strum = offset == 0 ? 1 : 0;
            const uint32_t seed = seed_base + static_cast<uint32_t>(block);
            ric_float_process(input, reference_out, reference_aux, n, strum, seed);
            ric_compact_process(input, qn_out, qn_aux, n, strum, seed);
            ric_half_process(input, half_out, half_aux, n, strum, seed);

            for (size_t i = 0; i < n; ++i) {
              const float ref_values[2] = {reference_out[i], reference_aux[i]};
              const float qn_values[2] = {qn_out[i], qn_aux[i]};
              const float half_values[2] = {half_out[i], half_aux[i]};
              for (int channel = 0; channel < 2; ++channel) {
                qn.Add(ref_values[channel], qn_values[channel]);
                half.Add(ref_values[channel], half_values[channel]);
              }
            }
          }

          const uint64_t qn_sat = ric_compact_saturations();
          const uint64_t half_sat = ric_half_saturations();
          const float qn_max = ric_compact_max_abs_delay();
          const float half_max = ric_half_max_abs_delay();
          total_qn_saturations += qn_sat;
          total_half_saturations += half_sat;
          std::fprintf(csv,
              "%d,%d,%d,%s,%.3f,"
              "%.4f,%.8f,%.9g,%.9g,%llu,%.9g,"
              "%.4f,%.8f,%.9g,%.9g,%llu,%.9g,"
              "%.9g,%.9g,%.9g,%llu,%llu,%llu\n",
              model, poly, note, profile.name, profile.seconds,
              qn.Snr(), qn.RmsRatio(), qn.RmsError(), qn.max_error,
              static_cast<unsigned long long>(qn_sat), qn_max,
              half.Snr(), half.RmsRatio(), half.RmsError(), half.max_error,
              static_cast<unsigned long long>(half_sat), half_max,
              qn.reference_peak, qn.compact_peak, half.compact_peak,
              static_cast<unsigned long long>(qn.compact_over_1),
              static_cast<unsigned long long>(half.compact_over_1),
              static_cast<unsigned long long>(qn.samples));
          std::printf("model=%d poly=%d note=%d profile=%s QN=%.2fdB/sat%llu HALF=%.2fdB/sat%llu\n",
              model, poly, note, profile.name, qn.Snr(),
              static_cast<unsigned long long>(qn_sat), half.Snr(),
              static_cast<unsigned long long>(half_sat));
        }
      }
    }
  }
  std::fclose(csv);
  std::printf("Total QN saturations: %llu; binary16 overflow events: %llu\n",
      static_cast<unsigned long long>(total_qn_saturations),
      static_cast<unsigned long long>(total_half_saturations));
  return total_half_saturations == 0 ? 0 : 1;
}
