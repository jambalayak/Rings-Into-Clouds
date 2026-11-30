/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: firmware-facing native project transaction boundary.
 * These entry points stage/apply the two-part runtime bundle but do not
 * replace the legacy project flash format or its UI workflows. */
#ifndef RIC_PROJECT_RUNTIME_LIVE_H
#define RIC_PROJECT_RUNTIME_LIVE_H
#include "project_bundle.h"
int ric_project_runtime_capture_live(ric_project_bundle_state_t *out);
int ric_project_runtime_apply_live(const ric_project_bundle_state_t *state);
#endif
