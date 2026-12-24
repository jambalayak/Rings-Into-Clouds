/* SPDX-License-Identifier: GPL-3.0-only
 * Disabled-gate CPU1 dispatch prototype.
 *
 * This helper is intentionally not called by fx.c or boot. It specifies the
 * caller contract: begin the modulation tick, run the owner stream, and only
 * expose workspace output to the mixer after a complete successful render.
 * On failure, partial workspace output is discarded and the caller closes the
 * modulation tick. The success consumer owns its normal modulation close.
 */
#ifndef RIC_RINGS_CPU1_DISPATCH_H
#define RIC_RINGS_CPU1_DISPATCH_H

#include "rings_owner_stream_bridge.h"

namespace ric {
namespace rings_event {

struct Cpu1DispatchOps {
  void (*begin_modulation)(void*);
  void (*close_modulation_on_error)(void*);
  /* On success this callback consumes the complete FM-rate output and closes
   * the modulation tick on both active and no-tail paths. */
  void (*consume_complete_output)(void*, const float*, const float*,
                                  uint32_t, bool);
};

inline int32_t OwnerStreamDispatchCpu1Prototype(
    OwnerStream* stream, const OwnerStreamOps* stream_ops,
    ric_rings_performance_t* performance, const ric_rings_patch_t* patch,
    const float* input, uint32_t input_frames,
    ric_rings_event_storage_t* storage, uint32_t output_capacity,
    const Cpu1DispatchOps* dispatch_ops, void* context) {
  if (!dispatch_ops || !dispatch_ops->begin_modulation ||
      !dispatch_ops->close_modulation_on_error ||
      !dispatch_ops->consume_complete_output)
    return -1;

  dispatch_ops->begin_modulation(context);
  const int32_t returned = OwnerStreamProcess(
      stream, stream_ops, performance, patch, input, input_frames,
      storage, output_capacity);
  if (returned < 0) {
    /* OwnerStreamProcess may have advanced DSP before faulting. Never pass
     * partially written workspace to the mixer or retry this stream. */
    dispatch_ops->close_modulation_on_error(context);
    return -1;
  }

  const ric_rings_event_workspace_t* workspace = &storage->workspace;
  dispatch_ops->consume_complete_output(
      context, workspace->rings_out, workspace->rings_aux,
      static_cast<uint32_t>(returned), OwnerStreamHasActiveOutput(stream));
  return returned;
}

}  // namespace rings_event
}  // namespace ric

#endif
