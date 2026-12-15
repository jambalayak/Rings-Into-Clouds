/* SPDX-License-Identifier: GPL-3.0-only
 * Portable range-overlap checks for fixed audio buffers.
 */
#ifndef RIC_RINGS_BUFFER_RANGES_H
#define RIC_RINGS_BUFFER_RANGES_H
#include <stddef.h>
#include <stdint.h>

/* Treat address arithmetic overflow as overlap/invalid. */
static inline int ric_rings_buffer_ranges_overlap(const void *a, size_t a_bytes,
                                                  const void *b, size_t b_bytes)
{
    uintptr_t ap, bp;
    if (!a_bytes || !b_bytes) return 0;
    if (!a || !b) return 1;
    ap = (uintptr_t)a; bp = (uintptr_t)b;
    if (a_bytes > UINTPTR_MAX - ap || b_bytes > UINTPTR_MAX - bp) return 1;
    return ap < bp + b_bytes && bp < ap + a_bytes;
}
#endif
