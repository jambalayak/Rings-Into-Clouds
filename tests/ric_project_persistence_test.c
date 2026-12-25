/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* RIC production UI state, project and flash autosave paths. DSP mailbox endpoints are test doubles. */
#include <stdint.h>
#include <assert.h>
static volatile uint32_t ric_midi_in_ticks[64];
static volatile uint32_t ric_audio_block_start_ticks;
static uint32_t fm1_ticks(void) { return 0u; }
#define main hostsim_main
#include "hostsim.c"
#undef main
/* Host allocation of the real shared event arena (normally supplied by the target consumer). */
ric_rings_event_storage_t ric_rings_event_storage;

static int32_t fm1_enc_take(uint32_t e) { (void)e; return 0; }
static uint32_t irq_start_race, irq_races;
static void fm1_irq_off(void)
{
    if (irq_start_race) {                         /* audio serviced PLAY immediately before main masks it */
        irq_start_race = 0;
        events_block(CTL);
        irq_races++;
    }
}
static void fm1_irq_on(void) {}
static void lcd_sync(void) {}
static void lcd_power(uint32_t s) { (void)s; }   /* (MENU > SCREEN OFF: lcd.c) */
static void lcd_wake_now(void) {}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{ (void)x; (void)y; (void)w; (void)h; (void)p; }
#define FELUCCA_FLASH 1
#include "../firmware/src/gfx.c"
#include "../firmware/src/panel.c"
#include "../firmware/src/ui.c"
#include "../firmware/src/menu_items.c"
static void panel_setup(void) {}

static uint8_t nor[0x100000], flash_ok = 1;
static int erase_error, fail_after = -1;
static uint32_t erases, as_erases;               /* (as_erases: the autosave's two sectors, 0xE5000 / 0xE6000) */
static int st_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst, nor + off, n); return 0; }
static int st_erase(uint32_t off)
{
    erases++;
    as_erases += off >= 0xE5000u && off < 0xE7000u;
    if (erase_error) return -8;
    memset(nor + off, 0xFF, 4096);
    return 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    const uint8_t *s = src;
    uint32_t i;
    if (fail_after == 0) return -9;
    if (fail_after > 0) fail_after--;
    for (i = 0; i < n; i++) nor[off + i] &= s[i];
    return 0;
}
static uint32_t irq_save(void) { return 0; }
static void irq_restore(uint32_t f) { (void)f; }
static uint32_t fl_jedec_ram(void) { return 0; }
static void fl_plain_window_init(void) {}
#define FL_FAR(fn) (fn)
#include "../firmware/src/storage.c"
#include "../firmware/src/upreset.c"
#include "../firmware/src/rings_clouds_abi.h"
static ric_clouds_params_t published_clouds;
static uint32_t sends, prepares, published_chord, published_model;
static ric_rings_performance_t published_performance;
static ric_rings_patch_t published_patch;
static uint16_t reverb[3];
static uint32_t reverb_bypass;
int32_t ric_clouds_get_params(ric_clouds_params_t *p) { (void)p; return -1; }
int32_t ric_clouds_set_params(const ric_clouds_params_t *p) { published_clouds = *p; return 0; }
void ric_clouds_prepare(void) { prepares++; }
int32_t ric_rings_publish_controls(uint32_t model, const ric_rings_performance_t *p,
                                   const ric_rings_patch_t *patch)
{ published_model = model; published_performance = *p; published_patch = *patch;
  published_chord = (uint32_t)p->chord; return 0; }
int32_t ric_reverb_set_params(uint16_t f, uint16_t d, uint16_t m, uint32_t b)
{ reverb[0] = f; reverb[1] = d; reverb[2] = m; reverb_bypass = b; return 0; }
int32_t ric_reverb_set_sends(uint32_t r, uint32_t d) { sends = r | (d << 16); return 0; }
uint32_t ric_reverb_get_sends(void) { return sends; }
#include "../firmware/src/ric_ui_project_state.h"
#include "../firmware/src/ric_ui_project_panel.h"
#include "../firmware/src/project.c"


static void power_on(void)
{
    memset(&song, 0, sizeof song);
    memset(trk, 0, sizeof trk);
    memset(&motion, 0, sizeof motion);
    memset(motion_active, 0, sizeof motion_active);
    memset(&chain, 0, sizeof chain);
    memset(&as, 0, sizeof as);
    memset(&ric_rings_event_storage, 0, sizeof ric_rings_event_storage);
    memset(&ui, 0, sizeof ui);
    memset(&ric_ui, 0, sizeof ric_ui);
    memset(&published_clouds, 0, sizeof published_clouds);
    memset(&marbles_ui, 0, sizeof marbles_ui);
    marbles_ui_ready = 0;
    for (uint8_t dest = 1; dest <= RIC_ROUTING_DRUMS; dest <<= 1)
        assert(ric_routing_requested_set_source(dest, RIC_RINGS_SEQUENCER_STANDARD));
    memset(proj_slot, 0, sizeof proj_slot);
    memset(proj_name, 0, sizeof proj_name);
    sends = prepares = published_chord = 0;
    chain_defaults(&chain_config);
    host_tracks_init();
    for (uint32_t k = 0; k < NTRK; k++) {
        trk[k].eng_req = trk[k].engine = TRK_DEF[k][0];
        for (uint32_t i = 0; i < P_COUNT; i++)
            trk[k].p[i] = param_desc_of(trk[k].eng_req, i)->def;
    }
    transport_req = panic_req = 0;
    fm1_in.notes = fm1_in.buttons = 0;
    fm1_ms = 0;
    ui_prefs = 0;
    panel = PANEL_DEFAULT;
}

static void run_ms(uint32_t ms)
{
    uint32_t end = fm1_ms + ms;
    while (fm1_ms < end) {
        fm1_ms += AS_POLL_MS;
        autosave_poll();
    }
}

static void capture(uint16_t *out)
{
    uint8_t bytes[RIC_EFFECTS_PROJECT_BYTES];
    ric_ui_effects_capture(bytes);
    assert(ric_effects_project_decode(bytes, out));
}

static void restore(const uint16_t *words)
{
    uint8_t bytes[RIC_EFFECTS_PROJECT_BYTES];
    ric_effects_project_encode(bytes, words);
    ric_ui_effects_restore(bytes);
}

static void expect(const uint16_t *words)
{
    uint16_t actual[RIC_EFFECTS_PROJECT_WORDS];
    capture(actual);
    assert(!memcmp(actual, words, sizeof actual));
}

/* Exercise actual grid edit, wire pack/import, project slot load and sequencer velocity. */
static const uint8_t drum_vel[NLANE] = {1, 2, 17, 63, 96, 100, 126, 127};
static void drum_pattern(void)
{
    track_t *d = &trk[PROJ_TRACK_DRUMS];
    d->p[P_SLEN] = NSTEP;
    for (unsigned lane = 0; lane < NLANE; ++lane) {
        grid_hit(d, lane, lane, 1);
        d->step[lane].vel = drum_vel[lane];
        grid_acc(d, NSTEP - NLANE + lane, lane, 1);
        d->step[NSTEP - NLANE + lane].vel = drum_vel[lane];
        d->p[P_LN0 + lane] = (int16_t)(127 - 13 * lane);
    }
    /* Mixed accented/unaccented hits on a single step share the base velocity. */
    grid_hit(d, 16, 0, 1);
    grid_acc(d, 16, 7, 1);
    d->step[16].vel = 41;
    step_set_ratchet(&d->step[16], 4);
    step_set_nudge(&d->step[16], -8);
    d->step[16].probability = 73;
    grid_acc(d, 17, 3, 1);
    grid_hit(d, 17, 3, 0); /* removing a hit also removes the accent */
    assert(!d->step[17].hit && !d->step[17].acc);
}

static void check_drum_pattern(const step_t *steps)
{
    for (unsigned lane = 0; lane < NLANE; ++lane) {
        const step_t *normal = &steps[lane];
        const step_t *accent = &steps[NSTEP - NLANE + lane];
        assert(normal->time == ST_NOTE && normal->hit == (1u << lane) &&
               normal->acc == 0 && normal->vel == drum_vel[lane]);
        assert(accent->time == ST_NOTE && accent->hit == (1u << lane) &&
               accent->acc == (1u << lane) && accent->vel == drum_vel[lane]);
    }
    assert(steps[16].hit == 129 && steps[16].acc == 128 &&
           steps[16].vel == 41 && step_ratchet(&steps[16]) == 4 &&
           step_nudge(&steps[16]) == -8 && steps[16].probability == 73);
    assert(!steps[17].hit && !steps[17].acc);
}

static void check_drum_playback(void)
{
    track_t *d = &trk[PROJ_TRACK_DRUMS];
    for (unsigned lane = 0; lane < NLANE; ++lane) {
        for (unsigned accented = 0; accented < 2; ++accented) {
            unsigned idx = (accented ? NSTEP - NLANE : 0) + lane;
            unsigned found = 0;
            memset(d->v, 0, sizeof d->v);
            d->seq_n = d->seq_hold = 0;
            seq_step(d, &d->step[idx], idx, 1024, SEQ_ROLLED);
            for (unsigned v = 0; v < NVOICE; ++v)
                if (d->v[v].active && d->v[v].note == DRUM_LANE_NOTE[lane]) {
                    assert(d->v[v].vel == (accented ? 127 : drum_vel[lane]));
                    ++found;
                }
            assert(found == 1);
        }
    }
    memset(d->v, 0, sizeof d->v);
    d->seq_n = d->seq_hold = 0;
}

static void drum_project_test(void)
{
    static project_t p;
    static project_store_t raw;
    static step_t expected[NSTEP];
    memset(nor, 0xFF, sizeof nor);
    erases = as_erases = 0;
    power_on();
    assert(!project_boot_session(1));
    track_t *d = &trk[PROJ_TRACK_DRUMS];
    drum_pattern();
    memcpy(expected, d->step, sizeof expected);
    assert(proj_changed());
    song.g[G_BPM] = 137;
    song.sel = PROJ_TRACK_DRUMS;
    trk[PROJ_TRACK_RINGS].step[0].time = ST_NOTE;
    trk[PROJ_TRACK_RINGS].step[0].n = 1;
    trk[PROJ_TRACK_RINGS].step[0].note[0] = 60;
    trk[PROJ_TRACK_RINGS].step[0].vel = 78;
    assert(!project_save_as(2, "DRUM TEST"));
    assert(!proj_changed());
    assert(st_load(OBJ_PROJECT0 + 2, &raw, sizeof raw) == sizeof raw);
    assert(proj_import(&p, &raw, sizeof raw));
    check_drum_pattern(p.t[PROJ_TRACK_DRUMS].step);
    /* Save a different slot and force flash reload: neither slot may alias. */
    d->step[0].vel = 62;
    assert(!project_save_as(3, "SECOND"));
    power_on();
    assert(!project_boot_session(1));
    project_load(3);
    assert(d->step[0].vel == 62 && str_eq(proj_name, "SECOND"));
    drum_mute[PROJ_TRACK_DRUMS] = 255;
    project_load(2);
    check_drum_pattern(d->step);
    assert(!memcmp(d->step, expected, sizeof expected));
    assert(!proj_changed() && !drum_mute[PROJ_TRACK_DRUMS] &&
           song.g[G_BPM] == 137 && song.sel == PROJ_TRACK_DRUMS &&
           str_eq(proj_name, "DRUM TEST"));
    for (unsigned lane = 0; lane < NLANE; ++lane)
        assert(d->p[P_LN0 + lane] == 127 - 13 * lane);
    assert(trk[PROJ_TRACK_RINGS].step[0].note[0] == 60 &&
           trk[PROJ_TRACK_RINGS].step[0].vel == 78);
    puts("RIC drums: all eight lanes, accents, velocity, ratchet/nudge/chance and slot isolation");
    check_drum_playback();
    puts("RIC drums: restored normal and accented hits reach the actual voice velocity");

    /* Every accent and velocity field independently influences the real signature. */
    proj_kept_now();
    for (unsigned lane = 0; lane < NLANE; ++lane) {
        grid_acc(d, lane, lane, 1);
        assert(proj_changed());
        grid_acc(d, lane, lane, 0);
        assert(!proj_changed());
        d->step[lane].vel = (uint8_t)(drum_vel[lane] ^ 1u);
        assert(proj_changed());
        d->step[lane].vel = drum_vel[lane];
        assert(!proj_changed());
    }
    /* First autosave baseline is the manually loaded project, so make it explicit. */
    proj_kept_now();
    as.saved = as.seen = autosave_sig();
    as.t = fm1_ms;
    grid_acc(d, 0, 0, 1);
    run_ms(9000);
    assert(!as.writes);
    run_ms(1500);
    assert(as.writes == 1);
    d->step[1].vel = 55;
    run_ms(70000);
    assert(as.writes == 2);
    power_on();
    assert(project_boot_session(1));
    assert(d->step[0].acc == 1 && d->step[1].vel == 55 && !proj_changed());
    assert(d->step[16].vel == 41 && d->step[16].acc == 128);
    run_ms(120000);
    assert(!as.writes && as_erases == 2);
    puts("RIC drums: isolated accent and velocity edits autosave and restore from boot");
    assert(!project_new());
    for (unsigned i = 0; i < NSTEP; ++i)
        assert(!d->step[i].hit && !d->step[i].acc);
    assert(!proj_changed());
    project_load(2);
    check_drum_pattern(d->step);
    puts("RIC drums: new project clears pattern without deleting saved slots");
}

static void set_routing(uint8_t mask)
{
    for (uint8_t dest = 1; dest <= RIC_ROUTING_DRUMS; dest <<= 1)
        assert(ric_routing_requested_set_source(dest, ric_routing_source(mask, dest)));
}

static void expect_marbles(const marbles_control_t *m, uint8_t route)
{
    assert(!memcmp(marbles_ui.value, m->value, sizeof m->value));
    assert(marbles_ui.enabled == m->enabled && ric_routing_requested_get() == route);
}

static void marbles_project_test(void)
{
    static project_t p;
    static project_store_t raw;
    marbles_control_t def, edited;
    uint16_t words[RIC_MARBLES_PROJECT_WORDS];
    marbles_control_init(&def);
    memset(nor, 0xFF, sizeof nor);
    erases = as_erases = 0;
    power_on();
    assert(!project_boot_session(1));
    expect_marbles(&def, 0);
    assert(!proj_changed());
    /* All eight control values, enabled and each selector influence autosave independently. */
    for (unsigned i = 0; i < MARBLES_PARAM_COUNT; ++i) {
        marbles_ui.value[i] ^= 1u;
        assert(proj_changed() && autosave_sig() != as.saved);
        marbles_ui.value[i] ^= 1u;
        assert(!proj_changed() && autosave_sig() == as.saved);
    }
    marbles_control_toggle_enabled(&marbles_ui);
    assert(proj_changed());
    marbles_control_toggle_enabled(&marbles_ui);
    for (uint8_t bit = 1; bit <= RIC_ROUTING_DRUMS; bit <<= 1) {
        set_routing(bit);
        assert(proj_changed() && autosave_sig() != as.saved);
        set_routing(0);
        assert(!proj_changed() && autosave_sig() == as.saved);
    }
    marbles_ui.bank = MARBLES_BANK_CLOCK;
    assert(!proj_changed()); /* navigation is intentionally excluded */
    edited = def;
    for (unsigned i = 0; i < MARBLES_PARAM_COUNT; ++i)
        edited.value[i] = (uint16_t)(65535u - i * 7919u);
    edited.enabled = 0;
    /* Test all independent combinations via the production FUN10 pack/import/restore. */
    for (uint8_t route = 0; route <= RIC_ROUTING_MASK; ++route) {
        memcpy(marbles_ui.value, edited.value, sizeof edited.value);
        marbles_ui.enabled = edited.enabled;
        set_routing(route);
        project_capture(&p);
        assert(proj_pack(&raw, &p) && proj_import(&p, &raw, sizeof raw));
        assert(ric_marbles_project_decode(p.fm6[0] + RIC_MARBLES_PROJECT_OFFSET, words));
        assert(words[MARBLES_PARAM_COUNT] == 0 && words[MARBLES_PARAM_COUNT + 1] == route);
        marbles_control_init(&marbles_ui);
        set_routing(route ^ RIC_ROUTING_MASK);
        assert(!project_restore_runtime(&p));
        expect_marbles(&edited, route);
        assert(!proj_changed());
    }
    puts("RIC Marbles: all eight routing combinations and ten persisted fields");
    set_routing(5);
    ric_ui.reverb_mix = 2345;
    assert(!project_save_as(0, "MARBLES FX"));
    power_on();
    assert(!project_boot_session(1));
    project_load(0);
    expect_marbles(&edited, 5);
    assert(ric_ui.reverb_mix == 2345 && !proj_changed());

    /* Save a previous FX-only FUN10 (no second extension); retain the effects and default Marbles. */
    project_capture(&p);
    memset(p.fm6[0] + RIC_MARBLES_PROJECT_OFFSET, 0, RIC_MARBLES_PROJECT_BYTES);
    p.sum = proj_sum(&p);
    assert(proj_pack(&raw, &p) && proj_import(&p, &raw, sizeof raw));
    assert(!project_restore_runtime(&p));
    expect_marbles(&def, 0);
    assert(ric_ui.reverb_mix == 2345 && !proj_changed());
    /* A tagged but semantically invalid route must also fall back atomically. */
    words[MARBLES_PARAM_COUNT + 1] = 8;
    ric_marbles_project_encode(p.fm6[0] + RIC_MARBLES_PROJECT_OFFSET, words);
    p.sum = proj_sum(&p);
    assert(proj_pack(&raw, &p) && proj_import(&p, &raw, sizeof raw));
    assert(!project_restore_runtime(&p));
    expect_marbles(&def, 0);
    assert(ric_ui.reverb_mix == 2345);
    puts("RIC Marbles: earlier FX-only / invalid extension defaults without losing effects");

    /* No other state changes: a route and control edit get separate autosaves. */
    as.saved = as.seen = autosave_sig();
    as.t = fm1_ms;
    set_routing(6);
    run_ms(10500);
    assert(as.writes == 1);
    marbles_ui.value[MARBLES_CLOCK_RATE] = 1234;
    run_ms(70000);
    assert(as.writes == 2);
    power_on();
    assert(project_boot_session(1));
    assert(ric_routing_requested_get() == 6 && marbles_ui.value[MARBLES_CLOCK_RATE] == 1234 &&
           ric_ui.reverb_mix == 2345 && !proj_changed());
    run_ms(120000);
    assert(!as.writes);
    /* Torn autosave must leave the previous complete record in charge. */
    marbles_ui.value[MARBLES_CLOCK_RATE] = 5678;
    fail_after = 2;
    run_ms(10500);
    assert(as.err);
    fail_after = -1;
    power_on();
    assert(project_boot_session(1));
    assert(marbles_ui.value[MARBLES_CLOCK_RATE] == 1234 && ric_routing_requested_get() == 6);
    assert(!project_new());
    expect_marbles(&def, 0);
    assert(!proj_changed());
    project_load(0);
    expect_marbles(&edited, 5);
    puts("RIC Marbles: flash slot, isolated autosave changes, torn-write recovery and new project");
}

static void rings_project_test(void)
{
    static const uint32_t slots[4] = {3, 127, 0, 99};
    memset(nor, 0xFF, sizeof nor);
    erases = as_erases = 0;
    power_on();
    assert(!project_boot_session(1));
    track_t *t = &trk[PROJ_TRACK_RINGS];
    t->p[P_SLEN] = 5;
    for (unsigned model = 0; model < RIC_RINGS_PARAMETER_MODEL_COUNT; ++model) {
        ric_ui.rings_model = (uint8_t)model;
        assert(ric_rings_parameter_patch_from_slots(&ric_ui.patch, slots[0], slots[1], slots[2], slots[3]));
        assert(ric_rings_parameter_performance_from_slots(&ric_ui.performance, -17, 1, 111));
        ric_ui.performance.chord = 10;
        ric_ui.rings_dirty = 1;
        ric_ui_publish();
        assert(proj_changed());
        assert(!project_save_as(0, "RINGS TEST"));
        ric_ui.rings_model = (uint8_t)((model + 1) % 5);
        ric_ui.performance.tonic = 24;
        ric_ui.patch.structure = 1.0f;
        ric_ui.rings_dirty = 1;
        ric_ui_publish();
        ui.cursor = NSTEP - 1;
        memset(proj_slot, 0, sizeof proj_slot);
        project_load(0);
        assert(!proj_changed() && ric_ui.rings_model == model && published_model == model);
        assert(t->p[P_E0] == model && t->p[P_E1] == -17 && t->p[P_E2] == slots[0] &&
               t->p[P_E3] == slots[1] && t->p[P_E4] == slots[2] && t->p[P_E5] == slots[3] &&
               t->p[P_E6] == 1 && t->p[P_E7] == 111);
        assert(published_performance.tonic == -17.0f && published_performance.internal_strum &&
               published_performance.fm == 111.0f / 127.0f && published_chord == 10);
        assert(published_patch.structure == slots[0] / 127.0f &&
               published_patch.brightness == slots[1] / 127.0f &&
               published_patch.damping == slots[2] / 127.0f &&
               published_patch.position == slots[3] / 127.0f);
        assert(t->p[P_SLEN] == 5 && ui.cursor == 4);
    }
    puts("RIC Rings: all five models, eight engine parameters, chord and short-pattern cursor restore");
    /* Reject saving while playing, and retain the existing flash project on a failed overwrite. */
    uint32_t before = erases;
    song.playing = 1;
    assert(project_save_as(0, "BUSY") != 0 && erases == before);
    song.playing = 0;
    ric_ui.rings_model = 0;
    ric_ui.rings_dirty = 1;
    ric_ui_publish();
    fail_after = 2;
    assert(project_save_as(0, "TORN") != 0);
    fail_after = -1;
    memset(proj_slot, 0, sizeof proj_slot);
    project_load(0);
    assert(ric_ui.rings_model == 4 && str_eq(proj_name, "RINGS TEST"));
    /* RAM-only fallback still loads saved parameters, but cannot promise a cold boot. */
    flash_ok = 0;
    ric_ui.rings_model = 2;
    ric_ui.rings_dirty = 1;
    ric_ui_publish();
    assert(!project_save_as(1, "RAM TEST"));
    ric_ui.rings_model = 1;
    ric_ui.rings_dirty = 1;
    ric_ui_publish();
    project_load(1);
    assert(ric_ui.rings_model == 2 && str_eq(proj_name, "RAM TEST"));
    flash_ok = 1;
    puts("RIC Rings: busy save refusal, torn manual-save recovery and RAM-only fallback");
}

static uint32_t button_edge(unsigned role)
{
    return 1u << panel.btn[role];
}

static void project_panel_test(void)
{
    char name[13];
    memset(nor, 0xff, sizeof nor);
    erases = as_erases = 0;
    power_on();
    assert(!project_boot_session(1));
    /* Use a learned button map to prove dispatch follows physical roles. */
    uint8_t tmp = panel.btn[B_SAVE];
    panel.btn[B_SAVE] = panel.btn[B_ARP];
    panel.btn[B_ARP] = tmp;
    uint32_t save = button_edge(B_SAVE), confirm = button_edge(B_OCTUP);
    uint32_t cancel = button_edge(B_OCTDN), home = button_edge(B_HOME);
    uint32_t play = button_edge(B_PLAY);
    ric_ui.page = RIC_UI_RINGS;
    assert(!ric_ui_project_dispatch(button_edge(B_ARP), 0, 0));
    assert(ric_ui_project_dispatch(save | confirm, 0, 0));
    assert(ric_ui.page == RIC_UI_PROJECT && ric_ui.project_pending == RIC_PROJECT_IDLE);
    assert(!erases && !proj_changed());
    assert(ric_ui_project_dispatch(confirm, 0, 0)); /* empty cannot load */
    assert(ric_ui.project_pending == RIC_PROJECT_IDLE && !erases);
    /* All four slots, a discrete slot move cannot write or load. */
    for (unsigned slot = 0; slot < 4; ++slot) {
        assert(ric_ui_project_slot() == slot);
        assert(!project_name(slot, name));
        song.g[G_BPM] = (int16_t)(101 + slot);
        assert(ric_ui_project_dispatch(save, 0, 0));
        assert(ric_ui.project_pending == RIC_PROJECT_SAVE && !project_used(slot));
        uint32_t before = erases;
        assert(ric_ui_project_dispatch(0, 0, 0)); /* no repeated edge while held */
        assert(erases == before && ric_ui.project_pending == RIC_PROJECT_SAVE);
        assert(ric_ui_project_dispatch(confirm, 0, 0));
        assert(ric_ui.project_pending == RIC_PROJECT_IDLE && erases == before + 1);
        assert(project_used(slot) && project_name(slot, name) && !proj_changed());
        if (slot != 3) assert(ric_ui_project_dispatch(0, 1, 0));
    }
    assert(ric_ui_project_dispatch(0, INT32_MAX, 0) && ric_ui_project_slot() == 3);
    assert(!proj_changed());
    /* Overwrite confirmation and navigation cancellation. */
    song.g[G_BPM] = 160;
    uint32_t before = erases;
    assert(ric_ui_project_dispatch(save, 0, 0));
    assert(ric_ui.project_pending == RIC_PROJECT_SAVE && ric_ui.project_pending_used);
    assert(ric_ui_project_dispatch(cancel, 0, 0) && !ric_ui.project_pending && erases == before);
    assert(ric_ui_project_dispatch(save, 0, 0));
    assert(ric_ui_project_dispatch(confirm, -1, 0)); /* moving + confirmation cannot write */
    assert(!ric_ui.project_pending && ric_ui_project_slot() == 2 && erases == before);
    assert(ric_ui_project_dispatch(save, 0, 0));
    assert(ric_ui_project_dispatch(save | confirm, 0, 0));
    assert(!ric_ui.project_pending && erases == before);
    assert(ric_ui_project_dispatch(save, 0, 0));
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(erases == before + 1 && !proj_changed());
    /* Dirty-load cancellation: confirm only on a separate physical edge. */
    song.g[G_BPM] = 180;
    assert(ric_ui_project_dispatch(0, -2, 0) && ric_ui_project_slot() == 0);
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(ric_ui.project_pending == RIC_PROJECT_LOAD && song.g[G_BPM] == 180 && proj_changed());
    assert(ric_ui_project_dispatch(cancel, 0, 0));
    assert(song.g[G_BPM] == 180 && proj_changed());
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(song.g[G_BPM] == 101 && !proj_changed());
    /* A clean project edited after requesting load must get a new prompt. */
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(!ric_ui.project_pending_dirty);
    song.g[G_BPM] = 177;
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(!ric_ui.project_pending && song.g[G_BPM] == 177 && str_eq(ui.msg, "CHANGES MADE"));
    assert(ric_ui_project_dispatch(confirm, 0, 0) && ric_ui.project_pending_dirty);
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(song.g[G_BPM] == 101 && !proj_changed());
    assert(ric_ui_project_dispatch(0, 0, 1) && ric_ui_project_slot() == 1);
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(ric_ui_project_dispatch(home, 0, 0)); /* HOME exits and cancels */
    assert(ric_ui.page == RIC_UI_PERFORMANCE && song.g[G_BPM] == 101);
    assert(ric_ui_project_dispatch(save, 0, 0));
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    transport_req = 1; /* even a queued start blocks a confirmed operation */
    before = erases;
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(!ric_ui.project_pending && song.g[G_BPM] == 101 && erases == before);
    transport_req = 0;
    song.playing = 1;
    assert(ric_ui_project_dispatch(save, 0, 0) && !ric_ui.project_pending);
    assert(ric_ui_project_dispatch(confirm, 0, 0) && !ric_ui.project_pending);
    assert(ric_ui_project_dispatch(play, 0, 0) && transport_req == 2);
    song.playing = 0;
    transport_req = 0;
    fm1_in.notes = 1;
    assert(ric_ui_project_dispatch(save, 0, 0) && !ric_ui.project_pending);
    fm1_in.notes = 0;
    /* Recheck the current slot on confirm if an external editor changed selection. */
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    song.g[G_SLOT] = 3;
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(!ric_ui.project_pending && song.g[G_BPM] == 101);
    /* Force flash error; prior slot survives and backend reports failure. */
    song.g[G_BPM] = 166;
    assert(ric_ui_project_dispatch(save, 0, 0));
    fail_after = 2;
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    fail_after = -1;
    assert(str_eq(ui.msg, "SAVE ERROR") && proj_changed());
    memset(proj_slot, 0, sizeof proj_slot);
    for (unsigned slot = 0; slot < 4; ++slot) proj_fetch(slot);
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(song.g[G_BPM] == 160 && !proj_changed());
    assert(ric_ui_project_dispatch(0, 1, 0));
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(ric_ui_project_dispatch(confirm, 0, 0));
    assert(song.g[G_BPM] == 104);
    puts("RIC Project panel: physical SAVE, four slots, explicit confirmation, cancellation, transport and failed-write guards");
}

int main(void)
{
    static const uint16_t defaults[16] = {
        32768,32768,32768,32768,32768,32768,0,48,8,24576,12000,8192,0,0,0,0
    };
    static const uint16_t edited[16] = {
        1,65535,1337,45678,12345,54321,32001,25,7,18000,21000,1234,1,1111,22222,9
    };
    static project_t p;
    static project_store_t raw;
    uint16_t single[16];
    memset(nor, 0xFF, sizeof nor);
    power_on();
    assert(!project_boot_session(1));
    expect(defaults);
    assert(!proj_changed());
    run_ms(120000);
    assert(as.writes == 0 && erases == 0);
    puts("RIC persistence: clean boot defaults stay clean");

    /* Every encoded field alone must make the real signature dirty. */
    for (unsigned i = 0; i < 16; ++i) {
        memcpy(single, defaults, sizeof single);
        single[i] = edited[i];
        restore(single);
        assert(proj_changed() && autosave_sig() != as.saved);
        restore(defaults);
        assert(!proj_changed() && autosave_sig() == as.saved);
    }
    for (unsigned mode = 0; mode < 4; ++mode) {
        memcpy(single, defaults, sizeof single);
        single[8] = mode | 4u | 8u;
        restore(single);
        expect(single);
        assert(published_clouds.playback_mode == mode && published_clouds.freeze && published_clouds.bypass);
    }
    restore(defaults);
    ric_ui.page = RIC_UI_EFFECTS;
    ric_ui.effects_bank = 1;
    song.sel = PROJ_TRACK_DRUMS;
    assert(!proj_changed());
    restore(edited);
    expect(edited);
    assert(project_save_as(1, "FX TEST") == 0);
    assert(!proj_changed());
    assert(st_load(OBJ_PROJECT0 + 1, &raw, sizeof raw) == sizeof raw);
    assert(proj_import(&p, &raw, sizeof raw));
    for (unsigned i = 0; i < sizeof p.fm6; i++)
        assert(((uint8_t *)p.fm6)[i] <= 127);
    assert(ric_effects_project_decode(p.fm6[0], single));
    assert(!memcmp(single, edited, sizeof single));
    restore(defaults);
    memset(proj_slot, 0, sizeof proj_slot); /* force flash load */
    project_load(1);
    expect(edited);
    assert(!proj_changed() && song.sel == PROJ_TRACK_DRUMS && ric_ui.active_track);
    assert(published_clouds.playback_mode == 3 && published_clouds.freeze && !published_clouds.bypass);
    assert(published_clouds.reverb == 0.0f && published_chord == 9 && prepares != 0);
    assert(sends == (1111u | (22222u << 16)) && reverb[0] == 18000 && reverb[1] == 21000 &&
           reverb[2] == 1234 && reverb_bypass == 1);
    puts("RIC persistence: all 16 fields, FUN10 flash save/load, backend publication");

    /* A project with no tagged extension (legacy or malformed) restores defaults. */
    memset(p.fm6, 0, sizeof p.fm6);
    p.sum = proj_sum(&p);
    assert(proj_pack(&raw, &p) && proj_import(&p, &raw, sizeof raw));
    assert(!project_restore_runtime(&p));
    expect(defaults);
    assert(!proj_changed());

    /* Autosave an effects-only change, but never while transport is busy. */
    restore(edited);
    song.playing = 1;
    run_ms(20000);
    assert(as.writes == 0);
    song.playing = 0;
    run_ms(9000);
    assert(as.writes == 0);
    run_ms(1500);
    assert(as.writes == 1 && as_erases == 1);
    run_ms(120000);
    assert(as.writes == 1);
    power_on();
    assert(project_boot_session(1) == 1);
    expect(edited);
    assert(!proj_changed() && as.saved == autosave_sig());
    run_ms(120000);
    assert(as.writes == 0 && as_erases == 1);
    power_on();
    assert(!project_boot_session(0)); /* unsafe last boot */
    expect(defaults);
    run_ms(120000);
    assert(!as.writes && as_erases == 1);
    power_on();
    ui_prefs |= PREF_RESTORE_OFF;
    assert(!project_boot_session(1));
    expect(defaults);
    restore(edited);
    run_ms(120000);
    assert(!as.writes && as_erases == 1);
    puts("RIC persistence: effects-only autosave, restored baseline, crash and opt-out");
    drum_project_test();
    marbles_project_test();
    rings_project_test();
    project_panel_test();
    return 0;
}
