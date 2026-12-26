/* SPDX-License-Identifier: GPL-3.0-only
 * RESONANT SKY: product UI for the FM-1 panel.
 *
 * This file is included into felucca.c after the low-level panel, graphics,
 * sequencer and parameter modules. Input and drawing stay in main context.
 */
#include "ric_ui_project_state.h"
#include "ric_ui_project_panel.h"

#define RIC_UI_RINGS_INK RGB(231, 158, 67)
#define RIC_UI_CLOUDS_INK RGB(83, 190, 160)
#define RIC_UI_MARBLES_INK RGB(169, 126, 220)
#define RIC_UI_DRUMS_INK RGB(205, 119, 76)
#define RIC_UI_ACCENT RGB(225, 183, 105)

static uint16_t ric_ui_page_ink(void)
{
    switch (ric_ui.page) {
    case RIC_UI_RINGS: return RIC_UI_RINGS_INK;
    case RIC_UI_CLOUDS: return RIC_UI_CLOUDS_INK;
    case RIC_UI_MARBLES: return RIC_UI_MARBLES_INK;
    case RIC_UI_DRUMS: return RIC_UI_DRUMS_INK;
    default: return RIC_UI_ACCENT;
    }
}

static void ric_ui_format_i32(char *out, int32_t value)
{
    char tmp[12];
    uint32_t n = 0, i;
    uint32_t v;
    if (value < 0) {
        *out++ = '-';
        v = (uint32_t)(-(int64_t)value);
    } else {
        v = (uint32_t)value;
    }
    do {
        tmp[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v && n < sizeof tmp);
    for (i = 0; i < n; ++i) out[i] = tmp[n - 1u - i];
    out[n] = 0;
}

static void ric_ui_format_percent(char *out, uint32_t value)
{
    ric_ui_format_i32(out, (int32_t)value);
    while (*out) ++out;
    *out++ = '%';
    *out = 0;
}

static void ric_ui_format_unit(char *out, float value)
{
    uint32_t pct = (uint32_t)(value * 100.0f + 0.5f);
    if (pct > 100u) pct = 100u;
    ric_ui_format_percent(out, pct);
}

static void ric_ui_append(char *out, uint32_t capacity, const char *suffix)
{
    uint32_t n, i = 0u;
    if (!capacity) return;
    n = 0u;
    while (n + 1u < capacity && out[n]) ++n;
    while (n + 1u < capacity && suffix[i]) out[n++] = suffix[i++];
    out[n] = 0;
}

static void ric_ui_set_page(uint8_t page)
{
    if (page >= RIC_UI_PAGE_COUNT) return;
    ric_ui.page = page;
    ric_ui.draw_dirty = 1u;
    ui.force = 1u;
    if (page == RIC_UI_RINGS) {
        ric_ui.active_track = 0u;
        song.sel = PROJ_TRACK_RINGS;
    } else if (page == RIC_UI_DRUMS) {
        ric_ui.active_track = 1u;
        song.sel = PROJ_TRACK_DRUMS;
    } else {
        song.sel = ric_ui.active_track ? PROJ_TRACK_DRUMS : PROJ_TRACK_RINGS;
    }
}

static void ric_ui_rings_knob(uint32_t knob, int32_t delta)
{
    if (!delta) return;
    switch (knob) {
    case 0:
        ric_ui.performance.tonic = (float)ric_ui_int_step(
            (int32_t)ric_ui.performance.tonic, delta,
            RIC_RINGS_PARAMETER_PITCH_MIN, RIC_RINGS_PARAMETER_PITCH_MAX);
        break;
    case 1:
        if (ric_ui.rings_model == 4u)
            ric_ui.performance.chord = ric_ui_chord_step(ric_ui.performance.chord, delta);
        else
            ric_ui.patch.structure = ric_ui_unit_step(ric_ui.patch.structure, delta);
        break;
    case 2: ric_ui.patch.brightness = ric_ui_unit_step(ric_ui.patch.brightness, delta); break;
    case 3: ric_ui.patch.damping = ric_ui_unit_step(ric_ui.patch.damping, delta); break;
    default: return;
    }
    ric_ui.rings_dirty = 1u;
}

static void ric_ui_clouds_knob(uint32_t knob, int32_t delta)
{
    if (!delta) return;
    if (ric_ui.clouds_bank == 0u) {
        switch (knob) {
        case 0: ric_ui.clouds.position = ric_ui_unit_step(ric_ui.clouds.position, delta); break;
        case 1: ric_ui.clouds.size = ric_ui_unit_step(ric_ui.clouds.size, delta); break;
        case 2:
            ric_ui.clouds.pitch = (float)ric_ui_int_step((int32_t)ric_ui.clouds.pitch,
                                                         delta, -48, 48);
            break;
        case 3: ric_ui.clouds.density = ric_ui_unit_step(ric_ui.clouds.density, delta); break;
        }
    } else {
        switch (knob) {
        case 0: ric_ui.clouds.texture = ric_ui_unit_step(ric_ui.clouds.texture, delta); break;
        case 1: ric_ui.clouds.dry_wet = ric_ui_unit_step(ric_ui.clouds.dry_wet, delta); break;
        case 2: ric_ui.clouds.stereo_spread = ric_ui_unit_step(ric_ui.clouds.stereo_spread, delta); break;
        case 3: ric_ui.clouds.feedback = ric_ui_unit_step(ric_ui.clouds.feedback, delta); break;
        }
    }
    ric_ui.clouds_dirty = 1u;
    ric_ui_clouds_apply();
}

static void ric_ui_marbles_knob(uint32_t knob, int32_t delta)
{
    if (!delta) return;
    (void)marbles_control_set(&marbles_ui, MARBLES_BANK_CLOCK,
                              (uint8_t)knob, delta * 512);
}

static void ric_ui_drums_knob(uint32_t knob, int32_t delta)
{
    track_t *t = ric_ui_drums_track();
    uint32_t lane = ric_ui_drum_lane(ric_ui.drums_bank, (uint8_t)knob);
    uint32_t p = P_LN0 + lane;
    if (!delta || lane >= 8u) return;
    t->p[p] = (int16_t)ric_ui_int_step(t->p[p], delta, 0, 127);
}

static void ric_ui_effects_knob(uint32_t knob, int32_t delta)
{
    if (!delta) return;
    if (ric_ui.effects_bank == 0u) {
        (void)ric_ui_reverb_send_step(knob, delta);
        return;
    }
    switch (knob) {
    case 0: ric_ui.reverb_feedback = ric_ui_q15_step(
                ric_ui.reverb_feedback, delta, RIC_REVERB_MAX_FEEDBACK_Q15); break;
    case 1: ric_ui.reverb_damping = ric_ui_q15_step(
                ric_ui.reverb_damping, delta, 32767u); break;
    case 2: ric_ui.reverb_mix = ric_ui_q15_step(
                ric_ui.reverb_mix, delta, 32767u); break;
    default: return;
    }
    ric_ui_reverb_apply();
}

static void ric_ui_input(uint32_t pressed, uint32_t notes)
{
    uint32_t id, b;
    int32_t knobs[4], select_delta, algo_delta, preset_delta;
    song.sel = ric_ui.active_track ? PROJ_TRACK_DRUMS : PROJ_TRACK_RINGS;
    /* The legacy page state is no longer authoritative for the keybed. */
    song.grid = ric_ui.active_track ? 1u : 0u;
    kb_mask = 0u;
    perf_mask = 0u;
    kb_lock = 0u;
    select_delta = panel_enc(EN_SELECT);
    algo_delta = panel_enc(EN_ALGO);
    preset_delta = panel_enc(EN_PRESET);
    for (id = 0; id < 4u; ++id) knobs[id] = panel_enc(EN_K1 + id);
#if FELUCCA_RIC_PANEL_DIAG
    /* PLAY cannot be serviced with events_block intentionally suspended. */
#if FELUCCA_RIC_PANEL_DRY_DIAG
    ric_dry_dac_probe = (fm1_in.buttons & (1u << panel.btn[B_PLAY])) != 0u;
#endif
    if (pressed & (1u << panel.btn[B_PLAY])) {
        pressed &= ~(1u << panel.btn[B_PLAY]);
#if FELUCCA_RIC_PANEL_DRY_DIAG
        ui_message("DAC TEST: HOLD PLAY");
#else
        ui_message("PANEL TEST: NO AUDIO");
#endif
        ric_ui.draw_dirty = 1u;
    }
#endif
    if (ric_ui_project_dispatch(pressed, select_delta, knobs[0])) {
        song.grid = ric_ui.active_track ? 1u : 0u;
        ric_ui_publish();
        return;
    }

    if (select_delta) {
        if (ric_ui.page == RIC_UI_CLOUDS) {
            ric_ui.clouds_bank = ric_ui_two_bank_step(ric_ui.clouds_bank, select_delta);
        } else if (ric_ui.page == RIC_UI_SEQUENCER) {
            ric_ui.sequencer_edit = ric_ui_two_bank_step(ric_ui.sequencer_edit, select_delta);
            ui.entry_open = 0;
        } else if (ric_ui.page == RIC_UI_DRUMS) {
            ric_ui.drums_bank = ric_ui_two_bank_step(ric_ui.drums_bank, select_delta);
        } else if (ric_ui.page == RIC_UI_EFFECTS) {
            ric_ui.effects_bank = ric_ui_two_bank_step(ric_ui.effects_bank, select_delta);
        } else if (ric_ui.page == RIC_UI_PERFORMANCE || ric_ui.page == RIC_UI_GLOBAL) {
            ric_ui.active_track = (uint8_t)(ric_ui.active_track ^ 1u);
            song.sel = ric_ui.active_track ? PROJ_TRACK_DRUMS : PROJ_TRACK_RINGS;
        }
    }
    if (algo_delta) {
#if FELUCCA_RIC_AUDIO_POLL_DIAG
        if (ric_ui.page == RIC_UI_GLOBAL) {
#if FELUCCA_RIC_PERF_EXCITE
            ric_dry_perf_view = (uint8_t)((ric_dry_perf_view + 1u) % 5u);
#else
            ric_dry_perf_view ^= 1u;
#endif
            ric_ui.draw_dirty = 1u;
        } else
#endif
        if (ric_ui.page == RIC_UI_SEQUENCER && !fm1_in.notes && !TSEL->nheld) {
            ric_ui.active_track = ric_ui_two_bank_step(ric_ui.active_track, algo_delta);
            song.sel = ric_ui.active_track ? PROJ_TRACK_DRUMS : PROJ_TRACK_RINGS;
            cursor_fix();
        } else if (ric_ui.page == RIC_UI_RINGS) {
            ric_ui.rings_model = (uint8_t)ric_ui_int_step(ric_ui.rings_model, algo_delta, 0, 4);
            ric_ui.rings_dirty = 1u;
        } else if (ric_ui.page == RIC_UI_CLOUDS) {
            uint32_t old_mode = ric_ui.clouds.playback_mode;
            ric_ui.clouds.playback_mode = (uint32_t)ric_ui_int_step(
                (int32_t)ric_ui.clouds.playback_mode, algo_delta, 0, 3);
#if !FELUCCA_RIC_RINGS_ONLY
            if (old_mode != ric_ui.clouds.playback_mode) {
                if (ric_clouds_set_params(&ric_ui.clouds) == 0) {
                    ric_clouds_prepare();
                    ric_ui.clouds_dirty = 0u;
                } else {
                    ric_ui.clouds.playback_mode = old_mode;
                }
            }
#else
            ric_ui.clouds.playback_mode = old_mode;
#endif
        }
    }
    if (preset_delta && ric_ui.page == RIC_UI_RINGS) {
        /* K2 is the discrete chord control on QSS; PRESETS adjusts Position
         * on every model (Feedback on FM Voice). */
        ric_ui.patch.position = ric_ui_unit_step(ric_ui.patch.position, preset_delta);
        ric_ui.rings_dirty = 1u;
    } else if (preset_delta && ric_ui.page == RIC_UI_SEQUENCER &&
               ric_ui.sequencer_edit && ric_ui.active_track && !chain_busy()) {
        step_t *st = &TSEL->step[ui.cursor];
        if (step_lanes(st)) {
            int32_t vel = ric_ui_int_step(st->vel ? st->vel : 100, preset_delta, 1, 127);
            step_undo_take(TSEL, 0);
            uint32_t f = motion_guard();
            st->vel = (uint8_t)vel;
            motion_unguard(f);
            motion_undo_done(TSEL);
        }
    } else if (preset_delta && ric_ui.page == RIC_UI_DRUMS) {
        track_t *t = ric_ui_drums_track();
        t->p[P_LEVEL] = (int16_t)ric_ui_int_step(t->p[P_LEVEL], preset_delta, 0, 127);
    }

    for (id = 0; id < 4u; ++id) {
        switch (ric_ui.page) {
        case RIC_UI_RINGS: ric_ui_rings_knob(id, knobs[id]); break;
        case RIC_UI_CLOUDS: ric_ui_clouds_knob(id, knobs[id]); break;
        case RIC_UI_MARBLES: ric_ui_marbles_knob(id, knobs[id]); break;
        case RIC_UI_SEQUENCER:
            if (!ric_ui.sequencer_edit) (void)ric_ui_routing_step(id, knobs[id]);
            else if (id == 0u && knobs[id]) cursor_set((int32_t)ui.cursor + knobs[id]);
            else if (ric_ui.active_track && id >= 2u && knobs[id] && !chain_busy()) {
                if (id == 2u) ui.lane = (uint8_t)ric_ui_int_step(ui.lane, knobs[id], 0, NLANE - 1);
                else grid_edit(2u, knobs[id]);
            }
            else if (id == 1u && knobs[id] && !chain_busy() && !fm1_in.notes) {
                int32_t len = ric_ui_int_step(TSEL->p[P_SLEN], knobs[id], 1, NSTEP);
                if (len != TSEL->p[P_SLEN]) {
                    step_undo_take(TSEL, 0);
                    uint32_t f = motion_guard();
                    TSEL->p[P_SLEN] = (int16_t)len;
                    cursor_fix();
                    motion_unguard(f);
                    motion_undo_done(TSEL);
                }
            }
            break;
        case RIC_UI_DRUMS: ric_ui_drums_knob(id, knobs[id]); break;
        case RIC_UI_EFFECTS: ric_ui_effects_knob(id, knobs[id]); break;
        case RIC_UI_GLOBAL:
            switch (id) {
            case 0: song.g[G_BPM] = ric_ui_int_step(song.g[G_BPM], knobs[id], 40, 240); break;
            case 1: song.g[G_SWING] = ric_ui_int_step(song.g[G_SWING], knobs[id], 0, 100); break;
            case 2: song.g[G_CLOCK] = ric_ui_int_step(song.g[G_CLOCK], knobs[id], 0, 2); break;
            case 3: song.g[G_TUNE] = ric_ui_int_step(song.g[G_TUNE], knobs[id], -50, 50); break;
            }
            break;
        case RIC_UI_PERFORMANCE:
            break;
        default: break;
        }
    }

    for (id = 0; id < NB; ++id) {
        if (!((pressed >> panel.btn[id]) & 1u)) continue;
        b = id;
        switch (b) {
        case B_HOME: ric_ui_set_page(RIC_UI_PERFORMANCE); break;
        case B_ENV: ric_ui_set_page(RIC_UI_RINGS); break;
        case B_SCL: ric_ui_set_page(RIC_UI_CLOUDS); break;
        case B_LFO: ric_ui_set_page(RIC_UI_MARBLES); break;
        case B_SEQ: ric_ui_set_page(RIC_UI_SEQUENCER); break;
        case B_EDIT:
            if (ric_ui.page == RIC_UI_SEQUENCER && ric_ui.sequencer_edit) {
                if (!chain_busy() && !fm1_in.notes) {
                    step_undo_take(TSEL, 0);
                    uint32_t f = motion_guard();
                    step_clear(&TSEL->step[ui.cursor]);
                    motion_unguard(f);
                    (void)motion_clear_locks(TSEL, ui.cursor);
                    motion_undo_done(TSEL);
                    cursor_set(ui.cursor + 1);
                }
            } else ric_ui_set_page(RIC_UI_DRUMS);
            break;
        case B_FX: ric_ui_set_page(RIC_UI_EFFECTS); break;
        case B_GLO: ric_ui_set_page(RIC_UI_GLOBAL); break;
        case B_PLAY:
            transport_req = (song.playing || transport_req == 1u) ? 2u : 1u;
            break;
        case B_REC:
#if FELUCCA_RIC_AUDIO_POLL_DIAG
            if (ric_ui.page == RIC_UI_GLOBAL && ric_dry_perf_view) {
#if FELUCCA_RIC_PERF_EXCITE
                /* One-shot timeline: never mix ON/OFF samples in a window. */
                ric_ui.draw_dirty = 1u;
                break;
#else
                ric_dry_profile_enabled ^= 1u;
                /* Start a fresh window for the newly selected profile. */
                ric_dry_perf_windows[ric_dry_profile_enabled][0] = (ric_perf_window_t){0};
                ric_dry_perf_windows[ric_dry_profile_enabled][1] = (ric_perf_window_t){0};
                ric_ui.draw_dirty = 1u;
                break;
#endif
            }
#endif
            if (ric_ui.page == RIC_UI_SEQUENCER) {
                uint8_t bit = (uint8_t)(1u << song.sel);
                if (!chain_busy() && !fm1_in.notes && !TSEL->nheld) {
                    uint32_t f = motion_guard();
                    song.rec ^= bit;
                    if (ric_ui.sequencer_edit) step_record_mask |= bit;
                    else step_record_mask &= (uint8_t)~bit;
                    TSEL->rh_n = TSEL->rskip_n = 0;
                    ui.entry_open = 0;
                    motion_unguard(f);
                }
            } else if (ric_ui.page == RIC_UI_MARBLES)
                marbles_control_toggle_enabled(&marbles_ui);
            else if (ric_ui.page == RIC_UI_RINGS) {
                ric_ui.performance.internal_strum = !ric_ui.performance.internal_strum;
                ric_ui.rings_dirty = 1u;
            } else if (ric_ui.page == RIC_UI_CLOUDS) {
                ric_ui.clouds.freeze = !ric_ui.clouds.freeze;
                ric_ui.clouds_dirty = 1u;
                ric_ui_clouds_apply();
            } else if (ric_ui.page == RIC_UI_EFFECTS) {
                ric_ui.reverb_bypass = (uint8_t)!ric_ui.reverb_bypass;
                ric_ui_reverb_apply();
            }
            break;
        case B_OCTDN:
            if (ric_ui.page == RIC_UI_SEQUENCER && ric_ui.sequencer_edit && ric_ui.active_track && !chain_busy()) {
                step_undo_take(TSEL, 0x1000u | ui.lane);
                grid_acc(TSEL, ui.cursor, ui.lane, 2u);
                motion_undo_done(TSEL);
            }
            break;
        case B_OCTUP:
            if (ric_ui.page == RIC_UI_CLOUDS) {
                ric_ui.clouds.bypass = !ric_ui.clouds.bypass;
                ric_ui.clouds_dirty = 1u;
                ric_ui_clouds_apply();
            }
            break;
        default: break;
        }
    }
    song.grid = ric_ui.active_track ? 1u : 0u;
    if (ric_ui.page == RIC_UI_SEQUENCER && ric_ui.sequencer_edit &&
        (song.rec & step_record_mask & (1u << song.sel)) && !chain_busy())
        {
            if (ric_ui.active_track) {
                for (uint32_t k = 0; k < 27u; ++k) {
                    if (!(notes & (1u << k))) continue;
                    uint32_t p = key_place(k);
                    if (key_black(k)) {
                        if (p < NLANE) ui.lane = (uint8_t)p;
                    } else {
                        uint32_t step = ui.bank * 16u + p;
                        if (step >= (uint32_t)TSEL->p[P_SLEN] || step >= NSTEP) continue;
                        step_undo_take(TSEL, 0x1000u | ui.lane);
                        grid_hit(TSEL, step, ui.lane, !((step_lanes(&TSEL->step[step]) >> ui.lane) & 1u));
                        motion_undo_done(TSEL);
                        cursor_set(step);
                    }
                }
            } else seq_entry(notes);
        }
    else ui.entry_open = 0;
    /* In the dry timing isolation, key-only events do not schedule a
     * full-screen redraw. Physical page/parameter controls still do. */
    if (pressed ||
#if !FELUCCA_RIC_AUDIO_POLL_DIAG
        notes ||
#endif
        select_delta || algo_delta || preset_delta ||
        knobs[0] || knobs[1] || knobs[2] || knobs[3]) {
        ric_ui.draw_dirty = 1u;
        ui.force = 1u;
    }
    ric_ui_publish();
}

static const char *ric_ui_page_name(void)
{
    static const char *const names[RIC_UI_PAGE_COUNT] = {
        "PERFORMANCE", "RINGS", "CLOUDS", "MARBLES",
        "SEQUENCER", "DRUMS", "EFFECTS", "GLOBAL", "PROJECT"
    };
    static const char *const rings_models[5] = {
        "RINGS / MODAL", "RINGS / SYMPATHETIC", "RINGS / INHARMONIC",
        "RINGS / FM VOICE", "RINGS / QUANTIZED"
    };
    static const char *const clouds_modes[4] = {
        "CLOUDS / GRANULAR", "CLOUDS / STRETCH",
        "CLOUDS / LOOPING DELAY", "CLOUDS / SPECTRAL"
    };
    if (ric_ui.page == RIC_UI_RINGS)
        return rings_models[ric_ui.rings_model < 5u ? ric_ui.rings_model : 0u];
    if (ric_ui.page == RIC_UI_CLOUDS)
        return clouds_modes[ric_ui.clouds.playback_mode < 4u ? ric_ui.clouds.playback_mode : 0u];
    return names[ric_ui.page < RIC_UI_PAGE_COUNT ? ric_ui.page : 0u];
}

static void ric_ui_leds(void)
{
    static uint8_t ready;
    uint8_t nl[FM1_NCOL] = {0};
    uint32_t page_button = B_HOME;
    if (!ready) {
        led_pos_init();
        ready = 1u;
    }
    switch (ric_ui.page) {
    case RIC_UI_RINGS: page_button = B_ENV; break;
    case RIC_UI_CLOUDS: page_button = B_SCL; break;
    case RIC_UI_MARBLES: page_button = B_LFO; break;
    case RIC_UI_SEQUENCER: page_button = B_SEQ; break;
    case RIC_UI_DRUMS: page_button = B_EDIT; break;
    case RIC_UI_EFFECTS: page_button = B_FX; break;
    case RIC_UI_GLOBAL: page_button = B_GLO; break;
    case RIC_UI_PROJECT: page_button = B_SAVE; break;
    default: break;
    }
    led_put(nl, panel.btn[page_button], 1);
    led_put(nl, panel.btn[B_REC], (song.rec & (1u << song.sel)) != 0u);
    if (song.playing)
        nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    memset(fm1_led, 0, sizeof fm1_led);
    memset(fm1_led_dim, 0, sizeof fm1_led_dim);
    memset(fm1_led_breath, 0, sizeof fm1_led_breath);
    memset(fm1_led_mid, 0, sizeof fm1_led_mid);
    memcpy(fm1_led, nl, sizeof nl);
    fm1_led_dim_level(settings_leds == LEDS_DIM_LO);
}

static void ric_ui_display_values(char labels[4][12], char values[4][16])
{
    uint32_t i;
    for (i = 0; i < 4u; ++i) { labels[i][0] = 0; values[i][0] = 0; }
    switch (ric_ui.page) {
    case RIC_UI_PERFORMANCE:
        str_cpy(labels[0], "TRACK 1", 12); str_cpy(values[0], "RINGS", 16);
        str_cpy(labels[1], "TRACK 2", 12); str_cpy(values[1], "DRUMS", 16);
        str_cpy(labels[2], "TRANSPORT", 12); str_cpy(values[2], song.playing ? "PLAY" : "STOP", 16);
        str_cpy(labels[3], "MASTER", 12); ric_ui_format_percent(values[3], (uint32_t)song.master_q12 * 100u / 4095u);
        break;
    case RIC_UI_RINGS:
        str_cpy(labels[0], "PITCH", 12); ric_ui_format_i32(values[0], (int32_t)ric_ui.performance.tonic);
        str_cpy(labels[1], ric_ui.rings_model == 4u ? "CHORD" : "STRUCT", 12);
        if (ric_ui.rings_model == 4u)
            str_cpy(values[1], ric_ui_chord_name(ric_ui.performance.chord), 16);
        else ric_ui_format_unit(values[1], ric_ui.patch.structure);
        str_cpy(labels[2], "BRIGHT", 12); ric_ui_format_unit(values[2], ric_ui.patch.brightness);
        str_cpy(labels[3], "DAMP", 12); ric_ui_format_unit(values[3], ric_ui.patch.damping);
        break;
    case RIC_UI_CLOUDS:
        if (ric_ui.clouds_bank == 0u) {
            str_cpy(labels[0], "POSITION", 12); ric_ui_format_unit(values[0], ric_ui.clouds.position);
            str_cpy(labels[1], "SIZE", 12); ric_ui_format_unit(values[1], ric_ui.clouds.size);
            str_cpy(labels[2], "PITCH", 12); ric_ui_format_i32(values[2], (int32_t)ric_ui.clouds.pitch);
            str_cpy(labels[3], "DENSITY", 12); ric_ui_format_unit(values[3], ric_ui.clouds.density);
        } else {
            str_cpy(labels[0], "TEXTURE", 12); ric_ui_format_unit(values[0], ric_ui.clouds.texture);
            str_cpy(labels[1], "BLEND", 12); ric_ui_format_unit(values[1], ric_ui.clouds.dry_wet);
            str_cpy(labels[2], "SPREAD", 12); ric_ui_format_unit(values[2], ric_ui.clouds.stereo_spread);
            str_cpy(labels[3], "FEEDBACK", 12); ric_ui_format_unit(values[3], ric_ui.clouds.feedback);
        }
        break;
    case RIC_UI_MARBLES:
        str_cpy(labels[0], "RATE", 12); ric_ui_format_percent(values[0], ric_ui_percent_u16(marbles_ui.value[MARBLES_CLOCK_RATE]));
        str_cpy(labels[1], "JITTER", 12); ric_ui_format_percent(values[1], ric_ui_percent_u16(marbles_ui.value[MARBLES_CLOCK_JITTER]));
        str_cpy(labels[2], "LENGTH", 12); ric_ui_format_i32(values[2], (int32_t)marbles_control_length(&marbles_ui));
        str_cpy(labels[3], "STEPS", 12); ric_ui_format_i32(values[3], (int32_t)marbles_control_steps(&marbles_ui));
        break;
    case RIC_UI_SEQUENCER:
        if (ric_ui.sequencer_edit) {
            str_cpy(labels[0], "STEP", 12); ric_ui_format_i32(values[0], ui.cursor + 1u);
            str_cpy(labels[1], "LENGTH", 12); ric_ui_format_i32(values[1], TSEL->p[P_SLEN]);
            str_cpy(labels[2], "RECORD", 12); str_cpy(values[2], (song.rec & (1u << song.sel)) ? "ARMED" : "OFF", 16);
            str_cpy(labels[3], ric_ui.active_track ? "LANE" : "ENTRY", 12);
            if (ric_ui.active_track) ric_ui_format_i32(values[3], ui.lane + 1u);
            else str_cpy(values[3], "KEYS", 16);
            break;
        }
        str_cpy(labels[0], "RINGS V/OCT", 12);
        str_cpy(labels[1], "RINGS STRUM", 12);
        str_cpy(labels[2], "DRUM SRC", 12);
        for (i = 0; i < 3u; ++i)
            str_cpy(values[i], ric_routing_source(ric_routing_requested_get(), (uint8_t)(1u << i)) ? "MARBLES" : "STANDARD", 16);
        str_cpy(labels[3], "TRANSPORT", 12); str_cpy(values[3], song.playing ? "PLAY" : "STOP", 16);
        break;
    case RIC_UI_DRUMS: {
        track_t *t = ric_ui_drums_track();
        static const char *const lanes[8] = {
            "KICK", "SNARE", "CLAP", "HAT CL", "HAT OP", "TOM", "RIM", "BELL"
        };
        for (i = 0; i < 4u; ++i) {
            uint8_t lane = ric_ui_drum_lane(ric_ui.drums_bank, (uint8_t)i);
            if (lane >= 8u) continue;
            str_cpy(labels[i], lanes[lane], 12);
            ric_ui_format_percent(values[i], ((uint32_t)t->p[P_LN0 + lane] * 100u + 63u) / 127u);
        }
        break;
    }
    case RIC_UI_EFFECTS:
        if (ric_ui.effects_bank == 0u) {
            uint32_t sends = ric_reverb_get_sends();
            str_cpy(labels[0], "RINGS SEND", 12);
            ric_ui_format_percent(values[0], (sends & 32767u) * 100u / 32767u);
            str_cpy(labels[1], "DRUM SEND", 12);
            ric_ui_format_percent(values[1], ((sends >> 16) & 32767u) * 100u / 32767u);
        } else {
            str_cpy(labels[0], "FEEDBACK", 12); ric_ui_format_percent(values[0], (uint32_t)ric_ui.reverb_feedback * 100u / 32768u);
            str_cpy(labels[1], "DAMPING", 12); ric_ui_format_percent(values[1], (uint32_t)ric_ui.reverb_damping * 100u / 32767u);
            str_cpy(labels[2], "MIX", 12); ric_ui_format_percent(values[2], (uint32_t)ric_ui.reverb_mix * 100u / 32767u);
        }
        break;
    case RIC_UI_GLOBAL:
        str_cpy(labels[0], "BPM", 12); ric_ui_format_i32(values[0], song.g[G_BPM]);
        str_cpy(labels[1], "SWING", 12); ric_ui_format_percent(values[1], (uint32_t)song.g[G_SWING]);
        str_cpy(labels[2], "CLOCK", 12); str_cpy(values[2], N_CLOCK[song.g[G_CLOCK] < 3 ? song.g[G_CLOCK] : 0], 16);
        str_cpy(labels[3], "TUNE", 12); ric_ui_format_i32(values[3], song.g[G_TUNE]);
        break;
    default:
        str_cpy(labels[0], "ACTIVE", 12); str_cpy(values[0], ric_ui.active_track ? "TRACK 2" : "TRACK 1", 16);
        str_cpy(labels[1], "PLAY", 12); str_cpy(values[1], song.playing ? "ON" : "OFF", 16);
        str_cpy(labels[2], "MARBLES", 12); str_cpy(values[2], marbles_ui.enabled ? "RUN" : "HOLD", 16);
        str_cpy(labels[3], "ROUTING", 12); str_cpy(values[3], "SEQ PAGE", 16);
        break;
    }
}

static uint8_t ric_ui_message_changed(const char *a, const char *b, uint32_t size)
{
    for (uint32_t i = 0; i < size; ++i) {
        if (a[i] != b[i]) return 1u;
        if (!a[i]) return 0u;
    }
    return 0u;
}

/* Slot rows are redrawn on entry, selection, confirmation and storage feedback.
 * Use existing project metadata, never write flash from drawing code. */
/* Only these main-context diagnostic canvases may service audio during
 * their pixel transfer. Boot, fault, power and normal UI keep BSP waits.
 * Finish the transfer before the shared canvas is reused. */
static void ric_ui_begin(uint32_t w, uint32_t h, uint16_t bg)
{
#if FELUCCA_RIC_AUDIO_POLL_DIAG
    ric_audio_poll_phase(RIC_POLL_CANVAS);
#endif
    cv_begin(w, h, bg);
}

static void ric_ui_blit(uint32_t x, uint32_t y)
{
#if FELUCCA_RIC_AUDIO_POLL_DIAG
    ric_audio_poll_phase(RIC_POLL_SETUP);
#endif
    cv_blit(x, y);
#if FELUCCA_RIC_AUDIO_POLL_DIAG
    ric_audio_poll_phase(RIC_POLL_WAIT);
    lcd_sync_cooperative(ric_audio_poll_diag);
    ric_audio_poll_phase(RIC_POLL_MAIN);
#endif
}

static void ric_ui_project_draw(void)
{
    uint8_t selected = ric_ui_project_slot();
    uint8_t pending = ric_ui.project_pending;
    uint16_t ink = RIC_UI_ACCENT;
    char name[13], heading[24], slot_text[2] = {0, 0};
    ric_ui_begin(240u, 124u, T_BG);
    cv_rect(0, 0, 240, 30, T_SURF);
    cv_rect(0, 29, 240, 1, ink);
    cv_text(10, 7, &AF_M, "PROJECT", T_TEXT);
    cv_text_r(230, 9, &AF_S, song.playing ? "PLAYING" : "STOPPED", ink, T_SURF);
    cv_text(10, 36, &AF_S, "SELECT / K1: SLOT", T_MID);
    for (uint8_t i = 0; i < 4u; ++i) {
        int32_t y = 54 + i * 17;
        uint16_t bg = i == selected ? T_SURF : T_BG;
        uint16_t fg = i == selected ? ink : T_MID;
        int used = project_name(i, name);
        cv_rect(6, y, 228, 16, bg);
        if (i == selected) cv_rect(6, y, 3, 16, ink);
        slot_text[0] = (char)('A' + i);
        cv_text(16, y + 1, &AF_S, slot_text, fg);
        cv_text_fit(39, y + 1, &AF_S, used ? (name[0] ? name : "UNTITLED") : "EMPTY",
                    used ? T_TEXT : T_MID, bg, 185);
    }
    ric_ui_blit(0u, 0u);
    ric_ui_begin(240u, 116u, T_BG);
    project_cur_name(name);
    int changed = proj_changed();
    int discard = pending == RIC_PROJECT_LOAD && (changed || ric_ui.project_pending_dirty);
    cv_text(10, 4, &AF_S, changed ? "CURRENT / UNSAVED" : "CURRENT", T_MID);
    cv_text_fit(10, 20, &AF_M, name[0] ? name : "UNTITLED", T_TEXT, T_BG, 220);
    if (pending != RIC_PROJECT_IDLE) {
        str_cpy(heading, pending == RIC_PROJECT_SAVE ?
            (ric_ui.project_pending_used ? "OVERWRITE SLOT " : "SAVE TO SLOT ") : "LOAD SLOT ", sizeof heading);
        slot_text[0] = (char)('A' + ric_ui.project_pending_slot);
        ric_ui_append(heading, sizeof heading, slot_text);
        cv_rrect(6, 48, 228, 43, 5, T_SURF, T_BG);
        cv_text_fit(12, 53, &AF_M, heading, ink, T_SURF, 216);
        cv_text_fit(12, 73, &AF_S, discard ?
            "UNSAVED CHANGES WILL BE LOST" : "OCT+ CONFIRM   OCT- CANCEL", T_TEXT, T_SURF, 216);
        if (discard)
            cv_text_fit(10, 97, &AF_S, "OCT+ CONFIRM   OCT- CANCEL", ink, T_BG, 220);
        else cv_text_fit(10, 97, &AF_S, "HOME: EXIT", T_MID, T_BG, 220);
    } else {
        cv_text_fit(10, 52, &AF_S, "SAVE: WRITE    OCT+: LOAD", ink, T_BG, 220);
        cv_text_fit(10, 73, &AF_S, ui.msg_t && ui.msg[0] ? ui.msg :
            "OCT+ CONFIRMS THE PROMPT", T_MID, T_BG, 220);
        cv_text_fit(10, 97, &AF_S, "PLAY: TRANSPORT    HOME: EXIT", T_MID, T_BG, 220);
    }
    ric_ui_blit(0u, 124u);
}

static void ric_ui_draw(void)
{
    static uint8_t last_playing = 0xFFu;
    static uint32_t last_pattern_sig = 0xffffffffu;
    static uint8_t last_source = 0xFFu;
#if !FELUCCA_RIC_AUDIO_POLL_DIAG
    static uint16_t last_master = 0xFFFFu;
#endif
    static uint32_t last_sends = 0xffffffffu;
    static char last_msg[32];
    char labels[4][12], values[4][16], status[32];
    uint32_t i;
    uint16_t ink = ric_ui_page_ink();
#if FELUCCA_RIC_PANEL_DIAG
#if !FELUCCA_RIC_AUDIO_POLL_DIAG
    static uint32_t last_panel_second = UINT32_MAX;
#endif
    uint32_t panel_second = fm1_ms / 1000u;
#if FELUCCA_RIC_TIMER5_PROBE_DIAG
    /* Refresh independently of the IRQ's clock so a frozen TIMER5 counter
     * is distinguishable from a frozen display. */
    static uint32_t probe_last_ticks;
    uint32_t probe_ticks = fm1_ticks();
    if ((uint32_t)(probe_ticks - probe_last_ticks) >= 1000000u * FM1_TICKS_PER_US) {
        probe_last_ticks = probe_ticks;
        ric_ui.draw_dirty = 1u;
    }
#endif
#if !FELUCCA_RIC_AUDIO_POLL_DIAG
    if (ric_ui.page == RIC_UI_PERFORMANCE && panel_second != last_panel_second) {
        last_panel_second = panel_second;
        ric_ui.draw_dirty = 1u;
    }
#endif
    /* Polled audio: press HOME/GLO again to capture a snapshot. Do not
     * generate periodic full LCD transfers merely to refresh counters. */
#endif
    if (ui.force || last_playing != (uint8_t)song.playing) {
        ric_ui.draw_dirty = 1u;
        last_playing = (uint8_t)song.playing;
    }
    if (ric_ui.page == RIC_UI_SEQUENCER || ric_ui.page == RIC_UI_MARBLES) {
        uint8_t source = ric_routing_requested_get();
        if (last_source != source) {
            last_source = source;
            ric_ui.draw_dirty = 1u;
        }
    }
    if (ric_ui.page == RIC_UI_SEQUENCER && ric_ui.sequencer_edit) {
        uint32_t sig = steps_hash(TSEL) + (uint32_t)TSEL->p[P_SLEN] * 13u +
            (song.playing ? TSEL->seq_idx : 255u) * 97u + ui.cursor * 3001u +
            (uint32_t)song.rec * 7121u + ui.lane * 131u;
        if (sig != last_pattern_sig) {
            last_pattern_sig = sig;
            ric_ui.draw_dirty = 1u;
        }
    }
    if (ric_ui.page == RIC_UI_EFFECTS && ric_ui.effects_bank == 0u) {
        uint32_t sends = ric_reverb_get_sends();
        if (last_sends != sends) {
            last_sends = sends;
            ric_ui.draw_dirty = 1u;
        }
    }
#if !FELUCCA_RIC_AUDIO_POLL_DIAG
    if (ric_ui.page == RIC_UI_PERFORMANCE && last_master != song.master_q12) {
        ric_ui.draw_dirty = 1u;
        last_master = song.master_q12;
    }
#endif
    if (ui.msg_t && ric_ui_message_changed(ui.msg, last_msg, sizeof last_msg)) {
        str_cpy(last_msg, ui.msg, sizeof last_msg);
        ric_ui.draw_dirty = 1u;
    } else if (!ui.msg_t && last_msg[0]) {
        last_msg[0] = 0;
        ric_ui.draw_dirty = 1u;
    }
    if (ui.msg_t && !--ui.msg_t)
        ric_ui.draw_dirty = 1u;
    if (!ric_ui.draw_dirty)
        return;
    if (ric_ui.page == RIC_UI_PROJECT) {
        ric_ui_project_draw();
        ric_ui.draw_dirty = 0u;
        ui.force = 0u;
        return;
    }
    ric_ui_display_values(labels, values);
    if (ui.msg_t && ui.msg[0]) {
        str_cpy(status, ui.msg, sizeof status);
    } else {
        str_cpy(status, song.playing ? "PLAYING" : "STOPPED", sizeof status);

    }

    ric_ui_begin(240u, 124u, T_BG);
    cv_rect(0, 0, 240, 30, T_SURF);
    cv_rect(0, 29, 240, 1, ink);
    cv_text(10, 7, &AF_M, "RESONANT SKY", T_TEXT);
    cv_text_r(230, 9, &AF_S, status, ink, T_SURF);
    cv_text_fit(10, 42, &AF_M, ric_ui_page_name(), T_THEME, T_BG, 220);
#if FELUCCA_RIC_PANEL_DRY_DIAG
    if (ric_ui.page != RIC_UI_PERFORMANCE)
#endif
    cv_text_r(230, 63, &AF_S, ric_ui.active_track ? "TRACK 2 / DRUMS" : "TRACK 1 / RINGS", T_MID, T_BG);
    if (ric_ui.page == RIC_UI_CLOUDS) {
#if FELUCCA_RIC_PANEL_DRY_DIAG
        cv_text(10, 78, &AF_S, "DRY: BYPASS", ink);
#else
        cv_text(10, 78, &AF_S, ric_ui.clouds.bypass ? "BYPASS ON" : "BYPASS OFF", ink);
#endif
        cv_text_r(230, 78, &AF_S, ric_ui.clouds.freeze ? "FREEZE ON" : "FREEZE OFF", ink, T_BG);
    } else if (ric_ui.page == RIC_UI_SEQUENCER) {
        if (ric_ui.sequencer_edit) {
            uint32_t base = (ui.cursor / 16u) * 16u;
            if (ric_ui.active_track) {
                for (uint32_t lane = 0; lane < NLANE; ++lane) {
                    for (i = 0; i < 16u; ++i) {
                        uint32_t step = base + i;
                        uint16_t fill = T_SURF;
                        if (step < (uint32_t)TSEL->p[P_SLEN] && step < NSTEP &&
                            (step_lanes(&TSEL->step[step]) & (1u << lane))) fill = ink;
                        cv_rect(10 + i * 14, 70 + lane * 6, 11, 4, fill);
                        if (step < (uint32_t)TSEL->p[P_SLEN] && step < NSTEP &&
                            (step_accents(&TSEL->step[step]) & (1u << lane)))
                            cv_rect(10 + i * 14, 70 + lane * 6, 3, 4, T_TEXT);
                    }
                    if (lane == ui.lane) cv_rect(3, 70 + lane * 6, 4, 4, ink);
                }
                cv_rect(10 + (ui.cursor % 16u) * 14, 119, 11, 2, T_TEXT);
                if (song.playing && TSEL->seq_idx / 16u == ui.cursor / 16u)
                    cv_rect(10 + (TSEL->seq_idx % 16u) * 14, 67, 11, 2, ink);
            } else for (i = 0; i < 16u; ++i) {
                uint32_t step = base + i;
                int32_t x = 8 + (int32_t)i * 14;
                uint16_t fill = T_SURF;
                if (step < (uint32_t)TSEL->p[P_SLEN] && step < NSTEP) {
                    const step_t *st = &TSEL->step[step];
                    if (st->time == ST_NOTE && st->n) fill = ink;
                    else if (st->time != ST_REST) fill = T_MID;
                }
                cv_rect(x, 82, 11, 16, fill);
                if (step == ui.cursor) cv_rect(x, 100, 11, 3, T_TEXT);
                if (song.playing && step == TSEL->seq_idx && step < (uint32_t)TSEL->p[P_SLEN])
                    cv_rect(x, 77, 11, 3, ink);
            }
        } else cv_text_fit(10, 83, &AF_S, "K1 PITCH  K2 STRUM  K3 DRUMS", T_MID, T_BG, 220);
    } else if (ric_ui.page == RIC_UI_MARBLES) {
        cv_text_fit(10, 83, &AF_S, "SOURCE ROUTING: SEQ PAGE", T_MID, T_BG, 220);
    } else if (ric_ui.page == RIC_UI_RINGS) {
        char extra[24];
        str_cpy(extra, ric_ui.rings_model == 3u ? "FB " : "POS ", sizeof extra);
        ric_ui_format_unit(extra + (ric_ui.rings_model == 3u ? 3u : 4u), ric_ui.patch.position);
        cv_text(10, 83, &AF_S, ric_ui.performance.internal_strum ? "STRUM ON" : "STRUM OFF", ink);
        cv_text_r(230, 83, &AF_S, extra, ink, T_BG);
    } else if (ric_ui.page == RIC_UI_EFFECTS) {
        cv_text(10, 83, &AF_S, ric_ui.effects_bank ? "MASTER REVERB" : "TRACK SENDS", ink);
        cv_text_r(230, 83, &AF_S, ric_ui.reverb_bypass ? "BYPASS ON" : "BYPASS OFF", ink, T_BG);
    } else if (ric_ui.page == RIC_UI_DRUMS) {
        char level[16];
        const char *unit;
        track_t *t = ric_ui_drums_track();
        param_format(&TP[P_LEVEL], t->p[P_LEVEL], level, &unit);
        ric_ui_append(level, sizeof level, unit);
        cv_text(10, 83, &AF_S, ric_ui.drums_bank ? "LANES 5-8" : "LANES 1-4", ink);
        cv_text_r(230, 83, &AF_S, level, ink, T_BG);
    }
#if FELUCCA_RIC_AUDIO_POLL_DIAG
    else if (ric_ui.page == RIC_UI_GLOBAL) {
        /* The retained PC may describe an earlier CPU fault. A zero fault
         * count means no valid saved record, not proof of no reset. */
        char val[16];
        const uint32_t fault_valid = fm1_crash.magic == FM1_CRASH_MAGIC;
        const char *names[] = {"BOOT", "RST", "STG", "FAULT", "PC", "DRAWus"};
        uint32_t vals[] = {felucca_dbg.boots, felucca_dbg.prev_rst, felucca_dbg.prev_stage,
            fault_valid ? fm1_crash.count : 0u, fault_valid ? fm1_crash.pc : 0u,
            ric_dry_ui_draw_peak / FM1_TICKS_PER_US};
        for (uint32_t j = 0u; j < 6u; ++j) {
            int32_t x = 5 + (int32_t)(j % 3u) * 79;
            int32_t y = 74 + (int32_t)(j / 3u) * 24;
            cv_text(x, y, &AF_S, names[j], T_MID);
            if (j == 4u) {
                for (uint32_t k = 0u; k < 8u; ++k)
                    val[k] = "0123456789ABCDEF"[(vals[j] >> (28u - 4u * k)) & 15u];
                val[8] = 0;
            } else {
                ric_ui_format_i32(val, (int32_t)vals[j]);
            }
            cv_text_fit(x, y + 11, &AF_S, val, T_TEXT, T_BG, 75);
        }
    }
#endif
    else {
#if FELUCCA_RIC_PANEL_DIAG
#if FELUCCA_RIC_PANEL_DRY_DIAG
#if FELUCCA_RIC_AUDIO_POLL_DIAG
        char heartbeat[24] = "POLL AUDIO ";
        ric_ui_format_i32(heartbeat + 11, (int32_t)panel_second);
#else
        char heartbeat[24] = "DRY TEST ";
        ric_ui_format_i32(heartbeat + 9, (int32_t)panel_second);
#endif
        char dry_value[16];
        cv_text(10, 65, &AF_S, "BLOCK", T_MID);
        ric_ui_format_i32(dry_value, (int32_t)ric_dry_blocks);
        cv_text(47, 65, &AF_S, dry_value, T_MID);
        cv_text(110, 65, &AF_S, "ERR", T_MID);
        ric_ui_format_i32(dry_value, (int32_t)ric_dry_errors);
        cv_text(140, 65, &AF_S, dry_value, T_MID);
#if FELUCCA_RIC_AUDIO_POLL_DIAG
        const char *dma_names[] = {"CFG", "RAW", "DMA", "LATE"};
        uint32_t dma_vals[] = {ric_dry_dma_cfg, ric_dry_raw_pending,
                               ric_dry_dma_halves, ric_dry_poll_late};
#else
        const char *dma_names[] = {"CFG", "RAW", "DMA", "IPND"};
        uint8_t dma_vals[] = {ric_dry_dma_cfg, ric_dry_raw_pending,
                              ric_dry_dma_halves, ric_dry_irq_pending};
#endif
        for (uint32_t j = 0u; j < 5u; ++j) {
            int32_t x = 5 + (int32_t)j * 47;
            cv_text(x, 94, &AF_S, dma_names[j], T_MID);
            ric_ui_format_i32(dry_value, dma_vals[j]);
            cv_text_fit(x, 108, &AF_S, dry_value, T_TEXT, T_BG, 55);
        }
#elif FELUCCA_RIC_TIMER5_PROBE_DIAG
        char heartbeat[24] = "IRQ TEST ";
        char timer4_seconds[12];
        ric_ui_format_i32(heartbeat + 9, (int32_t)panel_second);
        ric_ui_format_i32(timer4_seconds, (int32_t)(probe_ticks / (1000000u * FM1_TICKS_PER_US)));
        ric_ui_append(heartbeat, sizeof heartbeat, " / ");
        ric_ui_append(heartbeat, sizeof heartbeat, timer4_seconds);
#elif FELUCCA_RIC_PANEL_POLL_DIAG
        char heartbeat[24] = "POLL TEST ";
        ric_ui_format_i32(heartbeat + 10, (int32_t)panel_second);
#else
        char heartbeat[24] = "PANEL TEST ";
        ric_ui_format_i32(heartbeat + 11, (int32_t)panel_second);
#endif
#if FELUCCA_RIC_AUDIO_POLL_DIAG
        cv_text_fit(5, 78, &AF_S, heartbeat, T_MID, T_BG, 104);
        char timing[20];
        str_cpy(timing, "Hus ", sizeof timing);
        ric_ui_format_i32(timing + 4, ric_dry_poll_half_peak / FM1_TICKS_PER_US);
        cv_text_fit(110, 78, &AF_S, timing, T_MID, T_BG, 62);
        str_cpy(timing, "Gus ", sizeof timing);
        ric_ui_format_i32(timing + 4, ric_dry_poll_gap_peak / FM1_TICKS_PER_US);
        cv_text_fit(174, 78, &AF_S, timing, T_MID, T_BG, 65);
        str_cpy(timing, "PUB ", sizeof timing);
        ric_ui_format_i32(timing + 4, ric_dry_poll_published);
        cv_text_fit(175, 65, &AF_S, timing, T_MID, T_BG, 65);
#else
        cv_text_fit(10, 78, &AF_S, heartbeat, T_MID, T_BG, 220);
#endif
#else
        cv_text_fit(10, 78, &AF_S, "SELECT A PAGE WITH THE PANEL BUTTONS", T_MID, T_BG, 220);
#endif
    }
    ric_ui_blit(0u, 0u);

    ric_ui_begin(240u, 116u, T_BG);
#if FELUCCA_RIC_AUDIO_POLL_DIAG
    if (ric_ui.page != RIC_UI_GLOBAL)
#endif
    for (i = 0; i < 4u; ++i) {
        int32_t x = 5 + (int32_t)i * 59;
        if (!labels[i][0]) continue;
        #if FELUCCA_RIC_PANEL_DRY_DIAG
        cv_rrect(x, 4, 55, ric_ui.page == RIC_UI_PERFORMANCE ? 42 : 78, 6, T_SURF, T_BG);
#else
        cv_rrect(x, 4, 55, 78, 6, T_SURF, T_BG);
#endif
        cv_text_fit(x + 5, 13, &AF_S, labels[i], ink, T_SURF, 46);
        #if FELUCCA_RIC_PANEL_DRY_DIAG
        cv_text_fit(x + 5, ric_ui.page == RIC_UI_PERFORMANCE ? 25 : 37, &AF_M, values[i], T_TEXT, T_SURF, 46);
#else
        cv_text_fit(x + 5, 37, &AF_M, values[i], T_TEXT, T_SURF, 46);
#endif

    }
#if FELUCCA_RIC_PANEL_DRY_DIAG
    if (ric_ui.page == RIC_UI_PERFORMANCE) {
#if FELUCCA_RIC_PERF_DAC_ONLY
        cv_text_fit(5, 33, &AF_S, "DAC ONLY: HOLD PLAY", T_TEXT, T_BG, 230);
#endif
        char value[16];
        const char *names[] = {"KEY", "EVT", "BAD", "ACT", "DAC", "OVR"};
        uint32_t vals[] = {ric_dry_key_edges, ric_dry_events, ric_dry_invalid,
                           ric_dry_active_peak, ric_dry_dac_peak >> OUT_SHIFT, ric_dry_overrange_samples};
        const char *entry_names[] = {"IDLE", "DSP", "PROF", "HALF", "ENTRY"};
        uint32_t entry_vals[] = {ric_dry_dsp_idle_ticks / FM1_TICKS_PER_US, ric_dry_dsp_active_ticks / FM1_TICKS_PER_US,
                                 ric_dry_profile_blocks, ric_dry_half_entries, ric_dry_audio_entries};
        const char *stage_names[] = {"UP", "STRUM", "PART", "DOWN", "TAIL"};
        for (uint32_t j = 0; j < 4u; ++j) {
            int32_t x = 5 + (int32_t)j * 59;
            cv_text(x, 46, &AF_S, stage_names[j], T_MID);
            ric_ui_format_i32(value, (int32_t)(ric_dry_stage_peak[j] / FM1_TICKS_PER_US));
            cv_text_fit(x, 57, &AF_S, value, T_TEXT, T_BG, 45);
        }
        for (uint32_t j = 0; j < 5u; ++j) {
            int32_t x = 5 + (int32_t)j * 47;
            cv_text(x, 69, &AF_S, entry_names[j], T_MID);
            ric_ui_format_i32(value, (int32_t)entry_vals[j]);
            cv_text_fit(x, 80, &AF_S, value, T_TEXT, T_BG, 45);
        }
        for (uint32_t j = 0; j < 6u; ++j) {
            int32_t x = 5 + (int32_t)j * 39;
            cv_text(x, 92, &AF_S, names[j], T_MID);
            ric_ui_format_i32(value, (int32_t)vals[j]);
            cv_text_fit(x, 103, &AF_S, value, T_TEXT, T_BG, 37);
        }
    } else
#endif
    if (ric_ui.page == RIC_UI_SEQUENCER && ric_ui.sequencer_edit && ric_ui.active_track) {
        char vel[16];
        ric_ui_format_i32(vel, TSEL->step[ui.cursor].vel);
        cv_text(9, 84, &AF_S, "PRESET: VEL  OCT-: ACC", T_MID);
        cv_text_r(230, 84, &AF_S, vel, ink, T_BG);
        cv_text_fit(9, 99, &AF_S, "K1 STEP K2 LEN K3 LANE K4 HIT", T_MID, T_BG, 222);
    } else if (ric_ui.page == RIC_UI_SEQUENCER)
        cv_text_fit(9, 94, &AF_S, ric_ui.sequencer_edit ? (ric_ui.active_track ? "K1 STEP K2 LEN K3 LANE K4 HIT" : "K1 STEP  K2 LEN  EDIT CLEAR  REC ARM") : "K1-K3 SOURCE  SELECT: PATTERN", T_MID, T_BG, 222);
    else if (ric_ui.page == RIC_UI_MARBLES)
        cv_text_fit(9, 94, &AF_S, marbles_ui.enabled ? "RUN ON   REC: HOLD   PLAY: TRANSPORT" :
                    "RUN OFF   REC: RUN   PLAY: TRANSPORT", T_MID, T_BG, 222);
    else if (ric_ui.page == RIC_UI_CLOUDS)
        cv_text_fit(9, 94, &AF_S, "ALGO: MODE   SELECT: BANK   REC: FREEZE", T_MID, T_BG, 222);
    else if (ric_ui.page == RIC_UI_RINGS) {
        cv_text_fit(9, 94, &AF_S, ric_ui.rings_model == 3u ?
                    "ALGO: MODEL  REC: STRUM  PRESET: FB" :
                    "ALGO: MODEL  REC: STRUM  PRESET: POS", T_MID, T_BG, 222);
    }
    else if (ric_ui.page == RIC_UI_DRUMS)
        cv_text_fit(9, 94, &AF_S, "SELECT: BANK   PRESET: TRACK LEVEL", T_MID, T_BG, 222);
    else if (ric_ui.page == RIC_UI_EFFECTS)
        cv_text_fit(9, 94, &AF_S, ric_ui.reverb_bypass ?
                    "SELECT: BANK   REC: ENABLE" :
                    "SELECT: BANK   REC: BYPASS", T_MID, T_BG, 222);
    else if (ric_ui.page == RIC_UI_GLOBAL) {
#if FELUCCA_RIC_AUDIO_POLL_DIAG
        char diagnostic[20];
#if FELUCCA_RIC_PERF_EXCITE
        if (ric_dry_perf_view == 4u) {
            /* Manual snapshot. All fields copied before any text rendering. */
            const uint32_t values[] = {ric_dry_audio_entries, ric_dry_poll_published,
                ric_dry_dma_signal.rendered, ric_dry_dma_signal.published,
                ric_dry_dma_signal.discarded, ric_dry_dma_signal.pending_peak != 0u,
                ric_dry_dma_signal.published_peak >> OUT_SHIFT,
                ric_dry_dac_peak >> OUT_SHIFT};
            const char *names[] = {"ENTRY", "PUB", "SYNTH", "AUD PUB",
                "AUD LOST", "PENDING", "PUB PEAK", "GEN PEAK"};
            cv_text_fit(5, 3, &AF_S, ric_dry_float_probe_ok ?
                "C FLOAT: PASS" : "C FLOAT: FAIL", T_TEXT, T_BG, 230);
            for (uint32_t j = 0; j < 8u; ++j) {
                int32_t x = 5 + (int32_t)(j % 3u) * 79;
                int32_t y = 19 + (int32_t)(j / 3u) * 26;
                cv_text_fit(x, y, &AF_S, names[j], T_MID, T_BG, 75);
                ric_ui_format_i32(diagnostic, values[j]);
                cv_text_fit(x, y + 11, &AF_S, diagnostic, T_TEXT, T_BG, 75);
            }
            cv_text_fit(5, 103, &AF_S, "GLO: REFRESH  ALGO: NEXT", T_MID, T_BG, 230);
        } else if (ric_dry_perf_view >= 2u) {
            cv_text_fit(5, 3, &AF_S, ric_dry_profile_enabled ? "LANES us PROFILE ON" : "LANES us PROFILE OFF", T_TEXT, T_BG, 230);
            cv_text_fit(5, 16, &AF_S, ric_dry_perf_view == 2u ? "LANE  N   DSP  PART  DOWN  TAIL" : "LANE  N   UP  STRUM  BLK  REJ", T_MID, T_BG, 230);
            const char *names[] = {"0", "1", "2", "3", "4", "REL", "MIX"};
            for (uint32_t j = 0; j < RIC_PERF_LANE_CLASSES; ++j) {
                const ric_perf_lane_window_t *w = &ric_bench_lane_windows[j];
                uint32_t n = w->block.count;
                uint32_t v[] = {n, n ? w->block.dsp_sum / n / FM1_TICKS_PER_US : 0u,
                    n ? w->stage_sum[2] / n / FM1_TICKS_PER_US : 0u,
                    n ? w->stage_sum[3] / n / FM1_TICKS_PER_US : 0u,
                    n ? w->stage_sum[4] / n / FM1_TICKS_PER_US : 0u};
                if (ric_dry_perf_view == 3u) {
                    v[1] = n ? w->stage_sum[0] / n / FM1_TICKS_PER_US : 0u;
                    v[2] = n ? w->stage_sum[1] / n / FM1_TICKS_PER_US : 0u;
                    v[3] = n ? w->block.block_sum / n / FM1_TICKS_PER_US : 0u;
                    v[4] = w->block.outliers;
                }
                int32_t y = 25 + (int32_t)j * 11;
                cv_text_fit(5, y, &AF_S, names[j], T_MID, T_BG, 33);
                for (uint32_t k = 0; k < 5u; ++k) {
                    ric_ui_format_i32(diagnostic, v[k]);
                    cv_text_fit(41 + (int32_t)k * 39, y, &AF_S, diagnostic, T_TEXT, T_BG, 37);
                }
            }
            cv_text_fit(5, 103, &AF_S, "REL: TAIL ONLY  MIX: BOTH", T_MID, T_BG, 230);
        } else
#endif
        if (ric_dry_perf_view) {
#if FELUCCA_RIC_PERF_EXCITE
            cv_text_fit(5, 3, &AF_S, ric_dry_profile_enabled ? "PROFILE ON  BOOT FIXED" : "PROFILE OFF  BOOT FIXED", T_TEXT, T_BG, 230);
#else
            cv_text_fit(5, 3, &AF_S, ric_dry_profile_enabled ? "PROFILE ON  REC: OFF" : "PROFILE OFF  REC: ON", T_TEXT, T_BG, 230);
#endif
            cv_text_fit(5, 17, &AF_S, "MODE      N     DSPus  BLKus  MAX", T_MID, T_BG, 230);
            cv_text_fit(5, 103, &AF_S, "ALGO: GAPS  GLO: SNAPSHOT", T_MID, T_BG, 230);
            for (uint32_t j = 0; j < 4u; ++j) {
                const ric_perf_window_t *w = &ric_dry_perf_windows[j / 2u][j % 2u];
                const char *names[] = {"OFF I", "OFF A", "ON I", "ON A"};
                uint32_t v[] = {w->count,
                    w->count ? w->dsp_sum / w->count / FM1_TICKS_PER_US : 0u,
                    w->count ? w->block_sum / w->count / FM1_TICKS_PER_US : 0u,
                    w->block_peak / FM1_TICKS_PER_US};
                int32_t y = 27 + (int32_t)j * 12;
                cv_text_fit(5, y, &AF_S, names[j], T_MID, T_BG, 47);
                for (uint32_t k = 0; k < 4u; ++k) {
                    ric_ui_format_i32(diagnostic, v[k]);
                    cv_text_fit(53 + (int32_t)k * 46, y, &AF_S, diagnostic, T_TEXT, T_BG, 44);
                }
            }
#if FELUCCA_RIC_PERF_EXCITE && FELUCCA_RIC_AUDIO_POLL_DIAG
            for (uint32_t j = 0; j < 5u; ++j) {
                int32_t x = 5 + (int32_t)j * 47;
                ric_ui_format_i32(diagnostic, j);
                cv_text_fit(x, 76, &AF_S, diagnostic, T_MID, T_BG, 45);
                ric_ui_format_i32(diagnostic, ric_bench_active_hist[j]);
                cv_text_fit(x, 88, &AF_S, diagnostic, T_TEXT, T_BG, 45);
            }
#else
            for (uint32_t j = 0; j < 2u; ++j) {
                const ric_perf_window_t *w = &ric_dry_panel_windows[j];
                int32_t y = 76 + (int32_t)j * 12;
                cv_text_fit(5, y, &AF_S, j ? "SCAN" : "PANEL", T_MID, T_BG, 47);
                uint32_t v[] = {w->count, w->count ? w->block_sum / w->count / FM1_TICKS_PER_US : 0u,
                                w->block_peak / FM1_TICKS_PER_US};
                for (uint32_t k = 0; k < 3u; ++k) {
                    ric_ui_format_i32(diagnostic, v[k]);
                    cv_text_fit(53 + (int32_t)k * 60, y, &AF_S, diagnostic, T_TEXT, T_BG, 58);
                }
            }
#endif
        } else {
        const char *phase_names[] = {"MAINus", "CANVus", "SETus", "SPIus", "LOOPus"};
        for (uint32_t j = 0; j < RIC_POLL_PHASE_COUNT; ++j) {
            int32_t x = 5 + (int32_t)(j % 3u) * 79;
            int32_t y = 5 + (int32_t)(j / 3u) * 28;
            cv_text_fit(x, y, &AF_S, phase_names[j], T_MID, T_BG, 75);
            ric_ui_format_i32(diagnostic, ric_dry_phase_gap[j] / FM1_TICKS_PER_US);
            cv_text_fit(x, y + 12, &AF_S, diagnostic, T_TEXT, T_BG, 75);
        }
        cv_text_fit(163, 33, &AF_S, "SCANus ", T_MID, T_BG, 75);
        ric_ui_format_i32(diagnostic, ric_dry_scan_peak / FM1_TICKS_PER_US);
        cv_text_fit(163, 45, &AF_S, diagnostic, T_TEXT, T_BG, 75);
        str_cpy(diagnostic, "SCANlate ", sizeof diagnostic);
        ric_ui_format_i32(diagnostic + 9, ric_dry_scan_late);
        cv_text_fit(5, 61, &AF_S, diagnostic, T_MID, T_BG, 114);
        str_cpy(diagnostic, "PRIME ", sizeof diagnostic);
        ric_ui_format_i32(diagnostic + 6, ric_dry_poll_prime);
        cv_text_fit(125, 61, &AF_S, diagnostic, T_MID, T_BG, 110);
        str_cpy(diagnostic, "WAITus ", sizeof diagnostic);
        ric_ui_format_i32(diagnostic + 7, ric_dry_lcd_wait_peak / FM1_TICKS_PER_US);
        cv_text_fit(5, 82, &AF_S, diagnostic, T_MID, T_BG, 114);
        str_cpy(diagnostic, "LCDTO ", sizeof diagnostic);
        ric_ui_format_i32(diagnostic + 6, fm1_lcd_timeouts);
        cv_text_fit(125, 82, &AF_S, diagnostic, T_MID, T_BG, 110);
        cv_text_fit(9, 103, &AF_S, "GLO: SNAPSHOT  HOME: AUDIO", T_MID, T_BG, 222);
        }
#else
        cv_text_fit(9, 94, &AF_S, "K1 BPM   K2 SWING   K3 CLOCK   K4 TUNE", T_MID, T_BG, 222);
#endif
    }
    else
        cv_text_fit(9, 94, &AF_S, "PLAY: TRANSPORT    HOME: PERFORMANCE", T_MID, T_BG, 222);
    ric_ui_blit(0u, 124u);
    ric_ui.draw_dirty = 0u;
    ui.force = 0u;
}
