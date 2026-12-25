/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* FELUCCA: one compilation unit (the HAL is header-only). Each file uses what the files above it
 * define, so the order matters. */

/* ---------------------------------------------------- build options --- */
/* build.py: FELUCCA_<NAME>=0 / 1 in the environment overrides these. Elsewhere: FELUCCA_SLICE, FELUCCA_FM4
 * (core.h: the SLICE engine, the DIGITAL engine), FELUCCA_ICONS (icons.c, the parameter icons; on by default),
 * FELUCCA_OTA_RAMONLY (ota.c). */
#ifndef FELUCCA_MARBLES_TIMING_DIAG
#define FELUCCA_MARBLES_TIMING_DIAG 0
#endif
#ifndef FELUCCA_RINGS_BENCH_DIAG
#define FELUCCA_RINGS_BENCH_DIAG 0
#endif
#ifndef FELUCCA_RINGS_BENCH_PACKED24
#define FELUCCA_RINGS_BENCH_PACKED24 0
#endif
#ifndef FELUCCA_REVERB_BENCH_DIAG
#define FELUCCA_REVERB_BENCH_DIAG 0
#endif
#ifndef FELUCCA_STACK_WATERMARK_DIAG
#define FELUCCA_STACK_WATERMARK_DIAG 0 /* diagnostic-only CPU0 supervisor-stack high-water mark */
#endif
#ifndef FELUCCA_RIC
#define FELUCCA_RIC 0          /* link Rings/Clouds C ABI for memory diagnostics; no audio route */
#endif
#ifndef FELUCCA_RIC_RUNTIME
#define FELUCCA_RIC_RUNTIME 0  /* opt-in two-live-part runtime; keep off until every runtime consumer is gated */
#endif
#ifndef FELUCCA_RIC_AUDIO_POLL_DIAG
#define FELUCCA_RIC_AUDIO_POLL_DIAG 0 /* Harbor-only, exclusive polled DMA service */
#endif
#if FELUCCA_RIC_AUDIO_POLL_DIAG && (!FELUCCA_RIC_PANEL_DRY_DIAG || !FELUCCA_RIC_PANEL_POLL_DIAG || !FELUCCA_RIC_PANEL_DIAG || !FELUCCA_RIC_RUNTIME)
#error "Polled audio diagnostic requires the TIMER4-polled dry Rings profile"
#endif
#ifndef FELUCCA_FLASH
#define FELUCCA_FLASH 1          /* flash driver + storage.c: settings, projects, user presets */
#endif
#ifndef FELUCCA_OTA
#define FELUCCA_OTA 1            /* M-UPGRADE update entry and the editor SysEx; needs FELUCCA_FLASH */
#endif
#ifndef FELUCCA_OTA_DRYRUN
#define FELUCCA_OTA_DRYRUN 0     /* 1 = stage, ask "success", then undo: no record, no reset */
#endif
#ifndef FELUCCA_CDC
#define FELUCCA_CDC 1            /* USB CDC-ACM serial console */
#endif
#ifndef FELUCCA_UAC
#define FELUCCA_UAC 1            /* USB audio input: the master output, 16-bit stereo 44.1 kHz (usb.c) */
#endif
#ifndef FELUCCA_UAC_AS_FIRST
#define FELUCCA_UAC_AS_FIRST 1   /* bsp/chip/usb.c (off there by default): the audio streaming interface first in the AC
                                  * collection, as since 1.5.1 (#67: macOS) */
#endif
#ifndef FELUCCA_UAC_MIDI_LAST
#define FELUCCA_UAC_MIDI_LAST 1  /* bsp/chip/usb.c (off there by default): the audio streaming interface right after the
                                  * audio control one and MIDI last, the collection in that order (#67: macOS 13 .. 15 show
                                  * no audio device while MIDI is interface 1, whatever the collection's order; MIDI stays
                                  * in the collection for Linux). It replaces FELUCCA_UAC_AS_FIRST. 0: 1.5.1 .. 1.8's layout */
#endif
#ifndef FELUCCA_UAC_TONE
#define FELUCCA_UAC_TONE 0       /* bench: the USB input sends test triangles instead of the music */
#endif
#ifndef FELUCCA_UART
#define FELUCCA_UART 1           /* TRS MIDI IN on UART1 / PH8 */
#endif
#ifndef FELUCCA_ID
#define FELUCCA_ID "FM-1_900"    /* package identity (build.py: the .fwsc marker string) */
#endif
#ifndef FELUCCA_CPU2
#define FELUCCA_CPU2 1           /* 1 (1.6.1): the second core is built in and renders some parts when MENU > SYSTEM >
                                  * 2ND CORE is ON (BETA; OFF by default: one core, as 1.6; bsp/chip/fm1_cpu1.h, fx.c
                                  * mix_block). 0 (FELUCCA_CPU2=0 build.py): none of it (no core 1 stack, waiting loop,
                                  * buffers or menu row). (The same default: core.h) */
#endif
#define FM1_CPU1 FELUCCA_CPU2      /* felucca-bsp chip/fm1_cpu1.h: the second core is built in (fm1_irq.h hands its
                                    * faults to it); every reset holds it first either way (chip/fm1_sys.h) */
#define FM1_CPU1_FALLBACK 1        /* a misread, a fault or a late job: core 1 retired, one core until power-off (and
                                    * main.c turns 2ND CORE off), not a restart: as Felucca's own second core did */
#define FM1_CRASH_CTX_N 1u         /* chip/fm1_irq.h: the registers of the last crash only (80 B of .noinit; four would
                                    * not fit beside the project slots) */
#ifndef FELUCCA_VERSION
#define FELUCCA_VERSION "v1.8.3" /* shown in the menu, the console and the editor; build.py --release X.Y */
#endif
#if FELUCCA_OTA && !FELUCCA_FLASH
#error "FELUCCA_OTA needs FELUCCA_FLASH"
#endif

/* ------------------------------------------------------------- HAL --- */
#include <stdint.h>
#include "fm1_time.h"
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
#if FELUCCA_CPU2
#include "fm1_cpu1.h"
#define C1_ON() fm1_cpu1_on                  /* fx.c mix_block: a second core is answering */
#define C1_RUN(fn, arg) fm1_cpu1_run(fn, arg)
static __attribute__((noinline)) int c1_wait(void) { return fm1_cpu1_wait(); }   /* out of line: its retirement
                                                 * path (chip/fm1_cpu1.h fm1_cpu1_retire) stays out of the audio ISR */
#define C1_WAIT() c1_wait()
#endif
#include "keytouch.h"        /* 1.8 AFTERTOUCH: the scan's hooks (MPL-2.0, from fm1-base), before fm1_input.h */
#include "fm1_input.h"
#include "fm1_timer.h"
#include "fm1_audio.h"
#include "fm1_adc.h"
#include "fm1_lcd_hw.h"
#include "felucca_tables.h"      /* generated by build.py (tools/gen_tables.py) */

/* ----------------------------------------------------- base, display --- */
#include "../bsp/chip/libc.c"
#include "lcd.c"
#include "gfx.c"

/* ----------------------------------------------------------- sound --- */
#include "core.h"
#include "engines.c"             /* dsp.c, the eng_*.c files, the factory patterns */
#include "params.c"
#include "mod.c"               /* the modulation matrix, used by voice.c and fx.c */
#include "voice.c"
#include "fx.c"

/* ------------------------------------------------- MIDI, sequencer --- */
/* High-resolution stamps parallel the BSP's 64-entry MIDI ring. TIMER4
 * runs at 24 MHz. USB is stamped when its 2 kHz poll reads EP1; TRS when
 * the UART parser completes a message. */
static volatile uint32_t ric_midi_in_ticks[64];
static volatile uint32_t ric_audio_block_start_ticks;
#define usb_poll ric_usb_poll_raw
#include "../bsp/chip/usb.c"
#undef usb_poll
static void usb_poll(void)
{
    uint32_t first = mi_w;
    uint32_t last, stamp;
    ric_usb_poll_raw();
    last = mi_w;
    stamp = fm1_ticks();
    while (first != last) {
        ric_midi_in_ticks[first % 64u] = stamp;
        first++;
    }
}
#if FELUCCA_UART
#include "midi_uart.c"
#endif
#include "song_chain.c"
#include "seq.c"
#include "audio.c"

/* -------------------------------------------------------------- UI --- */
#include "panel.c"
#include "ui.c"
#include "menu_items.c"          /* MENU's rows and settings (ui_menu.c, editor_menu.c) */
#include "icons.c"               /* parameter icons (FELUCCA_ICONS), used by ui_draw.c */
#include "ui_graph.c"
#if FELUCCA_RIC_RUNTIME
static void ric_ui_input(uint32_t pressed, uint32_t notes);
static void ric_ui_draw(void);
static void ric_ui_leds(void);
static void ric_ui_init(void);
static void ric_ui_publish(void);
#endif
#include "ui_draw.c"
#include "ui_menu.c"
#include "ui_input.c"
#include "ui_layer.c"              /* the quick layers (FX GLO SCL EDIT REC held; SEQ TOOLS: ui_tools.c) */

#if FELUCCA_RIC_RUNTIME
#include "ric_ui.c"
#endif

/* --------------------------------------------- storage, update, editor --- */
#if FELUCCA_FLASH
#include "fm1_flash.h"
#include "storage_hw.c"
#include "storage.c"
#endif
#include "upreset.c"             /* user presets (RAM mirror; flash with FELUCCA_FLASH) */
#include "project.c"
#if FELUCCA_OTA
#include "../bsp/chip/ota.c"
#include "ota_hw.c"
#include "editor.c"              /* web editor SysEx (needs the OTA SysEx plumbing) */
#endif
#if FELUCCA_CDC
#if FELUCCA_MARBLES_TIMING_DIAG
#include "../../tests/marbles_pi32v2_timing_probe.c"
#endif
#include "console.c"
#endif
#include "keytouch.c"           /* 1.8 AFTERTOUCH: the keys' pressure (MPL-2.0, from fm1-base) */
#include "master.c"              /* the MASTER pot (#137: read before the audio starts) */
#if FELUCCA_RINGS_BENCH_DIAG
#include "../../tests/rings_benchmark_diag.c"
#endif
#if FELUCCA_REVERB_BENCH_DIAG
#include "../../tests/rings_stereo_reverb_benchmark_diag.c"
#endif
#include "main.c"
