/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: ordinary-firmware control state, independent of DSP link.
 *
 * This is the front-panel/project-facing source of truth. It is deliberately
 * separate from the C++ DSP mailbox so the normal FM-1 image can edit and save
 * controls before the production DSP route is enabled. Access is main-loop
 * only; project capture/apply must exclude audio IRQs, and callers must not
 * read or write this state from an interrupt or concurrent task.
 */
#ifndef RIC_RINGS_CLOUDS_CONTROL_STATE_H
#define RIC_RINGS_CLOUDS_CONTROL_STATE_H

#include "rings_project_codec.h"
#include "clouds_project_codec.h"

#ifdef __cplusplus
extern "C" {
#endif

int ric_rings_control_state_get(ric_rings_project_state_t *state);
int ric_rings_control_state_set(const ric_rings_project_state_t *state);
int ric_clouds_control_state_get(ric_clouds_project_state_t *state);
int ric_clouds_control_state_set(const ric_clouds_project_state_t *state);

#ifdef __cplusplus
}
#endif
#endif
