/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: project/runtime boundary adapter.
 * Ordinary-firmware control state is authoritative; DSP submission is gated.
 */
#ifndef RIC_CLOUDS_PROJECT_ADAPTER_H
#define RIC_CLOUDS_PROJECT_ADAPTER_H
#include "rings_clouds_control_state.h"

static inline int ric_clouds_project_capture(ric_clouds_project_state_t *state)
{
    return ric_clouds_control_state_get(state);
}

static inline int ric_clouds_project_apply(const ric_clouds_project_state_t *state)
{
    if (!ric_clouds_project_valid(state))
        return 0;
    return ric_clouds_control_state_set(state);
}
#endif
