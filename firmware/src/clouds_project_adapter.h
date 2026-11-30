/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: atomic Clouds project/runtime boundary adapter.
 * Captures and applies params, mode and bypass as one coherent C ABI snapshot.
 */
#ifndef RIC_CLOUDS_PROJECT_ADAPTER_H
#define RIC_CLOUDS_PROJECT_ADAPTER_H
#include "clouds_project_codec.h"

static inline int ric_clouds_project_capture(ric_clouds_project_state_t *state)
{
    ric_clouds_state_t live;
    ric_clouds_project_state_t staged;
    if (!state || ric_clouds_get_state(&live) != 0)
        return 0;
    staged.params = live.params;
    staged.mode = (uint8_t)live.options.mode;
    staged.bypass = (uint8_t)live.options.bypass;
    staged.quality = 0u;
    if (!ric_clouds_project_valid(&staged))
        return 0;
    *state = staged;
    return 1;
}

static inline int ric_clouds_project_apply(const ric_clouds_project_state_t *state)
{
    ric_clouds_state_t live;
    if (!ric_clouds_project_valid(state))
        return 0;
    live.params = state->params;
    live.options.mode = state->mode;
    live.options.bypass = state->bypass;
    return ric_clouds_set_state(&live) == 0;
}
#endif
