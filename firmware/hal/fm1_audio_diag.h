/* SPDX-License-Identifier: GPL-3.0-only */
/* Read-only ALNK0/DMA diagnostic snapshot. No register writes or IRQ ack. */
#pragma once
#include "fm1_audio.h"

static inline void fm1_audio_diag_sample(const int32_t *buf, uint32_t half_words,
                                        void (*isr)(void), uint8_t *cfg_out,
                                        uint8_t *raw_pending, uint8_t *dma_halves,
                                        uint8_t *irq_pending)
{
    uint16_t con0 = FM1_ALNK_CON0;
    uint8_t cfg = 0u;
    if (con0 & 0x800u) cfg |= 1u;
    if (FM1_ALNK_LEN == half_words) cfg |= 2u;
    if (FM1_ALNK_ADR3 == (uint32_t)(uintptr_t)buf) cfg |= 4u;
    if (FM1_VEC[FM1_IRQ_ALNK0] == (uint32_t)(uintptr_t)isr) cfg |= 8u;
    if (((FM1_ICFG(FM1_IRQ_ALNK0) >> ((FM1_IRQ_ALNK0 & 7u) * 4u)) & 15u) == 7u)
        cfg |= 16u; /* priority 3, enable 1, as configured by fm1_audio_init */
    if (fm1_icfg() & 0x100u) cfg |= 32u;
    *cfg_out = cfg;
    *raw_pending |= fm1_audio_pending() & 0xF0u;
    *dma_halves |= (uint8_t)(1u << (((con0 >> 15) & 1u) ^ 1u));
    *irq_pending |= (uint8_t)((FM1_IPND(FM1_IRQ_ALNK0 >> 5) >>
        (FM1_IRQ_ALNK0 & 31u)) & 1u);
}
