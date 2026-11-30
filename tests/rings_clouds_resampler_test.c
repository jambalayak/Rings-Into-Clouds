/* SPDX-License-Identifier: GPL-3.0-only
 * Host verification of the fixed-point stereo Rings <-> Clouds FIRs.
 * Not connected to the firmware audio route.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_clouds_resampler.h"
#define PI 3.14159265358979323846
#define CHECK(x, label) do { if (!(x)) { fprintf(stderr,"FAIL: %s (line %d)\n",label,__LINE__); return 1; } } while (0)
static double down_amplitude(double f) {
    ric_clouds_resampler_t s; ric_clouds_stereo_frame_t out[2]; double re=0,im=0; uint32_t n=0;
    ric_clouds_resampler_reset(&s);
    for(uint32_t i=0;i<80000u;++i) { int16_t x=(int16_t)lrint(20000*sin(2*PI*f*i/44117.64705882353));
        if(ric_clouds_downsample_step(&s,x,x,out)&&i>1000u) { double a=2*PI*f*n/32000.; re+=out[0].left*cos(a); im-=out[0].left*sin(a); ++n; } }
    return 2*hypot(re,im)/n/20000.;
}
static double up_amplitude(double fi,double fo) {
    ric_clouds_resampler_t s; ric_clouds_stereo_frame_t out[2]; double re=0,im=0; uint32_t n=0;
    ric_clouds_resampler_reset(&s);
    for(uint32_t i=0;i<80000u;++i) { int16_t x=(int16_t)lrint(20000*sin(2*PI*fi*i/32000.)); uint32_t count=ric_clouds_upsample_step(&s,x,x,out);
        for(uint32_t j=0;j<count;++j) if(i>1000u) { double a=2*PI*fo*n/44117.64705882353; re+=out[j].left*cos(a); im-=out[j].left*sin(a); ++n; } }
    return 2*hypot(re,im)/n/20000.;
}
static int16_t reference_convolve(const ric_clouds_resampler_t *state, uint16_t newest,
                                    const int16_t *coefficients, int reverse, uint32_t channel) {
    int64_t accumulator = 0;
    for (uint32_t tap = 0; tap < RIC_CLOUDS_FIR_TAPS; ++tap) {
        uint32_t index = ((uint32_t)newest + 1u + tap) % RIC_CLOUDS_FIR_TAPS;
        uint32_t coefficient = reverse ? RIC_CLOUDS_FIR_TAPS - 1u - tap : tap;
        accumulator += (int32_t)state->history[index][channel] * coefficients[coefficient];
    }
    return ric_clouds_resampler_saturate_q15(accumulator);
}
static int test_convolution_reference(void) {
    ric_clouds_resampler_t state;
    ric_clouds_resampler_reset(&state);
    for (uint32_t i = 0; i < RIC_CLOUDS_FIR_TAPS; ++i) {
        state.history[i][0] = (int16_t)((i * 1877u + 7919u) & 0xffffu);
        state.history[i][1] = (int16_t)(-state.history[i][0]);
    }
    for (uint32_t newest = 0; newest < RIC_CLOUDS_FIR_TAPS; ++newest) {
        for (uint32_t bank = 0; bank < 2u; ++bank) {
            uint32_t rows = bank ? RIC_CLOUDS_UP_PHASES : RIC_CLOUDS_DOWN_PHASES;
            const int16_t (*fir)[RIC_CLOUDS_FIR_TAPS] =
                bank ? RIC_CLOUDS_UP_FIR : RIC_CLOUDS_DOWN_FIR;
            for (uint32_t row = 0; row < rows; ++row) {
                for (int reverse = 0; reverse <= 1; ++reverse) {
                    for (uint32_t channel = 0; channel < 2u; ++channel) {
                        int16_t actual = ric_clouds_resampler_convolve(
                            &state, (uint16_t)newest, fir[row], reverse, channel);
                        int16_t expected = reference_convolve(
                            &state, (uint16_t)newest, fir[row], reverse, channel);
                        if (actual != expected) {
                            fprintf(stderr,
                                "FAIL: FIR reference mismatch (newest=%u row=%u reverse=%d channel=%u)\\n",
                                newest, row, reverse, channel);
                            return 0;
                        }
                    }
                }
            }
        }
    }
    return 1;
}
int main(void) {
    CHECK(test_convolution_reference(), "optimized FIR matches modulo reference sample-for-sample");
    ric_clouds_resampler_t down,up; ric_clouds_stereo_frame_t out[2]; uint32_t nd=0,nu=0;
    ric_clouds_resampler_reset(&down); ric_clouds_resampler_reset(&up);
    for(uint32_t block=0;block<10000u;++block) for(uint32_t i=0;i<128u;++i) {
        nd+=ric_clouds_downsample_step(&down,12000,-12000,out);
        if(block<2125u || (block==2125u && i<100u)) nu+=ric_clouds_upsample_step(&up,12000,-12000,out);
    }
    CHECK(nd==1280000u*272u/375u,"downsample count across 128-frame halves");
    CHECK(down.phase==(1280000u*272u)%375u,"downsample phase across blocks");
    CHECK(nu==272100u*375u/272u,"upsample count across 128-frame schedule");
    CHECK(up.phase==(272100u*375u)%272u,"upsample phase across blocks");
    ric_clouds_resampler_reset(&down); ric_clouds_resampler_reset(&up); nd=0; nu=0;
    for(uint32_t i=0;i<375u*100u;++i) nd+=ric_clouds_downsample_step(&down,10000,-10000,out);
    for(uint32_t i=0;i<272u*100u;++i) nu+=ric_clouds_upsample_step(&up,10000,-10000,out);
    CHECK(nd==27200u && nu==37500u,"both ratios over 100 rational periods");
    CHECK(out[0].left>9950 && out[0].right< -9950,"stereo polarity retained");
    CHECK(fabs(20*log10(down_amplitude(1000)))<0.05,"downsample 1 kHz gain");
    CHECK(fabs(20*log10(down_amplitude(12000)))<0.2,"downsample 12 kHz passband");
    CHECK(20*log10(down_amplitude(16000))< -65,"downsample alias rejection at 16 kHz");
    CHECK(20*log10(down_amplitude(17000))< -65,"downsample 17 kHz alias folds to 15 kHz");
    CHECK(fabs(20*log10(up_amplitude(12000,12000)))<0.2,"upsample 12 kHz passband");
    CHECK(20*log10(up_amplitude(12000,20000))< -65,"upsample 20 kHz image rejection");
    puts("PASS: stereo Q15 FIRs, both exact ratios, 128-frame schedule, passband and stopband"); return 0;
}
