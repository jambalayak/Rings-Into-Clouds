/* SPDX-License-Identifier: GPL-3.0-only
 * CPU1-only scratch reserved for the single Rings stereo render consumer.
 * Storage is allocated in POOL and consumed only by the CPU1 Rings mixer branch.
 */
#ifndef RIC_RINGS_STEREO_SCRATCH_H
#define RIC_RINGS_STEREO_SCRATCH_H

#include <stdint.h>

#define RIC_RINGS_STEREO_SCRATCH_FRAMES 130u

#ifdef __cplusplus
extern "C" {
#endif
extern int32_t ric_rings_stereo_mid_scratch[RIC_RINGS_STEREO_SCRATCH_FRAMES];
extern int32_t ric_rings_stereo_side_scratch[RIC_RINGS_STEREO_SCRATCH_FRAMES];
#ifdef __cplusplus
}
#endif

#endif
