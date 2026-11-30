/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: project/runtime boundary adapter.
 *
 * The ordinary-firmware C state is authoritative for front-panel edits and
 * native project capture. DSP mailbox submission remains a separate gate.
 */
#ifndef RIC_RINGS_PROJECT_ADAPTER_H
#define RIC_RINGS_PROJECT_ADAPTER_H
#include "rings_clouds_control_state.h"

static inline int ric_rings_project_capture(ric_rings_project_state_t *state)
{
    return ric_rings_control_state_get(state);
}

static inline int ric_rings_project_apply(const ric_rings_project_state_t *state)
{
    if (!ric_rings_project_valid(state))
        return 0;
    return ric_rings_control_state_set(state);
}
#endif
