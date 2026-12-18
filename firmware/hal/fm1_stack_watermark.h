/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* CPU0 supervisor-stack watermark primitives. Kept in HAL because this is
 * the only layer permitted to touch raw stack memory or issue csync. */
#pragma once
#include <stdint.h>

/* Bounds must be 4-byte aligned; the caller must exclude both guard bands. */
static inline void fm1_stack_watermark_fill(char *lo, char *top, uint32_t mark)
{
    volatile uint32_t *p = (volatile uint32_t *)lo;
    volatile uint32_t *end = (volatile uint32_t *)top;
    while (p < end)
        *p++ = mark;
    __asm__ volatile("csync" ::: "memory");
}

static inline uint32_t fm1_stack_watermark_used(const char *lo, const char *top,
                                                uint32_t mark)
{
    const volatile uint32_t *p = (const volatile uint32_t *)lo;
    const volatile uint32_t *end = (const volatile uint32_t *)top;
    while (p < end && *p == mark)
        p++;
    return (uint32_t)(end - p) * 4u;
}
