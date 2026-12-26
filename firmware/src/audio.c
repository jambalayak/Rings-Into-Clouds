/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* I2S output (ALNK0 -> external codec) and the
 * audio ISR: per half buffer, blocks of CTL samples: mix_block (fx.c: events ->
 * each synth part -> dist -> level / pan -> sends -> buses -> master) -> USB audio (uac_tap) -> the metronome's
 * click (click.c, the DAC only) -> 24-bit stereo. */
/* registers: bsp/boards/fm1/fm1_audio.h */
#define HALF_WORDS (HALF_FRAMES * 2u)
#define DAC_TICKS 544u            /* TIMER4 ticks per I2S frame (24 MHz / 44,117.6 Hz) */
#define CPU_AVG (4096u / HALF_FRAMES)   /* halves the load meter averages: ~93 ms whatever the half */
#define OUT_SHIFT 7               /* Q15 -> 24-bit, -6 dBFS ceiling (M0f ran clean at -18 dBFS) */
#include "rings_stereo_render.h"
#include "rings_audio_q15_overlay.h"
#ifndef FELUCCA_RIC_PANEL_DIAG
#define FELUCCA_RIC_PANEL_DIAG 0
#endif
#if FELUCCA_RIC_PANEL_DIAG && FELUCCA_RIC_RUNTIME
/* Volatile keeps the normal render path linked for a controlled comparison.
 * The diagnostic never changes the flag at runtime. */
static volatile uint8_t ric_panel_diag = 1u;
#endif
_Static_assert(CTL == RIC_AUDIO_Q15_MAX_FRAMES,
               "FM-1 audio block must match the bounded Q15 effect scratch");
#ifndef RIC_AUDIO_BLOCK_START_TICKS
#define RIC_AUDIO_BLOCK_START_TICKS() fm1_ticks()
#endif

#if FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME
typedef union {
    int32_t words[2u * HALF_WORDS];
    ric_audio_q15_overlay_t blocks[2u * HALF_FRAMES / CTL];
} ric_audio_dma_overlay_t;
static ric_audio_dma_overlay_t abuf __attribute__((aligned(4)));
_Static_assert(sizeof(ric_audio_q15_overlay_t) == 2u * CTL * sizeof(int32_t),
               "each DMA sub-block must be one typed Q15 overlay");
_Static_assert(sizeof(ric_audio_dma_overlay_t) == 2u * HALF_WORDS * sizeof(int32_t),
               "typed DMA overlay must preserve the original buffer size");
_Static_assert((HALF_FRAMES % CTL) == 0u,
               "I2S half must contain whole effect sub-blocks");
#else
static int32_t abuf[2u * HALF_WORDS] __attribute__((aligned(4)));
#endif

/* diagnostics, kept across resets and UBOOT entry: read with `fm1t memr` */
#define DBG_MAGIC 0x44424731u                       /* "DBG1" */
struct felucca_dbg {
    uint32_t magic, halves, max_us, nested, in_audio, late, timer_irqs, ui_frames;
    uint32_t last_us, cpu_q8, boots;
    uint32_t stage, page, home;           /* where the main loop is (breadcrumbs) */
    uint32_t prev_stage, prev_page, prev_home, prev_rst, prev_frames;   /* as found at boot */
} felucca_dbg __attribute__((section(".noinit")));
static volatile uint32_t audio_halves, audio_max_us;
static volatile uint32_t t5_nested_ticks;              /* TIMER4 ticks TIMER5 spent nested in this ISR (main.c) */
static uint32_t audio_cpu_rem;                         /* keep the fractional IIR step: no low-load bias */

#if FELUCCA_UAC
/* bsp/chip/usb.c uac_tap takes the samples as the I2S does (24-bit); here they are still Q15: up for it and back
 * (exact), only while a computer records (out of line: the audio ISR's own loops stay as they were) */
static __attribute__((noinline)) void uac_tap_q15(int32_t *out, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < 2u * n; i++)
        out[i] *= 256;
    uac_tap(out, n);
    for (i = 0; i < 2u * n; i++)
        out[i] >>= 8;
}
#endif

#ifndef FELUCCA_RIC_PERF_DAC_ONLY
#define FELUCCA_RIC_PERF_DAC_ONLY 0
#endif
#if FELUCCA_RIC_PERF_DAC_ONLY && !FELUCCA_RIC_AUDIO_POLL_DIAG
#error "DAC-only benchmark requires exclusive polled dry diagnostic"
#endif
#if FELUCCA_RIC_PANEL_DRY_DIAG
static volatile uint8_t ric_dry_dac_probe;
static volatile uint32_t ric_dry_dac_peak;
#if FELUCCA_RIC_PERF_EXCITE && FELUCCA_RIC_AUDIO_POLL_DIAG
#include "ric_dma_signal_diag.h"
static ric_dma_signal_diag_t ric_dry_dma_signal;
static uint32_t ric_dry_render_signal_peak, ric_dry_float_probe_ok;
#endif
static volatile uint32_t ric_dry_irq_entries, ric_dry_half_entries, ric_dry_audio_entries;
static volatile uint32_t ric_dry_pending_seen, ric_dry_audio_init_stage;
/* Main-loop observations only: distinct from ISR-owned counters above. */
static uint8_t ric_dry_dma_cfg, ric_dry_raw_pending, ric_dry_dma_halves, ric_dry_irq_pending;
#endif

static void audio_block(
#if FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME
    ric_audio_q15_overlay_t *overlay,
#else
    int32_t *out,
#endif
    uint32_t n)       /* mix, master reverb, USB, then Q15 -> 24 bit */
{
    uint32_t i;
#if FELUCCA_RIC_PANEL_DRY_DIAG
    ++ric_dry_audio_entries;
#endif
#if FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME
    int32_t *out = overlay ? overlay->mix_words : 0;
    if (!out)
        return;
#endif
#if FELUCCA_RIC_PANEL_DIAG && FELUCCA_RIC_RUNTIME
    /* Keep ALNK0/DMA acknowledgements and TIMER5 scanning alive, but do not
     * run the sequencer or DSP while isolating main-context panel response. */
    if (ric_panel_diag
#if FELUCCA_RIC_PANEL_DRY_DIAG
        && !ric_dry_panel_diag
#endif
    ) {
        for (i = 0; i < 2u * n; ++i) out[i] = 0;
        return;
    }
#endif
#if FELUCCA_RIC_PERF_DAC_ONLY
    /* Separate boot-only diagnostic: no frozen live owner/tail state to
     * resume. PLAY emits exactly the existing quiet DAC probe waveform. */
    {
        static uint32_t phase;
        const uint32_t started = fm1_ticks();
        const uint8_t active = !!ric_dry_dac_probe;
        for (i = 0; i < n; ++i) {
            int32_t sample = active ? ((phase++ & 32u) ? 512 : -512) : 0;
            out[2u * i] = out[2u * i + 1u] = sample * (1 << OUT_SHIFT);
        }
        /* The probe is exactly +/-512 Q15 while active; measure its known
         * generated word magnitude without a second scan of the half. */
        if (active && n && ric_dry_dac_peak < 512u * (1u << OUT_SHIFT))
            ric_dry_dac_peak = 512u * (1u << OUT_SHIFT);
        ric_perf_record(&ric_dry_perf_windows[ric_dry_profile_enabled][active],
                        0u, fm1_ticks() - started);
        return;
    }
#endif
    ric_audio_block_start_ticks = RIC_AUDIO_BLOCK_START_TICKS();
    mix_block(out, n);
#if FELUCCA_RIC_PANEL_DRY_DIAG
    if (ric_dry_panel_diag) {
        /* The dry mixer already applied master protection. Send only to the
         * DAC, without reverb staging, USB audio, scope or click work. */
        /* Hold PLAY for a quiet DAC-only probe, bypassing the Rings mixer.
         * No persistent setting, and release immediately restores dry audio. */
        if (ric_dry_dac_probe) {
            static uint32_t phase;
            for (i = 0; i < n; ++i) {
                int32_t sample = (phase & 32u) ? 512 : -512;
                ++phase;
                out[2u * i] = out[2u * i + 1u] = sample;
            }
        }
        for (i = 0; i < 2u * n; ++i) {
            out[i] *= 1 << OUT_SHIFT;
            if (!ric_dry_dac_probe) {
                uint32_t sample = (uint32_t)out[i];
                uint32_t magnitude = out[i] < 0 ? 0u - sample : sample;
                if (magnitude > ric_dry_dac_peak) ric_dry_dac_peak = magnitude;
#if FELUCCA_RIC_PERF_EXCITE && FELUCCA_RIC_AUDIO_POLL_DIAG
                if (magnitude > ric_dry_render_signal_peak)
                    ric_dry_render_signal_peak = magnitude;
#endif
            }
        }
#if FELUCCA_RIC_AUDIO_POLL_DIAG
        if (ric_dry_last_valid && !ric_dry_dac_probe) {
            uint32_t elapsed = fm1_ticks() - ric_audio_block_start_ticks;
            ric_perf_record(&ric_dry_perf_windows[ric_dry_profile_enabled][!!ric_dry_active],
                            ric_dry_last_dsp, elapsed);
#if FELUCCA_RIC_PERF_EXCITE
            if (ric_bench_last_class < RIC_PERF_LANE_CLASSES)
                ric_perf_record_lane(&ric_bench_lane_windows[ric_bench_last_class],
                                     ric_dry_last_dsp, elapsed, ric_dry_stage_total);
#endif
        }
#endif
        return;
    }
#endif
#if FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME
    /* The union is a real DMA sub-block object; no aliasing cast or new
     * scratch allocation is needed. Reverb is master-bus, after both tracks. */
    if (ric_audio_q15_overlay_pack(overlay, n) == 0) {
        ric_stereo_q15_buffer_t *q15 = ric_audio_q15_overlay_buffer(overlay);
        /* Independent master send return is handled in mix_block. */
        (void)q15;
        (void)ric_audio_q15_overlay_expand(overlay, n);
    }
#endif
#if FELUCCA_UAC
    if (uac.feed)                                       /* the USB audio input: the same master output */
        uac_tap_q15(out, n);
#endif
    if (fx_usb_fixed)                                   /* USB LEVEL FIXED: USB took the full level, the DAC */
        usb_fixed_dac(out, n);                          /* (speaker, headphones) gets MASTER's (fx.c) */
    if (!scope_mix)                                     /* the HOME scope (SCOPE OUT): the music, before the click */
        for (i = 1; i < n; i += 2u)                     /* (MIX: fx.c mix_block took it) */
            scope_buf[scope_w++ & (SCOPE_N - 1u)] = (int16_t)out[2u * i];
    click_render(out, n);                               /* the metronome (click.c): the DAC only, not USB */
    for (i = 0; i < n; i++) {
        out[2u * i] *= 1 << OUT_SHIFT;
        out[2u * i + 1u] *= 1 << OUT_SHIFT;
    }
}

/* Overload: two halves in a row above 85 % (the render plus TIMER5 nested in it), fade one voice over the
 * next block, and one more each half while it lasts. Keep each part's
 * lowest POLY note and MONO / LEGATO / UNISON lead, as the shared budget does. */
static volatile uint8_t shed_req;
static uint8_t shed_over;                              /* bit k: the half k halves ago was over 85 % */
#define SHED_TICKS ((HALF_FRAMES * 1000000u / FS) * 85u / 100u * FM1_TICKS_PER_US)   /* 85 % of a half */
static uint32_t shed_count;

/* end of a half: all = its ticks, TIMER5 nested in it included -> the render alone in us. The deadline sees
 * both; shed after 2 overloaded halves in a row (out of line: keeps the ISR's render loops as they were) */
static __attribute__((noinline)) uint32_t shed_check(uint32_t all)
{
    shed_over = (uint8_t)(shed_over << 1 | (all > SHED_TICKS));
    if ((shed_over & 3u) == 3u)
        shed_req = 1;
    return (all - t5_nested_ticks) / FM1_TICKS_PER_US;
}

static void shed_voice(void)
{
    uint32_t p, i;
    voice_t *best = 0;
#if FELUCCA_RIC_RUNTIME
    for (p = 0; p < NPART_LIVE; p++) {
        track_t *t = &trk[live_project_track(p)];
        for (i = 0; i < NVOICE; i++) {
            voice_t *v = &t->v[i];
            if (v->active && !v->gate && v->stage != 4u && (!best || v->env < best->env))
                best = v;
        }
    }
#else
    for (p = 0; p < NPART; p++)
        for (i = 0; i < NVOICE; i++) {
            voice_t *v = &trk[p].v[i];
            if (v->active && !v->gate && v->stage != 4u && (!best || v->env < best->env))
                best = v;
        }
#endif
    if (best) {
        voice_kill(best);
        shed_count++;
        return;
    }
#if FELUCCA_RIC_RUNTIME
    for (p = 0; p < NPART_LIVE; p++) {
        const track_t *t = &trk[live_project_track(p)];
#else
    for (p = 0; p < NPART; p++) {
        const track_t *t = &trk[p];
#endif
        uint32_t mode = trk_vmode(t), low = mode == V_POLY ? lowest_held(t) : 0u;
        for (i = 0; i < NVOICE; i++) {
            voice_t *v = &trk[(uint32_t)(t - trk)].v[i];
            if (v->active && v->gate && v->stage != 4u &&
                ((mode == V_POLY && i != low) || (mode != V_POLY && i > 0u))) {
                if (!best || v->age < best->age)
                    best = v;
            }
        }
    }
    if (best) {
        voice_kill(best);
        shed_count++;
    }
}

void fm1_alnk0_irq(void)                       /* via isr_alnk0 (bsp/chip/fm1_isr.S) */
{
#if FELUCCA_RIC_AUDIO_POLL_DIAG
    /* Unexpected IRQ must never contend with the main-loop buffer owner. */
    ++ric_dry_irq_entries;
    fm1_irq_mask(FM1_IRQ_ALNK0);
    return;
#else
    uint8_t p;
    uint32_t t0;
    felucca_dbg.in_audio = 1;                   /* first: TIMER5 nests from here on (main.c) */
    p = fm1_audio_pending();
#if FELUCCA_RIC_PANEL_DRY_DIAG
    ++ric_dry_irq_entries;
    ric_dry_pending_seen |= p;
#endif
    t0 = fm1_ticks();
    t5_nested_ticks = 0;
    fm1_audio_ack_aux(p);
    if (p & FM1_AUDIO_HALF) {
        uint32_t half = fm1_audio_free_half(), b, us;
#if FELUCCA_RIC_PANEL_DRY_DIAG
        ++ric_dry_half_entries;
#endif
#if FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME
        uint32_t block_base = half * (HALF_FRAMES / CTL);
#else
        int32_t *o = &abuf[half * HALF_WORDS];
#endif
        if (shed_req) {
            shed_req = 0;
            shed_voice();
        }
#if FELUCCA_UAC
        uac_render_start();
#endif
        for (b = 0; b < HALF_FRAMES; b += CTL) {
#ifdef FM1_INPUT_LAT
            kb_out_tick = t0 + (HALF_FRAMES + b) * DAC_TICKS;   /* when this block plays (seq.c kb_lat) */
#endif
#if FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME
            audio_block(&abuf.blocks[block_base + b / CTL], CTL);
#else
            audio_block(o + 2u * b, CTL);
#endif
        }
        fm1_audio_ack_half();
        audio_halves++;
        us = shed_check(fm1_ticks() - t0);
        if (us > audio_max_us)
            audio_max_us = us;
        {
            uint32_t load = song.cpu_q8 * (CPU_AVG - 1u) + (us * 256u) / (HALF_FRAMES * 1000000u / FS) + audio_cpu_rem;
            song.cpu_q8 = load / CPU_AVG;
            audio_cpu_rem = load % CPU_AVG;
        }
        if (fm1_audio_free_half() != half)
            felucca_dbg.late++;                         /* the DMA moved on while we rendered */
        felucca_dbg.halves++;
        felucca_dbg.last_us = us;
        if (us > felucca_dbg.max_us)
            felucca_dbg.max_us = us;
        felucca_dbg.cpu_q8 = song.cpu_q8;
    }
    felucca_dbg.in_audio = 0;
#endif
}
extern void isr_alnk0(void);

#if FELUCCA_RIC_PANEL_DRY_DIAG
#include "fm1_audio_diag.h"
/* Read-only, once per UI frame, independent of ALNK0 interrupt delivery.
 * CFG bits: run=1, length=2, address=4, vector=8, source enable/prio=16,
 * global ICFG enable=32. DMA reports sampled free-half bits (1/2/3);
 * RAW and IPND latch observed pending bits. Sampling can miss transients. */
static void ric_dry_sample_audio_entry(void)
{
#if FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME
    const int32_t *buf = abuf.words;
#else
    const int32_t *buf = abuf;
#endif
    fm1_audio_diag_sample(buf, HALF_WORDS, isr_alnk0, &ric_dry_dma_cfg,
                          &ric_dry_raw_pending, &ric_dry_dma_halves,
                          &ric_dry_irq_pending);
}
#endif

#if FELUCCA_RIC_AUDIO_POLL_DIAG
#if !FELUCCA_RIC_EVENT_STAGING || !FELUCCA_RIC_RUNTIME
#error "Polled audio diagnostic requires typed Rings DMA blocks"
#endif
#include "ric_audio_poll_gate.h"
#define RIC_POLL_HALF_TICKS (HALF_FRAMES * DAC_TICKS)
/* Scale the estimated publication reserve with the half size. NOT a
 * measured hardware WCET; the per-control-block guard still applies. */
#define RIC_POLL_COPY_RESERVE (HALF_FRAMES * FM1_TICKS_PER_US)
#define RIC_POLL_RENDER_STAGE (HALF_FRAMES == 128u ? 20u : 60u)
#define RIC_POLL_COPY_STAGE (HALF_FRAMES == 128u ? 25u : 40u)
#define RIC_POLL_BLOCK_RESERVE (32u * FM1_TICKS_PER_US)
static ric_audio_q15_overlay_t ric_dry_poll_stage[HALF_FRAMES / CTL];
_Static_assert(sizeof(ric_dry_poll_stage) == HALF_WORDS * sizeof(int32_t),
               "staging must be exactly one DMA half");
static ric_audio_poll_clock_t ric_dry_poll_clock;
static uint32_t ric_dry_poll_late, ric_dry_poll_published, ric_dry_poll_prime;
static uint32_t ric_dry_scan_peak, ric_dry_scan_late;
#if FELUCCA_RIC_PANEL_POLL_DIAG
static void panel_poll_diag_scan(void);
#endif
static uint32_t ric_dry_poll_half_peak, ric_dry_poll_gap_peak;
static uint32_t ric_dry_ui_draw_peak;
/* Entry-to-entry peaks by main-context phase. A gap includes the prior
 * poll's work, so these are starvation indicators, not exclusive CPU time. */
enum { RIC_POLL_MAIN, RIC_POLL_CANVAS, RIC_POLL_SETUP, RIC_POLL_WAIT,
       RIC_POLL_IDLE, RIC_POLL_PHASE_COUNT };
static uint32_t ric_dry_phase_gap[RIC_POLL_PHASE_COUNT];
static uint8_t ric_dry_phase;
static uint32_t ric_dry_poll_previous;
static uint8_t ric_dry_poll_seen;

/* Bracket the MMIO sample: pre-read ticks bound the previous observation,
 * post-read ticks bound the current age. No new MMIO register assumptions. */
static inline uint32_t ric_dry_poll_observe(void)
{
    uint32_t before = fm1_ticks();
    uint32_t half = fm1_audio_free_half();
    uint32_t after = fm1_ticks();
    ric_audio_poll_observe(&ric_dry_poll_clock, half, before, after, RIC_POLL_HALF_TICKS);
    return half;
}

static inline int ric_dry_poll_can_publish(uint32_t half, uint32_t epoch,
                                          uint32_t reserve)
{
    uint32_t observed = ric_dry_poll_observe();
    return observed == half && ric_audio_poll_window(&ric_dry_poll_clock,
        half, epoch, fm1_ticks(), RIC_POLL_HALF_TICKS, reserve);
}

/* One-half render-ahead, exclusive main-context service. Commit the previous
 * render first, then fill the same staging storage for the next boundary.
 * A missed or ambiguous boundary discards staging rather than replaying it. */
static void ric_audio_poll_diag(void)
{
    static uint8_t last = RIC_AUDIO_POLL_NO_HALF;
    static uint8_t ready, source_half;
    static uint32_t source_epoch;
    uint32_t start = fm1_ticks();
    if (ric_dry_poll_seen) {
        uint32_t gap = start - ric_dry_poll_previous;
        if (gap > ric_dry_poll_gap_peak) ric_dry_poll_gap_peak = gap;
        if (gap > ric_dry_phase_gap[ric_dry_phase])
            ric_dry_phase_gap[ric_dry_phase] = gap;
    }
    ric_dry_poll_previous = start;
    ric_dry_poll_seen = 1u;

#if FELUCCA_RIC_PANEL_POLL_DIAG
    panel_poll_diag_scan();
#endif
    uint8_t p = fm1_audio_pending();
    uint32_t half = ric_dry_poll_observe();
    if (!(p & FM1_AUDIO_HALF)) return;
    if (!ric_audio_poll_accept(&last, half)) return;
    ric_dry_pending_seen |= p;
    ++ric_dry_half_entries;
    fm1_audio_ack_aux(p);

    uint32_t epoch = ric_dry_poll_clock.epoch_start;
    volatile uint32_t *breadcrumb = &felucca_dbg.stage;
    uint32_t prior_stage = *breadcrumb;
    if (!ric_dry_poll_can_publish(half, epoch, RIC_POLL_COPY_RESERVE))
        goto late;

    /* Only the immediately following half may consume this render. The
     * age bound also rejects an aliased half after multiple transitions. */
    int publish = ready && source_half != half && source_epoch != epoch &&
        fm1_ticks() - source_epoch < 2u * RIC_POLL_HALF_TICKS;
    *breadcrumb = 24u;
    for (uint32_t b = 0; b < HALF_FRAMES / CTL; ++b) {
        if (!ric_dry_poll_can_publish(half, epoch, RIC_POLL_BLOCK_RESERVE))
            goto late;
        *breadcrumb = RIC_POLL_COPY_STAGE + b;
        volatile int32_t *dst = abuf.blocks[half * (HALF_FRAMES / CTL) + b].mix_words;
        for (uint32_t w = 0; w < 2u * CTL; ++w)
            dst[w] = publish ? ric_dry_poll_stage[b].mix_words[w] : 0;
    }
    if (!publish && ready) ++ric_dry_poll_late;
    *breadcrumb = 29u;
    if (!ric_dry_poll_can_publish(half, epoch, 0u))
        goto late;
    fm1_audio_ack_half();
#if FELUCCA_RIC_PERF_EXCITE
    ric_dma_signal_resolve(&ric_dry_dma_signal, publish);
    ric_dry_render_signal_peak = 0u;
#endif
    ready = 0;
    if (publish) ++ric_dry_poll_published;
    else ++ric_dry_poll_prime;

    /* No DMA writes during synthesis. Observe each completed control block
     * so an overrun cannot hide a boundary merely by returning the same bit. */
    for (uint32_t b = 0; b < HALF_FRAMES / CTL; ++b) {
        *breadcrumb = RIC_POLL_RENDER_STAGE + b;
        audio_block(&ric_dry_poll_stage[b], CTL);
#if FELUCCA_RIC_PANEL_POLL_DIAG
        panel_poll_diag_scan();
#endif
        (void)ric_dry_poll_observe();
    }
    source_half = (uint8_t)half;
    source_epoch = epoch;
    ready = fm1_ticks() - epoch < 2u * RIC_POLL_HALF_TICKS;
#if FELUCCA_RIC_PERF_EXCITE
    ric_dma_signal_rendered(&ric_dry_dma_signal, ric_dry_render_signal_peak);
    if (!ready) ric_dma_signal_resolve(&ric_dry_dma_signal, 0);
#endif
    if (!ready) ++ric_dry_poll_late;
    goto timed;

late:
    /* A copy interrupted by DMA movement may be partial; do not ACK the
     * new pending half or replay the interrupted render. */
    ready = 0;
#if FELUCCA_RIC_PERF_EXCITE
    ric_dma_signal_resolve(&ric_dry_dma_signal, 0);
#endif
    ++ric_dry_poll_late;
timed:
    *breadcrumb = prior_stage;
    {
        uint32_t elapsed = fm1_ticks() - start;
        if (elapsed > ric_dry_poll_half_peak) ric_dry_poll_half_peak = elapsed;
    }
}

/* Poll at each boundary so elapsed time is attributed to the phase ending,
 * never retroactively to the phase about to begin. Same main context only. */
static void ric_audio_poll_phase(uint8_t next)
{
    ric_audio_poll_diag();
    ric_dry_phase = next;
}

#endif

static void audio_init(void)                   /* codec and ALNK0 bring-up (fm1_audio.h) */
{
    uint32_t i;
#if FELUCCA_RIC_PANEL_DRY_DIAG
    ric_dry_audio_init_stage = 1u;
#if FELUCCA_RIC_PERF_EXCITE && FELUCCA_RIC_AUDIO_POLL_DIAG
    ric_dry_float_probe_ok = ric_c_float_runtime_probe();
#endif
#endif
#if FELUCCA_RIC_EVENT_STAGING && FELUCCA_RIC_RUNTIME
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf.words[i] = 0;
    fm1_audio_init(abuf.words, HALF_WORDS, isr_alnk0, 3);
#else
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
    fm1_audio_init(abuf, HALF_WORDS, isr_alnk0, 3);
#endif
#if FELUCCA_RIC_AUDIO_POLL_DIAG
    fm1_irq_mask(FM1_IRQ_ALNK0); /* before global enable; sole owner is polling */
#endif
#if FELUCCA_RIC_PANEL_DRY_DIAG
    ric_dry_audio_init_stage = 2u;
#endif
}
