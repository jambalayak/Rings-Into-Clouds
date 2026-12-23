/* SPDX-License-Identifier: GPL-3.0-only
 * Compile-only target stack probe for the dormant owner-stream consumer.
 * This function is never linked into the diagnostic firmware or executed.
 */
#include "rings_owner_stream_bridge.h"

extern "C" __attribute__((noinline)) int32_t ric_owner_stream_stack_probe(
    ric::rings_event::OwnerStream* stream,
    const ric::rings_event::OwnerStreamOps* ops,
    ric_rings_performance_t* performance,
    const ric_rings_patch_t* patch,
    const float* input,
    uint32_t input_frames,
    ric_rings_event_storage_t* storage,
    float* out,
    float* aux,
    uint32_t output_capacity) {
  return ric::rings_event::OwnerStreamProcess(
      stream, ops, performance, patch, input, input_frames,
      storage, out, aux, output_capacity);
}
