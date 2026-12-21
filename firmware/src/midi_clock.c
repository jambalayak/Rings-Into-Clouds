/* SPDX-License-Identifier: GPL-3.0-only
 * Adapted from MIDI clock contributions by ChanceTheMaker and keremimo (2026).
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Audio ISR state. Musical position is advanced in fixed GRID units while
 * pulse interpolation uses the same 24 MHz TIMER4 timestamps as audio blocks.
 * Millisecond time remains for the six-pulse BPM estimator and loss watchdog. */
#define MIDI_CLOCK_TIMER_HZ 24000000u
#define MIDI_CLOCK_MIN_INTERVAL_TICKS (8u * (MIDI_CLOCK_TIMER_HZ / 1000u))
#define MIDI_CLOCK_MAX_INTERVAL_TICKS (80u * (MIDI_CLOCK_TIMER_HZ / 1000u))

static struct {
    uint32_t last_ms, start_ms, tempo_ms;
    uint8_t mode, tempo_valid, tempo_n;
    ric_midi_clock_sample_phase_t phase;
} midi_clock;

static uint32_t midi_clock_nominal_interval_ticks(void)
{
    return (uint32_t)(((uint64_t)beat_samples() * MIDI_CLOCK_TIMER_HZ) /
                      ((uint64_t)FS * 24u));
}

static __attribute__((noinline)) void midi_clock_transport(
    uint32_t status, uint32_t ms, uint32_t ticks)
{
    uint32_t nominal = midi_clock_nominal_interval_ticks();
    if (status == 0xFAu) {                         /* Start: step zero */
        ric_midi_clock_sample_phase_start(
            &midi_clock.phase, MIDI_CLOCK_GRID / 24u, nominal);
        midi_clock.tempo_valid = 0u;
        midi_clock.start_ms = ms;
        seq_start();
    } else if (status == 0xFBu) {                  /* Continue: preserve the step */
        ric_midi_clock_sample_phase_continue(
            &midi_clock.phase, MIDI_CLOCK_GRID / 24u, nominal);
        midi_clock.tempo_valid = 0u;
        midi_clock.start_ms = ms;
        if (!song.playing)
            motion_begin();
        song.playing = 1;
    } else if (status == 0xFCu) {
        seq_stop();
    }
    (void)ticks; /* transport boundary is carried by the following first pulse */
}

static uint32_t midi_clock_scale(uint32_t value, uint32_t new_period, uint32_t old_period)
{
    return (uint32_t)(((uint64_t)value * new_period + old_period / 2u) / old_period);
}

static uint32_t midi_clock_period(uint32_t quarter, uint32_t div)
{
    return div < 6u ? quarter / DIV_DEN[div] : div < 10u ? quarter << (div - 5u) : quarter / DIV_DEN[div % 6u];
}

static uint32_t midi_clock_scale_phase(uint32_t value, uint32_t new_period, uint32_t old_period, midi_grid_t *grid)
{
    return ric_midi_grid_scale_phase(value, new_period, old_period, &grid->remainder);
}

static __attribute__((noinline)) void midi_clock_pulse(
    uint32_t ms, uint32_t ticks)
{
    if (!midi_clock.tempo_valid) {
        midi_clock.tempo_valid = 1;
        midi_clock.tempo_ms = ms;
        midi_clock.tempo_n = 0;
    } else if (++midi_clock.tempo_n == 6u) {
        uint32_t dt = ms - midi_clock.tempo_ms;
        midi_clock.tempo_ms = ms;
        midi_clock.tempo_n = 0;
        /* Six clocks are a quarter of a beat. Reject gaps and corrupt bursts. */
        if (dt >= 62u && dt <= 375u) {
            uint32_t old_beat = beat_samples(), new_beat = (uint32_t)FS * dt / 250u;
            if (song.playing && new_beat != old_beat) {
                uint32_t i;
                /* Preserve each track's fractional step phase when the master
                 * changes tempo. The next pulse then lands on its new boundary. */
                for (i = 0; i < NTRK; i++) {
                    uint32_t div = (uint32_t)trk[i].p[P_SDIV];
                    uint32_t old_period = midi_clock_period(old_beat, div), new_period = midi_clock_period(new_beat, div);
                    if (trk[i].seq_pos < 0x7FFFFFFFu)
                        trk[i].seq_pos = midi_clock_scale_phase(trk[i].seq_pos, new_period, old_period, &midi_seq_grid[i]);
                    if (trk[i].seq_off)
                        trk[i].seq_off = midi_clock_scale(trk[i].seq_off, new_period, old_period);
                    if (trk[i].nd_late)
                        trk[i].nd_late = midi_clock_scale(trk[i].nd_late - 1u, new_period, old_period) + 1u;
                    if (trk[i].nd_early)
                        trk[i].nd_early = midi_clock_scale(trk[i].nd_early - 1u, new_period, old_period) + 1u;
                    div = (uint32_t)trk[i].p[P_ARATE];
                    old_period = midi_clock_period(old_beat, div); new_period = midi_clock_period(new_beat, div);
                    if (trk[i].arp_pos < 0xFFFFFFFu)
                        trk[i].arp_pos = midi_clock_scale_phase(trk[i].arp_pos, new_period, old_period, &midi_arp_grid[i]);
                    if (trk[i].arp_off)
                        trk[i].arp_off = midi_clock_scale(trk[i].arp_off, new_period, old_period);
                }
                if (clk_pos != CLK_START)
                    clk_pos = midi_clock_scale_phase(clk_pos, new_beat / 4u, old_beat / 4u, &midi_click_grid);
                beat_pos = midi_clock_scale_phase(beat_pos, new_beat, old_beat, &midi_beat_grid);
            }
            midi_beat_samples = new_beat;
            song.g[G_BPM] = (int16_t)clamp((int32_t)((15000u + dt / 2u) / dt), 40, 240);
        }
    }
    if (song.playing) {
        if (!midi_clock.phase.have_pulse) {
            /* Enter a fresh start before later clocks in the same queue are
             * consumed; the start sentinel must not discard their progress. */
            for (uint32_t i = 0; i < NTRK; i++) {
                seq_tick(&trk[i], 0);
                if (trk[i].arp_pos == 0xFFFFFFFu) arp_step(&trk[i], 0, 0);
            }
        }
        ric_midi_clock_sample_phase_pulse_filtered(
            &midi_clock.phase, ticks,
            MIDI_CLOCK_MIN_INTERVAL_TICKS, MIDI_CLOCK_MAX_INTERVAL_TICKS);
    }
    midi_clock.last_ms = ms;
}

static uint32_t midi_clock_advance(uint32_t now_ticks)
{
    return ric_midi_clock_sample_phase_advance(&midi_clock.phase, now_ticks);
}
