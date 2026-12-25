/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef RIC_AUDIO_POLL_GATE_H
#define RIC_AUDIO_POLL_GATE_H
#include <stdint.h>
#define RIC_AUDIO_POLL_NO_HALF 2u
/* Only call after a real peripheral half-pending observation. Do not infer
 * missed halves or replay ambiguous epochs if polling was delayed. */
static inline int ric_audio_poll_accept(uint8_t *last, uint32_t half)
{
    if (!last || half > 1u || *last > RIC_AUDIO_POLL_NO_HALF || *last == half)
        return 0;
    *last = (uint8_t)half;
    return 1;
}
#endif
