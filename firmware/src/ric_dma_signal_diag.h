/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef RIC_DMA_SIGNAL_DIAG_H
#define RIC_DMA_SIGNAL_DIAG_H
#include <stdint.h>

/* Count only halves with nonzero Rings output (never the PLAY probe).
 * A pending signal is resolved once: successful final ownership check and
 * ACK, or discard. No reads of DMA-owned memory, no DSP mutations. */
typedef struct {
    uint32_t rendered, published, discarded;
    uint32_t pending_peak, published_peak;
} ric_dma_signal_diag_t;

static inline void ric_dma_signal_resolve(ric_dma_signal_diag_t *s, int committed)
{
    if (!s->pending_peak) return;
    if (committed) {
        ++s->published;
        if (s->pending_peak > s->published_peak)
            s->published_peak = s->pending_peak;
    } else {
        ++s->discarded;
    }
    s->pending_peak = 0u;
}

static inline void ric_dma_signal_rendered(ric_dma_signal_diag_t *s, uint32_t peak)
{
    /* Defensive: replacing unresolved staging is a discard, not a publish. */
    ric_dma_signal_resolve(s, 0);
    if (peak) {
        ++s->rendered;
        s->pending_peak = peak;
    }
}

/* Runtime arithmetic smoke check, compiled with the application's actual
 * C float flags. Exact binary fractions avoid tolerance or FMA ambiguity.
 * This is not an interrupt context preservation or DSP equivalence test. */
static __attribute__((noinline)) uint32_t ric_c_float_runtime_probe(void)
{
    volatile float a = 1.25f, b = -2.5f, c = 0.5f;
    volatile float product = a * b;
    volatile float sum = product + c;
    volatile float quotient = sum / c;
    union { float f; uint32_t u; } bits;
    bits.f = quotient;
    return bits.u == 0xc0a80000u && (int32_t)quotient == -5;
}
#endif
