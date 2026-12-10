// SPDX-License-Identifier: GPL-3.0-only
// Five-model x three-polyphony float-reference comparison for compact delay storage.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>

extern "C" {
void ric_float_init(int, int, float, float, float, float, float, int);
void ric_compact_init(int, int, float, float, float, float, float, int);
void ric_float_process(const float*, float*, float*, size_t, int, uint32_t);
void ric_compact_process(const float*, float*, float*, size_t, int, uint32_t);
size_t ric_float_part_size();
size_t ric_compact_part_size();
void ric_compact_reset_stats();
uint64_t ric_compact_saturations();
float ric_compact_max_abs_delay();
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

void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}
}

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  FILE* csv = std::fopen(argv[1], "w");
  if (!csv) return 3;
  std::fprintf(csv, "model,polyphony,note,profile,seconds,snr_db,rms_ratio,rms_error,max_abs_error,delay_saturations,max_abs_delay,reference_peak,compact_peak,reference_over_1,compact_over_1,samples\n");
  std::printf("Host sizeof(rings::Part): float=%lu compact=%lu bytes\n",
      static_cast<unsigned long>(ric_float_part_size()),
      static_cast<unsigned long>(ric_compact_part_size()));
  Require(ric_compact_part_size() < ric_float_part_size(),
          "compact Rings Part is not smaller than float reference");

  uint64_t total_saturations = 0;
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
          ric_compact_reset_stats();

          const uint64_t frames = static_cast<uint64_t>(profile.seconds * kRate);
          double error_energy = 0.0;
          double reference_energy = 0.0;
          double compact_energy = 0.0;
          float max_error = 0.0f;
          float reference_peak = 0.0f;
          float compact_peak = 0.0f;
          uint64_t reference_over_1 = 0;
          uint64_t compact_over_1 = 0;
          uint64_t samples = 0;
          uint32_t seed_base = 0x51A7C0DEu + static_cast<uint32_t>(
              model * 1009 + poly * 131 + ni * 37 + ci * 11);

          for (uint64_t offset = 0, block = 0; offset < frames;
               offset += kBlock, ++block) {
            const size_t n = static_cast<size_t>(
                std::min<uint64_t>(kBlock, frames - offset));
            float input[kBlock] = {};
            float reference_out[kBlock] = {}, reference_aux[kBlock] = {};
            float compact_out[kBlock] = {}, compact_aux[kBlock] = {};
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
            ric_compact_process(input, compact_out, compact_aux, n, strum, seed);

            for (size_t i = 0; i < n; ++i) {
              const float ref_values[2] = {reference_out[i], reference_aux[i]};
              const float compact_values[2] = {compact_out[i], compact_aux[i]};
              for (int channel = 0; channel < 2; ++channel) {
                const float a = ref_values[channel];
                const float b = compact_values[channel];
                Require(std::isfinite(a) && std::isfinite(b),
                        "non-finite sample in float or compact render");
                const float error = a - b;
                error_energy += static_cast<double>(error) * error;
                reference_energy += static_cast<double>(a) * a;
                compact_energy += static_cast<double>(b) * b;
                max_error = std::max(max_error, std::fabs(error));
                reference_peak = std::max(reference_peak, std::fabs(a));
                compact_peak = std::max(compact_peak, std::fabs(b));
                if (std::fabs(a) > 1.0f) ++reference_over_1;
                if (std::fabs(b) > 1.0f) ++compact_over_1;
                ++samples;
              }
            }
          }

          const uint64_t saturations = ric_compact_saturations();
          const float max_abs_delay = ric_compact_max_abs_delay();
          total_saturations += saturations;
          const double snr = 10.0 * std::log10(
              reference_energy / (error_energy + 1.0e-30));
          const double rms_ratio = std::sqrt(
              compact_energy / (reference_energy + 1.0e-30));
          const double rms_error = std::sqrt(
              error_energy / static_cast<double>(samples));
          std::fprintf(csv,
              "%d,%d,%d,%s,%.3f,%.4f,%.8f,%.9g,%.9g,%llu,%.9g,%.9g,%.9g,%llu,%llu,%llu\n",
              model, poly, note, profile.name, profile.seconds, snr, rms_ratio,
              rms_error, max_error,
              static_cast<unsigned long long>(saturations), max_abs_delay,
              reference_peak, compact_peak,
              static_cast<unsigned long long>(reference_over_1),
              static_cast<unsigned long long>(compact_over_1),
              static_cast<unsigned long long>(samples));
          std::printf("model=%d poly=%d note=%d profile=%s SNR=%.2f dB RMS-ratio=%.4f sat=%llu max-delay=%.5f\n",
              model, poly, note, profile.name, snr, rms_ratio,
              static_cast<unsigned long long>(saturations), max_abs_delay);
        }
      }
    }
  }
  std::fclose(csv);
  std::printf("Total compact delay saturations: %llu\n",
      static_cast<unsigned long long>(total_saturations));
  Require(total_saturations == 0,
          "compact delay storage saturated in at least one test case");
  return 0;
}
