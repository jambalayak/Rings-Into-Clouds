/* SPDX-License-Identifier: GPL-3.0-only
 * Diagnostic-only cooperative wait for the existing LCD SPI DMA.
 * Keep the BSP's completion bit, timeout counter and pending clear.
 * No clock, SPI DMA configuration or register address is changed.
 */
#pragma once
#include <stdint.h>
#define RIC_LCD_SERVICE_TICKS (100u * FM1_TICKS_PER_US)
#define RIC_LCD_TIMEOUT_TICKS (250000u * FM1_TICKS_PER_US)
static void fm1_lcd_wait_cooperative(void (*service)(void))
{
    uint32_t start = fm1_ticks();
    uint32_t last = start - RIC_LCD_SERVICE_TICKS;
    uint32_t spins = 0u;
    while (!(FM1_LCD_SPI_CON & 0x8000u)) {
        uint32_t now = fm1_ticks();
        if (now - start >= RIC_LCD_TIMEOUT_TICKS || ++spins >= 4000000u) {
            ++fm1_lcd_timeouts;
            break;
        }
        if (now - last >= RIC_LCD_SERVICE_TICKS) {
            last = now;
            service();
        }
    }
    FM1_LCD_SPI_CON |= 0x4000u;
}
