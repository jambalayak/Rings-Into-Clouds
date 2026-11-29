/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: project/runtime boundary adapter.
 *
 * The codec state and the C ABI project-state record intentionally share one
 * fixed-width field definition. This adapter is the only project-layer entry
 * point: validate before submitting a complete snapshot to the audio mailbox.
 * It does not construct DSP objects or connect the audio graph.
 */
#ifndef RIC_RINGS_PROJECT_ADAPTER_H
#define RIC_RINGS_PROJECT_ADAPTER_H
#include "rings_clouds_abi.h"

static inline int ric_rings_project_capture(ric_rings_project_state_t *state)
{
    if (!state)
        return 0;
    return ric_rings_get_project_state(state) == 0;
}

static inline int ric_rings_project_apply(const ric_rings_project_state_t *state)
{
    if (!ric_rings_project_valid(state))
        return 0;
    return ric_rings_set_project_state(state) == 0;
}
#endif
