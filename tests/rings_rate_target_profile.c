/* SPDX-License-Identifier: GPL-3.0-only
 * PI32v2 resource probe for the standalone Rings streaming rate adapter.
 * Compile-only: no firmware link, audio route, package or hardware execution.
 */
#include "rings_rate_adapter.h"
#include "rings_rate_fir_q15.h"

static ric_rate_converter_t up_converter;
static ric_rate_converter_t down_converter;
static ric_rate_converter_t down_q15_converter;
static float input_left[RIC_RATE_MAX_INPUT_BLOCK];
static float input_right[RIC_RATE_MAX_INPUT_BLOCK];
static float rings_left[RIC_RATE_MAX_OUTPUT_BLOCK];
static float rings_right[RIC_RATE_MAX_OUTPUT_BLOCK];
static float fm_left[RIC_RATE_MAX_INPUT_BLOCK];
static float fm_right[RIC_RATE_MAX_INPUT_BLOCK];
static volatile float q15_output_sink;

__attribute__((noinline))
void ric_rate_probe_reset(void) {
  ric_rate_converter_init(&up_converter, 0u);
  ric_rate_converter_init(&down_converter, 1u);
  ric_rate_converter_init(&down_q15_converter, 1u);
}

__attribute__((noinline))
int32_t ric_rate_probe_up_block(uint32_t frames, uint32_t capacity) {
  return ric_rate_convert_block(&up_converter, input_left, input_right,
                                frames, rings_left, rings_right, capacity);
}

__attribute__((noinline))
int32_t ric_rate_probe_down_block(uint32_t frames, uint32_t capacity) {
  return ric_rate_convert_block(&down_converter, rings_left, rings_right,
                                frames, fm_left, fm_right, capacity);
}

__attribute__((noinline))
uint32_t ric_rate_probe_push_up(float left, float right) {
  float out_left[2], out_right[2];
  return ric_rate_converter_push(&up_converter, left, right,
                                 out_left, out_right);
}

__attribute__((noinline))
uint32_t ric_rate_probe_push_down(float left, float right) {
  float out_left[2], out_right[2];
  return ric_rate_converter_push(&down_converter, left, right,
                                 out_left, out_right);
}

__attribute__((noinline))
uint64_t ric_rate_probe_event(uint64_t frame, uint8_t direction) {
  return ric_rate_event_frame(frame, direction);
}

__attribute__((noinline))
uint32_t ric_rate_probe_push_down_q15(float left, float right) {
  float out_left[2], out_right[2];
  uint32_t count = ric_rate_q15_converter_push(&down_q15_converter, left, right,
                                               out_left, out_right);
  q15_output_sink = out_left[0] + out_right[0];
  return count;
}
