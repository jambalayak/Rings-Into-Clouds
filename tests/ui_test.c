/* SPDX-License-dentifier: PL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), ügelton nstruments */
/* ost test of the U (firmware/src/ui*.c with the sound sources of hostsim.c;
 * the display and the AL are stubs, the buttons and knobs are driven through them):
 *   SOUNDS     a sound load (PRSTS knob / page, TOOLS NT, user preset) changes the sound only: the
 *              steps, LN DV SWN AT, ARP, SCL, the mix stays with the track. Power-on:
 *              every sequencer empty.
 *   PATTRNS   SAV > PRASS: KNOB 1 PAT (factory patterns, then user presets that hold one), OCT+
 *              LOAD; over the user's steps the RPLAC? dialog (OCT- / OCT+); the PRSTS hint.
 *   UNDO       a load keeps a copy of the track; SAV held swaps back what the loads changed (again:
 *              redo); browsing keeps the copy from before the first load; power-on and projects: none.
 *   RC        a tap on every screen arms the selected track and starts PLAY, without navigation.
 *              Long RC never clears. On STP, armed and playing: keys do not write the
 *              cursor step. With the ARP on, the arp's notes are recorded, not the keys.
 *   MD N    MNU > MD > MD N (ROUT): C1-4 (channels 5..16 ignored) / SL, note-offs follow their note-ons.
 *   SAV       refused while playing ("STOP TO SAV"); a used slot asks OVRWRT? (OCT+ / OCT-).
 *   ACTONS    PATTRNS, USR, PROJCT, TOOLS: the knobs pick, OCT+ does it, OCT- cancels or goes
 *              OM, on release, never both together; the OCT LDs (OCT- lit, OCT+ blinks).
 *   TRACKS     the PRSTS knob does nothing there; KNOB 1 is MUT.
 *   RD       SQ > STP on a DRUM track: white keys toggle the selected lane's steps of the page, black
 *              keys 1..8 select the lane (and only they play), 9 held = ACC, 10 / 11 the page; KNOB 1..4 STP
 *              LAN T ACC; the key LDs (hits, the playhead inverted, the lane, ACC, the page keys); a step's
 *              M notes shown on their lanes and made the lane's own by an edit; live recording into the grid
 *              (lane keys on the grid, M keys elsewhere; other M drums as notes; no T holds); 12 BAT from
 *              PATTRNS fills the grid (undo); sound loads keep it, and other engines play it as M notes.
 *   ROLL       the rolling digits of the card values and the header BPM: strips only, the last frame static,
 *              direction, retarget, the snaps (fast turn, names, shape, page, track, palette, force).
 *   SOAK       #63: 150000 random frames (turns, pages, transport, RC / motion, wrapping clocks): no roll
 *              outlives ROLL_RAMS, the cards always equal a forced redraw once the rolls are over.
 *   M6 OPS    (1.2, #76) DT > OPRATOR, OP NV, OPRATOR 2 on an M6 track: KNOB 1 the operator, each of the 84 bytes
 *              the pages edit written alone, SLOT OWN, the sound following, one undo per gesture, the macros on top,
 *              projects and user presets keep the patch; M6 only, not automatable.
 *   USB SRAL #67: MNU > USB SRAL ON (default, the descriptors as before) / O (audio + MD only, class 0):
 *              the menu, the settings, the descriptor at boot (built with the console, as the firmware: LUCCA_CDC).
 *   SCRN O (1.1.5): MNU > DSPLAY > SCRN O against a simulated clock and the panel's commands (lcd_power):
 *              dark after the time, nothing drawn, any input wakes it (SLPOUT, 120 ms, redraw, DSPON) and is
 *              swallowed; dialogs / count-in / UPDAT MOD keep it on; saved; the sound bit for bit while dark.
 * Built and run by tests/run_tests.sh. */
#ifndef LUCCA_CDC
#define LUCCA_CDC 1                                    /* (as src/felucca.c: the console built in, MNU > USB SRAL) */
#endif
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
static uint32_t host_slots[3u * 0x14000u / 4u];          /* USR1..3 (zero: empty), as the flash at 0xA0000 */
#define SMP_USR_XP(k) ((const uint8_t *)host_slots + (k) * SMP_USR_SZ)
#define main hostsim_main
#include "hostsim.c"
#undef main

/* ------------------------------------------------------------ AL stubs --- */
#define M1_NCOL 11u
static const int8_t M1_KYMAP[6][M1_NCOL];
static uint8_t fm1_led[M1_NCOL], fm1_led_dim[M1_NCOL], fm1_led_breath[M1_NCOL], fm1_led_mid[M1_NCOL];
static uint32_t host_dim_lo;                      /* bsp/boards/fm1/fm1_input.h: the glow MNU > LDS asked for (1: DM LO) */
static void fm1_led_dim_level(uint32_t lo) { host_dim_lo = lo; }
static int host_anim;                             /* bsp/boards/fm1/fm1_input.h: the power-on sweep running (it has the LDs) */
static int host_idle, host_idle_glow;             /* .. the idle animation (1.2: MNU > ANM DL) running, its glow */
static int fm1_led_anim_on(void) { return host_anim || host_idle; }
static void fm1_led_idle_start(uint32_t glow) { host_idle = 1; host_idle_glow = (int)glow; }
static int fm1_led_idle_on(void) { return host_idle; }
static void fm1_led_anim_stop(void) { host_anim = host_idle = 0; }
#define M1_TCKS_PR_US 1u
static uint32_t host_ticks, host_pressed, host_notes;
static int32_t host_enc[7];
static uint32_t fm1_ticks(void) { return host_ticks; }
static uint32_t fm1_input_edges(int x) { uint32_t p = host_pressed; (void)x; host_pressed = 0; return p; }
static uint32_t fm1_input_note_edges(void) { uint32_t n = host_notes; host_notes = 0; return n; }
/* host_enc_late: detents the TMR5 scan counts just after a read (#102: while ui_input runs); the next read has them */
static int32_t host_enc_late[7];
static int32_t fm1_enc_take(uint32_t e)
{
    int32_t s = host_enc[e % 7u];
    host_enc[e % 7u] = host_enc_late[e % 7u];
    host_enc_late[e % 7u] = 0;
    return s;
}
static void (*host_wdt_hook)(void);                /* (a test's: time passing in a blocking loop, as panel_setup's) */
static void fm1_wdt_feed(void) { if (host_wdt_hook) host_wdt_hook(); }
#ifndef OST_RQ_STUBS                                   /* (tests/drumfuzz_test.c: its own, an emulated SR) */
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
#endif
static uint16_t host_screen[240 * 240];
/* #181 a blank frame: while host_fl_on, every write of a frame is watched (host_fl_begin .. host_fl_end); a pixel that
 * shows, between two writes, a value that is neither the one before the frame nor the one after (a fill of the
 * background before a canvas lands over it) flashed */
static uint8_t host_fl_on, host_fl_n[240 * 240];
static uint16_t host_fl_was[240 * 240], host_fl_mid[240 * 240];
static void host_put(uint32_t k, uint16_t v)
{
    if (host_fl_on) {
        if (!host_fl_n[k])
            host_fl_was[k] = host_screen[k];
        else if (host_screen[k] != host_fl_was[k] && host_fl_n[k] < 2u)
            host_fl_mid[k] = host_screen[k], host_fl_n[k] = 2;   /* (2: an in-between value kept) */
        if (!host_fl_n[k])
            host_fl_n[k] = 1;
    }
    host_screen[k] = v;
}
static void host_fl_begin(void) { memset(host_fl_n, 0, sizeof host_fl_n); host_fl_on = 1; }
static uint32_t host_fl_end(uint32_t y0, uint32_t y1)   /* the rows y0..y1-1: pixels that flashed */
{
    uint32_t k, n = 0;
    host_fl_on = 0;
    for (k = y0 * 240u; k < y1 * 240u; k++)
        n += host_fl_n[k] == 2u && host_fl_mid[k] != host_screen[k];
    return n;
}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j;
#ifdef U_LL_OOK
    U_LL_OOK(x, y, w, h);                     /* (tests/ui_render.c: what a fill covers is gone) */
#endif
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++)
            host_put((y + j) * 240u + x + i, (uint16_t)((c >> 8) | (c << 8)));
}
static void lcd_sync(void) {}
/* MNU > SCRN O (lcd.c lcd_power / lcd_wake_now): what the panel was told, in order (0 off: DSPO, SLPN;
 * 1 SLPOUT; 2 DSPON; 3 lcd_wake_now), with the time; host_bl the panel showing (the backlight itself stays on: PA2 is
 * the key matrix's /O too, lcd.c lcd_power) */
static uint32_t host_pw_n, host_pw[256], host_pw_ms[256];
static int host_bl = 1;
static void host_pw_log(uint32_t s)
{
    if (host_pw_n < 256u) { host_pw[host_pw_n] = s; host_pw_ms[host_pw_n] = fm1_ms; }
    host_pw_n++;
    host_bl = s != 0u;
}
static void lcd_power(uint32_t s) { host_pw_log(s); }
static void lcd_wake_now(void) { host_pw_log(3u); }
/* (the OM oscilloscope's buffer, scope_buf: fx.c, with hostsim.c) */
static uint32_t host_blit_rows;                    /* rows blitted (what a frame draws) */
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *p)
{
    uint32_t i, j;
    host_blit_rows += h;
    for (j = 0; j < h && y + j < 240u; j++)
        for (i = 0; i < w && x + i < 240u; i++) host_put((y + j) * 240u + x + i, p[j * w + i]);
}
static struct { uint32_t stage; } felucca_dbg;
#define LUCCA_LAS 0
#ifndef LUCCA_VRSON
#define LUCCA_VRSON "TST"
#endif
#include "../firmware/src/gfx.c"
#include "../firmware/src/panel.c"
#include "../firmware/src/ui.c"
#include "../firmware/src/menu_items.c"
#include "../firmware/src/icons.c"
#include "../firmware/src/ui_graph.c"
#include "../firmware/src/ui_draw.c"
#include "../firmware/src/ui_menu.c"
#include "../firmware/src/ui_input.c"
#include "../firmware/src/ui_layer.c"
#include "../firmware/src/upreset.c"
#include "../firmware/src/project.c"

static int check(const char *what, int ok)
{
    printf("ui: %-74s %s\n", what, ok ? "ok" : "AL");
    return ok ? 0 : 1;
}

/* main.c felucca_init */
static void ui_power_on(void)
{
    uint32_t i;
    memset(trk, 0, sizeof trk);
    memset(&song, 0, sizeof song);
    memset(midi_lit_ms, 0, sizeof midi_lit_ms); midi_seen = 0;   /* (1.5.5: no MD N light) */
    memset(&chain, 0, sizeof chain);
    step_record_mask = 0;
    chain_defaults(&chain_config);
    memset(&ui, 0, sizeof ui);
    page_over = 0;                                /* (no layer's knobs; roll_settle's test page gone) */
    cin_left = cin_total = 0;                     /* (no count-in) */
    memset(&nm, 0, sizeof nm);                    /* NAM closed, no project name */
    memset(&mom, 0, sizeof mom);                  /* MOMNTARY: no value held (the pool at power-on) */
    proj_name[0] = 0;
    proj_cur = PROJ_NO_SLOT;
    memset(&favorites, 0, sizeof favorites);
    ml_off();                                     /* (MD LARN off, nothing learned) */
    memset(&undo, 0, sizeof undo);
    fop_op = fop_stg = 0;                         /* (M6's operator pages: OP 1, stage 1, as at power-on) */
    memset(pat_last, 0, sizeof pat_last);
    memset(pat_from, 0, sizeof pat_from);                /* (the header's slot letter: none) */
    memset(proj_slot, 0, sizeof proj_slot);
    memset(up_bank, 0, sizeof up_bank);
    for (i = 0; i < _COUNT; i++)
        song.g[i] = P[i].def;
    undo_depth++;
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        track_defaults(t);
        set_engine_of(t, TRK_D[i][0]);
        apply_preset_to(t, TRK_D[i][1]);
        t->engine = t->eng_req;
        track_defaults_steps(t);
        if (TRK_D[i][2])
            load_pat16(t, PATTRNS[TRK_D[i][2] - 1u].note, PATTRNS[TRK_D[i][2] - 1u].flags);
        pat_sig[i] = steps_sig(t);
        pat_last[i] = TRK_D[i][2];
    }
    undo_depth--;
    song.sel = 0;
    ui.home = 1;
    ui.force = 1;
    panel = PANL_DAULT;
    settings.palette = U_RY_NDX;
    palette_set(U_RY_NDX);
    transport_req = 0;
    panic_req = 0;
    mi_r = mi_w = midi_in_overflow = 0;
    memset(midi_sel_on, 0, sizeof midi_sel_on);
    memset(midi_ch, 0, sizeof midi_ch);
    memset(midi_owners, 0, sizeof midi_owners);
    memset(midi_bend_q8, 0, sizeof midi_bend_q8);
    memset(midi_bend_target, 0, sizeof midi_bend_target);
    memset(kb_chn, 0, sizeof kb_chn);                   /* chord.c: no key, MD chord or last chord */
    memset(mchord, 0, sizeof mchord);
    memset(chord_last, 0, sizeof chord_last);
    perf_held = perf_act = kb_layer = perf_mask = 0;      /* the X layer: nothing held */
    perf_latched = 0;
    memcpy((void *)perf_map, P_D, sizeof P_D);    /* .. its default key map (the settings' 0), no key's effect */
    perf_remap = 0;
    memset(kb_fx, 0, sizeof kb_fx);
    perf_kill = 0;
    perf_mask = 1u << panel.btn[B_X];                  /* (ui_input sets them every frame) */
    kb_mask = layer_bits();
    perf_solo = 0;
    memset(&lys, 0, sizeof lys);
    perf_k[0] = perf_k[1] = perf_k[2] = perf_k[3] = 0;
    settings_hold = OLD_D;
    fm1_in.buttons = fm1_in.notes = 0;
    memset(&motion, 0, sizeof motion);                  /* (main.c: no motion at power-on) */
    memset(motion_active, 0, sizeof motion_active);
    memset(motion_locked, 0, sizeof motion_locked);
    motion_base_valid = motion_full = 0;
    memset(snd_said, 0, sizeof snd_said);               /* (.bss at power-on: nothing said yet) */
    memset(&scrn, 0, sizeof scrn);                        /* MNU > SCRN O: on, idle from now (main.c) */
    scrn.idle = fm1_ms;
    kb_asleep = 0;
    panel_moved = 0;
}
/* card slot drawn with MOTON's mark (ui_draw.c card_mot: its icon, or a long label in the theme colour) */
static int card_motion(uint32_t slot) { return (card_mot >> slot) & 1u; }

/* one U frame (input, then the drawing on the stub display) */
static void frame(void)
{
    host_ticks += 16000u;
    fm1_ms += 16u;
    ui_input();
    ui_draw();
}
static void press(uint32_t label)                 /* a tap: down, a frame, up, a frame */
{
    fm1_in.buttons |= 1u << panel.btn[label];
    host_pressed |= 1u << panel.btn[label];
    frame();
    fm1_in.buttons &= ~(1u << panel.btn[label]);
    frame();
}
static void frames(uint32_t ms) { uint32_t i; for (i = 0; i < ms / 16u; i++) frame(); }
static void btn_down(uint32_t label) { fm1_in.buttons |= 1u << panel.btn[label]; host_pressed |= 1u << panel.btn[label]; }
static void btn_up(uint32_t label) { fm1_in.buttons &= ~(1u << panel.btn[label]); }
static void hold(uint32_t label)                  /* held 0.8 s, then let go */
{
    uint32_t k;
    fm1_in.buttons |= 1u << panel.btn[label];
    host_pressed |= 1u << panel.btn[label];
    for (k = 0; k < 52u; k++)
        frame();
    fm1_in.buttons &= ~(1u << panel.btn[label]);
    frame();
}
static void turn(uint32_t role, int32_t s)
{
    host_enc[panel.enc[role]] += s * panel.dir[role];
    frame();
    host_ticks += 200000u;                        /* (no knob acceleration between the turns) */
}
static void stop_transport(void) { transport_req = 0; song.playing = 0; }
static int16_t stored_param(uint32_t slot, uint32_t track, uint32_t id)
{
    project_t p;
    return proj_import(&p, &proj_slot[slot], sizeof proj_slot[slot]) ? p.t[track].p[id] : -32768;
}
static uint8_t stored_note(uint32_t slot, uint32_t track, uint32_t step)
{
    project_t p;
    return proj_import(&p, &proj_slot[slot], sizeof proj_slot[slot]) ? p.t[track].step[step].note[0] : 0;
}
static int msg_is(const char *s) { return ui.msg_t && str_eq(ui.msg, s); }
static void my_steps(track_t *t)                  /* "recorded" steps */
{
    uint32_t i;
    track_defaults_steps(t);
    for (i = 0; i < 32u; i += 3u) {
        t->step[i].note[0] = (uint8_t)(40 + i);
        t->step[i].n = 1;
        t->step[i].time = ST_NOT;
        t->step[i].vel = 99;
    }
    t->p[P_SLN] = 32;
}

static void go_page(uint32_t graph)               /* the page that draws graph */
{
    uint32_t i;
    for (i = 0; i < NPAS; i++)
        if (PAS[i].graph == graph)
            break;
    ui.home = 0;
    ui.page = (uint8_t)i;
    page_entered();
}
/* SQ > AUTOMATON (1.2): its first row (PLAY, CLAR); + ADD with id (a parameter, V_CANC, V_RATC) on step */
static void go_auto_top(void)
{
    go_page(R_VNTS);
    ui.ev_row = 0;
    ui.ev_keep = 0;
}
static void go_auto_add(uint32_t id, uint32_t step)
{
    go_page(R_VNTS);
    ui.ev_row = 0xu;                          /* (ev_row: the last, + ADD) */
    ui.ev_keep = 0;
    ui.ev_id = (uint8_t)id;
    ui.ev_step = (uint8_t)step;
}
/* the row showing c (VC), selected; 0: not listed */
static int auto_pick(uint32_t c)
{
    uint16_t rw[V_ROWS];
    uint32_t n = ev_list(rw), r;
    for (r = 0; r < n && rw[r] != c; r++)
        ;
    if (r == n)
        return 0;
    ui.ev_row = (uint16_t)r;
    return 1;
}
static int steps_are(const track_t *t, uint32_t n)  /* steps 1..16 = PATTRNS[n], 17..64 empty, LN 16 */
{
    uint32_t i;
    for (i = 0; i < NSTP; i++) {
        uint8_t want = i < 16u ? PATTRNS[n].note[i] : 0u;
        if (t->step[i].note[0] != want || t->step[i].n != (want ? 1u : 0u))
            return 0;
    }
    return t->p[P_SLN] == 16;
}
/* the sound of a track: engine, preset and the parameters that are not the track's own (param_kept) */
static int same_sound(const track_t *a, const track_t *b)
{
    uint32_t i;
    for (i = 0; i < P_COUNT; i++)
        if (!param_kept(i) && a->p[i] != b->p[i])
            return 0;
    return a->eng_req == b->eng_req && a->preset == b->preset;
}

/* the track's  values are DRUM's default kit (core.h DRUM_KT_: what a SAMPL PRC sound loads as) */
static int perc_kit(const track_t *t)
{
    static const int16_t KT[8] = DRUM_KT_;
    return !memcmp(&t->p[P_0], KT, sizeof KT);
}
/* the M drums a DRUM track plays: a kick, a snare and a closed hat each strike their lane and sound */
static int gm_hits_play(track_t *t)
{
    static const uint8_t N[3] = {36, 38, 42}, L[3] = {DV_KCK, DV_SNAR, DV_ATC};
    int32_t o[2u * CTL];
    uint32_t k, i, b, ok = 1, m = t->p[P_MUT], mq = song.master_q12;
    t->p[P_MUT] = 0;
    song.master_q12 = 4096;                       /* (the MASTR knob: main.c; 0 in this test) */
    for (b = 0; b < 256u && (t->xf_on || t->eng_req != t->engine); b++)   /* the engine switch done (its fade) */
        mix_block(o, CTL);
    for (k = 0; k < 3u; k++) {
        uint64_t e = 0;
        int lane = 0;
        trk_note_on(t, N[k], 100);
        for (b = 0; b < 16u; b++) {
            memset(o, 0, sizeof o);
            mix_block(o, CTL);
            for (i = 0; i < 2u * CTL; i++)
                e += (uint64_t)(o[i] < 0 ? -o[i] : o[i]);
            for (i = 0; i < NVOC; i++)
                lane |= t->v[i].active && t->v[i].note == N[k] && (uint32_t)t->v[i].s[0] == L[k];
        }
        trk_note_off(t, N[k]);
        ok &= NNS[t->engine] == &N_DRUM && drum_lane(N[k]) == L[k] && lane && e > 0;
    }
    t->p[P_MUT] = (int16_t)m;
    song.master_q12 = mq;
    return (int)ok;
}

/* sounds never touch the steps; the arp, the scale and the pattern parameters are the track's */
static int test_sound_loads(void)
{
    int bad = 0;
    uint32_t i, empty = 1;
    track_t *t = &trk[0], before;
    ui_power_on();
    for (i = 0; i < NTRK; i++)
        empty &= (uint32_t)seq_is_empty(&trk[i]);
    bad += check("power-on: the four sounds, every sequencer empty, no undo copy", empty && undo.trk == 0 && undo_depth == 0 &&
                 trk[3].eng_req == N_DRUM && trk[3].preset == 0u && trk[0].preset == TRK_D[0][1]);
    my_steps(t);
    t->p[P_0 + 1] = 77;                          /* a sound edit */
    t->p[P_AMOD] = 2;                            /* and the track's own settings */
    t->p[P_AOCT] = 3;
    t->p[P_SCAL] = 2;
    t->p[P_TRANS] = 5;
    t->p[P_SDV] = 1;
    t->p[P_LVL] = 90;
    before = *t;
    turn(N_PRST, 1);                           /* OM: the next preset */
    bad += check("PRSTS on OM loads the sound: steps, LN, DV untouched", t->preset == (uint8_t)((before.preset + 1u) % NNS[0]->npresets) &&
                 !memcmp(t->step, before.step, sizeof t->step) && t->p[P_SLN] == 32 && t->p[P_SDV] == 1);
    bad += check("..ARP, SCL and the mix stay the track's", t->p[P_AMOD] == 2 && t->p[P_AOCT] == 3 && t->p[P_SCAL] == 2 &&
                 t->p[P_TRANS] == 5 && t->p[P_LVL] == 90);
    bad += check("..and no warning about the sequence", !msg_is("T1 SQ RPLACD"));
    for (i = 0; i < NNS[0]->npresets; i++)
        if (str_eq(NNS[0]->presets[i].name, "RAV"))
            break;
    t->p[P_AMOD] = 0;
    t->preset = (uint8_t)(i - 1u);
    turn(N_PRST, 1);
    bad += check("RAV (an ARP preset) leaves the arp off; it suggests pattern 13 ARP", t->preset == i && t->p[P_AMOD] == 0 &&
                 preset_pat_hint() == 12 && ui.ppick == 12 && str_eq(PATTRNS[12].name, "ARP"));
    t->p[P_AMOD] = 2;
    before = *t;
    for (i = 0; i < 6u; i++)                      /* several loads, into the next engine */
        turn(N_PRST, 1);
    bad += check("browsing on, into another engine: the steps still untouched", t->eng_req != before.eng_req &&
                 !memcmp(t->step, before.step, sizeof t->step) && t->p[P_AMOD] == 2);
    bad += check("browsing keeps the copy from before the first load", undo.trk == 1u && undo.what == UNDO_SOUND &&
                 undo.p[P_0 + 1] == before.p[P_0 + 1] && undo.eng == before.eng_req && undo.preset == before.preset);
    t->step[0].note[0] = 99;                      /* recorded after the loads */
    hold(B_SAV);
    bad += check("SAV held: the sound back (UNDO/RDO T1 SOUND); steps recorded since stay", same_sound(t, &before) &&
                 t->step[0].note[0] == 99 && msg_is("UNDO/RDO T1 SOUND"));
    bad += check("SAV held does not open the SAV pages", ui.home);
    hold(B_SAV);
    bad += check("SAV held again: the loads again (redo)", t->eng_req != before.eng_req && t->step[0].note[0] == 99);
    hold(B_SAV);
    t->p[P_LVL] = 50;                           /* a mix change after the undo */
    turn(N_PRST, 1);                           /* a load after an undo copies the track as it is now */
    hold(B_SAV);
    bad += check("a load after the undo: its own copy; the mix (LVL) is never swapped", same_sound(t, &before) && t->p[P_LVL] == 50);
    press(B_SAV);
    bad += check("SAV tap opens the SAV pages (on release)", !ui.home && cur_page()->fam == AM_SAV);
    /* TOOLS NT, user preset load: the sound only, undoable; one copy for all tracks */
    ui_power_on();
    my_steps(&trk[PROJ_TRACK_DRUMS]);
    before = trk[PROJ_TRACK_DRUMS];
    track_select(PROJ_TRACK_DRUMS);
    set_engine(trk[PROJ_TRACK_DRUMS].eng_req);         /* TOOLS NT */
    bad += check("TOOLS NT: the sound only (steps kept), a copy of Drums", undo.trk == PROJ_TRACK_DRUMS + 1u &&
                 !memcmp(trk[PROJ_TRACK_DRUMS].step, before.step, sizeof before.step));
    track_select(0);
    my_steps(&trk[0]);
    trk[0].p[P_SDV] = 2;
    up_store(3, "MN");
    bad += check("a user preset keeps its pattern in the record (format unchanged)", up_has_pat(3) && up_rec(3)->note[0] == 40);
    trk[0].p[P_SDV] = 0;
    track_defaults_steps(&trk[0]);
    trk[0].step[5].note[0] = 33;
    trk[0].step[5].n = 1;
    before = trk[0];
    up_load(3);
    bad += check("a user preset load: the sound only (steps, DV kept); the copy is now T1's", trk[0].user == 4u && undo.trk == 1u &&
                 !memcmp(trk[0].step, before.step, sizeof before.step) && trk[0].p[P_SDV] == 0);
    undo_swap();
    bad += check("undo of a user preset load", trk[0].user == 0 && !memcmp(trk[0].step, before.step, sizeof before.step));
    /* project load: no copy, and the old one is gone */
    project_save(1);
    up_load(3);
    project_load(1);
    bad += check("a project load drops the copy and takes none", undo.trk == 0 && undo_depth == 0);
    ui_power_on();
    bad += check("SAMPL factory browsing has four melodic presets and no PRC",
                 NNS[4]->npresets == 4u && str_eq(NNS[4]->presets[0].name, "PANO") &&
                 str_eq(NNS[4]->presets[3].name, "SAX"));
    {   /* TRAN (ST 1, preset 1) is gone: both are PANO aliases, kept for old data, never offered */
        const param_desc_t *sd = &NNS[4]->edit[0];
        uint32_t all, pos, k, e, pos0, shown = 0;
        set_engine_of(TSL, 4);
        pos0 = preset_all_pos(&all);
        TSL->preset = 1;
        TSL->p[P_0] = 1;
        pos = preset_all_pos(&all);
        for (k = 0; k < all; k++)
            if (preset_all_at(k, &e) == 4u)
                shown++;
        e = preset_all_at(pos0 + 1u, &k);
        apply_preset_to(TSL, 1);
        bad += check("SAMPL: old ST 1 / preset 1 (TRAN) play PANO; browsing and knobs skip them",
                     SMP_STS[1].z0 == SMP_STS[0].z0 && SMP_STS[1].nz == SMP_STS[0].nz && pos == pos0 &&
                     shown == 3u && e == 4u && k == 2u && TSL->preset == 0u && TSL->p[P_0] == 0 &&
                     str_eq(sd->names[1], "PANO") && enum_step(sd, 0, 1) == 2 && enum_step(sd, 2, 1) == 0 &&
                     enum_step(sd, 1, 2) == 2 && enum_orig(sd, 1) == 0 && enum_orig(sd, 5) == 5 &&
                     enum_orig(&NNS[8]->edit[0], 1) == 0);
        bad += check("SAMPL / RAN ST 4 (PRC, retired): a PANO alias, knobs skip it, USR1..3 stay 5..7",
                     str_eq(sd->names[SMP_ST_PRC], "PANO") && enum_orig(sd, SMP_ST_PRC) == 0 &&
                     enum_step(sd, 3, 4) == 5 && enum_step(sd, 5, 4) == 3 && str_eq(sd->names[5], "USR1") &&
                     str_eq(sd->names[7], "USR3") && sd->max == 7 &&
                     enum_orig(&NNS[8]->edit[0], SMP_ST_PRC) == 0 && SMP_STS[SMP_ST_PRC].z0 == SMP_STS[0].z0);
    }
    host_legacy_sample_perc(t);                /* SAMPL PRC (ST 4, retired after 1.0.2): every load gives DRUM */
    t->preset = 4;                             /* a project written before the factory removal */
    my_steps(t);
    t->p[P_LVL] = 71;
    t->p[P_DST] = 33;
    before = *t;
    project_save(0);
    apply_preset_to(t, 0);
    track_defaults_steps(t);
    project_load(0);
    bad += check("saved SAMPL PRC project: a DRUM track (its kit), the rest of the sound and every step kept",
                 t->eng_req == N_DRUM && t->preset == 0u && perc_kit(t) &&
                 !memcmp(t->p, before.p, P_0 * sizeof t->p[0]) && !memcmp(t->step, before.step, sizeof t->step));
    bad += check("  its M hits play as drums (kick, snare, closed hat on their lanes)", gm_hits_play(t));
    {   /* a user preset of SAMPL PRC (UP_PUT from an older editor, or a bank read): DRUM, its kit */
        up_rec_t r;
        int16_t keep[P_COUNT];
        uint32_t k;
        memset(&r, 0, sizeof r);
        r.used = UP_USD; r.ver = UP_VR; r.engine = N_SAMPL; r.np = P_COUNT;
        memcpy(r.name, "OLD PRC", 8);
        host_legacy_sample_perc(t);
        for (k = 0; k < P_COUNT; k++)
            up_set_value(&r, k, t->p[k]);
        up_migrate(&r);
        *up_rec(7) = r;
        set_engine_of(t, 0);
        memcpy(keep, t->p, sizeof keep);
        song.sel = (uint8_t)(t - trk);
        up_load(7);
        bad += check("SAMPL PRC user preset: loads as a DRUM track (its kit)", t->eng_req == N_DRUM && perc_kit(t) &&
                     t->p[P_LVL] == keep[P_LVL]);
        bad += check("  its M hits play as drums", gm_hits_play(t));
        memset(up_rec(7), 0, sizeof r);
    }
    set_engine_of(t, 0);
    apply_preset_to(t, SMP_ST_PRC);             /* (engine 0: an ANALO preset 4, not PRC) */
    bad += check("factory preset 4 of another engine stays that engine's", t->eng_req == 0u && t->preset == 4u);
    set_engine_of(t, N_SAMPL);
    apply_preset_to(t, SMP_ST_PRC);             /* SAMPL preset 4 (once PRC): the editor's PRST, a favourite */
    bad += check("SAMPL preset 4 (once PRC): DRUM's kit", t->eng_req == N_DRUM && t->preset == 0u && perc_kit(t) &&
                 gm_hits_play(t));
    ui_power_on();
    host_legacy_sample_perc(&trk[3]);
    my_steps(&trk[3]);
    trk[3].p[P_SDV] = 3;
    before = trk[3];
    project_save(1);
    project_v6_t legacy = {0};
    project_t decoded;
    proj_import(&decoded, &proj_slot[1], sizeof proj_slot[1]);
    legacy.magic = PROJ_MAC_V6; legacy.size = sizeof legacy;
    legacy.parts = 0; legacy.phys = PROJ_PYS;
    memcpy(legacy.g, decoded.g, sizeof legacy.g);
    for (uint32_t ti = 0; ti < NTRK; ti++) {
        memcpy(legacy.t[ti].p, decoded.t[ti].p, 61u * sizeof(int16_t));
        memcpy(legacy.t[ti].p + 61, decoded.t[ti].p + P_0, 8u * sizeof(int16_t));
        legacy.t[ti].engine = decoded.t[ti].engine; legacy.t[ti].preset = decoded.t[ti].preset;
        for (uint32_t st = 0; st < NSTP; st++) memcpy(&legacy.t[ti].step[st], &decoded.t[ti].step[st], sizeof(step10_t));
    }
    legacy.t[3].engine = 0;
    legacy.g[_DRLVL] = 71; legacy.g[_DRRV] = 43;
    legacy.g[_RTYP] = 10;                               /* (id 24 was the M drum part's MD channel: 10) */
    legacy.sum = proj_hash(&legacy, offsetof(project_v6_t, sum));
    memcpy(&proj_slot[1], &legacy, sizeof legacy);
    project_load(1);
    bad += check("old M projects (the drum part) load as DRUM's kit, their mix and steps kept",
                 trk[3].eng_req == N_DRUM && trk[3].preset == 0u && perc_kit(&trk[3]) &&
                 trk[3].p[P_LVL] == 71 && trk[3].p[P_RV] == 0 && trk[3].p[P_SDV] == 3 &&
                 !memcmp(trk[3].step, before.step, sizeof trk[3].step));
    bad += check("  their M hits play as drums", gm_hits_play(&trk[3]));
    bad += check("  its old drum-channel id (24) loads as the reserved global default", song.g[_RTYP] == 0);
    printf("ui: undo copy %u bytes\n", (unsigned)sizeof undo);
    return bad;
}

/* SAV > PRASS: K1 PAT, OCT+ LOAD; the dialog over the user's steps; undo */
static int test_patterns(void)
{
    int bad = 0;
    track_t *t = &trk[0], before;
    ui_power_on();
    go_page(R_PATS);
    bad += check("1.2: PRASS is a SAV page (SAV > PRASS)", cur_page()->fam == AM_SAV &&
                 str_eq(cur_page()->title, "PRASS") && !song.seq_mode);
    before = *t;
    turn(N_K2, 1);
    bad += check("KNOB 2 loads nothing (the knobs only pick)", seq_is_empty(t) && ui.confirm == C_NON);
    press(B_OCTUP);                               /* LOAD 01 ACD into the empty sequencer */
    bad += check("LOAD into an empty sequencer: at once, LOADD 01 ACD", ui.confirm == C_NON && steps_are(t, 0) &&
                 msg_is("LOADD 01 ACD"));
    bad += check("..the sound and the track's settings untouched", same_sound(t, &before) && t->p[P_SDV] == before.p[P_SDV] &&
                 t->p[P_AMOD] == before.p[P_AMOD]);
    turn(N_K1, 2);
    press(B_OCTUP);
    bad += check("a loaded pattern, untouched: the next one without asking (03 MLODY)", ui.confirm == C_NON && steps_are(t, 2) &&
                 msg_is("LOADD 03 MLODY"));
    hold(B_SAV);
    bad += check("SAV held: back past both loads (empty again), the sound untouched", seq_is_empty(t) && same_sound(t, &before) &&
                 t->p[P_SLN] == before.p[P_SLN]);
    hold(B_SAV);                                 /* redo */
    t->step[3].note[0] = 70;                      /* an edit: the user's steps now */
    t->step[3].n = 1;
    t->step[3].time = ST_NOT;
    press(B_OCTUP);
    bad += check("edited steps: the RPLAC T1 SQUNC? dialog", ui.confirm == C_LOAD_PAT && ui.confirm_trk == 0u &&
                 t->step[3].note[0] == 70);
    press(B_OCTDN);
    bad += check("OCT- keeps them", ui.confirm == C_NON && t->step[3].note[0] == 70);
    my_steps(t);
    before = *t;
    turn(N_K1, 9);                               /* 12 BAT */
    press(B_OCTUP);
    press(B_OCTUP);
    bad += check("OCT+ loads (12 BAT), then OLD SAV: UNDO", ui.confirm == C_NON && steps_are(t, 11) &&
                 msg_is("LOADD 12 BAT") && str_eq(ui.msg2, "[SAV] OLD TO UNDO"));
    hold(B_SAV);
    bad += check("SAV held: the user's steps and LN back", !memcmp(t->step, before.step, sizeof t->step) && t->p[P_SLN] == 32);
    /* a user preset's pattern: listed after the factory ones as U06, with its LN DV SWN AT */
    t->p[P_SDV] = 2;
    t->p[P_SSWN] = 40;
    up_store(5, "UPAT");
    t->p[P_SDV] = 0;
    t->p[P_SSWN] = 0;
    up_store(6, "NOPAT");
    memset(up_rec(6)->note, 0, sizeof up_rec(6)->note);   /* .. a record with no pattern: not listed */
    bad += check("user presets with a pattern are listed after the factory ones", pat_count() == NPATTRNS + 1u);
    track_defaults_steps(t);
    turn(N_K1, 20);                              /* (to the end of the list) */
    press(B_OCTUP);
    bad += check("LOAD U06: its 16 steps, LN 16 (at most), DV and SWN", msg_is("LOADD U06 UPAT") && t->step[0].note[0] == 40 &&
                 t->step[3].note[0] == 43 && !t->step[30].n && t->p[P_SLN] == 16 && t->p[P_SDV] == 2 && t->p[P_SSWN] == 40);
    /* a project's steps count as the user's */
    project_save(2);
    project_load(2);
    press(B_OCTUP);
    bad += check("over a project's steps: the dialog", ui.confirm == C_LOAD_PAT);
    press(B_OCTDN);
    /* the hint: PRSTS page K3 PAT, and a load moves the pick there */
    go_page(R_BROWS);
    turn(N_K1, 1);
    bad += check("PRSTS: a factory preset's suggested pattern becomes the pick", preset_pat_hint() >= 0 &&
                 ui.ppick == (uint8_t)preset_pat_hint());
    return bad;
}

static int test_rec(void)
{
    static const uint8_t AMS[3] = {AM_TRK, AM_SQ, AM_ARP};
    int bad = 0;
    uint32_t k;
    for (k = 0; k < 3u; k++) {
        ui_power_on();
        track_select(PROJ_TRACK_DRUMS);
        if (k == 1u) track_select(PROJ_TRACK_RNS); /* STP's note-entry test is the Rings piano roll, not the Drums grid */
        open_family(AMS[k]);
        if (k == 1u) open_family(AMS[k]);   /* SQ enters MARBLS; the RC test is for STP */
        press(B_RC);
        bad += check(k == 0 ? "RC on TRACKS: arms the selected track, PLAY starts" :
                     k == 1 ? "#133 RC on SQ > STP: arms the selected track for step recording, PLAY does not start" :
                     "RC on ARP: arms the selected track, PLAY starts",
                     song.rec == (1u << (k == 1u ? PROJ_TRACK_RNS : PROJ_TRACK_DRUMS)) &&
                     (k == 1u ? transport_req == 0u && msg_is("KYS WRT STPS") : transport_req == 1u));
        song.playing = 1;
        transport_req = 0;
        frames(400);                                   /* (not a double tap: that locks the RC layer) */
        press(B_RC);
        bad += check("RC again disarms (the transport runs on)", song.rec == 0u && transport_req == 0u);
        frames(400);
        hold(B_RC);                                   /* 1.1.5: held, the RC layer (ui_layer.c); the arming stays */
        bad += check("RC held: its layer, closed when let go; no dialog, the arming as it was",
                     ui.confirm == C_NON && song.rec == 0u && !ui.layer && !transport_req);
        ui.confirm = 0;
    }
    ui_power_on();
    press(B_RC);
    bad += check("RC on OM records without changing the screen", ui.home && song.rec == 1u && transport_req == 1u);
    /* STP page: armed + playing -> the keys record live only */
    ui_power_on();
    open_family(AM_SQ);
    open_family(AM_SQ);                       /* MARBLS -> STP */
    bad += check("SQ opens STP", cur_page()->scope == SC_STP);
    press(B_RC);
    song.playing = 1;
    transport_req = 0;
    fm1_in.notes = host_notes = 1u << 7;
    frame();
    fm1_in.notes = 0;
    frame();
    bad += check("STP, armed and playing: a key does not write the cursor step", !trk[0].step[0].n && ui.cursor == 0);
    song.rec = 0;
    fm1_in.notes = host_notes = 1u << 7;
    frame();
    fm1_in.notes = 0;
    frame();
    bad += check("#133 STP, not armed: the key only plays (nothing written, the cursor stays)",
                 !trk[0].step[0].n && ui.cursor == 0);
    song.rec = 1;
    song.playing = 0;
    fm1_in.notes = host_notes = 1u << 7;
    frame();
    fm1_in.notes = 0;
    frame();
    bad += check("#133 STP, armed and stopped: the key writes the cursor step (and moves on)",
                 trk[0].step[0].n == 1 && ui.cursor == 1);
    /* ARP: the arp's notes are recorded, not the key */
    ui_power_on();
    {
        track_t *t = &trk[0];
        uint32_t i, n = 0, notes = 0;
        t->engine = t->eng_req;
        t->p[P_AMOD] = 1;
        t->p[P_AOCT] = 2;
        t->p[P_APROB] = 127;
        song.rec = 1;
        song.playing = 1;
        input_on(t, 60, 100);
        for (i = 0; i < NSTP; i++)
            n += t->step[i].n;
        bad += check("ARP on: the key held is not recorded", n == 0);
        arp_tick(t, 1);
        for (i = 0; i < NSTP; i++)
            if (t->step[i].n)
                notes = t->step[i].note[0];
        bad += check("ARP on: the note the arp plays is recorded", notes == 60u);
        t->p[P_AMOD] = 0;
        input_off(t, 60);
    }
    return bad;
}

static uint32_t gated_notes(const track_t *t)
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOC; i++) n += t->v[i].gate != 0;
    return n;
}

static int test_midi(void)
{
    int bad = 0;
    track_t *a, *b;
    ui_power_on();
    song.sel = PROJ_TRACK_DRUMS;
    midi_hint = 0;
    midi_event(0x90, 0, 60, 100); midi_event(0x90, 9, 61, 100);
    bad += check("ROUT C1-4 (default): channel 1 -> part 1, channel 10 ignored",
                 song.g[_ROUT] == 0 && midi_sel_on[0][60] == 1u && !midi_sel_on[9][61] && !gated_notes(&trk[2]));
    bad += check("a note into another track tells the U", midi_hint == 1u);
    frame(); bad += check("MD N -> T1 shown", msg_is("MD N -> T1"));
    song.g[_ROUT] = 1;
    midi_event(0x80, 0, 60, 0); midi_event(0x90, 0, 62, 100);
    bad += check("ROUT changes: note-off releases original owner, new note uses selection",
                 !gated_notes(&trk[0]) && midi_sel_on[0][62] == 4u && midi_track(4) == &trk[3]);
    song.sel = PROJ_TRACK_RNS; midi_event(0x80, 0, 62, 0);
    bad += check("note-off after selection follows the note-on's track", !midi_sel_on[0][62]);
    midi_event(0x80, 9, 61, 0);
    ui_power_on();
    song.g[_ROUT] = 1;
    midi_event(0x90, 0, 60, 100);
    song.sel = PROJ_TRACK_DRUMS;
    midi_event(0x90, 0, 60, 100);
    bad += check("same MD channel/pitch on a new selected track releases its old owner",
                 !gated_notes(&trk[0]) && gated_notes(&trk[3]) && midi_sel_on[0][60] == 4u);
    midi_event(0x80, 0, 60, 0);
    midi_event(0x80, 0, 60, 0);
    bad += check("both note-offs after a MD ownership change leave neither track held",
                 !gated_notes(&trk[0]) && !gated_notes(&trk[3]) && !midi_sel_on[0][60]);
    ui_power_on();
    song.sel = PROJ_TRACK_DRUMS; song.g[_ROUT] = 1;
    midi_event(0x90, 0, 61, 100);
    song.g[_ROUT] = 0;
    midi_event(0x90, 0, 61, 100);
    midi_event(0x80, 0, 61, 0);
    bad += check("same channel/pitch across a ROUT change cannot leave its previous part held",
                 !gated_notes(&trk[3]) && !gated_notes(&trk[0]) && !midi_sel_on[0][61]);
    {
        uint32_t hold;
        for (hold = 0; hold < 2u; hold++) {
            ui_power_on();
            song.g[_ROUT] = 1;
            trk[0].p[P_AMOD] = 1; trk[0].p[P_AOLD] = (int16_t)hold;
            midi_event(0x90, 0, 60, 100);
            song.sel = PROJ_TRACK_DRUMS;
            midi_event(0x90, 0, 60, 100);
            bad += check("MD ownership transfer releases old ARP keys and respects explicit OLD",
                         !trk[0].arp_phys && trk[0].nheld == hold && midi_sel_on[0][60] == 4u);
        }
    }
    ui_power_on();
    trk[3].p[P_AMOD] = trk[3].p[P_AOLD] = 1;
    midi_event(0x90, 0, 60, 100);
    midi_event(0x90, 1, 64, 100);
    song.playing = 1;
    {
        uint32_t i, held = 0;
        for (i = 0; i < MQ; i++) midi_in_event(0x643C9909u);
        midi_in_event(0x003C8908u);                      /* note-off lost to a full ring */
        events_block(CTL);
        for (i = 0; i < NTRK * NVOC; i++) held += trk[i / NVOC].v[i % NVOC].gate;
        bad += check("MD overflow releases held notes and latched ARP, keeps transport running",
                     !held && !trk[3].nheld && !trk[3].arp_phys && !midi_sel_on[0][60] &&
                     !midi_sel_on[1][64] && !midi_in_overflow && mi_r == mi_w && song.playing);
        midi_in_event(0x643D9009u);
        events_block(CTL);
        bad += check("MD accepts a fresh note after overflow recovery", midi_sel_on[0][61] == 1u && trk[0].v[0].gate);
    }
    {   /* 1.2: MNU > MD > MD N (up to 1.1.5 LO > SYSTM K3 ROUT): the project's _ROUT, its names ROUT's */
        uint32_t k;
        int16_t r0 = song.g[_ROUT];
        int ok = M_TAB[M_MDN] == MTAB_MD && str_eq(M_NAM[M_MDN], "MD N") &&
                 menu_n(M_MDN) == (uint32_t)P[_ROUT].max + 1u;
        for (k = 0; k < menu_n(M_MDN); k++) {
            menu_put(M_MDN, k);
            ok &= song.g[_ROUT] == (int16_t)k && menu_get(M_MDN) == k && str_eq(menu_vname(M_MDN, k), P[_ROUT].names[k]);
        }
        menu_put(M_MDN, 1u);
        ok &= str_eq(menu_vname(M_MDN, menu_get(M_MDN)), "SL");
        song.g[_ROUT] = r0;
        bad += check("MNU > MD > MD N: C1-4 / SL / C5-8 .. C13-16, the project's ROUT (_ROUT)", ok);
    }
    {   /* #192: PRSTS loads into the selected track for good (no preview): MD N SL plays it on any channel;
         * C1-4 (the default) keeps channel 1 on track 1 whatever is selected, so browsing on T3 is not heard there */
        uint8_t e1 = trk[0].eng_req, p1 = trk[0].preset, e3, p3;
        int ok;
        ui_power_on();
        song.sel = PROJ_TRACK_DRUMS;
        go_page(R_BROWS);
        e3 = TSL->eng_req; p3 = TSL->preset;
        e1 = trk[0].eng_req; p1 = trk[0].preset;
        turn(N_PRST, 1);
        turn(N_PRST, 1);
        ok = (TSL->eng_req != e3 || TSL->preset != p3) && trk[0].eng_req == e1 && trk[0].preset == p1;
        song.g[_ROUT] = 1;                             /* SL */
        midi_event(0x90, 0, 60, 100);
        ok &= gated_notes(&trk[3]) == 1u && !gated_notes(&trk[0]) && midi_sel_on[0][60] == 4u;
        midi_event(0x80, 0, 60, 0);
        song.g[_ROUT] = 0;                             /* C1-4 */
        midi_event(0x90, 0, 60, 100);
        ok &= gated_notes(&trk[0]) == 1u && !gated_notes(&trk[3]) && midi_sel_on[0][60] == 1u;
        midi_event(0x80, 0, 60, 0);
        midi_event(0x90, 2, 62, 100);                    /* C1-4: retired channel 3 is ignored */
        ok &= !gated_notes(&trk[1]) && !gated_notes(&trk[2]) && !midi_sel_on[2][62];
        midi_event(0x80, 2, 62, 0);
        bad += check("#192 PRSTS on Drums: SL plays the loaded sound, C1-4 channel 1 stays Rings and retired channel 3 is ignored", ok);
    }
    return bad;
}

static int test_save(void)
{
    int bad = 0;
    uint32_t i;
    ui_power_on();
    trk[0].p[P_0] = 5;
    press(B_SAV);
    bad += check("SAV opens USR with SAV selected, without writing a slot",
                 !ui.home && cur_page()->graph == R_USR && ui.act == 4u && !up_used(0));
    press(B_OCTUP);
    bad += check("SAV then OCT+ opens NAM (the automatic name), writes nothing yet",
                 name_on() && nm.kind == NK_USR_SAV && str_eq(nm.s, nm.ph) && nm.cur == nm.len && !up_used(0));
    press(B_OCTUP);
    {
        char nmb[16], au[16];
        up_name(0, nmb);
        up_auto_name(au, trk[0].eng_req, 0);
        bad += check("..OCT+ again stores the edited sound with that name (SAV, OCT+, OCT+)",
                     !name_on() && up_used(0) && up_value(up_rec(0), P_0) == 5 && ui.act == 0u && str_eq(nmb, au));
    }
    press(B_SAV);
    bad += check("1.5 (#173): SAV again: PRSTS (the engines and sounds, one tap on)", cur_page()->graph == R_BROWS);
    press(B_SAV);
    bad += check("1.2: SAV again: PRASS (the patterns, after the sounds)", cur_page()->graph == R_PATS);
    press(B_SAV);
    bad += check("SAV again still cycles to PROJCT", cur_page()->graph == R_SLOTS);
    go_home();
    press(B_SAV);
    bad += check("SAV from OM returns directly to USR, even after visiting PROJCT",
                 cur_page()->graph == R_USR && ui.act == 4u);
    press(B_OCTUP);
    bad += check("direct SAV still asks before overwriting an occupied slot",
                 ui.confirm == C_OVR_USR && up_value(up_rec(0), P_0) == 5);
    press(B_OCTDN);
    ui_power_on();
    song.playing = 1;
    project_save(0);
    bad += check("project save while playing: refused, STOP TO SAV", !project_used(0) && msg_is("STOP TO SAV"));
    bad += check("user preset save while playing: refused", up_store(0, "X") == 2 && !up_used(0));
    song.playing = 0;
    transport_req = 1;
    project_save(0);
    bad += check("a pending PLAY cannot save a project", !project_used(0) && msg_is("STOP TO SAV"));
    bad += check("a pending PLAY cannot save a user preset", up_store(0, "X") == 2 && !up_used(0));
    transport_req = 0;
    chain.armed = 1;
    bad += check("a pending SON cannot save a user preset", up_store(0, "X") == 2 && !up_used(0));
    chain.armed = 0;
    song.playing = 1;
    for (i = 0; i < NPAS; i++)
        if (PAS[i].graph == R_SLOTS)
            break;
    ui.home = 0;
    ui.page = (uint8_t)i;
    page_entered();
    ui.msg_t = 0;
    turn(N_K4, 1);                               /* SAV picked */
    bad += check("PROJCT KNOB 4 picks SAV, saves nothing", ui.act == 4u && !project_used(0) && !ui.msg_t);
    press(B_OCTUP);
    bad += check("OCT+ while playing: STOP TO SAV, no NAM", msg_is("STOP TO SAV") && !project_used(0) &&
                 song.g[_SAV] == 0 && !name_on());
    stop_transport();
    turn(N_K4, 1);
    press(B_OCTUP);
    bad += check("stopped, an empty slot: OCT+ opens NAM (no name yet: PROJCT A)", name_on() && nm.kind == NK_PROJ_SAV &&
                 nm.len == 0u && str_eq(nm.ph, "PROJCT A") && !project_used(0));
    press(B_OCTUP);
    bad += check("..OCT+ saves it unnamed, SAV dropped", !name_on() && project_used(0) && msg_is("SAVD (RAM)") &&
                 ui.act == 0u);
    turn(N_K4, 1);
    press(B_OCTUP);
    bad += check("a used slot: the OVRWRT? dialog", ui.confirm == C_OVR_PROJ && ui.confirm_trk == 0);
    trk[0].p[P_0] = 5;
    press(B_OCTDN);
    bad += check("OCT- keeps the slot", ui.confirm == C_NON && stored_param(0, 0, P_0) != 5);
    turn(N_K4, 1);
    press(B_OCTUP);
    press(B_OCTUP);
    bad += check("OCT+ (YS): NAM, the slot not written yet", name_on() && stored_param(0, 0, P_0) != 5);
    press(B_OCTUP);
    bad += check("OCT+ overwrites it", ui.confirm == C_NON && !name_on() && stored_param(0, 0, P_0) == 5);
    turn(N_K3, 1);
    press(B_OCTUP);
    bad += check("KNOB 3 LOAD, OCT+, nothing changed since the save: loaded at once; LOAD stays picked",
                 ui.confirm == C_NON && msg_is("LOADD") && ui.act == 3u);
    trk[0].p[P_LVL] = 11;
    press(B_OCTUP);
    {
        char qa[24], qb[24];
        confirm_text(qa, qb);
        bad += check("1.8 LOAD over changes not saved: the LOAD PROJCT A? dialog, nothing loaded yet",
                     ui.confirm == C_LOAD_PROJ && str_eq(qa, "LOAD PROJCT A?") && str_eq(qb, "CANS NOT SAVD O") &&
                     trk[0].p[P_LVL] == 11);
    }
    press(B_OCTDN);
    bad += check("1.8   OCT- keeps the changes", ui.confirm == C_NON && trk[0].p[P_LVL] == 11);
    turn(N_K3, 1);
    press(B_OCTUP); press(B_OCTUP);
    bad += check("1.8   OCT+ (YS): the project back", trk[0].p[P_LVL] != 11 &&
                 trk[0].p[P_LVL] == stored_param(0, 0, P_LVL) && msg_is("LOADD"));
    /* user presets */
    for (i = 0; i < NPAS; i++)
        if (PAS[i].graph == R_USR)
            break;
    ui.page = (uint8_t)i;
    page_entered();
    up_store(4, "OLD");
    ui.uslot = 4;
    turn(N_K4, 1);
    press(B_OCTUP);
    bad += check("USR SAV over a used slot: the OVRWRT? dialog", ui.confirm == C_OVR_USR && ui.confirm_trk == 4u);
    press(B_OCTUP);
    bad += check("YS: NAM with the sound's name (not the old slot's)", name_on() && !str_eq(nm.s, "OLD"));
    press(B_OCTUP);
    {
        char nm[16];
        up_name(4, nm);
        bad += check("OCT+ stores the sound there", ui.confirm == C_NON && !str_eq(nm, "OLD"));
    }
    song.playing = 1;
    ui.msg_t = 0;
    turn(N_K3, 1);                               /* RAS */
    press(B_OCTUP);
    bad += check("USR RAS while playing: STOP TO SAV", msg_is("STOP TO SAV") && up_used(4));
    stop_transport();
    return bad;
}

static void go_title(const char *title)
{
    uint32_t i;
    for (i = 0; i < NPAS && !str_eq(PAS[i].title, title); i++)
        ;
    if (i >= NPAS) {
        fprintf(stderr, "go_title: page '%s' does not exist\n", title);
        abort();
    }
    ui.home = 0;
    ui.page = (uint8_t)i;
    page_entered();
}
static uint32_t oct_leds_seen(int all)            /* over 1 s: the OCT LD bits lit at some point (all: throughout) */
{
    uint32_t k, any = 0, every = 3u | OCT_BRAT;
    for (k = 0; k < 64u; k++) {
        frame();
        any |= oct_leds();
        every &= oct_leds();
    }
    return all ? every : any;
}

/* the action pages: the knobs pick, OCT+ does it, OCT- cancels / goes OM; the LDs; chords */
static int test_actions(void)
{
    int bad = 0;
    track_t *t = &trk[0];
    ui_power_on();
    press(B_OCTUP);
    bad += check("OM: OCT+ shifts the octave (lit)", song.octave == 1 && oct_leds() == 2u);
    go_page(R_PATS);
    bad += check("PATTRNS: OCT+ breathes (a pattern to load), OCT- lit", oct_leds_seen(0) == (1u | OCT_BRAT) &&
                 oct_leds_seen(1) == (1u | OCT_BRAT));
    press(B_OCTUP);
    bad += check("..OCT+ loads it, the octave stays", steps_are(t, 0) && song.octave == 1 && !ui.home);
    bad += check("..the same pattern again would change nothing: OCT+ dark", oct_leds_seen(0) == 1u);
    turn(N_K1, 1);
    bad += check("..another one picked: OCT+ breathes again", oct_leds_seen(0) == (1u | OCT_BRAT));
    {
        char a[16], b[16];
        foot_hint(a, b);
        bad += check("..the footer: OCT+ LOAD / OCT- BACK", str_eq(a, "OCT+ LOAD") && str_eq(b, "OCT- BACK"));
    }
    fm1_in.buttons |= 1u << panel.btn[B_OCTUP];   /* both together (the UPDAT MOD hold): nothing */
    host_pressed |= 1u << panel.btn[B_OCTUP];
    frame();
    fm1_in.buttons |= 1u << panel.btn[B_OCTDN];
    host_pressed |= 1u << panel.btn[B_OCTDN];
    frame();
    fm1_in.buttons &= ~(1u << panel.btn[B_OCTUP]);
    frame();
    fm1_in.buttons &= ~(1u << panel.btn[B_OCTDN]);
    frame();
    bad += check("OCT- + OCT+ together: no load, no OM, no octave change", steps_are(t, 0) && !ui.home && song.octave == 1);
    go_home();
    fm1_in.buttons |= 1u << panel.btn[B_OCTUP];   /* pressed on OM, let go on PATTRNS: no load */
    host_pressed |= 1u << panel.btn[B_OCTUP];
    frame();
    go_page(R_PATS);
    fm1_in.buttons &= ~(1u << panel.btn[B_OCTUP]);
    frame();
    bad += check("a press that began elsewhere does not load", steps_are(t, 0) && song.octave == 2);
    press(B_OCTDN);
    bad += check("PATTRNS: OCT- goes OM (the octave stays)", ui.home && song.octave == 2);
    /* TOOLS: CLRSQ and NT are picked, not done, by their knobs */
    my_steps(t);
    go_title("TOOLS");
    bad += check("TOOLS: nothing picked, OCT+ dark", act_cols() == 15u && act_col() == 0u && oct_leds_seen(0) == 1u);
    turn(N_K1, 3);
    bad += check("KNOB 1 picks CLAR, the steps stay; OCT+ breathes", ui.act == 1u && !seq_is_empty(t) &&
                 oct_leds_seen(0) == (1u | OCT_BRAT));
    {
        char a[16], b[16];
        foot_hint(a, b);
        bad += check("..the footer: OCT+ CLAR / OCT- CANCL", str_eq(a, "OCT+ CLAR") && str_eq(b, "OCT- CANCL"));
    }
    turn(N_K1, -1);
    bad += check("KNOB 1 left drops it", ui.act == 0u);
    turn(N_K1, 1);
    press(B_OCTDN);
    bad += check("OCT- cancels the pick (still on TOOLS)", ui.act == 0u && !ui.home && !seq_is_empty(t));
    turn(N_K1, 1);
    press(B_OCTUP);
    bad += check("TOOLS CLAR first asks confirmation", ui.confirm == C_CLAR_SQ && !seq_is_empty(t));
    press(B_OCTUP);
    bad += check("OCT+ clears the pattern, the pick dropped", seq_is_empty(t) && msg_is("PATTRN CLARD") && ui.act == 0u);
    turn(N_K1, 1);
    bad += check("nothing to clear: OCT+ dark", oct_leds_seen(0) == 1u);
    turn(N_K2, 1);
    t->p[P_0] = (int16_t)(t->p[P_0] + 1);
    press(B_OCTUP);
    bad += check("TOOLS NT first asks confirmation", ui.confirm == C_NT_SOUND);
    press(B_OCTUP);
    bad += check("KNOB 2 NT, OCT+: SOUND NT", msg_is("SOUND NT") && ui.act == 0u);
    press(B_OCTDN);
    bad += check("OCT- with nothing picked: OM", ui.home);
    /* the dialogs and the menu */
    open_family(AM_SQ);
    my_steps(t);
    confirm_open(C_CLAR_SQ, song.sel);
    frame();
    bad += check("a dialog: OCT+ breathes, OCT- lit", ui.confirm == C_CLAR_SQ && oct_leds_seen(0) == (1u | OCT_BRAT) &&
                 oct_leds_seen(1) == (1u | OCT_BRAT));
    fm1_in.buttons |= 1u << panel.btn[B_OCTUP];
    host_pressed |= 1u << panel.btn[B_OCTUP];
    frame();
    bad += check("..it answers on release, not on the press", ui.confirm == C_CLAR_SQ && !seq_is_empty(t));
    fm1_in.buttons &= ~(1u << panel.btn[B_OCTUP]);
    frame();
    bad += check("..OCT+ let go: cleared", ui.confirm == C_NON && seq_is_empty(t));
    bad += check("back on SQ: the octave LDs again", oct_leds() == 2u);
    return bad;
}

static int test_tracks(void)
{
    int bad = 0;
    track_t before;
    ui_power_on();
    open_family(AM_TRK);
    before = trk[0];
    turn(N_PRST, 1);
    bad += check("#94 MXR: the PRSTS knob loads the next sound; the steps and the mix stay",
                 trk[0].preset != before.preset && !memcmp(trk[0].step, before.step, sizeof before.step) &&
                 trk[0].p[P_LVL] == before.p[P_LVL] && cur_page()->graph == R_TRK);
    hold(B_SAV);
    bad += check("#94 MXR: SAV held undoes it", trk[0].preset == before.preset && !memcmp(trk[0].p, before.p, sizeof before.p));
    turn(N_K4, 1);
    bad += check("MXR KNOB 4 right: MUT ON (the selected track stays)", trk[0].p[P_MUT] == 1 && song.sel == 0);
    turn(N_K1, -3);
    bad += check("KNOB 1 changes LVL only (MUT stays)", trk[0].p[P_MUT] == 1 && trk[0].p[P_LVL] == before.p[P_LVL] - 3);
    turn(N_K2, 2);
    bad += check("KNOB 2 changes PAN", trk[0].p[P_PAN] == before.p[P_PAN] + 2);
    turn(N_K4, -1);
    bad += check("MXR KNOB 4 left: MUT O", trk[0].p[P_MUT] == 0);
    turn(N_ALO, 1);
    bad += check("ALORTM selects the next live part (Drums)", song.sel == PROJ_TRACK_DRUMS);
    return bad;
}

/* key k of colour black (1) / white (0) at place p (seq.c key_place) */
static uint32_t key_at(int black, uint32_t p)
{
    uint32_t k;
    for (k = 0; k < 27u; k++)
        if (key_black(k) == black && key_place(k) == p)
            return k;
    return 0;
}
static void tap_key(uint32_t k)                   /* a key down for a frame, then up */
{
    fm1_in.notes |= 1u << k;
    host_notes |= 1u << k;
    frame();
    fm1_in.notes &= ~(1u << k);
    frame();
}
static uint32_t lane_steps(const track_t *t, uint32_t l)   /* bit i: lane l strikes at step i (0..31) */
{
    uint32_t i, m = 0;
    for (i = 0; i < 32u; i++)
        m |= ((step_lanes(&t->step[i]) >> l) & 1u) << i;
    return m;
}

static int test_grid(void)
{
    int bad = 0;
    track_t *t = &trk[0];
    uint32_t i, k, leds, ok;
    ui_power_on();
    set_engine_of(t, N_DRUM);
    t->engine = t->eng_req;
    open_family(AM_SQ);
    open_family(AM_SQ);                       /* MARBLS -> STP */
    frame();
    bad += check("SQ > STP on a DRUM track is the grid (keys to the U), RD in the footer", grid_on() && song.grid == 1u &&
                 cur_page()->scope == SC_STP);
    bad += check("the lanes: KCK SNAR CLAP ATCL ATOP TOM RM BLL on M 36 38 39 42 46 45 37 56",
                 str_eq(drum_lane_name(t, 0), "KCK") && str_eq(drum_lane_name(t, 7), "BLL") && DRUM_LAN_NOT[3] == 42 &&
                 DRUM_LAN_NOT[6] == 37 && drum_lane(41) == DV_TOM && drum_lane(49) == DV_BLL && drum_lane(35) == DV_KCK);
    tap_key(key_at(1, 1));
    bad += check("black key 2: lane 2 (SNAR) selected", ui.lane == 1u);
    tap_key(key_at(0, 4));
    bad += check("white key 5: SNAR on step 5, the cursor there", t->step[4].hit == 1u << DV_SNAR && t->step[4].time == ST_NOT &&
                 !t->step[4].n && ui.cursor == 4u);
    leds = grid_leds();
    bad += check("LDs: white key 5 lit, black key 2 lit, ACC and the page keys dark (LN 16)",
                 (leds >> key_at(0, 4) & 1u) && (leds >> key_at(1, 1) & 1u) && !(leds >> key_at(0, 3) & 1u) &&
                 !(leds >> key_at(1, 0) & 1u) && !(leds >> key_at(1, K_ACC) & 1u) && !(leds >> key_at(1, K_PUP) & 1u));
    song.playing = 1;
    t->seq_idx = 4;
    leds = grid_leds();
    ok = !(leds >> key_at(0, 4) & 1u);
    t->seq_idx = 6;
    leds = grid_leds();
    ok &= (leds >> key_at(0, 6) & 1u) && !(leds >> key_at(0, 4) & 1u) == 0u;
    song.playing = 0;
    bad += check("LDs: the step playing inverted (a hit goes dark, an empty step lights)", ok);
    tap_key(key_at(0, 4));
    bad += check("white key 5 again: off, an empty step (RST)", !t->step[4].hit && t->step[4].time == ST_RST);
    /* ACC held: the white keys set accents, their LDs show them */
    fm1_in.notes |= 1u << key_at(1, K_ACC);
    frame();
    tap_key(key_at(0, 0));
    fm1_in.notes |= 1u << key_at(1, K_ACC);
    leds = grid_leds();
    ok = t->step[0].hit == 1u << DV_SNAR && t->step[0].acc == 1u << DV_SNAR && (leds >> key_at(0, 0) & 1u) &&
         (leds >> key_at(1, K_ACC) & 1u);
    tap_key(key_at(0, 0));
    fm1_in.notes |= 1u << key_at(1, K_ACC);
    leds = grid_leds();
    ok &= t->step[0].hit == 1u << DV_SNAR && !t->step[0].acc && !(leds >> key_at(0, 0) & 1u);
    fm1_in.notes = 0;
    frame();
    leds = grid_leds();
    ok &= (leds >> key_at(0, 0) & 1u) != 0u;
    bad += check("ACC held: a tap adds the hit accented, again drops the accent only; the LDs show accents", ok);
    /* the knobs: STP LAN T ACC */
    turn(N_K1, 2);
    turn(N_K2, 1);
    turn(N_K3, 1);
    ok = ui.cursor == 2u && ui.lane == 2u && t->step[2].hit == 1u << DV_CLAP;
    turn(N_K4, 1);
    ok &= t->step[2].acc == 1u << DV_CLAP;
    turn(N_K3, -1);
    ok &= !t->step[2].hit && !t->step[2].acc && t->step[2].time == ST_RST;
    turn(N_K4, 1);
    ok &= t->step[2].hit == 1u << DV_CLAP && t->step[2].acc == 1u << DV_CLAP;
    bad += check("KNOB 1 STP, 2 LAN, 3 T on / off, 4 ACC (an accent adds the hit)", ok);
    press(B_DT);
    bad += check("DT: the cursor step cleared, on to the next", t->step[2].time == ST_RST && !t->step[2].hit && ui.cursor == 3u &&
                 grid_on());
    /* pages: LN 32, the page keys */
    t->p[P_SLN] = 32;
    leds = grid_leds();
    tap_key(key_at(1, K_PUP));
    ok = ui.bank == 1u && ui.cursor == 19u && (leds >> key_at(1, K_PUP) & 1u) && (leds >> key_at(1, K_PDN) & 1u);
    tap_key(key_at(0, 15));
    ok &= t->step[31].hit == 1u << DV_CLAP;
    tap_key(key_at(1, K_PDN));
    ok &= ui.bank == 0u && ui.cursor == 15u;
    t->p[P_SLN] = 12;
    frame();
    tap_key(key_at(0, 13));
    ok &= !t->step[13].hit && !t->step[13].n;
    bad += check("pages: black keys 11 / 10 up / down (the cursor along); past LN a key does nothing", ok);
    t->p[P_SLN] = 16;
    /* a step's M notes on their lanes */
    t->step[8] = (step_t){{41, 49, 36, 0}, 3, ST_NOT, S_ACCNT, 96, 0, 0};
    ok = step_lanes(&t->step[8]) == ((1u << DV_TOM) | (1u << DV_BLL) | (1u << DV_KCK)) &&
         step_accents(&t->step[8]) == step_lanes(&t->step[8]);
    grid_hit(t, 8, DV_TOM, 0);
    ok &= t->step[8].n == 1 && t->step[8].note[0] == 49 && t->step[8].hit == 1u << DV_KCK && (t->step[8].flags & S_ACCNT);
    grid_acc(t, 8, DV_KCK, 0);
    ok &= !t->step[8].acc && !(t->step[8].flags & S_ACCNT) && t->step[8].n == 1 && (step_lanes(&t->step[8]) >> DV_BLL & 1u);
    grid_acc(t, 8, DV_BLL, 1);
    ok &= !t->step[8].n && t->step[8].hit == ((1u << DV_KCK) | (1u << DV_BLL)) && t->step[8].acc == 1u << DV_BLL;
    bad += check("M notes on the grid: a low tom / crash on their lanes; an edit makes the lane its hit", ok);
    /* the keys in the audio SR: on the grid only the lane keys play */
    kb_prev = 0;
    fm1_in.notes = (1u << key_at(0, 3)) | (1u << key_at(1, 3)) | (1u << key_at(1, K_ACC));
    keyboard_block();
    ok = kb_note[key_at(0, 3)] == KB_SLNT && kb_note[key_at(1, 3)] == 42u && kb_note[key_at(1, K_ACC)] == KB_SLNT;
    fm1_in.notes = 0;
    keyboard_block();
    bad += check("grid keys in the SR: white keys and ACC silent, black key 4 plays AT CL (42)", ok);
    /* live recording on the grid: armed and playing, a lane key records its hit at the play head */
    track_defaults_steps(t);
    song.rec = 1;
    song.playing = 1;
    t->seq_idx = 5;
    t->seq_pos = 0;
    fm1_in.notes = 1u << key_at(1, 4);
    keyboard_block();
    fm1_in.notes = 0;
    keyboard_block();
    ok = t->step[5].hit == 1u << DV_ATO && !t->step[5].n && t->rskip_n == 0u;
    t->seq_pos = step_samples(t, div_samples((uint32_t)t->p[P_SDV]), 5) - 10u;   /* late in step 6: into step 7 */
    fm1_in.notes = 1u << key_at(1, 0);
    keyboard_block();
    ok &= t->step[6].hit == 1u << DV_KCK && t->rskip_n == 1u && t->rskip[0] == 36u;
    rec_hold(t, 7, 16);
    fm1_in.notes = 0;
    keyboard_block();
    ok &= t->step[7].time == ST_RST && !t->rh_n;
    bad += check("RC on the grid: lane keys record hits, quantised (the next step late), no T holds", ok);
    /* live recording elsewhere (OM): the M keys; a lane's note a hit, another M drum a note */
    go_home();
    frame();
    t->seq_idx = 9;
    t->seq_pos = 0;
    fm1_in.notes = (1u << 7) | (1u << 13) | (1u << 6);   /* C 36 KCK, # 42 AT CL,  35 (a kick 2 st down) */
    keyboard_block();
    fm1_in.notes = 0;
    keyboard_block();
    ok = !song.grid && t->step[9].hit == ((1u << DV_KCK) | (1u << DV_ATC)) && t->step[9].n == 1 && t->step[9].note[0] == 35 &&
         step_lanes(&t->step[9]) == ((1u << DV_KCK) | (1u << DV_ATC));
    song.rec = 0;
    song.playing = 0;
    bad += check("RC on OM: M keys quantised into the grid (35 a note on the KCK lane)", ok);
    /* SAV > PRASS: 12 BAT into the DRUM track fills the grid */
    track_defaults_steps(t);
    pat_sig[0] = steps_sig(t);
    go_page(R_PATS);
    ui.ppick = 11;
    press(B_OCTUP);
    ok = msg_is("LOADD 12 BAT") && t->p[P_SLN] == 16 && lane_steps(t, DV_KCK) == ((1u << 0) | (1u << 6) | (1u << 8) | (1u << 11)) &&
         lane_steps(t, DV_SNAR) == ((1u << 4) | (1u << 12)) && lane_steps(t, DV_ATO) == 1u << 14 &&
         lane_steps(t, DV_ATC) == 0xA6Au && t->step[0].acc == 1u << DV_KCK && t->step[4].acc == 1u << DV_SNAR &&
         t->step[1].acc == 0u && t->step[16].time == ST_RST;
    for (i = 0; i < 16u; i++)
        ok &= t->step[i].n == 0u && !(t->step[i].flags & S_ACCNT);
    bad += check("PATTRNS 12 BAT into a DRUM track: the grid (hits, the accents on 1 5 9 13)", ok);
    open_family(AM_SQ);
    open_family(AM_SQ);                       /* enter STP after MARBLS */
    ui.lane = DV_KCK;
    cursor_set(0);
    leds = grid_leds();
    ok = 1;
    for (i = 0; i < 16u; i++)
        ok &= (leds >> key_at(0, i) & 1u) == ((0x0941u >> i) & 1u);
    bad += check("..its KCK lane on the white key LDs (1 7 9 12)", ok);
    {   /* the sound changes, the grid stays and plays as M notes on another engine */
        step_t keep[NSTP];
        memcpy(keep, t->step, sizeof keep);
        go_home();
        turn(N_PRST, 1);
        set_engine_of(t, 0);
        t->engine = t->eng_req;
        ok = !memcmp(keep, t->step, sizeof keep) && !grid_on();
        t->seq_hold = 0;
        t->seq_n = 0;
        seq_step(t, &t->step[0], 0, div_samples((uint32_t)t->p[P_SDV]), 0);
        ok &= t->seq_n == 1u && t->seq_notes[0] == 36u;
        seq_release(t);
        bad += check("a sound load keeps the grid; on ANALO its hits play as their M notes", ok);
        hold(B_SAV);                             /* undo the sound loads: DRUM again */
        set_engine_of(t, N_DRUM);
        t->engine = t->eng_req;
    }
    my_steps(t);
    go_page(R_PATS);
    ui.ppick = 11;
    press(B_OCTUP);
    press(B_OCTUP);
    hold(B_SAV);
    bad += check("BAT over the user's steps: the dialog, then SAV held brings them back", t->step[0].note[0] == 40 &&
                 !t->step[0].hit && t->p[P_SLN] == 32);
    /* the menu: the keys play again */
    go_page(R_ROLL);
    frame();
    k = song.grid;
    hold(B_OM);
    frame();
    bad += check("OM held (the menu): the keys are no longer the grid's", k == 1u && ui.menu && !song.grid);
    menu_close();
    return bad;
}

static int test_screen(void)
{
    int bad = 0;
    ui_power_on();
    ui_say("STOP TO SAV", "");
    ui.force = 1;
    ui_draw();
    bad += check("a message keeps the header's transport and BPM (drawn right of x 80)", ui.msg_t != 0);
    ui.uboot = 3;
    ui.menu = 1;
    ui.force = 1;
    ui_draw();
    bad += check("UPDAT MOD countdown drawn over the menu", ui.force == 0);
    ui.uboot = 0;
    ui.menu = 0;
    return bad;
}

static int test_favorites(void)
{
    int bad = 0;
    uint32_t total, pos;
    track_t before;
    ui_power_on();
    my_steps(TSL);
    TSL->p[P_AMOD] = 2;
    go_page(R_BROWS);
    before = *TSL;
    turn(N_K3, 1);
    turn(N_K4, 1);
    pos = preset_pos(&total);
    bad += check("AV and LST mark/filter the current sound without loading or touching its steps",
                 preset_favorite() && favorites.filter && total == 1 && pos == 0 &&
                 !memcmp(TSL, &before, sizeof before));
    bad += check("one favorite occupies one display row, without repeated copies",
                 preset_visible(pos, total, 0) == 0 && preset_visible(pos, total, 1) == total);
    select_engine(N_DRUM);
    before = *TSL;
    turn(N_K3, 1);
    bad += check("a DRUM sound can be a favorite on any track", preset_favorite() &&
                 favorite_has(N_DRUM, 0) && !memcmp(TSL, &before, sizeof before));
    turn(N_PRST, 1);
    bad += check("filtered browsing crosses DRUM and synth sounds while retaining the track's pattern and ARP",
                 TSL->eng_req == 0 && preset_favorite() && !memcmp(TSL->step, before.step, sizeof before.step) &&
                 TSL->p[P_AMOD] == 2);
    turn(N_K3, -1);
    pos = preset_pos(&total);
    bad += check("unmarking the current sound leaves it loaded even when outside the filtered list",
                 !preset_favorite() && total == 1 && pos == total && TSL->eng_req == 0);
    turn(N_PRST, -1);
    bad += check("browsing from a nonfavorite selects the last favorite", TSL->eng_req == N_DRUM);
    turn(N_K3, -1);
    before = *TSL;
    turn(N_PRST, 1);
    bad += check("empty favorites explains LST ALL and retains the current sound and steps",
                 msg_is("NO AVORTS") && !memcmp(TSL, &before, sizeof before));
    turn(N_K4, -1);
    preset_pos(&total);
    bad += check("LST ALL restores the full browser without an implicit load", !favorites.filter && total > 1 &&
                 !memcmp(TSL, &before, sizeof before));
    up_store(31, "avorite");
    up_load(31);
    turn(N_K3, 1);
    bad += check("user slot 32 has its own favorite reference", favorite_has(NNNS, 31) && preset_favorite());
    up_store(31, "Renamed");
    bad += check("overwriting or renaming a user slot retains its star", favorite_has(NNNS, 31));
    up_put(31, 0);
    bad += check("successful erasure removes the user slot star and source label",
                 !favorite_has(NNNS, 31) && !up_used(31) && !TSL->user);
    up_store(31, "New sound");
    bad += check("reusing the erased slot does not restore its old star", !favorite_has(NNNS, 31));
    return bad;
}

/* 1.2 (Discussion #90): sound categories. The factory table covers every preset; PRSTS > LST (KNOB 4) steps ALL AV
 * BASS .. OTR without a wrap and browses only that category (factory and user presets), kept with the settings in
 * favorites.factory[15][11] with favorites.filter 0 / 1 as before; the NAM screen's KNOB 3 sets a user preset's
 * category (from the sound's own), written with the name and kept by a rename; a record of before (version 2) gets
 * one by a rename, its sound unchanged; PROJCT's KNOB 3 a random name */
static int test_categories(void)
{
    int bad = 0, ok = 1;
    uint32_t e, k, total, pos, n, i;
    char b[16], s1[16];
    ui_power_on();
    memset(&favorites, 0, sizeof favorites);
    memset(up_bank, 0, sizeof up_bank);
    for (e = 0; e < NNNS; e++) {
        const char *c = PRST_CAT[e];
        if (!eng_ok(e) || e == N_DTAL) continue;    /* (DTAL: LUCCA_M4 builds only, its sounds no category) */
        ok &= str_len(c) == NNS[e]->npresets;
        for (k = 0; k < NNS[e]->npresets; k++)
            ok &= preset_cat(e, k) >= CAT_BASS && preset_cat(e, k) <= CAT_OTR;
    }
    bad += check("categories: every factory preset of every engine has one (the table's strings == the preset counts)",
                 ok && preset_cat(0, 2) == CAT_BASS && preset_cat(N_DRUM, 0) == CAT_DRUM && preset_cat(N_M6, 0) == CAT_KYS &&
                 preset_cat(N_DRUM, 9) == CAT_DRUM && preset_cat(0, 99) == CAT_OTR);
#if LUCCA_ADPCM
    {   /* 1.8: ADPCM (engine 14, no row of its own) keeps its favourites in settings byte [15][13], through a round trip */
        persist_t p;
        int fok = favorite_set(N_ADPCM, 6, 1) && favorite_has(N_ADPCM, 6) && favorites.factory[15][13] == 0x40u &&
                  !favorite_set(N_ADPCM, 8, 1) && !favorite_has(N_ADPCM, 9);
        settings_export(&p);
        favorites.factory[15][13] = 0;
        fok &= settings_import(&p, sizeof p) == 1 && favorite_has(N_ADPCM, 6) && !favorite_has(N_ADPCM, 5);
        fok &= favorite_set(N_ADPCM, 6, 0) && !favorites.factory[15][13] && ml_tab[0] == ml_tab[0];
        bad += check("favourites: ADPCM's in settings byte [15][13] (MD LARN's row 14 untouched), kept with the settings", fok);
    }
#endif
    go_page(R_BROWS);
    select_engine(0);
    apply_preset(0);                                       /* ANALO SAW LAD */
    turn(N_K4, 1);
    turn(N_K4, 1);
    pos = preset_pos(&total);
    for (n = 0, e = 0; e < NNNS; e++)
        for (k = 0; eng_ok(e) && k < preset_shown(e); k++)
            n += preset_cat(e, k) == CAT_BASS;
    bad += check("  KNOB 4: ALL, AV, then BASS: the list holds the factory basses only, the sound not loaded",
                 list_mode() == 2u && str_eq(list_name(list_mode()), "BASS") && !favorites.filter && ui_lcat == CAT_BASS &&
                 total == n && n >= 6u && pos == total && TSL->eng_req == 0u && TSL->preset == 0u);
    ok = 1;
    for (i = 0; i < total; i++) {
        turn(N_PRST, 1);
        ok &= track_cat(TSL) == CAT_BASS;
    }
    bad += check("  the PRSTS knob steps through basses only (every engine), and round", ok && preset_pos(&total) == total - 1u);
    turn(N_K4, 20);
    bad += check("  .. right to OTR and no further (no wrap)", list_mode() == LST_N - 1u && str_eq(list_name(list_mode()), "OTR"));
#if !LUCCA_M4                                           /* (DTAL's presets: OTR's) */
    {
        track_t before = *TSL;
        ui.msg_t = 0;
        turn(N_PRST, 1);
        bad += check("  OTR contains the PYS MNMALST factory sound",
                     !msg_is("NO SOUNDS N LST") && TSL->eng_req == N_PYS &&
                     track_cat(TSL) == CAT_OTR && memcmp(TSL, &before, sizeof before));
    }
#endif
    {   /* the settings: the category's byte, unknown = none; AV clears it */
        persist_t p;
        list_set(1u + CAT_PAD);
        settings_export(&p);
        ok = p.favorites.factory[15][11] == CAT_PAD && p.favorites.filter == 0u;
        p.favorites.factory[15][11] = 9;
        ok &= settings_import(&p, sizeof p) == 1 && list_mode() == 0u;
        p.favorites.factory[15][11] = CAT_X;
        ok &= settings_import(&p, sizeof p) == 1 && list_mode() == 1u + CAT_X;
        turn(N_K4, -20);
        turn(N_K4, 1);
        bad += check("  kept with the settings ([15][11], an unknown value: none); AV clears it, ALL at the left end",
                     ok && list_mode() == 1u && favorites.filter == 1u && ui_lcat == 0u);
        turn(N_K4, -1);
    }
    {   /* #197: LST / AV not written on every detent (a flash erase stops the LD scan: the whole panel flashed) */
        uint32_t m0 = list_mode();
        int ok2;
        set_later.on = 0;
        frames(200);
        turn(N_K4, 1);
        ok = set_later.on && list_mode() == m0 + 1u;
        turn(N_K4, 1);
        turn(N_K3, 1);
        frames(3000);
        ok &= set_later.on;                                /* (still on PRSTS, touched 3 s ago: not yet) */
        frames(ST_LATR_MS);
        ok &= !set_later.on;                               /* idle: written */
        turn(N_K4, -2);
        turn(N_K3, -1);
        ok2 = set_later.on && list_mode() == m0;
        go_page(R_X);                                    /* the page left: written at once */
        frame();
        ok2 &= !set_later.on;
        go_page(R_BROWS);
        bad += check("  #197 LST / AV (KNOB 4 / 3): saved once idle or the page left, never on a detent", ok && ok2);
    }
    /* NAM: USR SAV takes the sound's category; KNOB 3 changes it; written with the name */
    select_engine(0);
    apply_preset(2);                                       /* SQR BASS */
    song.playing = 0;
    go_page(R_USR);
    ui.uslot = 4;
    press(B_OCTUP);
    bad += check("NAM: USR SAV starts at the sound's category (a factory BASS)", name_on() && nm.cat == CAT_BASS);
    turn(N_K3, 1);
    ok = nm.cat == CAT_LAD;
    turn(N_K3, -5);
    ok &= nm.cat == CAT_BASS;
    turn(N_K3, 1);
    press(B_OCTUP);
    bad += check("  KNOB 3 steps the category (no wrap below BASS); OCT+ writes it with the name",
                 ok && !name_on() && up_used(4) && up_cat(4) == CAT_LAD && up_rec(4)->packed[UP_CAT_AT] == CAT_LAD);
    list_set(1u + CAT_LAD);
    up_load(4);
    pos = preset_pos(&total);
    bad += check("  the user preset is in the LAD list (after the factory leads), not in BASS",
                 pos == total - 1u && preset_at(pos, &k) == NNNS && k == 4u &&
                 (list_set(1u + CAT_BASS), preset_pos(&total) == total));
    list_set(0);
    go_page(R_USR);
    ui.uslot = 4;
    press(B_DT);
    ok = name_on() && nm.kind == NK_USR_RNAM && nm.cat == CAT_LAD;
    turn(N_K3, 3);                                        /* LAD -> KYS */
    press(B_OCTUP);
    up_name(4, b);
    bad += check("  a rename starts at the slot's own category and writes the new one, the sound as it was",
                 ok && up_cat(4) == CAT_KYS && up_engine(4) == 0u);
    up_load(4);
    name_open(NK_USR_SAV, 5);
    ok = name_on() && nm.cat == CAT_KYS;
    press(B_OCTDN);
    bad += check("  saving a sound loaded from a user preset starts at that preset's category", ok && !name_on() && !up_used(5));
    {   /* a record of before categories (version 2: 16-bit values) */
        up_rec_t *r = up_rec(9);
        int16_t v0[P_COUNT], v1[P_COUNT];
        uint32_t c0;
        memset(r, 0, sizeof *r);
        r->used = UP_USD; r->ver = 2; r->engine = N_DRUM; r->np = 72;
        str_cpy(r->name, "OLD KT", 12);
        for (i = 0; i < 72u; i++) r->p[i] = (int16_t)(i % 100u);
        up_bank[0].magic = UP_BANK_MAC; up_bank[0].rsize = sizeof(up_rec_t); up_bank[0].nslot = UP_PR_BANK;
        c0 = up_cat(9);
        up_values(r, v0);
        ok = up_rename_cat(9, "OLD KT", CAT_X) != 1;
        up_values(r, v1);
        bad += check("  a version 2 record: listed by its engine (DRUM); a rename with a category makes it version 4, same sound",
                     c0 == CAT_DRUM && ok && r->ver == UP_VR && up_cat(9) == CAT_X && !memcmp(v0, v1, sizeof v0));
        r->ver = 1; r->engine = N_PYS;
        bad += check("  a version 1 PYS record keeps its version (MODL 2 = DUST): no category",
                     (up_set_cat(r, CAT_PAD), r->ver == 1u && up_cat(9) == cat_of_engine(N_PYS)));
        memset(r, 0, sizeof *r);
    }
    /* PROJCT: KNOB 3 a random name */
    go_page(R_SLOTS);
    name_open(NK_PROJ_SAV, 1);
    turn(N_K3, 1);
    str_cpy(s1, nm.s, sizeof s1);
    ok = nm.len >= 8u && nm.len <= 12u && nm.cur == nm.len && str_len(s1) == nm.len;
    for (i = 0, k = 0; i < 16u; i++)
        k |= (uint32_t)(str_len(NM_RA[i]) > 5u || str_len(NM_RB[i]) > 6u);
    turn(N_K3, 1);
    bad += check("NAM: PROJCT's KNOB 3 types a random name (adjective + noun, at most 12), another one each detent",
                 ok && !k && !str_eq(s1, nm.s) && nm.len <= 12u && strchr(nm.s, ' '));
    name_close();
    memset(up_bank, 0, sizeof up_bank);
    memset(&favorites, 0, sizeof favorites);
    return bad;
}

static int test_display_preferences(void)
{
    int bad = 0, k;
    track_t sounds[NTRK];
    uint16_t before[240 * 240];
    ui_power_on();
    memcpy(sounds, trk, sizeof sounds);
    hold(B_OM);
    ui.menu_sel = M_COLOR;
    ui.force = 1; ui_draw();
    memcpy(before, host_screen, sizeof before);
    settings.palette = 5; palette_set(5);
    press(B_OCTUP);
    bad += check("COLOR OCT+ previews the next palette (PAPR, light) without closing the menu",
                 settings.palette == 6 && T_B == U_PALTTS[6].c1 && ux.light && ui.menu == 1 && !song.octave &&
                 memcmp(before, host_screen, sizeof before) && !memcmp(sounds, trk, sizeof sounds));
    turn(N_K1, 1);
    bad += check("COLOR KNOB 1 steps on to -CON, NT (#50: true black), MONO (1.0.2: black and white), then wraps to RY",
                 settings.palette == 7 && (turn(N_K1, 1), settings.palette == 8u) && T_B == 0u &&
                 str_eq(U_PALTTS[8].name, "NT") && (turn(N_K1, 1), settings.palette == U_BW_NDX) &&
                 str_eq(U_PALTTS[U_BW_NDX].name, "MONO") && T_B == 0u && T_TXT == 0xu &&
                 (turn(N_K1, 1), settings.palette == U_RY_NDX) && str_eq(U_PALTTS[U_RY_NDX].name, "RY"));
    settings.lowcut = 2;
    ui.menu_sel = M_LOWCUT;
    press(B_OCTUP);
    k = settings.lowcut == 2u;                         /* (OCT+ stops at the end, as the knobs) */
    press(B_OCTDN);
    k &= settings.lowcut == 1u && fx_lowcut == 1u;
    press(B_OCTDN);
    bad += check("the expanded menu retains all three SPAKR modes (OCT+ / OCT- step them, stopping at the ends)",
                 k && settings.lowcut == 0 && !fx_lowcut && ui.menu == 1);
    {   /* #42: SPAKR Q LAT (the old O, stored 0) LOWCUT BASS+; KNOB 1 steps them, the audio follows at once */
        int ok = str_eq(M_NAM[M_LOWCUT], "SPAKR Q") && str_eq(SPK_Q[0], "LAT") && str_eq(SPK_Q[1], "LOWCUT") &&
                 str_eq(SPK_Q[2], "BASS+");
        turn(N_K1, 1); ok &= settings.lowcut == 1u && fx_lowcut == 1u;
        turn(N_K1, 1); ok &= settings.lowcut == 2u && fx_lowcut == 2u;
        turn(N_K1, 1); ok &= settings.lowcut == 2u;                  /* (KNOB 1 stops at the ends) */
        turn(N_K1, -1); turn(N_K1, -1); ok &= settings.lowcut == 0u && !fx_lowcut;
        bad += check("#42 SPAKR Q: LAT (old O) / LOWCUT / BASS+ on KNOB 1, fx_lowcut follows", ok);
    }
    press(B_OCTDN);
    k = ui.menu == 1 && settings.lowcut == 0u;         /* (OCT- at the first value: nothing, the menu stays) */
    press(B_OM);
    bad += check("OM leaves display preferences without changing musical state (OCT- no longer closes)",
                 k && !ui.menu && settings.palette == U_RY_NDX && !memcmp(sounds, trk, sizeof sounds));
    return bad;
}

/* 1.0.5: the MNU in tabs (ui_menu.c, menu_items.c M_TAB): every tab 1..MTAB_ROWS rows in a run, each fitting the
 * page in S and LAR; ALORTM between the tabs (wraps, back at a tab's last row), PRSTS within one (wraps), any of
 * KNOB 1..4 and OCT+ / OCT- change a value, OCT+ opens CALBRATON and ABOUT, OM closes (OCT- not); reopened at the
 * same tab and row; the tabs slide with ANM ON (only their strip drawn again), snap with ANM O */
static void wdt_ms(void) { fm1_ms++; }
static void wdt_key(void) { fm1_ms++; if (fm1_ms % 50u == 0u) fm1_in.notes = 1u; }   /* a key pressed after a moment */
static int test_menu_tabs(void)
{
    int bad = 0, ok = 1;
    uint32_t t, i, n;
    for (t = 0; t < MTAB_COUNT; t++) {
        uint32_t f = mtab_first(t);
        n = mtab_rows(t);
        ok &= n >= 1u && n <= MTAB_ROWS && f < M_COUNT;
        for (i = 0; i < M_COUNT; i++)                  /* its rows in one run */
            ok &= (M_TAB[i] == t) == (i >= f && i < f + n);
        ui.menu_sel = (uint8_t)f;
        ui_prefs = 0;
        ok &= mr_y(n) - mr_gap() + MP_PAD <= MK_Y - 6;
        ui_prefs = PR_LAR;
        ok &= mr_y(n) - mr_gap() + MP_PAD <= MK_Y - 6;
    }
    ok &= MP_Y + MP_PAD + (int32_t)MTAB_ROWS * 19 - 1 + MP_PAD <= MK_Y - 6;   /* (room for MTAB_ROWS: 18 px rows 1 px apart) */
    for (i = 0; i < M_COUNT; i++) ok &= M_TAB[i] < MTAB_COUNT;
    {   /* the tab bar: MT_AP between every two tabs at every place of the slide, inside MT_X0..MT_X1 (S and LAR) */
        int32_t a[MTAB_COUNT], x[MTAB_COUNT], w[MTAB_COUNT], p;
        for (n = 0; n < 2u; n++)
            for (p = 0; p <= (int32_t)(MTAB_COUNT - 1u) * MT_ON; p++) {
                ui_prefs = n ? PR_LAR : 0u;
                mt.pos = (int16_t)p;
                mt_layout(a, x, w);
                ok &= x[0] >= MT_X0 && x[MTAB_COUNT - 1u] + w[MTAB_COUNT - 1u] <= MT_X1;
                for (t = 1; t < MTAB_COUNT; t++) ok &= x[t] - (x[t - 1u] + w[t - 1u]) == MT_AP;
            }
    }
    ui_prefs = 0;
    bad += check("MNU tabs: DSPLAY CONTROL AUDO MD SYSTM (8 8 6 8 8 rows: 1.6.1 2ND COR, a LUCCA_CPU2=0 build SYSTM 7; 1.8: CLAR ALL; 1.5.5: SLCT, T1..T4 CANNL, AUTO SLCT, SCRN WAK), 1..8 each in a run, fit the page; tab gaps "
                 "constant (S, LAR)",
                 ok && MTAB_COUNT == 5u && str_eq(MTAB_NAM[0], "DSPLAY") && str_eq(MTAB_NAM[MTAB_MD], "MD") &&
                 mtab_rows(MTAB_DSPLAY) == 8u && M_TAB[M_OM] == MTAB_DSPLAY && mtab_rows(MTAB_CONTROL) == 8u && M_TAB[M_SLCT] == MTAB_CONTROL && mtab_rows(MTAB_AUDO) == 6u &&
                 mtab_rows(MTAB_MD) == 8u && M_TAB[M_MOLLOW] == MTAB_MD && M_TAB[M_SCRWAK] == MTAB_MD && M_SCRWAK + 1u == M_LCLAR && M_TAB[M_LCLAR] == MTAB_MD && M_TAB[M_TC4] == MTAB_MD && mtab_rows(MTAB_SYSTM) == 7u + LUCCA_CPU2 && M_TAB[M_CLRALL] == MTAB_SYSTM && !menu_valued(M_CLRALL) &&
#if LUCCA_CPU2
                 M_TAB[M_CPU2] == MTAB_SYSTM &&
#endif
                 M_TAB[M_TUN] == MTAB_AUDO &&   /* (1.5: LARN CLAR, LP) */
                 M_TAB[M_MDN] == MTAB_MD && M_TAB[M_NO] == MTAB_SYSTM && M_NO >= M_VALUS);

    ui_power_on();
    hold(B_OM);
    ok = ui.menu == 1 && ui.menu_sel == M_COLOR && menu_tab() == MTAB_DSPLAY;
    for (i = 0; i < 7u; i++) turn(N_PRST, 1);
    ok &= ui.menu_sel == M_OM;
    turn(N_PRST, 1); ok &= ui.menu_sel == M_COLOR;  /* (wraps within the tab) */
    turn(N_PRST, -1); ok &= ui.menu_sel == M_OM;
    turn(N_PRST, -1); turn(N_PRST, -1); turn(N_PRST, -1); ok &= ui.menu_sel == M_LDS;
    bad += check("MNU: PRSTS moves within the tab and wraps there (COLOR .. OM)", ok);
    turn(N_ALO, 1); ok = ui.menu_sel == M_OLD && menu_tab() == MTAB_CONTROL;
    turn(N_PRST, 1); turn(N_PRST, 1); ok &= ui.menu_sel == M_LATC;
    turn(N_ALO, 1); ok &= ui.menu_sel == M_LOWCUT && menu_tab() == MTAB_AUDO;
    turn(N_ALO, 1); ok &= ui.menu_sel == M_MDN && menu_tab() == MTAB_MD;   /* (1.2) */
    turn(N_PRST, 1); ok &= ui.menu_sel == M_TC1;    /* (1.5.5: T1..T4 CANNL) */
    turn(N_PRST, -1); turn(N_PRST, -1); ok &= ui.menu_sel == M_LCLAR;   /* (1.5: LARN CLAR, the last: round) */
    turn(N_PRST, 1); ok &= ui.menu_sel == M_MDN;
    turn(N_ALO, 1); ok &= ui.menu_sel == M_SRAL && menu_tab() == MTAB_SYSTM;
    turn(N_ALO, -1); turn(N_ALO, -1); ok &= ui.menu_sel == M_LOWCUT;
    turn(N_ALO, -1); ok &= ui.menu_sel == M_LATC;   /* (back at the row left there) */
    turn(N_ALO, -1); ok &= ui.menu_sel == M_LDS;
    turn(N_ALO, -1); ok &= ui.menu_sel == M_SRAL && menu_tab() == MTAB_SYSTM;   /* (wraps) */
    turn(N_ALO, 1); ok &= ui.menu_sel == M_LDS;
    bad += check("MNU: ALORTM steps between the tabs and wraps, each tab back at its last row", ok && ui.menu == 1);
    turn(N_ALO, 1); turn(N_PRST, -1);            /* CONTROL: from X LATC up to KNOB ACCL */
    ok = ui.menu_sel == M_ACCL && !(ui_prefs & PR_ACCL);
    for (i = 0; i < 4u; i++) {                         /* any of KNOB 1..4: right ON, left O */
        turn(N_K1 + i, 1); ok &= (ui_prefs & PR_ACCL) != 0u;
        turn(N_K1 + i, -1); ok &= !(ui_prefs & PR_ACCL);
    }
    turn(N_ALO, 1); turn(N_PRST, 1);             /* AUDO: USB LVL */
    ok &= ui.menu_sel == M_USB;
    turn(N_K4, 1); ok &= (ui_prefs & PR_USB_XD) && fx_usb_fixed;
    turn(N_K2, -1); ok &= !(ui_prefs & PR_USB_XD) && !fx_usb_fixed;
    bad += check("MNU: any of KNOB 1..4 changes the selected row's value in any tab, the menu stays", ok && ui.menu == 1);
#if LUCCA_CPU2
    {   /* 1.6.1: 2ND COR, O in every older setting (bit 7 of ui_prefs2 clear); up ON (BTA), down O, each with a
         * restart message; the value in words, not a switch (ui_menu.c M_TXT) */
        uint8_t p2 = ui_prefs2;
        ui_prefs2 = 0x7u;                             /* (1.6's bits all set but bit 7) */
        ok = menu_get(M_CPU2) == 0u && str_eq(menu_vname(M_CPU2, 0), "O") &&
             str_eq(menu_vname(M_CPU2, 1), "ON (BTA)") && M_TXT(M_CPU2) && !M_TXT(M_LP);
        ui.menu_sel = M_CPU2; ui.msg_t = 0;
        press(B_OCTUP);
        ok &= menu_get(M_CPU2) == 1u && ui_prefs2 == 0xu && msg_is("2ND COR ON: RSTART");
        ui.msg_t = 0;
        press(B_OCTDN);
        ok &= menu_get(M_CPU2) == 0u && ui_prefs2 == 0x7u && msg_is("2ND COR O: RSTART");
        ui_prefs2 = p2; ui.msg_t = 0;
        bad += check("MNU > SYSTM > 2ND COR (1.6.1): O by default (bit 7 clear), O / ON (BTA) in words, a restart "
                     "message each way", ok && ui.menu == 1);
    }
#endif

    /* OCT+ / OCT-: the next / previous value on every kind of row (as the knobs: stopping at the ends; COLOR wraps) */
    ok = 1;
    for (i = 0; i < M_VALUS; i++) {
        uint32_t n = menu_n(i), v, j, want;
        if (!menu_valued(i))                           /* (1.5: LARN CLAR, an action) */
            continue;
        uint8_t seen[128] = {0};                       /* (1.2: TUN has 101 values) */
        ui.menu_sel = (uint8_t)i;
        for (j = 0; j <= n; j++)                       /* down to the first value (COLOR: round) */
            press(B_OCTDN);
        seen[menu_get(i) & 127u] = 1;
        for (j = 0; j <= n; j++) {                     /* up through every value */
            want = menu_step(i, 1);
            press(B_OCTUP);
            ok &= menu_get(i) == want && ui.menu == 1;
            seen[menu_get(i) & 127u] = 1;
        }
        for (j = 0; j < 128u; j++)
            ok &= seen[j] == (j < n);
        for (j = 0; j <= n; j++) {                     /* and down again */
            want = menu_step(i, -1);
            press(B_OCTDN);
            ok &= menu_get(i) == want && ui.menu == 1;
        }
        v = menu_get(i);                               /* the ends: COLOR wraps, the rest stop */
        if (i == M_COLOR) {
            menu_put(i, n - 1u); press(B_OCTUP); ok &= menu_get(i) == 0u;
            press(B_OCTDN); ok &= menu_get(i) == n - 1u;
        } else {
            press(B_OCTDN); ok &= menu_get(i) == v;
            for (j = 0; j < n; j++) press(B_OCTUP);
            v = menu_get(i);
            press(B_OCTUP); ok &= menu_get(i) == v && v != menu_step(i, -1);
        }
        want = menu_step(i, -1);                       /* a knob steps as OCT does */
        turn(N_K3, -1); ok &= menu_get(i) == want && ui.menu == 1;
    }
    ui_prefs = 0; settings_hold = OLD_D; settings_leds = LDS_DM; ui_style = ST_LAT;
    settings.lowcut = 0; fx_lowcut = 0; menu_put(M_COLOR, U_RY_NDX);
    song.g[_TUN] = 0; song.g[_ROUT] = 0;
    bad += check("MNU: OCT+ / OCT- step every value row up / down (COLOR wraps, the rest stop), the menu stays", ok);
    {   /* the ON / O rows: up (a knob right, OCT+) is ON, the switch's knob to the right, whichever bit it is */
        static const uint8_t SW[] = {M_LAR, M_ANM, M_ACCL, M_LATC, M_BPMLOCK, M_SRAL, M_RSTOR};
        ok = 1;
        for (i = 0; i < NLM(SW); i++) {
            ui.menu_sel = SW[i];
            press(B_OCTDN); ok &= str_eq(menu_vname(SW[i], menu_get(SW[i])), "O");
            press(B_OCTUP); ok &= str_eq(menu_vname(SW[i], menu_get(SW[i])), "ON");
            turn(N_K2, -1); ok &= str_eq(menu_vname(SW[i], menu_get(SW[i])), "O");
            turn(N_K2, 1); ok &= str_eq(menu_vname(SW[i], menu_get(SW[i])), "ON");
        }
        ui.menu_sel = M_STYL;
        press(B_OCTUP); ok &= ui_style == ST_LN;     /* (the others: up the second, LN) */
        press(B_OCTDN); ok &= ui_style == ST_LAT;
        ui_prefs = 0;
        bad += check("MNU: on an ON / O row OCT+ / a knob right is ON, OCT- / left O (ANM, USB SRAL, RSTOR LAST too)", ok);
    }
    ui.menu_sel = M_USB;
    press(B_OM);
    ok = !ui.menu;
    hold(B_OM);
    ok &= ui.menu == 1 && ui.menu_sel == M_USB && menu_tab() == MTAB_AUDO;
    frames(500);
    ok &= ui.menu == 1;                                 /* (the hold's release: no tap, the menu stays) */
    hold(B_OM);
    ok &= !ui.menu;
    frames(1000);
    ok &= !ui.menu;                                     /* (the hold that closed it: no reopen) */
    hold(B_OM);
    bad += check("MNU: OM pressed closes it, held too (no reopen); held opens it again at the same tab and row",
                 ok && ui.menu == 1 && ui.menu_sel == M_USB);
    turn(N_ALO, 1); turn(N_ALO, 1); turn(N_PRST, -1);   /* (MD,) SYSTM: ABOUT */
    ok = ui.menu_sel == M_ABOUT;
    frame();
    ok &= oct_leds() == OCT_BRAT;                     /* (OCT+ opens, OCT- does nothing: dark) */
    press(B_OCTDN); ok &= ui.menu == 1 && ui.menu_sel == M_ABOUT;   /* (no close, no back) */
    turn(N_K1, 1); ok &= ui.menu == 1 && ui.menu_sel == M_ABOUT;
    press(B_OCTUP); ok &= ui.menu == 2;
    ok &= oct_leds() == 1u;                             /* (ABOUT: OCT- back, lit) */
    press(B_OCTDN); ok &= ui.menu == 1 && ui.menu_sel == M_ABOUT;
    turn(N_PRST, -1); ok &= ui.menu_sel == M_NO;   /* (1.2) NO: as ABOUT, no scroll */
    frame();
    ok &= oct_leds() == OCT_BRAT;
    press(B_OCTDN); ok &= ui.menu == 1 && ui.menu_sel == M_NO;
    press(B_OCTUP); ok &= ui.menu == 3 && oct_leds() == 1u;
    turn(N_PRST, 3); turn(N_K1, 1); turn(N_ALO, 1);
    ok &= ui.menu == 3 && !ui.menu_scroll && ui.menu_sel == M_NO;
    press(B_OCTDN); ok &= ui.menu == 1 && ui.menu_sel == M_NO;
    turn(N_PRST, -1); ok &= ui.menu_sel == M_PANL;
    press(B_OCTDN); ok &= ui.menu == 1 && ui.menu_sel == M_PANL;
    {   /* CALBRATON: OCT+ starts the setup (nothing pressed here: it times out and keeps the table) */
        panel_t p0 = panel;
        host_wdt_hook = wdt_ms;
        press(B_OCTUP);
        host_wdt_hook = 0;
        ok &= !memcmp(&p0, &panel, sizeof panel) && msg_is("STUP CANCLLD") && ui.menu == 1;
    }
    {   /* CALBRATON: a piano key cancels at once (no 30 s wait), the table kept */
        panel_t p0 = panel;
        uint32_t t = fm1_ms;
        host_wdt_hook = wdt_key;
        press(B_OCTUP);
        host_wdt_hook = 0;
        fm1_in.notes = 0;
        ok &= !memcmp(&p0, &panel, sizeof panel) && msg_is("STUP CANCLLD") && ui.menu == 1 && fm1_ms - t < 1000u;
    }
    bad += check("MNU SYSTM: OCT+ opens ABOUT, NO (OCT- back to the tab) and CALBRATON; OCT- does nothing on them", ok);
    turn(N_PRST, 1); turn(N_PRST, 1); press(B_OCTUP);   /* (NO,) ABOUT, OM: closed, from the document */
    ok = ui.menu == 2;
    press(B_OM);
    ok &= !ui.menu && ui.home;
    hold(B_OM); ok &= ui.menu == 1 && ui.menu_sel == M_ABOUT;   /* (opened at the tabs, ABOUT's row) */
    turn(N_ALO, -1); frame();
    {   /* a value row: OCT- and OCT+ both breathe, each while that way has a value to go to; none lit */
        uint32_t r = ui.menu_sel, want = (menu_step(r, -1) != menu_get(r) ? OCT_BRAT_DN : 0u) |
                                         (menu_step(r, 1) != menu_get(r) ? OCT_BRAT : 0u);
        ok &= r < M_VALUS && oct_leds() == want && want != 0u;
        menu_put(M_OLD, 0u); ui.menu_sel = M_OLD;   /* OLD at its first value: OCT- dark, OCT+ breathing */
        ok &= oct_leds() == OCT_BRAT;
        menu_put(M_OLD, 1u);                          /* in between: both breathe */
        ok &= oct_leds() == (OCT_BRAT | OCT_BRAT_DN);
    }
    menu_close();
    bad += check("MNU: OM closes ABOUT too; reopened at the tabs; a value row breathes OCT- / OCT+ where they can go", ok);

    /* the slide: ANM ON, a few frames from DSPLAY to CONTROL drawing only the tab strip; ANM O, at once */
    ui_power_on();
    hold(B_OM);
    frame();
    turn(N_ALO, 1);
    ok = mt.pos > 0 && mt.pos < MT_ON;                 /* (a step on the way) */
    host_blit_rows = 0; frame();
    ok &= host_blit_rows == (uint32_t)(MP_Y - _AD);  /* (only the strip) */
    for (i = 0; i < 8u && mt.pos != MT_ON; i++) frame();
    ok &= mt.pos == MT_ON && i <= 6u;
    host_blit_rows = 0; frame();
    ok &= host_blit_rows == 0u;                         /* (settled: nothing drawn) */
    ui_prefs |= PR_ANM_O;
    turn(N_ALO, 1);
    ok &= mt.pos == 2 * MT_ON;
    ui_prefs &= ~PR_ANM_O;
    menu_close();
    bad += check("MNU tabs slide with ANM ON (their strip only, settled within 6 frames), snap with ANM O", ok);
    return bad;
}

/* 1.2: MNU > AUDO > TUN and MNU > MD > MD N edit the project's _TUN and _ROUT (up to 1.1.5 LO > LOBAL K4
 * and LO > SYSTM K3): the same values, stored with the project as before (a PROJCT save / load, the autosave), never
 * in the settings record */
static int test_menu_project_rows(void)
{
    int bad = 0, ok;
    persist_t p0, p1;
    uint32_t sig;
    ui_power_on();
    memset(&p0, 0, sizeof p0); memset(&p1, 0, sizeof p1);   /* (export keeps some fields as they were) */
    settings_export(&p0);
    sig = autosave_sig();
    hold(B_OM);
    ui.menu_sel = M_TUN;
    ok = ui.menu == 1 && menu_tab() == MTAB_AUDO && song.g[_TUN] == 0 && str_eq(menu_vname(M_TUN, menu_get(M_TUN)), "0");
    press(B_OCTUP); ok &= song.g[_TUN] == 1 && str_eq(menu_vname(M_TUN, menu_get(M_TUN)), "+1");
    turn(N_K2, 11); ok &= song.g[_TUN] == 12;         /* (a fast turn: as far as the knob went) */
    turn(N_K1, -40); ok &= song.g[_TUN] == -28 && str_eq(menu_vname(M_TUN, menu_get(M_TUN)), "-28");
    turn(N_K3, -100); ok &= song.g[_TUN] == -50;      /* (the ends: -50 .. +50 cents) */
    press(B_OCTDN); ok &= song.g[_TUN] == -50;
    turn(N_K4, 200); ok &= song.g[_TUN] == 50 && str_eq(menu_vname(M_TUN, menu_get(M_TUN)), "+50");
    turn(N_K4, -31); ok &= song.g[_TUN] == 19;
    bad += check("MNU > AUDO > TUN: the project's _TUN, -50 .. +50 cents (OCT one, a knob as far as it turned)", ok);
    ui.menu_sel = M_MDN;
    ok = menu_tab() == MTAB_MD && song.g[_ROUT] == 0 && str_eq(menu_vname(M_MDN, menu_get(M_MDN)), "C1-4");
    press(B_OCTUP); ok &= song.g[_ROUT] == 1;
    turn(N_K1, 1); turn(N_K1, 1); ok &= song.g[_ROUT] == 3 && str_eq(menu_vname(M_MDN, menu_get(M_MDN)), "C9-12");
    bad += check("MNU > MD > MD N: the project's _ROUT (ROUT), its names", ok);
    menu_close();
    settings_export(&p1);
    ok = !memcmp(&p0, &p1, sizeof p0) && autosave_sig() != sig;
    bad += check("TUN / MD N: nothing in the settings record; the autosave sees the change (the music's)", ok);
    project_save(2);                                     /* (PROJCT C) */
    song.g[_TUN] = 0; song.g[_ROUT] = 0;
    project_load(2);
    ok = song.g[_TUN] == 19 && song.g[_ROUT] == 3 && menu_get(M_TUN) == 69u && menu_get(M_MDN) == 3u;
    song.g[_TUN] = -7; song.g[_ROUT] = 4;            /* (another project's values: the rows follow the load) */
    project_save(3);
    project_load(2);
    ok &= song.g[_TUN] == 19 && song.g[_ROUT] == 3;
    project_load(3);
    ok &= song.g[_TUN] == -7 && song.g[_ROUT] == 4 && str_eq(menu_vname(M_TUN, menu_get(M_TUN)), "-7") &&
          str_eq(menu_vname(M_MDN, menu_get(M_MDN)), "C13-16");
    bad += check("TUN / MD N: saved with the project and loaded back (round trip; each project its own)", ok);
    ui_power_on();
    return bad;
}

static int test_information(void)
{
    uint16_t header[240 * _AD], footer[240 * 19], battery[240 * _AD];
    track_t sounds[NTRK];
    int bad = 0, quiet = 1;
    uint32_t x, y;
    ui_power_on();
    memcpy(sounds, trk, sizeof sounds);
    hold(B_OM);
    ui.menu_sel = M_ABOUT;
    press(B_OCTUP);
    ui_draw();
    bad += check("ABOUT opens one document with scrollable license text and credits", ui.menu == 2 && !ui.menu_scroll && menu_scroll_max() > MNU_DOC_);
    for (y = 146; y < 220; y++)
        for (x = 158; x < 232; x++)
            if (x < 166 || x >= 224 || y < 154 || y >= 212)
                quiet &= host_screen[y * 240 + x] == swap16(U_QR_LT);
    bad += check("ABOUT QR keeps its complete white quiet zone above the fixed footer", quiet);
    memcpy(header, host_screen, sizeof header);
    memcpy(footer, host_screen + 221 * 240, sizeof footer);
    turn(N_PRST, 3);
    ui_draw();
    bad += check("PRSTS scrolls ABOUT with its header and controls fixed",
                 ui.menu == 2 && ui.menu_scroll > 0 && !memcmp(header, host_screen, sizeof header) &&
                 !memcmp(footer, host_screen + 221 * 240, sizeof footer));
    turn(N_PRST, 12);
    ui_draw();
    bad += check("PRSTS continues from ABOUT into CRDTS without changing pages",
                 ui.menu == 2 && ui.menu_scroll > 216 && !memcmp(header, host_screen, sizeof header) &&
                 !memcmp(footer, host_screen + 221 * 240, sizeof footer));
    uint16_t position = ui.menu_scroll;
    press(B_OCTUP);
    bad += check("OCT+ does not switch pages or alter the octave in the document",
                 ui.menu == 2 && ui.menu_scroll == position && song.octave == 0);
    turn(N_PRST, 10000);
    turn(N_PRST, 10000);
    ui_draw();
    bad += check("the continuous document stops at its final credit",
                 ui.menu == 2 && ui.menu_scroll == menu_scroll_max());
    turn(N_PRST, -10000);
    bad += check("scrolling back through CRDTS returns to ABOUT's top", ui.menu == 2 && !ui.menu_scroll);
    press(B_OCTDN);
    bad += check("OCT- returns to the menu without changing sounds or patterns",
                 ui.menu == 1 && !memcmp(sounds, trk, sizeof sounds));
    press(B_OCTUP);
    bad += check("reopening ABOUT starts the continuous document at the top", ui.menu == 2 && !ui.menu_scroll);
    menu_close();
    ui.msg_t = 0;
    usb.config = 1; usb.suspended = 0;
    song.batt_raw = 530;
    ui.force = 1; draw_head(); ui.force = 0;
    memcpy(battery, host_screen, sizeof battery);
    uint32_t signature = ui.head_sig;
    for (x = 0; x < 4; x++) { fm1_ms += 600; draw_head(); }
    bad += check("USB power shows a steady bolt inside the battery without animation",
                 batt_shown() == 4 && ui.head_sig == signature && !memcmp(battery, host_screen, sizeof battery) &&
                 host_screen[6 * 240 + 217] != 0 && host_screen[9 * 240 + 225] != 0);
    usb.suspended = 1;
    draw_head();
    bad += check("USB suspension restores the battery outline and measured level",
                 batt_shown() == 0 && ui.head_sig != signature && host_screen[6 * 240 + 217] != 0);
    usb.config = 0; usb.suspended = 0;
    song.batt_raw = 531; int levels = batt_shown() == 1;
    song.batt_raw = 561; levels &= batt_shown() == 2;
    song.batt_raw = 591; levels &= batt_shown() == 3;
    bad += check("battery operation retains all three ADC level thresholds", levels);
    return bad;
}

/* RY is grayscale (but its primary and secondary, drawn gray here) on every screen: every page of every engine, OM, the menu, ABOUT, the dialogs (RB565 gray:
 * R = B,  = 2 R). MONO (black and white, blended per channel) is neutral on every screen: R = B,  within 2 of 2 R
 * (the 5-6-5 rounding of its edges), its primary, secondary and the battery's green (1.8) drawn white for the check */
static int screen_gray(void)
{
    uint32_t i;
    uint16_t acc = ux.accent, rec = ux.rec, okc = ux.ok;
    if (ux.mono) {                                  /* RY's two colours (secondary, primary) and the battery's green (1.8)
                                                     * are drawn gray for this check */
        ux.accent = ux.rec = ux.ok = ux.text; ux.gen++;
        ui.force = 1; ui_draw();
    }
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = swap16(host_screen[i]);
        if ((c >> 11) != (c & 31u) || ((c >> 5) & 63u) != (c >> 11) * 2u) {
            ux.accent = acc; ux.rec = rec; ux.ok = okc; ux.gen++; ui.force = 1;
            return 0;
        }
    }
    ux.accent = acc; ux.rec = rec; ux.ok = okc; ux.gen++; ui.force = 1;
    return 1;
}
static int screen_neutral(void)
{
    uint32_t i;
    uint16_t acc = ux.accent, rec = ux.rec, okc = ux.ok;
    ux.accent = ux.rec = ux.ok = ux.text; ux.gen++;    /* (1.8: MONO's three colours, as RY's, drawn white for this check) */
    ui.force = 1; ui_draw();
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = swap16(host_screen[i]);
        int32_t d = (int32_t)((c >> 5) & 63u) - (int32_t)(c >> 11) * 2;
        if ((c >> 11) != (c & 31u) || d < -2 || d > 2)
            break;
    }
    ux.accent = acc; ux.rec = rec; ux.ok = okc; ux.gen++; ui.force = 1;
    return i == 240u * 240u;
}
static int mono_screens(uint32_t pal, int (*chk)(void), uint32_t *n)
{
    int ok = 1;
    uint32_t e, i;
    for (e = 0; e < NNNS; e++) {
        if (!eng_ok(e))
            continue;                               /* (DTAL without LUCCA_M4: never a track's) */
        for (i = 0; i < NPAS; i++) {
            ui_power_on(); set_engine_of(TSL, e); song.playing = 1; song.rec = 1;
            ui.home = 0; ui.page = (uint8_t)i; page_entered();
            if (!page_visible(i)) continue;
            settings.palette = pal; palette_set(pal);
            memset(host_screen, 0, sizeof host_screen);
            ui.force = 1; ui_draw();
            ok &= chk();
            (*n)++;
        }
        ui_power_on(); set_engine_of(TSL, e); go_home();
        settings.palette = pal; palette_set(pal);
        ui.force = 1; ui_draw(); ok &= chk();
    }
    for (i = 0; i < 4u; i++) {
        ui_power_on(); song.rec = 3;
        settings.palette = pal; palette_set(pal);
        if (i < 2u) { ui.menu = (uint8_t)(i + 1u); ui.menu_scroll = 300; }
        else if (i == 2u) ui.confirm = C_OVR_PROJ;
        else ui.uboot = 2;
        ui.force = 1; ui_draw(); ok &= chk();
    }
    return ok;
}
static int test_mono_screens(void)
{
    int bad = 0, ok;
    uint32_t e, n = 0, nb = 0;
    ok = mono_screens(U_RY_NDX, screen_gray, &n);
    bad += check("RY: every pixel of every page, OM, menu, ABOUT, dialog and countdown is gray", ok && n > 200u);
    ok = mono_screens(U_BW_NDX, screen_neutral, &nb);
    bad += check("MONO (black and white): every pixel of every page, OM, menu, ABOUT, dialog and countdown is neutral",
                 ok && nb == n);
    ui_power_on();
    for (e = 0; e < NPALTTS; e++) {               /* the other palettes are not gray: the check sees colour */
        ui_power_on(); palette_set(e); ui.force = 1; ui_draw();
        ok = screen_gray();
        if (e == U_RY_NDX ? !ok : ok) bad += check("palette colour shows on OM", 0);
    }
    palette_set(U_RY_NDX);
    return bad;
}

/* ROLL: the rolling digits of the four cards and the header BPM (ui_draw.c roll_*). The old LOBAL page's four (1.2: a
 * test page over OM > CLOCK, whose KNOB 4 is empty since TUN went to the MNU): BPM (also in the header), SW, CLK (a
 * name), TUN (signed). A roll frame differs from the static render only inside the
 * value strip, its last frame is the static render; unchanged digits stay; the direction follows the sign; a
 * change mid-roll retargets; a fast turn, another shape, a page / track / palette change and ui.force snap. */
static uint16_t roll_shot[240 * 240];
static const page_t ROLL_P = {"CLOCK", AM_TRK, SC_LOBAL, R_NON, {_BPM, _SWN, _CLOCK, _TUN}};
static void roll_settle(void)                     /* CLOCK + TUN, nothing rolling, no knob hot */
{
    uint32_t k;
    go_title("CLOCK");
    page_over = &ROLL_P;                         /* (cur_page(): its knobs, its cards; a layer's way, ui_layer.c) */
    ui.hot_t = 0; ui.bpm_t = 0;
    for (k = 0; k < 12u; k++) frame();
}
/* host_screen against roll_shot: the pixels that differ inside the box (in = 1) or outside it */
static uint32_t roll_diff(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int in)
{
    uint32_t n = 0;
    int32_t x, y;
    for (y = 0; y < 240; y++)
        for (x = 0; x < 240; x++) {
            int inside = x >= x0 && x < x1 && y >= y0 && y < y1;
            if (inside == in && host_screen[y * 240 + x] != roll_shot[y * 240 + x]) n++;
        }
    return n;
}
/* the mean row (x16) of the ink (not the card surface) in columns x0..x1-1, rows y0..y1-1 of a screen */
static int32_t roll_ink_row(const uint16_t *s, int32_t x0, int32_t x1, int32_t y0, int32_t y1)
{
    int32_t x, y, n = 0, sum = 0;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            if (s[y * 240 + x] != swap16(T_SUR)) { n++; sum += y * 16; }
    return n ? sum / n : -1;
}
static int roll_static_now(void)                  /* the screen is the static render (a forced redraw changes nothing) */
{
    memcpy(roll_shot, host_screen, sizeof roll_shot);
    ui.force = 1;
    ui_draw();
    return roll_diff(0, 0, 0, 0, 0) == 0;
}
#define STRP(c) CARD_X(c), Y_LABL + ROLL_Y, CARD_X(c) + COL_W, Y_LABL + ROLL_Y + ROLL_
static int test_roll(void)
{
    int bad = 0, ok;
    uint32_t k, n, e, id;
    int32_t up, down, st;
    static const struct { const char *a, *b; int d; } DRS[] = {
        {"120", "121", 1}, {"121", "120", -1}, {"129", "130", 1}, {"-12", "-13", -1}, {"-13", "-12", 1}, {"+5", "+6", 1},
        {"1.25", "1.30", 1}, {"0.9", "0.8", -1}, {"9", "10", 0}, {"0", "-1", 0}, {"+5", "-5", 0}, {"C3", "C4", 0},
        {"1/4", "1/8", 0}, {"O", "ON", 0}, {"2X", "4X", 0}, {"120", "120", 0}, {"123456", "123457", 1},
        {"1234567", "1234568", 0}, {"12%", "13%", 0}};

    ok = 1;
    for (k = 0; k < sizeof DRS / sizeof DRS[0]; k++)
        if (roll_dir(DRS[k].a, DRS[k].b) != DRS[k].d) { printf("  roll_dir %s -> %s\n", DRS[k].a, DRS[k].b); ok = 0; }
    bad += check("roll: numbers of one shape roll by the sign of the change; names, length, sign changes snap", ok);
    ok = 1;                                         /* every page of every engine: names never roll, numbers do */
    n = 0;
    for (e = 0; e < NNNS; e++)
        for (id = 0; id < NPAS && eng_ok(e); id++) {
            uint32_t c;
            ui_power_on(); set_engine_of(TSL, e);
            ui.home = 0; ui.page = (uint8_t)id; page_entered();
            if (!page_visible(id) || PAS[id].graph == R_MOD) continue;
            ui.force = 1; ui_draw();
            for (c = 0; c < 4u; c++) {
                int16_t *vp;
                const param_desc_t *d = PAS[id].scope == SC_LOBAL || PAS[id].scope == SC_TRACK ||
                                        PAS[id].scope == SC_NN ? page_desc(cur_page(), c, &vp) : 0;
                int32_t v, v0;
                if (!d || !d->label || d->label[0] == '-' || ((act_cols() >> c) & 1u)) continue;
                v0 = *vp;
                for (v = d->min; v < d->max && v - d->min < 40; v++) {
                    *vp = (int16_t)v; ui.frame += ROLL_SNAP; draw_columns();
                    *vp = (int16_t)(v + 1); ui.frame += ROLL_SNAP; draw_columns();
                    if (ui.roll[c].from[0] && (d->fmt == _NUM || d->fmt == _NOT || d->fmt == _ONO)) {
                        printf("  %s/%s %s: %s rolls\n", NNS[e]->name, PAS[id].title, d->label, ui.roll[c].from);
                        ok = 0;
                    }
                    n += ui.roll[c].from[0] != 0;
                }
                *vp = (int16_t)v0;
            }
        }
    ok &= n > 500u;
    bad += check("roll: every page and engine: a name (enum, even AL 1..8, note, ON/O) snaps, numbers roll", ok);

    /* TUN 0 -> 1 (card 4): a roll of ROLL_RAMS frames, the last one the static render */
    ui_power_on(); roll_settle();
    turn(N_K4, 1);
    ok = song.g[_TUN] == 1 && str_eq(ui.roll[3].from, "0") && ui.roll[3].dir == 1;
    for (n = 1; ui.roll[3].from[0] && n < 20u; n++) frame();
    ok &= n == ROLL_RAMS;
    bad += check("roll: a card's value rolls for 9 frames (TUN 0 -> 1), the value itself at once", ok);
    bad += check("roll: the roll's last frame is pixel-identical to the static render", roll_static_now());

    /* mid-roll: only the value strip differs from the static render */
    ui_power_on(); roll_settle();
    turn(N_K4, 1); frame(); frame(); frame();
    memcpy(roll_shot, host_screen, sizeof roll_shot);
    ui.force = 1; ui_draw();                       /* (snaps: the static render) */
    ok = roll_diff(STRP(3), 0) == 0 && roll_diff(STRP(3), 1) > 20u && !ui.roll[3].from[0];
    bad += check("roll: a mid-roll frame differs from the static render inside the value strip only", ok);

    /* BPM 120 -> 121 (SLCT): the header rolls, the digits 1 and 2 stay; the BPM card too (no unit:
     * the label says BPM: set in M, it rolls like any number) */
    ui_power_on(); roll_settle();
    turn(N_SLCT, 1);
    ok = song.g[_BPM] == 121 && str_eq(ui.roll[ROLL_BPM].from, "120") && ui.roll[ROLL_BPM].dir == 1 &&
         str_eq(ui.roll[0].from, "120") && ui.roll[0].dir == 1;
    frame(); frame();
    memcpy(roll_shot, host_screen, sizeof roll_shot);
    ui.force = 1; ui_draw();
    {   /* the header's strip: from the metronome's ink to the lock's place (ui_draw.c draw_head) */
        head_geo_t g;
        int32_t x0, x1;
        head_geo(&g, "121");
        x0 = g.sx0; x1 = g.sx1;
        n = roll_diff(x0, 0, x1, _AD, 1);
        ok &= n > 20u && roll_diff(x0, 0, x1, _AD, 0) == roll_diff(STRP(0), 1);   /* (+ the card's strip) */
        ok &= roll_diff(g.bx, 0, g.bx + text_w(&A_M, "12"), _AD, 1) == 0;
        ok &= x0 < g.bx && x1 <= 160 && x1 - x0 <= 40;   /* (1.5.6: the group centred, the BPM right of x 120) */
    }
    ok &= roll_diff(CARD_X(0), Y_LABL + ROLL_Y, CARD_X(0) + 5 + text_w(&A_M, "12"), Y_LABL + ROLL_Y + ROLL_, 1) == 0;
    /* TUN 10 -> 11 on a card: the 1 stays */
    ui_power_on(); song.g[_TUN] = 10; roll_settle();
    turn(N_K4, 1); frame(); frame();
    memcpy(roll_shot, host_screen, sizeof roll_shot);
    ui.force = 1; ui_draw();
    ok &= song.g[_TUN] == 11 && roll_diff(STRP(3), 1) > 20u && roll_diff(STRP(3), 0) == 0;
    ok &= roll_diff(CARD_X(3), Y_LABL + ROLL_Y, CARD_X(3) + 5 + text_w(&A_M, "1"), Y_LABL + ROLL_Y + ROLL_, 1) == 0;
    bad += check("roll: header BPM 120 -> 121 and a card 10 -> 11: only the strip changes, unchanged digits stay put", ok);

    /* the direction: 5 -> 6 and -5 -> -6 at frame 4: the new digit comes from below (up) / above (down) */
    ui_power_on(); song.g[_TUN] = 5; roll_settle();
    st = roll_ink_row(host_screen, CARD_X(3) + 5, CARD_X(3) + 16, Y_LABL + ROLL_Y, Y_LABL + ROLL_Y + ROLL_);
    turn(N_K4, 1); frame(); frame(); frame();
    up = roll_ink_row(host_screen, CARD_X(3) + 5, CARD_X(3) + 16, Y_LABL + ROLL_Y, Y_LABL + ROLL_Y + ROLL_);
    ok = ui.roll[3].dir == 1;
    ui_power_on(); song.g[_TUN] = 7; roll_settle();
    turn(N_K4, -1); frame(); frame(); frame();
    down = roll_ink_row(host_screen, CARD_X(3) + 5, CARD_X(3) + 16, Y_LABL + ROLL_Y, Y_LABL + ROLL_Y + ROLL_);
    ok &= ui.roll[3].dir == -1 && st > 0 && up > st + 16 && down < st - 16;
    ui_power_on(); song.g[_TUN] = -5; roll_settle();
    turn(N_K4, -1);
    ok &= song.g[_TUN] == -6 && str_eq(ui.roll[3].from, "-5") && ui.roll[3].dir == -1;
    bad += check("roll: an increase rolls up, a decrease down (-5 -> -6 is down)", ok);

    /* retarget: a change mid-roll restarts from the value it was going to; a fast turn snaps */
    ui_power_on(); song.g[_TUN] = 1; roll_settle();
    turn(N_K4, 1); frame(); frame(); frame();
    turn(N_K4, 1);
    ok = song.g[_TUN] == 3 && str_eq(ui.roll[3].from, "2") && (uint8_t)(ui.frame - ui.roll[3].t0) == 0;
    for (n = 1; ui.roll[3].from[0] && n < 20u; n++) frame();
    ok &= n == ROLL_RAMS && roll_static_now();
    bad += check("roll: a change mid-roll retargets (from the last value, restarted) and ends static", ok);
    ui_power_on(); song.g[_TUN] = 1; roll_settle();
    turn(N_K4, 1); turn(N_K4, 1);
    ok = song.g[_TUN] == 3 && !ui.roll[3].from[0] && roll_static_now();
    bad += check("roll: a change within 40 ms of the last one snaps (a fast turn)", ok);

    /* snaps: another shape, a name, the page, the track, the palette, ui.force */
    ui_power_on(); roll_settle();
    turn(N_K4, -1);
    ok = song.g[_TUN] == -1 && !ui.roll[3].from[0] && roll_static_now();
    for (k = 0; k < 5u; k++) frame();
    turn(N_K3, 1);
    ok &= song.g[_CLOCK] != 0 && !ui.roll[2].from[0] && roll_static_now();
    bad += check("roll: a sign / length change (0 -> -1) and a name (CLK) snap", ok);
    ok = 1;
    for (k = 0; k < 5u; k++) {
        ui_power_on(); roll_settle();
        turn(N_K4, 1);
        ok &= ui.roll[3].from[0] != 0;
        if (k == 0) { page_over = 0; go_title("NV"); }
        else if (k == 1) turn(N_ALO, 1);
        else if (k == 2) { settings.palette = 1; palette_set(1); }          /* (no ui.force) */
        else if (k == 3) set_engine_of(TSL, eng_step(TSL->eng_req, 1));   /* (no ui.force) */
        else ui.force = 1;
        frame();
        ok &= !ui.roll[3].from[0] && !ui.roll[ROLL_BPM].from[0];
    }
    ui_power_on(); roll_settle();
    turn(N_SLCT, 1);
    ok &= ui.roll[ROLL_BPM].from[0] != 0;
    ui.force = 1; frame();
    ok &= !ui.roll[ROLL_BPM].from[0];
    bad += check("roll: a page, track, palette or engine change and ui.force snap", ok);
    palette_set(U_RY_NDX);

    /* MONO: every roll frame is gray */
    ui_power_on(); roll_settle();
    ok = 1;
    turn(N_SLCT, 9);
    turn(N_K4, -1);
    for (k = 0; k < ROLL_RAMS; k++) { ok &= screen_gray(); frame(); }
    bad += check("roll: MONO roll frames are gray", ok);
    page_over = 0;
    ui_power_on();
    return bad;
}

/* #63 ("parameters moving on their own, fixed by a page change"): a soak of the cards and the rolling digits.
 * ~40 min of U frames: random turns of KNOB 1..4 and SLCT (bursts back and forth), page / OM / track
 * changes, the transport and RC (motion recorded and played back), LO rates, uneven frame times, ui.frame
 * and fm1_ms wrapping. After every frame no roll is older than ROLL_RAMS; at random quiet moments (no
 * roll, nothing hot) the cards are pixel-identical to a forced redraw (what a page change would show). */
static int test_soak_cards(void)
{
    uint32_t seed = 63u, f, quiet = 0, old = 0, stale = 0, cmp = 0, c;
    static uint16_t shot[240 * CARD_];
#define SOAK_RND(n) ((seed = seed * 1103515245u + 12345u) >> 8) % (n)
    ui_power_on();
    ui.frame = 0x00u;
    fm1_ms = 0xu - 60000u;
    for (f = 0; f < 150000u; f++) {
        uint32_t r = SOAK_RND(1000u);
        if (r < 25u) {                                  /* a knob, 1..3 detents either way */
            uint32_t role = SOAK_RND(5u) ? N_K1 + SOAK_RND(4u) : N_SLCT;
            int32_t s = (int32_t)SOAK_RND(3u) + 1;
            host_enc[panel.enc[role]] += (SOAK_RND(2u) ? s : -s) * panel.dir[role];
            quiet = 0;
        } else if (r < 29u) {                           /* a page */
            uint32_t i = SOAK_RND(NPAS);
            if (page_visible(i)) { ui.home = 0; ui.page = (uint8_t)i; page_entered(); }
            quiet = 0;
        } else if (r < 30u) { ui.home = 1; page_entered(); quiet = 0; }
        else if (r < 31u) transport_req = song.playing ? 2u : 1u;
        else if (r == 31u && SOAK_RND(3u) == 0u) rec_tap();
        else if (r == 32u) { host_enc[panel.enc[N_ALO]] += SOAK_RND(2u) ? 1 : -1; quiet = 0; }
        else if (r == 33u) trk[SOAK_RND(NTRK)].p[P_LRAT] = (int16_t)SOAK_RND(128u);
        fm1_ms += SOAK_RND(50u) ? 16u : 1u + SOAK_RND(200u);
        host_ticks += 16000u + SOAK_RND(3u) * 4000u;
        ui_input();
        if (song.playing || transport_req) events_block(S * 16u / 1000u);
        ui_draw();
        quiet++;
        if (ui.menu || ui.layer || ui.confirm || name_on() || ui.uboot)
            continue;                                   /* (the cards are not drawn) */
        for (c = 0; c < 5u; c++)
            old += ui.roll[c].from[0] && (uint8_t)(ui.frame - ui.roll[c].t0) >= ROLL_RAMS;
        if (quiet > 45u && !ui.hot_t && !ui.bpm_t && !ui.msg_t && SOAK_RND(8u) == 0u) {
            for (c = 0; c < 5u && !ui.roll[c].from[0]; c++) {}
            if (c < 5u)
                continue;
            memcpy(shot, &host_screen[Y_LABL * 240], sizeof shot);
            ui.force = 1;
            ui_draw();
            cmp++;
            stale += memcmp(shot, &host_screen[Y_LABL * 240], sizeof shot) != 0;
        }
    }
#undef SOAK_RND
    if (old || stale || cmp < 500u) printf("  soak: %u old rolls, %u stale cards in %u checks\n", old, stale, cmp);
    stop_transport();
    memset(&motion, 0, sizeof motion);                  /* (what it recorded: the tests below start without) */
    memset(motion_active, 0, sizeof motion_active);
    motion_base_valid = motion_full = 0;
    ui_power_on();
    return check("#63 soak: 150000 random frames, wrapping clocks, motion: no roll lasts, cards = a forced redraw",
                 !old && !stale && cmp >= 500u);
}

static void screen_save(const char *dir, const char *name)
{
    char path[512];
    uint32_t i;
    L *f;
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    f = fopen(path, "wb");
    if (!f) return;
    ui.msg_t = 0; ui.hot_t = 0; ui.force = 1;
    ui_draw();
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = swap16(host_screen[i]);           /* canvas stores panel-order RB565 */
        uint8_t b[3] = {(uint8_t)((c >> 11) * 255u / 31u), (uint8_t)(((c >> 5) & 63u) * 255u / 63u), (uint8_t)((c & 31u) * 255u / 31u)};
        fwrite(b, 1, 3, f);
    }
    fclose(f);
}
static void chain_screens(const char *dir)
{
    uint32_t k;
    ui_power_on();
    go_page(R_SON);
    screen_save(dir, "song-empty");
    for (k = 0; k < 2u; k++) { my_steps(&trk[0]); project_save(k); }
    chain_config.count = 3;
    chain_config.row[0] = chain_row_of(0, 2);
    chain_config.row[1] = chain_row_of(1, 4);
    chain_config.row[2] = chain_row_of(0, 1);
    ui.song_row = 1;
    screen_save(dir, "song-ready");
    chain_prepare(); events_block(32);
    screen_save(dir, "song-playing");
    seq_stop();
}

static int test_chain(void)
{
    uint32_t i, k, period, last, n = 32u;
    int bad = 0, ok;
    step_t before[NTRK][NSTP];
    int16_t timing[NTRK][4], sounds[NTRK][P_COUNT];
    ui_power_on();
    bad += check("SON empty: PLAY does not start", chain_prepare() == 1 && !transport_req);
    for (k = 0; k < 2u; k++) {
        for (i = 0; i < NTRK; i++) {
            track_defaults_steps(&trk[i]);
            trk[i].p[P_SLN] = (int16_t)(2u + k);
            trk[i].step[0] = (step_t){{(uint8_t)(60u + 5u * k), 0, 0, 0}, 1, ST_NOT, 0, 96, 0, 0};
        }
        project_save(k);
    }
    for (i = 0; i < NTRK; i++) {
        my_steps(&trk[i]);
        trk[i].p[P_SLN] = 9;
        memcpy(before[i], trk[i].step, sizeof before[i]);
        memcpy(timing[i], &trk[i].p[P_SLN], sizeof timing[i]);
    }
    chain_config.count = 2;
    chain_config.row[0] = (chain_row_t){{0, CAN_SLNT, CAN_SLNT, 0}, 2};
    chain_config.row[1] = (chain_row_t){{3, CAN_SLNT, CAN_SLNT, 3}, 1};
    bad += check("SON missing source: refuses before changing any track", chain_prepare() == 6 && !chain.armed &&
        !memcmp(trk[0].step, before[0], sizeof before[0]));
    chain_config.row[1] = (chain_row_t){{1, CAN_SLNT, CAN_SLNT, 1}, 1};
    project_save(2);
    chain_defaults(&chain_config);
    project_load(2);
    /* Project import normalizes retired / engine-inapplicable parameters. Compare chain playback with the
     * live, post-load sound state, not the pre-serialization values that project_load is allowed to normalize. */
    for (i = 0; i < NTRK; i++)
        memcpy(sounds[i], trk[i].p, sizeof sounds[i]);
    bad += check("SON rows saved and loaded with their project", chain_config.count == 2 &&
        chain_config.row[0].repeat == 2 && !memcmp(&chain_config.row[1], &(chain_row_t){{1, CAN_SLNT, CAN_SLNT, 1}, 1}, sizeof(chain_row_t)));
    song.rec = (uint8_t)((1u << PROJ_TRACK_RNS) | (1u << PROJ_TRACK_DRUMS));
    bad += check("SON prepares while stopped, no starts over a pending start", chain_prepare() == 0 && chain_prepare() == 2);
    events_block(n);
    bad += check("SON starts Rings and Drums at source step 0; retired lanes stay silent, recording paused",
        chain.running && song.playing && !song.rec && trk[0].seq_idx == 0 && trk[3].seq_idx == 0 &&
        seq_steps(&trk[0])[0].note[0] == 60 && trk[0].seq_notes[0] == 60 &&
        seq_steps(&trk[3])[0].note[0] == 60 && trk[3].seq_notes[0] == 60 &&
        seq_steps(&trk[1]) == chain_silent && seq_steps(&trk[2]) == chain_silent);
    period = div_samples((uint32_t)trk[0].p[P_SDV]);
    events_block(period);
    events_block(period);
    bad += check("SON first row repeats without a gap", chain.row == 0 && chain.remaining == 1 && trk[0].seq_idx == 0);
    events_block(period);
    events_block(period);
    ok = chain.row == 1 && chain.remaining == 1;
    for (i = 0; i < NTRK; i++) {
        if (project_track_is_live(i))
            ok &= trk[i].seq_idx == 0 && trk[i].p[P_SLN] == 3 && seq_steps(&trk[i])[0].note[0] == 65;
        else
            ok &= !trk[i].seq_n && seq_steps(&trk[i]) == chain_silent;
        for (k = 0; k < P_COUNT; k++)
            if (k < P_SLN || k > P_SAT) {
                if (trk[i].p[k] != sounds[i][k])
                    printf("SON sound mismatch: T%u P%u %s was %d now %d\n", i + 1u, k,
                           TP[k].label ? TP[k].label : "-", sounds[i][k], trk[i].p[k]);
                ok &= trk[i].p[k] == sounds[i][k];
            }
    }
    if (!ok) printf("SON row state: row=%u rem=%u clk=%u carry=%u\n", chain.row, chain.remaining, chain.clk, chain.carry);
    bad += check("SON row change: Rings and Drums together, retired lanes silent, sounds unchanged", ok);
    open_family(AM_SQ);
    for (k = 0; k < NPAS && cur_page()->scope != SC_STP; k++) open_family(AM_SQ);
    turn(N_K2, 1); press(B_DT); hold(B_RC); hold(B_SAV);
    bad += check("SON playing: step edits, clears, recording and undo are blocked", !memcmp(trk[0].step, before[0], sizeof before[0]) && !ui.confirm);
    events_block(period);
    events_block(period);
    events_block(period);
    ok = !song.playing && !chain.running && song.rec == ((1u << PROJ_TRACK_RNS) | (1u << PROJ_TRACK_DRUMS));
    for (i = 0; i < NTRK; i++) ok &= !trk[i].seq_n && !memcmp(trk[i].step, before[i], sizeof before[i]) &&
        !memcmp(&trk[i].p[P_SLN], timing[i], sizeof timing[i]);
    bad += check("SON end: stops and restores editable patterns, timing and record arms", ok);
    bad += check("SON source projects stay unchanged", project_used(0) && project_used(1) && stored_note(0, 0, 0) == 60);
    chain_config.row[0].repeat = 1;
    chain_prepare(); events_block(n);
    trk[0].seq_idx = 1;
    last = step_samples(&trk[0], div_samples((uint32_t)trk[0].p[P_SDV]), 1);
    trk[0].seq_pos = last - n + 19u;
    events_block(n);
    ok = chain.row == 1;
    for (i = 0; i < NTRK; i++)
        if (project_track_is_live(i)) ok &= trk[i].seq_pos == 19u && trk[i].seq_idx == 0;
        else ok &= !trk[i].seq_n;
    bad += check("SON transition preserves fractional block time on all tracks", ok);
    transport_req = 2; events_block(n);
    bad += check("SON manual STOP restores the previous pattern", !chain.running && !song.playing && !memcmp(trk[0].step, before[0], sizeof before[0]));
    chain_prepare(); events_block(n);
    project_load(0);
    bad += check("PROJCT load during SON stops it before loading new timing", !chain.running && !song.playing &&
        trk[0].p[P_SLN] == 2 && trk[0].step[0].note[0] == 60 && !chain_config.count);
    ui_power_on();
    open_family(AM_LO);
    for (k = 0; k < NPAS && cur_page()->graph != R_SON; k++) open_family(AM_LO);
    press(B_PLAY);
    bad += check("SON page (LO's, 1.2) empty PLAY explains how to start", msg_is("ADD A SCTON") && !transport_req &&
                 cur_page()->fam == AM_LO);
    turn(N_K3, 1);
    bad += check("SON PAT knob (K3) on + ADD adds the first section: Rings and Drums on A",
                 chain_config.count == 1 && !memcmp(&chain_config.row[0],
                 &(chain_row_t){{0, CAN_SLNT, CAN_SLNT, 0}, 1}, sizeof(chain_row_t)));
    turn(N_K1, 1); turn(N_K3, 1); turn(N_K3, 1); turn(N_K4, 2);
    bad += check("SON section, pat and repeat knobs build a chain (the new section a copy, Rings B)",
                 chain_config.count == 2 && ui.song_row == 1 && ui.song_trk == PROJ_TRACK_RNS &&
                 !memcmp(&chain_config.row[1], &(chain_row_t){{1, CAN_SLNT, CAN_SLNT, 0}, 3}, sizeof(chain_row_t)));
    turn(N_K2, 1); turn(N_K3, 9);
    bad += check("SON K2 selects Drums; K3 runs A..D then - (silent)", ui.song_trk == PROJ_TRACK_DRUMS &&
                 chain_config.row[1].slot[3] == CAN_SLNT && chain_config.row[1].slot[1] == CAN_SLNT &&
                 chain_config.row[1].slot[2] == CAN_SLNT);
    turn(N_K3, -2);
    bad += check("SON K3 returns Drums from - to C", chain_config.row[1].slot[3] == 2);
    turn(N_K2, 1);
    bad += check("SON K2 returns to Rings", ui.song_trk == PROJ_TRACK_RNS);
    ui.song_trk = PROJ_TRACK_DRUMS;
    k = key_at(0, 3);                                /* B3: the white key place 3, slot B; held over an audio block */
    fm1_in.notes |= 1u << k; host_notes |= 1u << k; frame(); events_block(32);
    ok = kb_note[k] == KB_SLNT && song.grid == 3u;
    fm1_in.notes &= ~(1u << k); frame(); events_block(32);
    bad += check("SON white key B (B3) sets the Drums cell's slot, silently; its LD lit", ok && chain_config.row[1].slot[3] == 1 &&
                 (key_leds(0) >> k & 1u));
    k = key_at(0, 1);                                /* 3: not one of A..D, it plays */
    fm1_in.notes |= 1u << k; host_notes |= 1u << k; frame(); events_block(32);
    ok = kb_note[k] != KB_SLNT;
    fm1_in.notes &= ~(1u << k); frame(); events_block(32);
    bad += check("SON: the other keys play as anywhere", ok && chain_config.row[1].slot[3] == 1);
    turn(N_K1, 1); tap_key(key_at(0, 4));           /* (C4 on + ADD: a copy of section 2, its T2 on C) */
    bad += check("SON white key C (C4) on + ADD adds a section, a copy with Drums on C", chain_config.count == 3 &&
                 !memcmp(&chain_config.row[2], &(chain_row_t){{1, CAN_SLNT, CAN_SLNT, 2}, 3}, sizeof(chain_row_t)));
    chain_config.count = 2; ui.song_row = 1; ui.song_trk = 0;
    turn(N_K4, 30);
    project_save(0);
    chain_config.count = 1;
    chain_config.row[0] = (chain_row_t){{0, CAN_SLNT, CAN_SLNT, 0}, 1};
    fm1_in.buttons |= (1u << panel.btn[B_OCTUP]) | (1u << panel.btn[B_OCTDN]);
    host_pressed |= fm1_in.buttons; frame();
    fm1_in.buttons = 0; frame();
    bad += check("SON OCT chord does not start playback or leave the page", !transport_req && !ui.home);
    press(B_OCTUP);
    bad += check("SON OCT+ on release starts, pending start blocks SAV", chain.armed && transport_req == 1);
    project_save(3);
    bad += check("SON pending start cannot write a project", msg_is("STOP TO SAV") && !project_used(3));
    press(B_PLAY); events_block(32);
    bad += check("SON PLAY cancels a pending start", !chain.running && !chain.armed && !song.playing);
    uint32_t old_count = chain_config.count;
    ui.song_row = 0;
    turn(N_K4, 30);
    bad += check("SON K4 on a section: its repeats (at most 16), never the count", chain_config.count == old_count &&
                 chain_config.row[0].repeat == 16);
    for (k = chain_config.count; k < CAN_ROWS; k++) { turn(N_K1, 1); turn(N_K3, 1); }
    bad += check("SON append row stays bounded at 16", chain_config.count == CAN_ROWS && chain_valid(&chain_config));
    go_title("TOOLS"); turn(N_K4, 1); press(B_OCTUP);
    bad += check("CLAR SON requires explicit confirmation", ui.confirm == C_CLAR_SON && chain_config.count == CAN_ROWS);
    press(B_OCTDN);
    bad += check("cancel preserves the full song", chain_config.count == CAN_ROWS);
    turn(N_K4, 1); press(B_OCTUP); press(B_OCTUP);
    bad += check("confirmed CLAR SON keeps musical steps", !chain_config.count && !ui.song_row);
    {   /* 1.8 (#266): MNU > SYSTM > CLAR ALL: the dialog, then a new project (every track's steps and automation, the
         * song order, BPM); OCT- keeps it all */
        int ok = 1;
        char qa[24], qb[24];
        chain_config.count = 1;                         /* (a section of slot A) */
        trk[1].step[0].time = ST_NOT; trk[1].step[0].n = 1;
        song.g[_BPM] = (int16_t)(P[_BPM].def + 7);
        ui.menu = 1; ui.menu_sel = M_CLRALL; press(B_OCTUP);
        confirm_text(qa, qb);
        ok &= ui.confirm == C_CLAR_ALL && !ui.menu && str_eq(qa, "CLAR ALL?") && str_eq(qb, "SAVD PROJCTS STAY");
        press(B_OCTDN);
        ok &= !ui.confirm && chain_config.count && step_on(&trk[1].step[0]);
        ui.menu = 1; ui.menu_sel = M_CLRALL; press(B_OCTUP); press(B_OCTUP);
        ok &= !ui.confirm && !chain_config.count && song.g[_BPM] == P[_BPM].def && msg_is("ALL CLARD") &&
              proj_cur == PROJ_NO_SLOT && !proj_name[0];
        for (k = 0; k < NTRK; k++) {
            uint32_t i;
            ok &= !motion_count(&trk[k]) && trk[k].eng_req == trk_def_engine(k);
            for (i = 0; i < NSTP; i++)
                ok &= !step_on(&trk[k].step[i]);
        }
        bad += check("#266 MNU > SYSTM > CLAR ALL asks, OCT- keeps, OCT+ a new project (no steps, automation, song)", ok);
    }
    {   /* 1.8: SQ > STP, DT clears the step: SAV held puts it back */
        int ok = 1;
        ui_power_on();
        go_title("STP");
        ui.cursor = 2;
        TSL->step[2].time = ST_NOT; TSL->step[2].n = 1;
        press(B_DT);
        ok &= !step_on(&TSL->step[2]) && msg_is("STP CLARD") && str_eq(ui.msg2, "[SAV] OLD TO UNDO");
        hold(B_SAV);
        ok &= step_on(&TSL->step[2]);
        bad += check("1.8 SQ > STP: DT clears the step, SAV held puts it back", ok);
    }
    return bad;
}

/* SON's timeline (ui_graph.c song_layout / song_follow / graph_song): widths by bars, the least width, + ADD's slot,
 * the view following the cursor and the playing row, the styles of a slot not saved and of + ADD */
static int sg_seen(const song_lay_t *L, uint32_t r)  /* row r's block (r == n: + ADD's) wholly in the view */
{
    int32_t a = L->x[r], b = r < L->n ? L->x[r + 1u] - S_AP : L->x[r] + S_ADDW;
    return a >= sgv.off && b <= sgv.off + S_W;
}
static uint16_t sg_px(int32_t x, int32_t y) { return swap16(host_screen[(uint32_t)(Y_RAP + y) * 240u + (uint32_t)x]); }
static int test_song_timeline(void)
{
    song_lay_t L;
    uint32_t k, r;
    int bad = 0, ok;
    int32_t w0, w1, w2, x;
    ui_power_on();
    trk[0].p[P_SDV] = 2;                            /* 1/16 */
    trk[0].p[P_SLN] = 16; project_save(0);          /* A: 1 bar */
    trk[0].p[P_SLN] = 32; project_save(1);          /* B: 2 bars */
    trk[0].p[P_SLN] = 1; trk[0].p[P_SDV] = 3; project_save(2);   /* C: one 1/32, 1/32 bar */
    fm1_ms += 1000u;                                 /* (the slots read again) */
    chain_config.count = 3;
    chain_config.row[0] = chain_row_of(0, 1); chain_config.row[1] = chain_row_of(1, 2); chain_config.row[2] = chain_row_of(0, 1);
    ui.song_row = 0;
    go_page(R_SON); frame();
    song_layout(&L);
    w0 = L.x[1] - L.x[0]; w1 = L.x[2] - L.x[1]; w2 = L.x[3] - L.x[2];
    bad += check("SON timeline: 1 + 4 + 1 bars fitted, the widths by bars, + ADD's slot at the end",
                 L.fit && L.add && L.u0[3] == 6u * S_BARU && L.x[3] == S_W - S_ADDW && L.x[4] == S_W &&
                 6 * w1 >= 4 * (S_W - S_ADDW) - 6 && 6 * w1 <= 4 * (S_W - S_ADDW) + 6 && w0 - w2 <= 1 && w2 - w0 <= 1);
    chain_config.row[1] = chain_row_of(2, 1);       /* the 1/32 bar between two of 1 bar x 16 */
    chain_config.row[0].repeat = chain_config.row[2].repeat = 16;
    song_layout(&L);
    w0 = L.x[1] - L.x[0]; w1 = L.x[2] - L.x[1];
    bad += check("SON timeline: a block far shorter than the rest keeps the least width (its letter)",
                 L.fit && w1 >= S_MNW && w1 <= S_MNW + 1 && L.x[3] == S_W - S_ADDW && w0 > 80);
    chain_config.count = CAN_ROWS;                 /* 16 rows of 2 bars x 16: 512 bars, scrolled */
    for (k = 0; k < CAN_ROWS; k++) chain_config.row[k] = chain_row_of(1, 16);
    song_layout(&L);
    bad += check("SON timeline: a long song scrolls (6 px a bar), no + ADD at 16 rows",
                 !L.fit && !L.add && L.x[1] - L.x[0] == 32 * S_BAR && L.x[L.n + 1u] == L.x[L.n]);
    ui_prefs |= PR_ANM_O;
    ok = 1;
    for (r = 0; r < CAN_ROWS; r += 3u) {
        ui.song_row = (uint8_t)r; frame();
        ok &= sg_seen(&L, r);
    }
    ui.song_row = 0; frame();
    ok &= sgv.off == 0;
    bad += check("SON timeline: ANM O, the cursor's block in view at once, every row", ok);
    ui_prefs &= ~PR_ANM_O;
    turn(N_K1, 15);                                 /* (KNOB 1: the last row) */
    ok = ui.song_row == 15u && !sg_seen(&L, 15) && sgv.off > 0;   /* on its way */
    frames(800);
    bad += check("SON timeline: ANM ON, the view glides to the cursor's block, then holds it",
                 ok && sg_seen(&L, 15) && sgv.off == L.x[L.n + 1u] - S_W);
    chain_config.count = 12;                         /* + ADD's slot followed too */
    song_layout(&L);
    ui.song_row = 12; frames(800);
    bad += check("SON timeline: the cursor on + ADD (after 12 rows): its slot in view", L.add && sg_seen(&L, 12));
    /* playing: the playing row followed, the cursor after it moves */
    for (k = 0; k < 12u; k++) chain_config.row[k] = chain_row_of(0, 16);  /* 16 bars each (A saved): scrolled */
    song_layout(&L);
    ui.song_row = 0; frames(800);
    chain_prepare(); events_block(32);
    for (k = 0; k < 4000u && chain.running && chain.row < 9u; k++) events_block(div_samples(2));
    frames(800);
    bad += check("SON timeline: playing row 10 far from the cursor (row 1): the playing block in view",
                 chain.running && chain.row == 9u && ui.song_row == 0u && sg_seen(&L, 9) && !sg_seen(&L, 0) &&
                 song_playx(&L) >= L.x[9] && song_playx(&L) < L.x[10]);
    turn(N_K1, 1); frames(800);
    bad += check("SON timeline: the cursor moved while playing: its block in view", ui.song_row == 1u && sg_seen(&L, 1));
    seq_stop(); chain_stop(); frames(100);
    /* styles: a slot not saved outlined (DM), the selected one filled (TM), the others RAS; + ADD dashed */
    chain_config.count = 3;
    chain_config.row[0] = chain_row_of(0, 1); chain_config.row[1] = chain_row_of(3, 1); chain_config.row[2] = chain_row_of(0, 1);
    ui.song_row = 0; fm1_ms += 1000u; go_page(R_SON); frames(100);
    song_layout(&L);
    x = S_X0 + L.x[1] + 4;
    ok = sg_px(S_X0 + L.x[0] + 4, S_Y + S_L - 2) == T_TM && sg_px(S_X0 + L.x[2] + 4, S_Y + S_L - 2) == T_RAS;
    ok &= sg_px(x, S_Y) == T_DM && sg_px(x, S_Y + S_L - 3) == T_SUR && sg_px(S_X0 + L.x[1], S_Y + 3) == T_DM;
    bad += check("SON timeline: selected TM, others RAS, a slot not saved only outlined (DM)", ok);
    x = S_X0 + L.x[3];
    bad += check("SON timeline: + ADD's slot dashed (DM), TM when selected",
                 sg_px(x, S_Y) == T_DM && sg_px(x + 1, S_Y) == T_DM && sg_px(x + 2, S_Y) == T_SUR &&
                 sg_px(x + 4, S_Y) == T_DM && sg_px(x + 4, S_Y + 3) == T_SUR);
    ui.song_row = 3; frames(100);
    bad += check("SON timeline: + ADD selected", sg_px(x, S_Y) == T_TM && sg_px(x + 2, S_Y) == T_SUR);
    chain_defaults(&chain_config);
    ui.song_row = 0;
    return bad;
}

/* Product controls are exercised through the actual button/encoder handlers
 * and canvas, including all pages, both fonts and every shipped palette. */
/* Discussions #92 / #94: the PRSTS knob on every page. STP and the DRUM grid: the step cursor (a step held: its
 * NUD, 1.2: tests/fun10_test.c), the sound and the steps untouched; AUTOMATON, USR, PROJCT, PRASS, SON: the
 * selection, as KNOB 1; TOOLS: nothing; OM, PRSTS and every other page: the next sound, the steps untouched, SAV
 * held undoes it */
static int test_presets_knob(void)
{
    int bad = 0, cur_ok = 1, sel_ok = 1, snd_ok = 1, undo_ok = 1, tools_ok = 1, grid_ok;
    uint32_t i, n_snd = 0, n_cur = 0;
    for (i = 0; i < NPAS; i++) {
        track_t before;
        uint32_t g = PAS[i].graph, uslot, ppick;
        int16_t slot;
        ui_power_on();
        song.sel = 0;
        my_steps(TSL);
        ui.home = 0; ui.page = (uint8_t)i; page_entered();
        if (!page_visible(i))
            continue;
        frame();
        before = *TSL;
        uslot = ui.uslot; ppick = pat_pick(); slot = song.g[_SLOT];
        turn(N_PRST, 1);
        {
            int same_snd = TSL->preset == before.preset && TSL->eng_req == before.eng_req &&
                           !memcmp(TSL->p, before.p, sizeof before.p);
            int same_steps = !memcmp(TSL->step, before.step, sizeof before.step);
            if (g == R_ROLL) {
                cur_ok &= ui.cursor == 1u && same_snd && same_steps && ui.page == i;
                n_cur++;
            } else if (g == R_USR) {
                sel_ok &= ui.uslot == uslot + 1u && same_snd && same_steps;
            } else if (g == R_SLOTS) {
                sel_ok &= song.g[_SLOT] == slot + 1 && same_snd && same_steps;
            } else if (g == R_PATS) {
                sel_ok &= pat_pick() == ppick + 1u && same_snd && same_steps;
            } else if (g == R_SON) {
                sel_ok &= same_snd && same_steps && ui.page == i;
            } else if (g == R_VNTS) {               /* (AUTOMATON: its row, PLAY's to the first record's) */
                sel_ok &= same_snd && same_steps && ui.page == i && ui.ev_row == 1u;
            } else if (g == R_TOOLS) {
                tools_ok &= same_snd && same_steps && !ui.confirm;
            } else {
                snd_ok &= !same_snd && same_steps && ui.page == i && !ui.home;
                hold(B_SAV);
                undo_ok &= TSL->preset == before.preset && TSL->eng_req == before.eng_req &&
                           !memcmp(TSL->p, before.p, sizeof before.p) && !memcmp(TSL->step, before.step, sizeof before.step);
                n_snd++;
            }
        }
    }
    bad += check("#92 PRSTS on STP (and 1.5.1's DTAL): the step cursor; the sound and the steps stay", cur_ok && n_cur == 2u);
    bad += check("#94 PRSTS on USR, PROJCT, PRASS, SON, AUTOMATON: the selection (KNOB 1's); nothing loaded", sel_ok);
    bad += check("#94 PRSTS on TOOLS does nothing", tools_ok);
    bad += check("#94 PRSTS elsewhere (DT, NV, LO, X, SCL, ARP, MXR, LOBAL, ...): the next sound, the steps stay",
                 snd_ok && n_snd >= 15u);
    bad += check("#94   SAV held undoes each of those loads", undo_ok);
    ui_power_on();
    set_engine_of(TSL, N_DRUM);
    TSL->engine = TSL->eng_req;
    TSL->p[P_SLN] = 32;
    go_page(R_ROLL);
    frame();
    turn(N_PRST, 17);
    grid_ok = grid_on() && ui.cursor == 17u && ui.bank == 1u && TSL->eng_req == N_DRUM;
    turn(N_PRST, -18);
    grid_ok &= ui.cursor == 31u;
    bad += check("#92 the DRUM grid: PRSTS moves the cursor (and the page), as KNOB 1; wraps", grid_ok);
    ui_power_on();
    hold(B_OM);
    i = ui.menu_sel;
    turn(N_PRST, 1);
    bad += check("#94 the menu: PRSTS still moves the selection", ui.menu == 1 && ui.menu_sel == i + 1u);
    return bad;
}

/* 1.2 (Discussion #153): the pages by button. OM: OM > MXR > CLOCK; SQ: STP <-> AUTOMATON, held SQ TOOLS
 * everywhere; LO: SON (LOBAL became CLOCK, SYSTM the MNU's); SAV: USR -> PRSTS -> PRASS -> PROJCT -> TOOLS (1.5). AUTOMATON's list edits a step's
 * CANC / RATC (the step's own fields, nothing else), one undo each; a remembered page that left its family */
static int steps_but(const track_t *t, const step_t *ref, uint32_t at, const step_t *want)   /* the steps = ref, at: want */
{
    uint32_t i;
    for (i = 0; i < NSTP; i++)
        if (memcmp(&t->step[i], i == at ? want : &ref[i], sizeof ref[i]))
            return 0;
    return 1;
}
static uint32_t auto_cur(void) { uint16_t rw[V_ROWS]; return ev_cur(rw, 0); }
static int test_page_cycles(void)
{
    static const char *const SAV_CYC[6] = {"USR", "PRSTS", "PRASS", "PROJCT", "TOOLS", "USR"};   /* (1.5, #173) */
    int bad = 0, ok = 1;
    uint32_t i, n0;
    step_t ref[NSTP], want;
    int16_t p0[P_COUNT];
    uint16_t rw[V_ROWS];
    /* the cycles: each button's taps, in order */
    ui_power_on();
    for (i = 0; i < 6u; i++) {
        press(B_SAV); frames(320);
        ok &= !ui.home && cur_page()->fam == AM_SAV && str_eq(cur_page()->title, SAV_CYC[i]);
    }
    bad += check("1.5 (#173): SAV cycles USR > PRSTS > PRASS > PROJCT > TOOLS > USR", ok);
    ok = 1;
    for (i = 0; i < NPAS; i++) {                       /* every page in a family its button reaches, and its LD */
        uint32_t f = PAS[i].fam;
        ok &= f != AM_SQ || PAS[i].graph == R_ROLL || PAS[i].graph == R_VNTS || PAS[i].graph == R_MARBLS;
        ok &= f != AM_LO || PAS[i].graph == R_SON;   /* (1.2: LO's only page) */
        ok &= f != AM_TRK || PAS[i].graph == R_TRK || str_eq(PAS[i].title, "CLOCK");   /* OM's: MXR CLOCK */
        ok &= PAS[i].graph != R_TRK || f == AM_TRK;
        ui_power_on(); ui.home = 0; ui.page = (uint8_t)i; page_entered();
        ok &= AM_BTN[cur_fam()] == (f == AM_TRK ? B_OM : f == AM_LO ? B_LO : f == AM_SQ ? B_SQ :
                                    f == AM_SAV ? B_SAV : AM_BTN[f]);
    }
    for (i = 0; i < NPAS; i++)
        ok &= !str_eq(PAS[i].title, "PATTRN") && !str_eq(PAS[i].title, "CANC") && !str_eq(PAS[i].title, "AUTO LST");
    bad += check("SQ has STP, DTAL, AUTOMATON and MARBLS; SON is LO's only page, PRASS SAV's, MXR and CLOCK OM's "
                 "(their LD OM)", ok);
    {   /* 1.2: LOBAL and SYSTM are gone; their knobs: BPM SW CLK on OM > CLOCK, TUN and ROUT on no page (the MNU's),
         * MD SYNC CPU on none (NO shows the USB state and the CPU) */
        uint32_t k, clock = 0;
        ok = 1;
        for (i = 0; i < NPAS; i++) {
            ok &= !str_eq(PAS[i].title, "LOBAL") && !str_eq(PAS[i].title, "SYSTM");
            for (k = 0; k < 4u && PAS[i].scope == SC_LOBAL; k++)
                ok &= PAS[i].id[k] != _TUN && PAS[i].id[k] != _ROUT && PAS[i].id[k] != _MD &&
                      PAS[i].id[k] != _SYNC && PAS[i].id[k] != _NO;
            if (str_eq(PAS[i].title, "CLOCK"))
                clock = i + 1u;
        }
        ok &= clock && PAS[clock - 1u].fam == AM_TRK && PAS[clock - 1u].scope == SC_LOBAL &&
              PAS[clock - 1u].id[0] == _BPM && PAS[clock - 1u].id[1] == _SWN && PAS[clock - 1u].id[2] == _CLOCK &&
              PAS[clock - 1u].id[3] == 0xu;
        bad += check("1.2: no LOBAL, no SYSTM page; OM > CLOCK has BPM SW CLK (three knobs), TUN and ROUT on no page", ok);
    }
    /* remembered pages: one that left its family, or out of range, gives the family's first (1.2: LO's whatever it was,
     * LOBAL and SYSTM too, now SON; OM's never remembered: from OM the MXR) */
    ui_power_on();
    for (i = 0; i < NPAS; i++)
        if (PAS[i].graph == R_TRK) ui.fam_last[AM_LO] = (uint8_t)i;
        else if (PAS[i].graph == R_PATS) ui.fam_last[AM_SQ] = (uint8_t)i;
    ui.fam_last[AM_SAV] = 200u;
    ui.fam_last[AM_NV] = 250u;
    open_family(AM_LO); ok = str_eq(cur_page()->title, "SON");
    open_family(AM_SQ); ok &= cur_page()->graph == R_ROLL;
    open_family(AM_NV); ok &= str_eq(cur_page()->title, "NV");
    open_family(AM_SAV); ok &= str_eq(cur_page()->title, "USR");
    open_family(AM_LO); open_family(AM_LO);          /* SON again (its only page) */
    ok &= str_eq(cur_page()->title, "SON");
    go_home(); open_family(AM_LO); ok &= str_eq(cur_page()->title, "SON");
    for (i = 0; i < 256u; i++) {                         /* any remembered index (the old LOBAL 25, SYSTM 27, ..) */
        go_home(); ui.fam_last[AM_LO] = (uint8_t)i; open_family(AM_LO);
        ok &= str_eq(cur_page()->title, "SON") && ui.fam_last[AM_LO] == ui.page;
        go_home(); ui.fam_last[AM_TRK] = (uint8_t)i; press(B_OM);
        ok &= cur_page()->graph == R_TRK && !ui.home;
    }
    bad += check("1.2: a remembered page no longer in its family (or none) lands on the family's first; LO always SON, "
                 "OM always the MXR first", ok);

    /* AUTOMATON: + ADD CANC / RATC, the knobs, DT: the step's fields only */
    ui_power_on();
    my_steps(TSL);
    memcpy(ref, TSL->step, sizeof ref);
    memcpy(p0, TSL->p, sizeof p0);
    go_auto_top(); frame();
    n0 = ev_list(rw);
    ok = n0 == 3u && rw[0] == VC(VK_TOP, 0) && rw[1] == VC(VK_QNT, 0) && rw[2] == VC(VK_ADD, 0);
    go_auto_add(V_CANC, 3); frame();
    press(B_OCTUP);
    want = ref[3]; step_set_chance(&want, 50);
    ok &= steps_but(TSL, ref, 3, &want) && auto_cur() == VC(VK_CANC, 3) && msg_is("CANC ADDD") && !motion_count(TSL);
    bad += check("AUTOMATON + ADD CANC: step 4's CANC 50 %, nothing else; its row selected", ok);
    turn(N_K4, 10);
    want = ref[3]; step_set_chance(&want, 60);
    ok = steps_but(TSL, ref, 3, &want);
    turn(N_K2, 1);                                     /* to step 5 (at its default): step 4 back to 100 % */
    want = ref[4]; step_set_chance(&want, 60);
    ok &= steps_but(TSL, ref, 4, &want) && auto_cur() == VC(VK_CANC, 4);
    bad += check("  KNOB 4 the CANC, KNOB 2 moves it to the next step (the old one back to 100 %)", ok);
    hold(B_SAV);
    want = ref[3]; step_set_chance(&want, 60);
    ok = steps_but(TSL, ref, 3, &want) && !memcmp(TSL->p, p0, sizeof p0);
    hold(B_SAV);
    want = ref[4]; step_set_chance(&want, 60);
    ok &= steps_but(TSL, ref, 4, &want) && !memcmp(TSL->p, p0, sizeof p0);
    bad += check("  SAV held: the move undone (the sound and LN untouched); held again: redone", ok);
    turn(N_K4, 1000);                                  /* back at 100 %: the row stays while edited */
    ok = steps_but(TSL, ref, 0xu, 0) && auto_cur() == VC(VK_CANC, 4);
    turn(N_K1, -1);                                    /* (another row: it leaves the list) */
    ok &= auto_cur() == VC(VK_QNT, 0) && ev_list(rw) == 3u;
    bad += check("  at 100 % it stays listed while edited; another row picked: gone (nothing stored)", ok);
    memcpy(ref, TSL->step, sizeof ref);
    go_auto_add(V_RATC, 6); frame();
    press(B_OCTUP);
    turn(N_K4, 1); turn(N_K4, 1); turn(N_K4, 1);     /* x2 -> x4 (the end holds) */
    want = ref[6]; step_set_ratchet(&want, 4);
    ok = steps_but(TSL, ref, 6, &want) && auto_cur() == VC(VK_RATC, 6) && step_chance(&TSL->step[6]) == 100u;
    hold(B_SAV);                                       /* the turn (one undo): x2 again */
    want = ref[6]; step_set_ratchet(&want, 2);
    ok &= steps_but(TSL, ref, 6, &want);
    hold(B_SAV);
    press(B_DT);                                      /* DT: back to x1 */
    ok &= steps_but(TSL, ref, 0xu, 0) && msg_is("DLTD");
    hold(B_SAV);
    want = ref[6]; step_set_ratchet(&want, 4);
    ok &= steps_but(TSL, ref, 6, &want);
    bad += check("AUTOMATON RATC: + ADD x2, KNOB 4 to x4, DT x1; each one undo (SAV held), the step's flags only", ok);
    {   /* the order: PLAY, QUANTZ, then by step (CANC, RATC, NUD, the records), + ADD; a lock on the same step
         * after them */
        go_auto_add(V_CANC, 6); frame(); press(B_OCTUP);
        go_auto_add(V_NUD, 6); frame(); press(B_OCTUP);
        motion_set_lock(TSL, 6, P_ATK, 3);
        motion_set_lock(TSL, 2, P_ATK, 5);
        n0 = ev_list(rw);
        ok = n0 == 8u && rw[0] == VC(VK_TOP, 0) && rw[1] == VC(VK_QNT, 0) && rw[2] >> 8 == VK_RC &&
             rw[3] == VC(VK_CANC, 6) && rw[4] == VC(VK_RATC, 6) && rw[5] == VC(VK_NUD, 6) &&
             rw[6] >> 8 == VK_RC && rw[7] == VC(VK_ADD, 0);
        go_auto_add(V_CANC, 6); frame(); press(B_OCTUP);
        ok &= msg_is("ALRADY LSTD") && auto_cur() == VC(VK_CANC, 6);
        bad += check("  the rows: PLAY, QUANTZ, by step (CANC, RATC, NUD, then its locks / events), + ADD; one there: "
                     "ALRADY LSTD", ok);
        auto_pick(VC(VK_NUD, 6));
        press(B_DT);                                  /* (the NUD out again: the rest as before) */
        ok = step_nudge(&TSL->step[6]) == 0;
        bad += check("  DT on the NUD row: back to 0", ok);
    }
    memcpy(ref, TSL->step, sizeof ref);
    chain.running = 1;
    auto_pick(VC(VK_CANC, 6));
    turn(N_K4, 5); press(B_DT);
    ok = steps_but(TSL, ref, 0xu, 0) && msg_is("STOP TO DT");
    chain.running = 0;
    bad += check("  while a song plays: STOP TO DT, nothing changes", ok);
    return bad;
}

static int led_of(const uint8_t *l, uint32_t id);
static int test_product_ux(void)
{
    int bad = 0, ok = 1;
    uint32_t i, p, b;
    for (i = 0; i < NPAS; i++) {
        ui_power_on(); set_engine_of(TSL, 1);         /* (DTAL; without LUCCA_M4 M6: no OP pages) */
        ui.home = 0; ui.page = (uint8_t)i; page_entered();
        if (!page_visible(i))
            continue;
        press(B_RC);
        if (PAS[i].graph == R_SON)
            ok &= song.rec == 0 && !transport_req && msg_is("[SQ] TO RCORD");
        else if (PAS[i].graph == R_ROLL)            /* #133: STP's roll arms step recording, stopped */
            ok &= song.rec == 1 && !transport_req && ui.page == i && !ui.home;
        else ok &= song.rec == 1 && transport_req == 1 && ui.page == i && !ui.home;
    }
    bad += check("RC stays on every page, SON stopped asks for pattern recording (STP: step recording, stopped)", ok);
    ui_power_on(); hold(B_OM); press(B_RC);
    bad += check("RC in the MNU does nothing (the menu stays, no arm, no transport start)",
                 ui.menu == 1 && song.rec == 0 && !transport_req);
    ui.menu_sel = M_ABOUT; press(B_OCTUP); press(B_RC);
    bad += check("RC in ABOUT does nothing (the document and its scroll stay)",
                 ui.menu == 2 && !ui.menu_scroll && song.rec == 0 && !transport_req);
    ui_power_on(); press(B_OM);
    bad += check("1.2: OM tapped on OM opens the four-channel MXR", cur_page()->graph == R_TRK && !ui.home &&
                 cur_fam() == AM_TRK && AM_BTN[cur_fam()] == B_OM);
    int16_t len = TSL->p[P_SLN], spread = TSL->p[P_SPRD];
    turn(N_K3, 1);
    bad += check("MXR K3 edits stereo spread, never sequence length", TSL->p[P_SLN] == len && TSL->p[P_SPRD] == spread + 1);
    press(B_OM);
    ok = !ui.home && !ui.menu && str_eq(cur_page()->title, "CLOCK") && cur_fam() == AM_TRK && AM_BTN[cur_fam()] == B_OM;
    {   /* (CLOCK: OM's LD lit, as on MXR; LO's not) */
        uint8_t pos0[sizeof led_pos];
        ui_leds();                                      /* (its positions made once, then ours) */
        memcpy(pos0, led_pos, sizeof pos0);
        memset(led_pos, 0x, sizeof led_pos);
        led_pos[panel.btn[B_OM]] = 0u << 3 | 1u;
        led_pos[panel.btn[B_LO]] = 0u << 3 | 2u;
        frame(); ui_leds();
        ok &= led_of(fm1_led, panel.btn[B_OM]) && !led_of(fm1_led, panel.btn[B_LO]);
        memcpy(led_pos, pos0, sizeof pos0);
    }
    {   /* CLOCK's knobs: BPM SW CLK as LO > LOBAL's were; KNOB 4 nothing */
        int16_t bpm = song.g[_BPM], swg = song.g[_SWN], clk = song.g[_CLOCK], tune = song.g[_TUN];
        turn(N_K1, 1); turn(N_K2, 1); turn(N_K3, 1); turn(N_K4, 5);
        ok &= song.g[_BPM] == bpm + 1 && song.g[_SWN] == swg + 1 && song.g[_CLOCK] != clk && song.g[_TUN] == tune;
        song.g[_CLOCK] = clk;
    }
    press(B_OM);
    ok &= ui.home && !ui.menu;
    press(B_OM);
    ok &= cur_page()->graph == R_TRK;
    go_title("NV"); press(B_OM);
    ok &= ui.home;
    go_title("CLOCK"); press(B_OM);
    ok &= ui.home;
    bad += check("1.2: OM cycles OM > MXR > CLOCK > OM (CLOCK: BPM SW CLK, OM's LD); from any other page OM", ok);
    hold(B_OM);
    bad += check("1.2: OM held still opens the menu", ui.menu == 1);
    ui_power_on();
    frames(320);                                       /* (taps further apart than a double tap: #83) */
    press(B_LO); frames(320); ok = cur_page()->fam == AM_LO && str_eq(cur_page()->title, "SON");
    press(B_LO); frames(320); ok &= str_eq(cur_page()->title, "SON") && cur_page()->fam == AM_LO && !ui.home;
    go_title("CLOCK"); press(B_LO); frames(320); ok &= str_eq(cur_page()->title, "SON");
    bad += check("1.2: LO opens SON directly, again SON (no LOBAL, no SYSTM, no MXR)", ok);
    go_home(); btn_down(B_SQ); frames(500);
    ok = ui.layer == LAYR_SQ && ui.home;
    btn_up(B_SQ); frame();
    bad += check("1.2: SQ held on OM is SQ TOOLS (no SON, no tap on release)", ok && ui.home && !ui.layer);
    go_page(R_SON);
    song.rec = 1; chain.armed = 1; press(B_RC);
    bad += check("RC cannot write borrowed patterns while SON is armed", song.rec == 1 && msg_is("STOP TO RCORD"));
    ui_power_on(); open_family(AM_DT);
    ok = 1;
    for (i = 0; i < 8u; i++) { open_family(AM_DT); ok &= page_visible(ui.page) && !(cur_page()->id[0] >= P_M1_ATK && cur_page()->id[0] <= P_M4_LVL); }
    bad += check("operator envelope pages are hidden on non-DTAL instruments", ok);
#if LUCCA_M4
    set_engine_of(TSL, 1); open_family(AM_DT); ok = 0;
    for (i = 0; i < 12u; i++) { if (cur_page()->id[0] == P_M1_ATK) ok = 1; open_family(AM_DT); }
    bad += check("DTAL exposes four envelopes and independent operator levels", ok);
    go_title("OP1 NV"); turn(N_K1, 4);
    bad += check("operator envelope K1 edits only OP1 attack", TSL->p[P_M1_ATK] == 4 && !TSL->p[P_M2_ATK]);
    track_select(2); frame();
    bad += check("changing to a non-M track leaves the stale operator page", page_visible(ui.page) && cur_page()->id[0] == P_0);
#else
    set_engine_of(TSL, N_DTAL); open_family(AM_DT); ok = TSL->eng_req == N_M6;
    for (i = 0; i < 12u; i++) { ok &= !(cur_page()->id[0] >= P_M1_ATK && cur_page()->id[0] <= P_M4_LVL); open_family(AM_DT); }
    for (i = 0; i < NPAS; i++)
        if (PAS[i].fam == AM_DT && PAS[i].id[0] >= P_M1_ATK && PAS[i].id[0] <= P_M4_LVL)
            ok &= !page_visible(i);
    bad += check("DTAL retired: engine 1 asked for loads M6; the OP NV / OP LVL pages never show", ok);
#endif
    ui_power_on(); go_auto_add(V_CANC, 0); press(B_OCTUP); turn(N_K4, 15);
    bad += check("CANC is per step and starts at backward-compatible 100 percent", step_chance(&TSL->step[0]) == 65 && step_chance(&TSL->step[1]) == 100);
    turn(N_K4, -1000); ok = step_chance(&TSL->step[0]) == 0;
    turn(N_K4, 1000); ok &= step_chance(&TSL->step[0]) == 100;
    bad += check("CANC controls clamp to 0..100 without changing adjacent steps", ok);
    ui_power_on(); song.rec = 1; seq_start(); go_home();
    int16_t baseline = TSL->p[P_0]; turn(N_K1, 1);
    bad += check("RC plus a sound knob records motion through the U", motion_count(TSL) == 1 && motion_enabled(TSL));
    press(B_PLAY); events_block(32);
    bad += check("stopping returns the original sound after a recorded knob gesture", TSL->p[P_0] == baseline);
    go_auto_top(); turn(N_K4, -1);
    bad += check("#93 the page is AUTOMATON (R_VNTS inside)", str_eq(cur_page()->title, "AUTOMATON"));
    bad += check("MOTON playback O preserves its stored events", !motion_enabled(TSL) && motion_count(TSL) == 1);
    press(B_OCTUP);
    bad += check("MOTON clear always asks confirmation", ui.confirm == C_CLAR_MOTON && motion_count(TSL) == 1);
    {
        char qa[24], qb[24];
        confirm_text(qa, qb);
        bad += check("#93   the dialog asks CLAR T1 AUTOMATON?", str_eq(qa, "CLAR T1 AUTOMATON?"));
    }
    press(B_OCTDN); press(B_OCTUP); press(B_OCTUP);
    bad += check("confirmed MOTON clear removes events and SAV hold restores them", motion_count(TSL) == 0 &&
                 msg_is("AUTOMATON CLARD"));
    hold(B_SAV);
    bad += check("motion-clear UNDO restores the recorded events", motion_count(TSL) == 1);
    motion_full = 1; frame();
    bad += check("#93 the events used up: AUTOMATON ULL", msg_is("AUTOMATON ULL") && !motion_full);
    {   /* #63: a card shows MOTON's icon while the track's motion changes its parameter */
        uint32_t id = NNS[TSL->eng_req]->knob[0];
        ui_power_on(); go_home(); frame();
        ok = !card_motion(0) && !card_motion(1);
        song.rec = 1; seq_start(); go_home(); turn(N_K1, 1); frame();
        ok &= card_motion(0) && !card_motion(1) && !card_motion(2) && !card_motion(3);
        bad += check("MOTON: a recorded knob marks its OM card (and no other)", ok && motion_count(TSL) == 1);
        song.rec = 0; press(B_PLAY); events_block(32); frame();
        ok = card_motion(0);
        go_auto_top(); turn(N_K4, -1); go_home(); frame();
        ok &= !card_motion(0) && motion_count(TSL) == 1;
        bad += check("MOTON: PLAY O takes the icon off the card, the events stay", ok);
        go_auto_top(); turn(N_K4, 1); go_home(); frame();
        ok = card_motion(0);
        track_select(PROJ_TRACK_DRUMS); frame();
        ok &= !card_motion(0);                           /* (another track: its own motion, none) */
        track_select(0); frame();
        ok &= card_motion(0);
        bad += check("MOTON: PLAY ON again shows it; only on the track that has the motion", ok);
        go_page(R_TRK); frame();
        ok = !card_motion(0) && !card_motion(1) && !card_motion(2);
        motion_set_event(TSL, 3, P_PAN, 20); frame();
        ok &= card_motion(1) && !card_motion(0) && !card_motion(2) && !card_motion(3);
        bad += check("MOTON: a mix parameter's event marks its MXR card (PAN)", ok);
        go_auto_top(); press(B_OCTUP); press(B_OCTUP);
        ok = motion_count(TSL) == 0;
        go_home(); frame();
        ok &= !card_motion(0) && !card_motion(1);
        go_page(R_TRK); frame();
        ok &= !card_motion(1);
        bad += check("MOTON: CLAR takes the icon off every card", ok && id < P_COUNT);
    }
    ui_power_on(); ui_leds();
    memset(led_pos, 0x, sizeof led_pos);
    led_pos[panel.btn[B_PLAY]] = 1; led_pos[panel.btn[B_RC]] = 2;
    song.playing = song.rec = 1; ok = 1;
    for (i = 0; i < 120u; i++) { fm1_ms += 17; ui_leds(); ok &= (fm1_led[0] & 6u) == 4u && (fm1_led[8] & 2u); }
    bad += check("PLAY's green and RC LDs stay lit across time and audio block phase", ok);
    {   /* the power-on sweep (bsp/boards/fm1/fm1_input.h fm1_led_anim_on) has the LDs: the U writes none of them while it runs,
         * all of its own picture on the next frame after */
        uint8_t l0[M1_NCOL], d0[M1_NCOL];
        memset(fm1_led, 0x5A, sizeof fm1_led);
        memset(fm1_led_dim, 0xA5, sizeof fm1_led_dim);
        memcpy(l0, fm1_led, sizeof l0);
        memcpy(d0, fm1_led_dim, sizeof d0);
        host_anim = 1;
        ui_leds();
        ok = !memcmp(l0, fm1_led, sizeof l0) && !memcmp(d0, fm1_led_dim, sizeof d0);
        host_anim = 0;
        ui_leds();
        ok &= (fm1_led[0] & 6u) == 4u && (fm1_led[8] & 2u) && fm1_led[1] != 0x5A;
        bad += check("the power-on LD sweep: the U leaves the LDs alone while it runs, takes them after", ok);
    }
    led_pos_init();
    ok = 1;
    for (p = 0; p < NPALTTS; p++) for (b = 0; b < 1u; b++) {
        uint16_t graph[240 * _RAP], columns[240 * (Y_SP_ND - Y_LABL)];
        ui_power_on(); palette_set(p); settings.zoom = 1;
        open_family(AM_NV); frame();
        memcpy(graph, host_screen + Y_RAP * 240, sizeof graph);
        memcpy(columns, host_screen + Y_LABL * 240, sizeof columns);
        ui.hot_col = 1; ui.hot_t = 40; ui.force = 1; ui_draw();
        ok &= !memcmp(graph, host_screen + Y_RAP * 240, sizeof graph);
        int changed = 0;
        for (uint32_t y = 0; y < Y_SP_ND - Y_LABL; y++) for (uint32_t x = 0; x < 240; x++) {
            uint16_t old = columns[y * 240 + x], now = host_screen[(Y_LABL + y) * 240 + x];
            if (x >= 64 && x < 119) changed |= old != now;
            else ok &= old == now;
        }
        ok &= changed;
    }
    bad += check("all palettes: active column is subtle, stable-size, no zoom over graph", ok);
    ui_power_on(); set_engine_of(TSL, 4); open_family(AM_DT);
    memset(&sample_wave, 0, sizeof sample_wave); last_note = 60;
    voice_t voices[NVOC]; memcpy(voices, TSL->v, sizeof voices);
    ok = 1;
    for (i = 0; i < 2000u && !sample_wave.ready; i++) {
        uint32_t old = sample_wave.pos; sample_wave_tick(TSL);
        ok &= sample_wave.pos - old <= 512u;
    }
    ok &= sample_wave.ready && !memcmp(voices, TSL->v, sizeof voices);
    int16_t lo[SAMPL_WAV_COLS] = {0}, hi[SAMPL_WAV_COLS] = {0};
    voice_t probe = {0}; const smp_zone_t *zone = sample_wave.zone;
    if (zone) for (i = 0; i < zone->n; i++) {
        int32_t v = sample_next(zone, &probe, 0); uint32_t col = i * SAMPL_WAV_COLS / zone->n;
        if (v < lo[col]) lo[col] = (int16_t)v;
        if (v > hi[col]) hi[col] = (int16_t)v;
    }
    ok &= !memcmp(lo, sample_wave.lo, sizeof lo) && !memcmp(hi, sample_wave.hi, sizeof hi);
    bad += check("sample waveform is bounded, matches audio MA decode and leaves voices intact", ok);
    ui_power_on(); return bad;
}

static int test_panel(void)
{
    int bad = 0;
    panel = PANL_DAULT;
    panel.btn[B_PLAY] = panel.btn[B_RC];
    panel_init();
    bad += check("duplicate button mappings recover to the default panel", !memcmp(&panel, &PANL_DAULT, sizeof panel));
    panel.enc[N_K1] = panel.enc[N_K2];
    panel_init();
    bad += check("duplicate knob mappings recover to the default panel", !memcmp(&panel, &PANL_DAULT, sizeof panel));
    panel.btn[B_PLAY] = 255;
    panel_init();
    bad += check("out-of-range panel data recovers without an invalid shift", !memcmp(&panel, &PANL_DAULT, sizeof panel));
    panel.dir[N_K1] = -1;
    panel_init();
    bad += check("a valid reversed knob mapping is retained", panel.dir[N_K1] == -1);
    return bad;
}

/* ------------------------------------------------- the X hold layer --- */
static void key_down(uint32_t k) { fm1_in.notes |= 1u << k; host_notes |= 1u << k; keyboard_block(); }
static void key_up(uint32_t k) { fm1_in.notes &= ~(1u << k); keyboard_block(); }
static uint32_t gates(void)                        /* voices of every track with their key down */
{
    uint32_t p, i, n = 0;
    for (p = 0; p < NTRK; p++)
        for (i = 0; i < NVOC; i++)
            n += trk[p].v[i].gate != 0;
    return n;
}
static uint32_t white(uint32_t w) { return key_at(0, w); }

/* a layer's key LDs as the old 250 ms blink read them: lit, and the breathing ones (#119) "on" at even quarters,
 * so (a ^ b) over ms 0 and 250 = the ones that can be pressed, (a & b) = lit */
static uint32_t leds_at(uint32_t ms)
{
    uint32_t br, m;
    fm1_ms = ms;
    m = layer_leds(&br);
    return m | (((ms / 250u) & 1u) ? 0u : br);
}

static int test_layer(void)
{
    int bad = 0, ok, flash;
    uint32_t i, mo, k;
    /* tap: on release, the page; held briefly: no map ever */
    ui_power_on();
    btn_down(B_X); frame();
    ok = ui.home;
    frames(64); btn_up(B_X); frame();
    bad += check("X tap: nothing on press, the X page when let go", ok && !ui.home && cur_page()->fam == AM_X);
    frames(320);                                       /* (not a double tap: #83) */
    press(B_X);
    bad += check("  a second tap: the next page of the family (NSRT)", str_eq(cur_page()->title, "NSRT"));
    ui_power_on();
    btn_down(B_X);
    for (flash = 0, i = 0; i < 22u; i++) { frame(); flash |= ui.layer; }      /* 0.35 s */
    btn_up(B_X); frame();
    bad += check("  held 0.35 s (OLD 0.4): still a tap, the map never shown", !flash && !ui.home);
    /* peek: past OLD alone, the map; letting go does nothing */
    ui_power_on();
    btn_down(B_X); frames(368);
    ok = !ui.layer;
    frames(64);
    ok &= ui.layer == LAYR_X;
    btn_up(B_X); frame();
    bad += check("X held past 0.4 s: the map (not before); let go: no page, the map gone",
                 ok && ui.home && !ui.layer);
    /* the OLD setting: 0.6 s */
    ui_power_on();
    hold(B_OM); ui.menu_sel = M_OLD; turn(N_K1, 1); turn(N_K1, 1); ok = settings_hold == 3u; hold(B_OM);
    btn_down(B_X); frames(512); flash = ui.layer; btn_up(B_X); frame();
    bad += check("menu OLD 0.6 s (KNOB 1): X held 0.5 s is a tap, no map", ok && !flash && !ui.home && !ui.menu);
    {
        persist_t p = {0};
        p.magic = PRSST_MAC; p.panel = panel;
        settings_export(&p); settings_hold = OLD_D;
        bad += check("  OLD is saved with the settings and read back", settings_import(&p, sizeof p) && settings_hold == 3u);
    }
    /* the LDS setting: KNOB 1 / OCT+ up to NV, left / OCT- down to O; saved in the retired zoom field */
    ui_power_on();
    hold(B_OM); ui.menu_sel = M_LDS;
    ok = settings_leds == LDS_DM;
    turn(N_K1, 1); ok &= settings_leds == LDS_NV && !leds_inv();
    turn(N_K1, 1); ok &= settings_leds == LDS_NV && leds_inv() == 1u;   /* (1.5.6, #212: NV LO, NV  after NV) */
    turn(N_K1, 1); ok &= settings_leds == LDS_NV && leds_inv() == 2u;
    turn(N_K1, 1); ok &= settings_leds == LDS_NV && leds_inv() == 2u;
    turn(N_K1, -1); turn(N_K1, -1); ok &= settings_leds == LDS_NV && !leds_inv();
    turn(N_K1, -1); ok &= settings_leds == LDS_DM;
    turn(N_K1, -1); ok &= settings_leds == LDS_DM_LO;
    turn(N_K1, -1); ok &= settings_leds == LDS_O;
    turn(N_K1, -1); ok &= settings_leds == LDS_O;
    press(B_OCTUP); ok &= settings_leds == LDS_DM_LO && ui.menu == 1u;
    press(B_OCTUP); ok &= settings_leds == LDS_DM;
    press(B_OCTUP); ok &= settings_leds == LDS_NV;
    press(B_OCTUP); ok &= settings_leds == LDS_NV && leds_inv() == 1u && ui.menu == 1u;
    press(B_OCTUP); ok &= settings_leds == LDS_NV && leds_inv() == 2u;
    press(B_OCTUP); ok &= settings_leds == LDS_NV && leds_inv() == 2u && ui.menu == 1u;   /* (stops at the end) */
    for (k = 0; k < 6u; k++) press(B_OCTDN);
    ok &= settings_leds == LDS_O && ui.menu == 1u;
    ok &= !strcmp(LDS_NAM[LDS_O], "O") && !strcmp(LDS_NAM[LDS_DM_LO], "DM LO") &&
          !strcmp(LDS_NAM[LDS_DM], "DM ") && !strcmp(LDS_NAM[LDS_NV], "NV");
    {   /* a setting changed from elsewhere (the editor's MNU_ST: menu_put) while the MNU is shown: redrawn */
        static uint16_t before[240 * 240];
        frame();
        memcpy(before, host_screen, sizeof before);
        menu_put(M_LDS, 3);                          /* (O -> NV, the row shown) */
        frame();
        ok &= settings_leds == LDS_NV && memcmp(before, host_screen, sizeof before) && menu_get(M_LDS) == 3u;
        menu_put(M_LDS, 0);
        frame();
        ok &= !memcmp(before, host_screen, sizeof before);
    }
    hold(B_OM);
    bad += check("menu LDS: DM  by default; KNOB 1 O < DM LO < DM  < NV < NV LO < NV  (stops at the ends), OCT+ / OCT- the same; "
                 "a change from the editor redraws the shown MNU", ok && !ui.menu);
    {
        persist_t p = {0};
        uint32_t m;
        p.magic = PRSST_MAC; p.panel = panel;
        ok = 1;
        settings.zoom = 0;                              /* (DM  keeps an older record's 0 / 1 as saved) */
        for (m = 0; m < LDS_COUNT; m++) {
            settings_leds = (uint8_t)m;
            settings_export(&p); settings_leds = LDS_DM;
            ok &= settings_import(&p, sizeof p) && settings_leds == m && leds_stored_ok(p.zoom) &&
                  p.zoom == (m == LDS_DM ? 0u : LDS_TA | m);
            settings_export(&p);                    /* (idempotent: saved again, the same field) */
            ok &= p.zoom == (m == LDS_DM ? 0u : LDS_TA | m);
        }
        settings_leds = LDS_DM;
        settings_export(&p);
        bad += check("  LDS is saved with the settings and read back (all four); DM  saves the field as before (0)",
                     ok && p.zoom == 0u && settings_import(&p, sizeof p) && settings_leds == LDS_DM);
    }
    /* combo: a key with X: at once, silent, no MD, no recording, no step */
    ui_power_on();
    usb.config = 1; mo = mo_w;
    go_page(R_ROLL); my_steps(TSL); song.rec = 1; song.playing = 1;
    {
        step_t before[NSTP];
        uint32_t cur = ui.cursor;
        memcpy(before, TSL->step, sizeof before);
        btn_down(B_X); key_down(white(4)); frame();
        ok = ui.layer == LAYR_X && !gates() && mo_w == mo && (kb_layer >> white(4)) & 1u &&
             (perf_held & P_BT(P_LP));                    /* white key 5 (C4): retained LP */
        for (i = 0; i < 40u; i++) events_block(CTL);
        ok &= !memcmp(before, TSL->step, sizeof before) && ui.cursor == cur;
        bad += check("X + LP key: map at once; no voice, no MD, no recording, no step written", ok);
        key_up(white(4)); frame();
        bad += check("  the key let go: its effect off, no note-off sent", !perf_held && !kb_layer && mo_w == mo);
        btn_up(B_X); frame();
        bad += check("  X let go after a combo: no tap, the map gone", !ui.layer && cur_page()->graph == R_ROLL);
    }
    song.playing = 0; song.rec = 0;
    /* X let go first: the effect stays with its key, the map too; a key pressed now is a note */
    ui_power_on();
    btn_down(B_X); key_down(white(4)); frame();          /* white key 5 (C4): LP */
    btn_up(B_X); frame();
    ok = (perf_held & P_BT(P_LP)) && ui.layer == LAYR_X;
    key_down(white(0)); frame();
    ok &= gates() > 0 && !((kb_layer >> white(0)) & 1u);
    key_up(white(0)); key_up(white(4)); frame();
    bad += check("X let go first: the key holds its effect and the map; a new key is a note", ok && !ui.layer && !perf_held);
    /* The compact key map keeps LP / P / LANR / PASR; all other white keys are unassigned. */
    ui_power_on();
    usb.config = 1; mo = mo_w;
    btn_down(B_X); key_down(white(10)); frame();
    ok = ui.layer == LAYR_X && !gates() && mo_w == mo && perf_held == P_BT(P_L);
    perf_k[3] = 40;                         /* DPT displays 100 - this value; test its reversed direction */
    perf_begin(CTL);
    turn(N_K4, 40);
    ok &= perf_k[3] == 0;
    key_up(white(10)); key_down(white(11)); frame();
    ok &= perf_held == P_BT(P_PS) && !gates() && mo_w == mo;
    key_up(white(11)); key_down(white(12)); frame();
    ok &= !perf_held && (kb_layer >> white(12)) & 1u && !gates();
    key_up(white(12)); btn_up(B_X); frame();
    bad += check("X layer: LANR / PASR retained, other keys unassigned; depth knob resets on exit",
                 ok && !perf_held && !ui.layer && !perf_k[3] && mo_w == mo);
    /* lobal delay, chorus and reverb were removed. Their stored Ds are inert; no X pages expose them. */
    ok = TP[P_COR].max == 0 && TP[P_DLY].max == 0 && TP[P_RV].max == 0 && TP[P_SLCR].max == 0 &&
         TP[P_SLPAT].max == 0 && TP[P_SLRAT].max == 0 && TP[P_SLDPT].max == 0 &&
         P[_DTM].max == 0 && P[_DDBK].max == 0 && P[_DCOLOR].max == 0 && P[_DMX].max == 0 &&
         P[_RSZ].max == 0 && P[_RDAMP].max == 0 && P[_CRAT].max == 0 && P[_CDPT].max == 0 && P[_RTYP].max == 0;
    for (i = 0; i < NPAS; i++)
        ok &= !str_eq(PAS[i].title, "RVRB") && !str_eq(PAS[i].title, "CORUS") && !str_eq(PAS[i].title, "DLY") && !str_eq(PAS[i].title, "SLCR");
    bad += check("global delay / chorus / reverb and SLCR pages are absent; all legacy controls are inert", ok);
    /* chording: a key held before X stays a note, its note-off arrives */
    ui_power_on();
    mo = mo_w;
    key_down(white(4)); frame(); btn_down(B_X); frame(); key_up(white(4)); frame(); btn_up(B_X); frame();
    for (i = 0; i < 4u; i++) events_block(CTL);
    bad += check("a key held before X stays a note: note-on, note-off, nothing left held", mo_w == mo + 2u && !gates() &&
                 !kb_layer);
    /* knob macros: not the page's, not recorded, back to 0 when X is let go */
    ui_power_on();
    go_title("NV"); song.rec = 1; song.playing = 1;
    {
        int16_t atk = TSL->p[P_ATK];
        uint32_t ev = motion.count;
        btn_down(B_X); frame();
        turn(N_K1, -12); turn(N_K2, 30);
        ok = perf_k[0] == -12 && perf_k[1] == 30 && TSL->p[P_ATK] == atk && motion.count == ev && ui.layer == LAYR_X;
        turn(N_PRST, 3);
        ok &= user_of(TSL) == UP_SLOTS && TSL->preset == trk[0].preset;
        btn_up(B_X); frame();
        bad += check("X + KNOB 1 / 2: the macros, not ATK, not recorded; X let go: back to 0, no tap",
                     ok && !perf_k[0] && !perf_k[1] && str_eq(cur_page()->title, "NV"));
    }
    song.rec = 0; song.playing = 0;
    /* buttons in the layer: PLAY works, SAV, OM, a page button are swallowed */
    ui_power_on();
    btn_down(B_X); frame();
    press(B_PLAY);
    ok = transport_req == 1u && ui.layer == LAYR_X;
    transport_req = 0;
    press(B_SAV); ok &= ui.home;
    hold(B_SAV); ok &= !(ui.msg_t && !memcmp(ui.msg, "UNDO/RDO", 9)) && ui.home;
    press(B_NV); ok &= ui.home;
    hold(B_OM); ok &= !ui.menu && ui.home;
    btn_up(B_X); frame();
    bad += check("in the layer: PLAY plays; SAV (tap and hold), NV, OM (hold) do nothing", ok && ui.home && !ui.menu);
    btn_down(B_X); frame(); btn_down(B_NV); frame(); btn_up(B_X); frame(); btn_up(B_NV); frame();
    bad += check("  a page button pressed with X, let go after it: still nothing", ui.home);
    /* release-act: every page button acts when let go */
    {
        static const uint8_t PB[6] = {B_NV, B_LO, B_SCL, B_ARP, B_LO, B_DT};
        static const uint8_t P[6] = {AM_NV, AM_LO, AM_SCL, AM_ARP, AM_LO, AM_DT};
        ok = 1;
        for (i = 0; i < 6u; i++) {
            ui_power_on();
            btn_down(PB[i]); frame();
            ok &= ui.home;
            btn_up(PB[i]); frame();
            ok &= !ui.home && cur_page()->fam == P[i];
            if (PB[i] == B_SCL || PB[i] == B_LO || PB[i] == B_DT)
                continue;                             /* (a layer of their own: held long is a peek) */
            ui_power_on();
            hold(PB[i]);                              /* (no layer of their own: a long press is a tap too) */
            ok &= !ui.home && cur_page()->fam == P[i];
        }
        bad += check("NV LO SCL ARP LO DT act when let go, not on press (NV LO ARP held long: the same)", ok);
    }
    ui_power_on();
    go_page(R_ROLL); my_steps(TSL); ui.cursor = 0;
    btn_down(B_DT); frame();
    ok = step_on(&TSL->step[0]) && ui.cursor == 0;
    btn_up(B_DT); frame();
    bad += check("DT on STP clears the step when let go (not on press)", ok && !step_on(&TSL->step[0]) && ui.cursor == 1);
    ui_power_on(); hold(B_OM);
    ok = ui.menu == 1; hold(B_OM); ok &= !ui.menu;
    go_home(); hold(B_SQ); ok &= ui.home && !ui.layer;
    bad += check("OM (menu) hold of 0.7 s unchanged; SQ held: its layer, no page (1.2)", ok);
    /* no layer in the menu or a dialog: X + a key is a note */
    ui_power_on(); hold(B_OM);
    btn_down(B_X); frame(); key_down(white(3)); frame();
    ok = !ui.layer && !perf_mask && gates() > 0 && !kb_layer;
    key_up(white(3)); btn_up(B_X); frame();
    bad += check("in the menu: no layer, X + a key plays the key; X let go: no page", ok && ui.menu == 1);
    ui_power_on(); ui.confirm = C_CLAR_SQ;
    btn_down(B_X); frames(512);
    ok = !ui.layer;
    btn_up(B_X); frame();
    bad += check("in a dialog: X held shows no map and taps nothing", ok && ui.confirm == C_CLAR_SQ);
    /* UBOOT: the countdown closes the map and stops every effect; OCT- + OCT+ are still seen */
    ui_power_on();
    btn_down(B_X); key_down(white(5)); frame();
    btn_down(B_OCTDN); btn_down(B_OCTUP); frame();
    ok = ui.layer == LAYR_X && (fm1_in.buttons & 3u << panel.btn[B_OCTDN]) != 0u;
    ui.uboot = 3; frame();                          /* (main.c: OCT- + OCT+ held 2 s) */
    ok &= !ui.layer && perf_kill && !perf_mask && perf_begin(CTL) >= 0;
    ok &= (fm1_in.buttons & ((1u << panel.btn[B_OCTDN]) | (1u << panel.btn[B_OCTUP]))) ==
          ((1u << panel.btn[B_OCTDN]) | (1u << panel.btn[B_OCTUP]));
    ui.uboot = 0;
    btn_up(B_OCTDN); btn_up(B_OCTUP); key_up(white(5)); btn_up(B_X); frame();
    bad += check("UBOOT countdown over the layer: the map closes, effects off; OCT- + OCT+ untouched", ok && !perf_kill && !kb_layer);
    /* the LDs of the compact map: LP / P / LANR / PASR only */
    ui_power_on();
    btn_down(B_X); key_down(white(4)); frame();
    {
        static const uint8_t mapped[] = {4, 5, 10, 11};
        uint32_t a, b2, q;
        a = leds_at(0); b2 = leds_at(250);
        k = white(4);
        ok = ((a >> k) & 1u) && ((b2 >> k) & 1u);                    /* held LP: lit */
        for (i = 0; i < NLM(mapped); i++)
            if (mapped[i] != 4u)
                ok &= ((a ^ b2) >> white(mapped[i])) & 1u;           /* other assigned effects breathe */
        for (i = 0; i < 16u; i++) {
            int assigned = 0;
            for (q = 0; q < NLM(mapped); q++) assigned |= i == mapped[q];
            if (!assigned)
                ok &= !((a | b2) >> white(i) & 1u);                  /* unassigned white keys stay dark */
        }
        ok &= ((a ^ b2) >> key_at(1, 0)) & 1u && !((a | b2) >> key_at(1, 4) & 1u);
    }
    key_up(white(4)); btn_up(B_X); frame();
    bad += check("map LDs: four assigned effects breathe, held LP stays lit, unassigned keys stay dark", ok);
    usb.config = 0;
    return bad;
}

/* ------------------------------------------------------------ NAM --- */
static void nm_tap(uint32_t k)                    /* a key tapped in NAM: down a frame, up a frame (32 ms) */
{
    fm1_in.notes |= 1u << k; host_notes |= 1u << k; frame();
    fm1_in.notes &= ~(1u << k); frame();
}
static uint32_t nm_black_key(uint32_t f, uint32_t octave)   /* the black key of function f (NB_*: # # A# C# D#), octave 0 / 1 */
{
    return key_at(1, f + 5u * octave);
}
static int test_name(void)
{
    int bad = 0, ok;
    uint32_t i, mo;
    char b[16];
    ui_power_on();
    go_page(R_USR);
    ui.uslot = 2;
    press(B_OCTUP);                               /* (SAV picked on entry) */
    up_auto_name(b, TSL->eng_req, 2);
    bad += check("NAM: USR SAV into an empty slot opens NAM, prefilled with the automatic name",
                 name_on() && nm.kind == NK_USR_SAV && nm.slot == 2u && str_eq(nm.s, b) && nm.cur == nm.len);
    for (i = 0; i < 12u; i++) nm_tap(nm_black_key(NB_DL, 0));
    bad += check("  DLT removes the character before the cursor, down to empty", nm.len == 0u && nm.cur == 0u && !nm.s[0]);
    /* multi-tap: the same key cycles, another key commits, 0.8 s commits */
    nm_tap(white(0));
    ok = nm.len == 1u && nm.s[0] == 'A' && nm.key == 1u && nm.cur == 0u;
    nm_tap(white(0));
    ok &= nm.s[0] == 'B' && nm.len == 1u;
    nm_tap(white(0));
    bad += check("  a white key types its first letter; tapped again within 0.8 s: the next one, cycling (A B A)",
                 ok && nm.s[0] == 'A' && nm.len == 1u && nm.cur == 0u);
    nm_tap(white(1));
    bad += check("  another key keeps the letter and types its own (A, C)", nm.len == 2u && str_eq(nm.s, "AC") && nm.cur == 1u &&
                 nm.key == 2u);
    frames(800);
    bad += check("  0.8 s without a tap keeps it: the cursor moves on", nm.key == 0u && nm.cur == 2u && str_eq(nm.s, "AC"));
    nm_tap(white(1));
    frames(400);
    nm_tap(white(1));
    bad += check("  a second tap within 0.8 s (0.43 s later) still cycles (C -> D)", str_eq(nm.s, "ACD") && nm.key == 2u);
    frames(800);
    nm_tap(white(4)); nm_tap(white(4)); nm_tap(white(4));   /* JK: K */
    nm_tap(nm_black_key(NB_SPAC, 1));                       /* SPAC (the upper octave's #) keeps K first */
    bad += check("  a three-letter key (JK) cycles to K; SPAC keeps it and adds a space", str_eq(nm.s, "ACDK ") && nm.cur == 5u &&
                 !nm.key);
    nm_tap(nm_black_key(NB_DL, 1));
    nm_tap(nm_black_key(NB_LT, 0));
    nm_tap(nm_black_key(NB_LT, 0));
    nm_tap(white(2));                             /*  inserted before D */
    frames(800);
    bad += check("  DLT, cursor left twice, a letter inserted at the cursor", str_eq(nm.s, "ACDK") && nm.cur == 3u);
    nm_tap(nm_black_key(NB_RT, 1));
    nm_tap(nm_black_key(NB_RT, 0));
    nm_tap(nm_black_key(NB_RT, 0));
    bad += check("  cursor right stops at the end", nm.cur == 5u);
    /* 123 */
    nm_tap(nm_black_key(NB_MOD, 0));
    nm_tap(white(1)); nm_tap(white(9)); nm_tap(white(15));
    bad += check("  D# switches to 123: one tap, one character (2, 0, +), no cycling", nm.num && str_eq(nm.s, "ACDK20+") &&
                 nm.cur == 8u && !nm.key);
    nm_tap(nm_black_key(NB_MOD, 1));
    nm_tap(white(15)); nm_tap(white(15)); nm_tap(white(15));
    frames(800);
    bad += check("  back to ABC: the last key (0-.) gives 0, then -, then .", !nm.num && str_eq(nm.s, "ACDK20+.") && nm.cur == 9u);
    /* the knobs */
    turn(N_K1, -2);
    turn(N_K2, 1);
    bad += check("  KNOB 1 moves the cursor, KNOB 2 changes the character there (+ -> SPAC, wrapping)",
                 nm.cur == 7u && str_eq(nm.s, "ACDK20 ."));
    turn(N_K2, 5);
    bad += check("  KNOB 2 on: SPAC + 5 = ", nm.s[7] == '');
    turn(N_K1, 9);
    turn(N_K2, 1);
    bad += check("  KNOB 1 to the end, KNOB 2 adds a character there (A)", str_eq(nm.s, "ACDK20.A") && nm.cur == 9u && nm.len == 10u);
    turn(N_K2, -2);
    bad += check("  .. and turns it back past SPAC to the last symbol (+)", nm.s[9] == '+');
    /* full */
    nm_tap(nm_black_key(NB_RT, 0));
    nm_tap(white(7)); frames(800); nm_tap(white(7)); frames(800);
    ui.msg_t = 0;
    nm_tap(white(7));
    bad += check("  12 characters at most: NAM ULL, nothing typed", nm.len == 12u && msg_is("NAM ULL") && str_eq(nm.s, "ACDK20.+PP"));
    /* held DLT repeats */
    fm1_in.notes |= 1u << nm_black_key(NB_DL, 0); host_notes |= 1u << nm_black_key(NB_DL, 0);
    frames(16 * 40);
    fm1_in.notes &= ~(1u << nm_black_key(NB_DL, 0)); frame();
    bad += check("  DLT held 0.64 s: one, then it repeats after 0.45 s, every 0.09 s (3 in all)", nm.len == 9u);
    /* the keys never sound, record or send MD */
    usb.config = 1; mo = mo_w; song.rec = 1;
    {
        step_t before[NSTP];
        memcpy(before, TSL->step, sizeof before);
        key_down(white(3)); key_down(nm_black_key(NB_SPAC, 0)); frame();
        for (i = 0; i < 8u; i++) events_block(CTL);
        ok = !gates() && mo_w == mo && !memcmp(before, TSL->step, sizeof before) && song.grid == 2u;
        key_up(white(3)); key_up(nm_black_key(NB_SPAC, 0)); frame();
        bad += check("  keys in NAM: no voice, no MD, nothing recorded (seq.c: song.grid 2)", ok && mo_w == mo);
    }
    song.rec = 0; usb.config = 0;
    {   /* LDs: all 27 keys do something; the cycling key blinks */
        uint32_t a, c, t0;
        nm_tap(nm_black_key(NB_DL, 0)); nm_tap(nm_black_key(NB_DL, 0));
        nm_tap(white(5));
        t0 = (fm1_ms / 500u + 1u) * 500u;
        fm1_ms = t0; a = name_leds(); fm1_ms = t0 + 250u; c = name_leds();
        nm.t = fm1_ms;                            /* (the letter still cycling) */
        bad += check("  LDs: every key lit, the cycling key (LM) blinks", ((a | c) == 0x7u) && ((a ^ c) == (1u << white(5))));
    }
    /* cancel */
    {
        uint32_t page = ui.page;
        press(B_OCTDN);
        bad += check("  OCT- cancels: nothing written, back on the USR page", !name_on() && !up_used(2) && ui.page == page && !ui.home);
    }
    /* typing a name and saving it */
    ui.act = 4;
    press(B_OCTUP);
    for (i = 0; i < 12u; i++) nm_tap(nm_black_key(NB_DL, 0));
    nm_tap(white(1)); nm_tap(white(0)); nm_tap(white(0)); nm_tap(nm_black_key(NB_RT, 0));    /* C B */
    nm_tap(nm_black_key(NB_SPAC, 0)); nm_tap(nm_black_key(NB_MOD, 0)); nm_tap(white(1));        /* " 2" */
    nm_tap(nm_black_key(NB_SPAC, 0));                                                           /* a trailing space */
    song.playing = 1;
    press(B_OCTUP);
    bad += check("  OCT+ while playing: STOP TO SAV, NAM stays", name_on() && msg_is("STOP TO SAV") && !up_used(2));
    stop_transport();
    press(B_OCTUP);
    up_name(2, b);
    bad += check("  OCT+ stopped: saved as typed, the trailing space dropped (CB 2)", !name_on() && up_used(2) && str_eq(b, "CB 2") &&
                 msg_is("SAVD (RAM)"));
    /* SAV held does nothing in NAM; the X layer neither */
    ui.act = 4; press(B_OCTUP); press(B_OCTUP);   /* (U03 used: OVRWRT?, YS) */
    bad += check("  overwrite: the dialog, then NAM", name_on() && nm.kind == NK_USR_SAV);
    ui.msg_t = 0;
    hold(B_SAV);
    btn_down(B_X); frames(600); ok = !ui.layer; btn_up(B_X); frame();
    bad += check("  SAV held, X held: nothing in NAM (no undo, no map, no page)", name_on() && ok && cur_page()->graph == R_USR &&
                 !ui.msg_t);
    press(B_OCTDN);
    /* rename: DT on USR */
    ui.uslot = 5;
    press(B_DT);
    bad += check("  DT on an empty slot: MPTY SLOT", !name_on() && msg_is("MPTY SLOT") && cur_page()->graph == R_USR);
    ui.uslot = 2;
    up_load(2);                                   /* (the sound now comes from U03) */
    trk[0].p[P_0] = 33;                          /* an edit: a rename must not store it */
    press(B_DT);
    bad += check("  DT on a used slot: NAM (rename) with its name", name_on() && nm.kind == NK_USR_RNAM && str_eq(nm.s, "CB 2"));
    nm_tap(nm_black_key(NB_DL, 0));
    nm_tap(white(10)); nm_tap(white(10));          /* VW: W */
    press(B_OCTUP);
    up_name(2, b);
    bad += check("  OCT+: renamed (CB W), the sound stored there unchanged", !name_on() && str_eq(b, "CB W") &&
                 up_value(up_rec(2), P_0) != 33 && msg_is("RNAMD (RAM)"));
    press(B_DT);
    for (i = 0; i < 12u; i++) nm_tap(nm_black_key(NB_DL, 0));
    press(B_OCTUP);
    {
        char au[16];
        up_name(2, b);
        up_auto_name(au, up_rec(2)->engine, 2);
        bad += check("  a name deleted to nothing: the automatic one", str_eq(b, au));
    }
    /* the sound's own name is the prefill */
    trk[0].user = 3;
    ui.uslot = 7; ui.act = 4;
    press(B_OCTUP);
    up_name(2, b);
    bad += check("  SAV of a sound that came from U03: prefilled with U03's name", name_on() && str_eq(nm.s, b));
    press(B_OCTDN);
    /* projects */
    go_page(R_SLOTS);
    song.g[_SLOT] = 2;
    turn(N_K4, 1);
    press(B_OCTUP);
    for (i = 0; i < 4u; i++) { nm_tap(white(7)); nm_tap(white(6)); frames(800); }   /* P N P N .. */
    press(B_OCTUP);
    {
        char pn[16];
        int named = project_name(1, pn);
        bad += check("PROJCT SAV: NAM, typed, saved: the slot has the name, the project too", named && str_eq(pn, "PNPNPNPN") &&
                     str_eq(proj_name, "PNPNPNPN"));
    }
    proj_name[0] = 0;
    project_load(1);
    bad += check("  loading it brings its name back (the next save's prefill)", str_eq(proj_name, "PNPNPNPN"));
    trk[0].p[P_LVL] = 7;
    press(B_DT);
    for (i = 0; i < 4u; i++) nm_tap(nm_black_key(NB_DL, 1));
    press(B_OCTUP);
    {
        char pn[16];
        project_name(1, pn);
        bad += check("  DT renames a project (PNPN); its music unchanged", str_eq(pn, "PNPN") && stored_param(1, 0, P_LVL) != 7 &&
                     msg_is("RNAMD (RAM)"));
    }
    song.g[_SLOT] = 4;
    press(B_DT);
    bad += check("  DT on an empty project slot: MPTY SLOT", !name_on() && msg_is("MPTY SLOT"));
    song.g[_SLOT] = 2;
    press(B_DT);
    hold(B_OM);
    bad += check("  OM held in NAM: the menu, NAM closed", ui.menu && !name_on());
    hold(B_OM);
    return bad;
}

/* the DT cycle (no NN page: engines are the DT layer's) and its memory */
static int engine_cycle(const char *const *want, uint32_t n)   /* DT tapped from OM, then n - 1 times more */
{
    uint32_t i;
    int ok = 1;
    frames(320);
    go_home(); frame();
    for (i = 0; i < n; i++) {
        press(B_DT);
        frames(320);                                  /* (taps further apart than a double tap: #83 locks) */
        ok &= str_eq(cur_page()->title, want[i]);
    }
    return ok;
}
static int test_edit_cycle(void)
{
    static const char *const CYC_A[] = {"DT 1", "DT 2", "LTR", "VOC", "VOC 2", "VOC 3", "DT 1"};   /* (1.5: LTR) */
    static const char *const CYC_D[] = {"DT 1", "DT 2", "OP1 NV", "OP2 NV", "OP3 NV", "OP4 NV",
                                        "OP LVL", "VOC", "VOC 2", "VOC 3", "DT 1"};
    int bad = 0, ok;
    uint32_t i;
    ui_power_on();
    btn_down(B_DT); frame();
    ok = ui.home;
    btn_up(B_DT); frame();
    bad += check("DT opens DT 1, when let go (not on press)", ok && str_eq(cur_page()->title, "DT 1"));
    for (i = 0; i < NPAS; i++)
        ok &= !str_eq(PAS[i].title, "NN");
    bad += check("no NN page (engines are the DT layer's)", ok);
    set_engine_of(TSL, 0);
    bad += check("DT cycle (ANALO): DT 1 DT 2 LTR VOC VOC 2 VOC 3 DT 1", engine_cycle(CYC_A, NLM(CYC_A)));
#if LUCCA_M4
    set_engine_of(TSL, 1);
    bad += check("DT cycle (DTAL): DT 1 DT 2 OP1..OP4 NV OP LVL VOC VOC 2 VOC 3 DT 1",
                 engine_cycle(CYC_D, NLM(CYC_D)));
#else
    set_engine_of(TSL, N_DTAL);
    {
        static const char *const CYC_[] = {"DT 1", "DT 2", "OPRATOR", "OP NV", "OPRATOR 2", "VOC", "VOC 2", "VOC 3", "DT 1"};
        bad += check("DT cycle (engine 1 asked for: M6, DTAL retired): DT 1 DT 2 OPRATOR OP NV OPRATOR 2 VOC .. VOC 3",
                     TSL->eng_req == N_M6 && engine_cycle(CYC_, NLM(CYC_)));
    }
    (void)CYC_D;
#endif
    {   /* #97: a DRUM track's lane levels on DT > LANS (KCK SNAR CLAP ATCL) and LANS 2 (ATOP TOM RM BLL) */
        static const char *const CYC_K[] = {"DT 1", "DT 2", "LANS", "LANS 2", "VOC", "VOC 2", "VOC 3", "DT 1"};
        set_engine_of(TSL, N_DRUM);
        bad += check("DT cycle (DRUM): DT 1 DT 2 LANS LANS 2 VOC VOC 2 VOC 3 DT 1", engine_cycle(CYC_K, NLM(CYC_K)));
        go_title("LANS 2"); frame();
        ok = TSL->p[P_LN5] == 127;
        turn(N_K2, -3);
        ok &= TSL->p[P_LN5] == 124 && TSL->p[P_LN4] == 127 && TSL->p[P_LN6] == 127;
        bad += check("LANS 2: KNOB 2 turns TOM's level (100 % by default), the other lanes stay", ok);
        apply_preset_to(TSL, 0);
        bad += check("a factory preset load: every lane 100 % again", TSL->p[P_LN5] == 127);
        ui.fam_last[AM_DT] = ui.page;
        set_engine_of(TSL, 0); frame();
        bad += check("LANS 2 of a track no longer DRUM falls back to DT 1", str_eq(cur_page()->title, "DT 1"));
    }
    go_title("OP2 NV"); ui.fam_last[AM_DT] = ui.page;
    set_engine_of(TSL, 0); frame();
    bad += check("an OP page of a track no longer DTAL falls back to DT 1", str_eq(cur_page()->title, "DT 1"));
    go_title("DT 2"); ui.fam_last[AM_DT] = ui.page;
    go_home(); press(B_DT);
    bad += check("DT remembers its last page (as every family)", str_eq(cur_page()->title, "DT 2"));
    return bad;
}

/* a missing sample (an empty user slot; a set this build lacks): it plays a sine (eng_sample.c smp_sine) and the U
 * says NO SAMPL, led by the no-file icon (ui.c MS_NO_SAMPL), once per track and source (ui_input.c
 * sample_notice): when it is chosen, not on its notes; again for another source; after a project load (behind
 * LOADD); the icon and the words fit the header */
static int test_sample_alert(void)
{
    const char *nf = MS_NO_SAMPL;
    int bad = 0, ok, seen;
    uint32_t i;
    char b[48];
    ui_power_on();
    frames(100);
    bad += check("missing sample: the power-on sounds have their samples (no alert)", !snd_missing(&trk[0], &i) &&
                 !snd_missing(&trk[1], &i) && !snd_missing(&trk[2], &i) && !snd_missing(&trk[3], &i) &&
                 !str_eq(ui.msg, nf));
    set_engine_of(TSL, N_SAMPL);
    TSL->p[P_0] = (int16_t)(SMP_NSTS + 1u);      /* ST USR2: empty */
    frame();
    ok = msg_is(nf);
    frames(1500);
    trk_note_on(TSL, 60, 100);
    frames(100);
    trk_note_off(TSL, 60);
    frames(100);
    ok &= !ui.msg_t;
    bad += check("SAMPL on an empty USR2: NO SAMPL once (not again on a note)", ok);
    TSL->p[P_0] = (int16_t)(SMP_NSTS + 2u);      /* USR3: said for it */
    frame();
    ok = msg_is(nf);
    TSL->p[P_0] = 0;                              /* PANO: nothing; then USR3 again: said again */
    frames(1500);
    ok &= !ui.msg_t;
    TSL->p[P_0] = (int16_t)(SMP_NSTS + 2u);
    frame();
    ok &= msg_is(nf);
    bad += check("SAMPL: another empty slot is said; back to it after a sample: said again", ok);
    frames(1500);
    set_engine_of(TSL, 8u);                         /* RAN, SRC USR2 */
    TSL->p[P_0] = (int16_t)(SMP_NSTS + 1u);
    frame();
    bad += check("RAN on an empty USR2: said", msg_is(nf));
    frames(1500);
#if LUCCA_SLC
    set_engine_of(TSL, 13u);                        /* SLC, SRC USR3 */
    TSL->p[P_0] = 3;
    frame();
    ok = msg_is(nf);
    frames(1500);
    TSL->p[P_0] = 4;                               /* PANO: there (the CC0 build) */
    frame();
    ok &= !ui.msg_t && !snd_missing(TSL, &i) == (SLC_PANO.len != 0u);
    bad += check("SLC on an empty USR3: said; PANO: not (it has its sample)", ok);
    frames(1500);
#endif
    /* a project with an empty slot: said after LOADD */
    set_engine_of(TSL, N_SAMPL);
    TSL->p[P_0] = (int16_t)(SMP_NSTS + 1u);
    frames(1500);
    project_save(2);
    frames(1500);
    project_load(2);
    frame();
    ok = msg_is("LOADD") && str_eq(ui.msg2, nf);
    for (seen = 0, i = 0; i < 200u && !seen; i++) {
        frame();
        seen = msg_is(nf);
    }
    bad += check("a project load with an empty slot: LOADD, then NO SAMPL", ok && seen);
    bad += check("missing sample: the icon and NO SAMPL fit the header",
                 nf[0] == MS_NOL[0] && !text_fit(b, sizeof b, nf + 1, &A_S, 236 - 106 - 16 - K_AP));
    ui_power_on();
    return bad;
}

#if LUCCA_SLC
/* SLCS (DT family, a SLC track: ui_slice.c; the MAN slices of eng_slice.c, ported from hugelton/elucca#27 by
 * andreahaku): in the DT cycle after DT 2 on SLC only; BRAK shows its slices, edits need a user slot; the first
 * edit takes the slices shown (8 equal) as MAN and sets DV MAN; KNOB 1 the marker (then ND), KNOB 2 moves it,
 * KNOB 3 / 4 pick SPLT / JON and OCT+ does it (it stays picked), OCT- drops the pick, then goes OM; a key picks
 * its slice and the keys of the selected slice are lit; the slot is marked for the store; another engine: DT 1 */
static void host_slot_make(uint32_t k)                /* USR k + 1: 2 s at 22.05 kz, a noise burst every 0.25 s */
{
    smp_user_hdr_t *h = (smp_user_hdr_t *)((uint8_t *)host_slots + k * SMP_USR_SZ);
    uint8_t *d = (uint8_t *)h + SMP_USR_DATA;
    uint32_t n = 44100u, i, r = 12345u;
    memset(h, 0, SMP_USR_SZ);
    h->magic = SMP_USR_MAC;
    h->version = 1;
    h->nz = 1;
    memcpy(h->name, "TST", 4);
    h->data_len = n / 2u;
    for (i = 0; i < n / 2u; i++) {                   /* (MA codes: a burst of random ones, then +-1/8 steps) */
        r = r * 1103515245u + 12345u;
        d[i] = i % 2756u < 400u ? (uint8_t)(r >> 16) : 0x80u;
    }
    h->zone[0].n = n;
    h->zone[0].le = n - 1u;
    h->zone[0].rate = 32768u;                        /* 22050 / 44100, Q16 */
    h->zone[0].root16 = 60 * 16;
    h->zone[0].hi = 127;
}
static int test_slices(void)
{
    static const char *const CYC_S[] = {"DT 1", "DT 2", "SLCS", "VOC", "VOC 2", "VOC 3", "DT 1"};
    int bad = 0, ok;
    uint32_t n, j, p0, k, note;
    ui_power_on();
    set_engine_of(TSL, 13u);                        /* SLC COP: BRAK, 16 */
    bad += check("SLCS: SLC's DT cycle DT 1 DT 2 SLCS VOC VOC 2 VOC 3 DT 1", engine_cycle(CYC_S, NLM(CYC_S)));
    go_page(R_SLCS); frame();
    n = slice_count();
    p0 = TSL->p[P_1];
    turn(N_K1, 2); turn(N_K2, 3);
    ok = n == 16u && slice_sel() == 2u && TSL->p[P_1] == p0 && msg_is("SRC USR1-3 TO DT") && !slice_act_ready(2);
    bad += check("SLCS on BRAK: its 16 slices shown, KNOB 1 picks; edits need USR1-3 (DV unchanged)", ok);
    TSL->p[P_0] = 2;                               /* SRC USR2, empty: no slices (a sine plays): NO SAMPL */
    frame();
    ok = slice_count() == 0u && (msg_is(MS_NO_SAMPL) || str_eq(ui.msg2, MS_NO_SAMPL));
    turn(N_K2, 1);
    ok &= TSL->p[P_1] == p0 && msg_is("USR2 MPTY");
    TSL->p[P_0] = 0;
    bad += check("SLCS on an empty USR2: NO SAMPL, no slices; edits: \"USR2 MPTY\"", ok);
    TSL->p[P_0] = 4;                               /* SRC PANO: its 16 slices shown, no edits */
    frame();
    turn(N_K2, 1);
    ok = slice_count() == 16u && TSL->p[P_1] == p0 && msg_is("SRC USR1-3 TO DT");
    TSL->p[P_0] = 0;
    frame();
    bad += check("SLCS on PANO: its 16 slices shown; edits need USR1-3 (DV unchanged)", ok);

    host_slot_make(0);
    smp_user_scan(0);
    TSL->p[P_0] = 1;                               /* SRC USR1, DV 8 */
    TSL->p[P_1] = 1;
    frame();
    n = slice_count();
    p0 = slice_mark(2);
    turn(N_K2, 5);
    ok = n == 8u && TSL->p[P_1] == SLC_DV_MAN && msg_is("DV MAN") && slice_count() == 8u && slice_sel() == 2u &&
         slice_mark(2) > p0 && slc_man_of(slc_get(1)) && (slc_man_save & 1u);
    bad += check("SLCS on USR1: the first KNOB 2 turn takes the 8 slices as MAN (DV MAN), moves slice 3's start", ok);
    turn(N_K3, 1);
    ok = ui.act == 3u && act_ready();
    press(B_OCTUP);
    ok &= slice_count() == 9u && slice_sel() == 3u && ui.act == 3u;
    press(B_OCTUP);
    ok &= slice_count() == 10u && slice_sel() == 4u;
    bad += check("SLCS: KNOB 3 picks SPLT, OCT+ splits the slice (again: it stays picked)", ok);
    turn(N_K4, 1);
    ok = ui.act == 4u && act_ready();
    press(B_OCTUP);
    ok &= slice_count() == 9u && slice_sel() == 3u;
    turn(N_K1, -20);
    ok &= slice_sel() == 0u && !act_ready();
    press(B_OCTUP);
    ok &= slice_count() == 9u && msg_is("RST SLC");
    bad += check("SLCS: KNOB 4 picks JON, OCT+ joins to the slice before; not the first slice", ok);
    turn(N_K1, 20);
    p0 = slice_mark(slice_count());
    turn(N_K2, -4);
    ok = slice_sel() == slice_count() && slice_mark(slice_count()) < p0 && !act_ready();
    bad += check("SLCS: after the last slice the ND marker: KNOB 2 trims the tail", ok);
    {   /* DV set back to a grid: the first touch shows the slot's MAN slices (DV MAN), it does not replace them */
        slc_man_t keep = *slc_man_of(slc_get(1));
        TSL->p[P_1] = 2;                           /* DV 16 */
        frame();
        turn(N_K1, -1); turn(N_K2, 1);
        ok = TSL->p[P_1] == SLC_DV_MAN && msg_is("DV MAN") && slc_man_of(slc_get(1))->n == keep.n &&
             !memcmp(slc_man_of(slc_get(1))->pos, keep.pos, keep.n * sizeof keep.pos[0]);
        turn(N_K1, -20); turn(N_K2, 1);            /* then KNOB 2 edits that table */
        ok &= slc_man_of(slc_get(1))->n == keep.n && memcmp(slc_man_of(slc_get(1))->pos, keep.pos, keep.n * sizeof keep.pos[0]);
        bad += check("SLCS: DV 16 over a slot's MAN slices: KNOB 2 goes back to them (DV MAN), keeps them", ok);
    }

    note = 5u;                                       /* (the 6th key: SLC maps every key) */
    key_down(note); frame(); key_up(note); frame();
    j = slc_note_slice(TSL->p, kb_map(TSL, note), slice_count());
    ok = slice_sel() == j && ((slice_leds() >> note) & 1u);
    for (k = 0; k < 27u; k++)
        ok &= ((slice_leds() >> k) & 1u) == (slc_note_slice(TSL->p, kb_map(TSL, k), slice_count()) == j);
    bad += check("SLCS: a key picks the slice it plays; the keys of the selected slice are lit", ok);
    btn_down(B_OCTDN); frame(); btn_up(B_OCTDN); frame();
    ok = ui.act == 0u && !ui.home;
    btn_down(B_OCTDN); frame(); btn_up(B_OCTDN); frame();
    ok &= ui.home;
    bad += check("SLCS: OCT- drops the pick, then goes OM", ok);
    go_page(R_SLCS); frame();
    set_engine_of(TSL, 0); frame();
    bad += check("SLCS: on another engine the page is not there (DT 1)", str_eq(cur_page()->title, "DT 1"));
    {   /* the engine changed (the editor's ST between two ui_input passes) while the page is still the current one:
         * its knobs and actions do nothing to the track or the slot */
        track_t before;
        slc_man_t keep;
        set_engine_of(TSL, 13u);
        TSL->p[P_0] = 1;
        TSL->p[P_1] = SLC_DV_MAN;
        go_page(R_SLCS); frame();
        keep = *slc_man_of(slc_get(1));
        set_engine(3u);                              /* LO, as ed_service's ST _NSL */
        TSL->p[P_0] = 1;
        before = *TSL;
        slc_man_save = 0;
        host_enc[panel.enc[N_K2]] += 2 * panel.dir[N_K2];
        host_ticks += 16000u; fm1_ms += 16u;
        ui_input();                                  /* (no ui_draw yet) */
        ok = cur_page()->graph == R_SLCS && !slice_page_ok() && !act_cols();
        ui.act = 3u;
        act_do();
        ui.act = 0;
        ok &= !memcmp(&before, TSL, sizeof before) && !slc_man_save && slc_man_of(slc_get(1))->n == keep.n &&
              !memcmp(slc_man_of(slc_get(1))->pos, keep.pos, keep.n * sizeof keep.pos[0]);
        bad += check("SLCS: left by an engine change not yet drawn: KNOB 2 and OCT+ change nothing", ok);
        frame();
    }
    {   /* another sample of the same length uploaded into the slot: the waveform is decoded again */
        int8_t lo0[SP_COLS], hi0[SP_COLS];
        uint8_t *d = (uint8_t *)host_slots + SMP_USR_DATA;
        smp_user_hdr_t *h = (smp_user_hdr_t *)host_slots;
        set_engine_of(TSL, 13u);
        TSL->p[P_0] = 1;
        TSL->p[P_1] = 2;
        go_page(R_SLCS); ui.force = 1; frame();
        memcpy(lo0, sp.lo, sizeof lo0);
        memcpy(hi0, sp.hi, sizeof hi0);
        for (k = 0; k < h->data_len; k++)
            d[k] = 0x80u;                            /* silence, the same length */
        h->crc ^= 1u;
        smp_user_scan(0);                            /* (the upload's ND) */
        ui.force = 1; frame();
        ok = memcmp(lo0, sp.lo, sizeof lo0) || memcmp(hi0, sp.hi, sizeof hi0);
        for (k = 0; k < SP_COLS; k++)
            ok &= sp.lo[k] >= -1 && sp.hi[k] <= 1;   /* (near silence) */
        bad += check("SLCS: a re-upload of the same length redraws the waveform", ok);
        set_engine_of(TSL, 0); frame();
    }
    memset(host_slots, 0, sizeof host_slots);        /* (the other tests: empty slots) */
    smp_user_scan(0);
    slc_man_save = 0;
    return bad;
}
#endif

/* ------------------------------------------------ the LO SCL DT layers --- */
static uint32_t black(uint32_t b) { return key_at(1, b); }
static void lay_combo(uint32_t btn, uint32_t k) { btn_down(btn); key_down(k); frame(); }
static void oct_back(void) { btn_down(B_OCTDN); frame(); btn_up(B_OCTDN); frame(); }

static int test_quick_layers(void)
{
    static const uint8_t LB[3] = {B_LO, B_SCL, B_DT};
    static const uint8_t LL[3] = {LAYR_LO, LAYR_SCL, LAYR_DT};
    static const char *const NT[3] = {"OLD [LO] QUCK", "OLD [SCL] QUCK", "OLD [DT] QUCK"};
    int bad = 0, ok, flash, hint;
    uint32_t i, k, a, b2, mo;
    track_t before;
    /* tap / peek / combo, the hint once */
    ok = 1; hint = 1;
    for (i = 0; i < 3u; i++) {
        ui_power_on();
        btn_down(LB[i]);
        for (flash = 0, k = 0; k < 20u; k++) { frame(); flash |= ui.layer; }      /* 0.32 s */
        btn_up(LB[i]); frame();
        ok &= !flash && !ui.home && (LB[i] == B_LO ? str_eq(cur_page()->title, "SON") :
                                     LB[i] == B_SCL ? cur_page()->fam == AM_SCL : str_eq(cur_page()->title, "DT 1"));
        hint &= msg_is(NT[i]);
        go_home(); frame();
        btn_down(LB[i]); frames(368);
        ok &= !ui.layer;
        frames(64);
        ok &= ui.layer == LL[i] && ((layer_seen >> LL[i]) & 1u);
        btn_up(LB[i]); frame();
        ok &= ui.home && !ui.layer;
        ui.msg_t = 0;
        press(LB[i]);
        hint &= !msg_is(NT[i]);
        go_home(); frame();
        btn_down(LB[i]); key_down(white(9)); frame();
        ok &= ui.layer == LL[i] && !gates();
        key_up(white(9)); btn_up(LB[i]); frame();
        ok &= ui.home && !ui.layer;
    }
    bad += check("LO SCL DT: a tap opens the page, held past OLD the map (no page), a key: the map at once", ok);
    bad += check("  after a tap \"OLD [BTN] QUCK\" until the layer has been opened once", hint);
    {
        persist_t p = {0};
        p.magic = PRSST_MAC; p.panel = panel;
        layer_seen = 0x1Cu;
        settings_export(&p); layer_seen = 0;
        bad += check("  the seen bits are kept with the settings (a spare favorites byte)",
                     settings_import(&p, sizeof p) && layer_seen == 0x1Cu);
    }

    /* LO: the two live parts only (Rings in legacy slot 1, Drums in slot 4) */
    ui_power_on();
    usb.config = 1; mo = mo_w;
    lay_combo(B_LO, black(1));
    ok = trk[3].p[P_MUT] == 1 && ui.layer == LAYR_LO && !gates() && mo_w == mo;
    a = leds_at(0); b2 = leds_at(250);
    ok &= ((a & b2) >> black(0)) & 1u && !(((a | b2) >> black(1)) & 1u);
    ok &= ((a ^ b2) >> white(0)) & 1u && ((a ^ b2) >> white(7)) & 1u && ((a ^ b2) >> white(5)) & 1u &&
          ((a ^ b2) >> white(6)) & 1u && !(((a | b2) >> white(8)) & 1u);
    key_up(black(1)); btn_up(B_LO); frame();
    bad += check("LO + black key 2: Drums MUT latched; LDs show Rings sounding and Drums muted",
                 ok && trk[3].p[P_MUT] == 1 && !ui.layer);
    lay_combo(B_LO, black(1)); key_up(black(1)); frame();
    key_down(white(4)); key_up(white(4)); frame();
    lay_combo(B_LO, black(2)); key_up(black(2)); frame();
    ok = trk[3].p[P_MUT] == 0 && !trk[1].p[P_MUT] && !trk[2].p[P_MUT];
    key_down(white(4)); frame(); key_up(white(4)); frame();
    btn_up(B_LO); frame();
    bad += check("  again: Drums unmuted; C4: UNMUT ALL", ok && !trk[3].p[P_MUT]);
    lay_combo(B_LO, white(1));
    perf_begin(CTL);
    ok = perf_solo == (1u << PROJ_TRACK_DRUMS) && ((perf_act >> P_M1) & 15u) == 0x7u;
    btn_up(B_LO); frame();
    perf_begin(CTL);
    ok &= perf_solo == (1u << PROJ_TRACK_DRUMS) && ui.layer == LAYR_LO;
    key_up(white(1)); frame();
    perf_begin(CTL);
    bad += check("LO + 3 held: SOLO Drums, lasts while the key is held, not P_MUT",
                 ok && !perf_solo && !((perf_act >> P_M1) & 15u) && !trk[0].p[P_MUT] && !ui.layer);
    song.g[_BPM] = 100;
    btn_down(B_LO); frame();
    for (i = 0; i < 3u; i++) { key_down(white(7)); frame(); key_up(white(7)); frames(480); }
    ok = song.g[_BPM] == 120;
    btn_up(B_LO); frame();
    song.g[_CLOCK] = 1;
    lay_combo(B_LO, white(7)); key_up(white(7)); frame();
    ok &= msg_is("TAP: CLK S XT") && song.g[_BPM] == 120;
    btn_up(B_LO); frame(); song.g[_CLOCK] = 0;
    bad += check("LO + 4 x3 at 0.5 s: TAP 120 BPM; with CLK XT: dimmed, it says why", ok);
    {
        int16_t l4 = trk[3].p[P_LVL], atk = TSL->p[P_ATK];
        int16_t retired = trk[2].p[P_LVL];
        go_title("NV");
        btn_down(B_LO); frame();
        turn(N_K2, -10);
        ok = trk[3].p[P_LVL] == l4 - 10 && trk[2].p[P_LVL] == retired &&
             TSL->p[P_ATK] == atk && ui.layer == LAYR_LO;
        key_down(black(0)); frame(); key_up(black(0)); frame();
        ok &= trk[0].p[P_MUT] == 1 && song.octave == 0;
        oct_back();
        ok &= trk[3].p[P_LVL] == l4 && trk[2].p[P_LVL] == retired &&
              !trk[0].p[P_MUT] && song.octave == 0 && ui.layer == LAYR_LO;
        btn_up(B_LO); frame();
        bad += check("LO KNOB 2: Drums LVL; retired Knob 3 is inactive; OCT- restores levels and mutes", ok &&
                     str_eq(cur_page()->title, "NV"));
    }
    song.playing = 1; transport_req = 0;
    btn_down(B_LO); frame(); press(B_PLAY);
    ok = transport_req == 3u;
    events_block(CTL);
    ok &= song.playing && transport_req == 0u;
    btn_up(B_LO); frame();
    stop_transport();
    btn_down(B_LO); frame(); press(B_PLAY);
    ok &= transport_req == 1u;
    btn_up(B_LO); frame(); transport_req = 0;
    bad += check("LO + PLAY: RSTART playing (from the top, not stopped); stopped: PLAY", ok);
    usb.config = 0;

    /* SCL: a key is ROOT, KNOB 2 the scale, the LDs, OCT- */
    ui_power_on();
    TSL->p[P_ROOT] = 0; TSL->p[P_SCAL] = 1;                     /* C MAJ */
    lay_combo(B_SCL, black(4));                                    /* D#4 */
    ok = TSL->p[P_ROOT] == 3 && ui.layer == LAYR_SCL && !gates();
    key_up(black(4)); frame();
    key_down(white(1)); key_up(white(1)); frame();                  /* 3 */
    ok &= TSL->p[P_ROOT] == 7;
    turn(N_K2, 1);
    ok &= TSL->p[P_SCAL] == 2;
    a = leds_at(0); b2 = leds_at(250);
    ok &= ((a & b2) >> white(1)) & 1u && ((a & b2) >> white(8)) & 1u;   /* 3 4: the root, lit */
    ok &= ((a ^ b2) >> white(2)) & 1u && ((a ^ b2) >> black(4)) & 1u;   /* A, A# ( minor): blink */
    ok &= !(((a | b2) >> black(0)) & 1u);                               /* #: not in  minor, dark */
    btn_up(B_SCL); frame();
    bad += check("SCL + D#4, then 3: ROOT D#,  (latched); KNOB 2: SCL; LDs: root lit, the scale breathes", ok &&
                 TSL->p[P_ROOT] == 7 && TSL->p[P_SCAL] == 2 && ui.home);
    btn_down(B_SCL); frame(); key_down(white(4)); key_up(white(4)); frame(); turn(N_K2, 3);
    ok = TSL->p[P_ROOT] == 0 && TSL->p[P_SCAL] == 5;
    oct_back();
    btn_up(B_SCL); frame();
    bad += check("  OCT- in SCL: ROOT and SCL as the layer opened", ok && TSL->p[P_ROOT] == 7 && TSL->p[P_SCAL] == 2);

    /* DT: the engines from 3 (NNNS of them), sound loads with UNDO, NT with the dialog */
    ui_power_on();
    set_engine_of(TSL, 0); go_home(); frame();
    my_steps(TSL); song.playing = 1;
    before = *TSL;
    sync_reload = 0;
    lay_combo(B_DT, white(eng_rank(2)));             /* (the keys: the engines one can pick, engines.c eng_vis) */
    ok = TSL->eng_req == 2u && TSL->preset == 0u && ui.layer == LAYR_DT && sync_reload && !gates();
    key_up(white(eng_rank(2))); frame();
    key_down(white(1)); key_up(white(1)); frame();
    ok &= TSL->eng_req == N_M6;                    /* (3: M6, second in NN_ORDR) */
    key_down(white(LY_NT - 1u)); key_up(white(LY_NT - 1u)); frame();
    ok &= TSL->eng_req == N_DRUM;                   /* (the last key: DRUM; ADPCM, after it, has none) */
    ok &= !memcmp(TSL->step, before.step, sizeof before.step) && TSL->p[P_SLN] == before.p[P_SLN];
    btn_up(B_DT); frame();
    bad += check("DT + white key n: the n-th engine shown (M6 2nd, DRUM last), while playing; steps and LN stay", ok);
    hold(B_SAV);
    bad += check("  SAV held: UNDO back to before the layer's loads, the steps untouched",
                 TSL->eng_req == 0u && TSL->preset == before.preset && !memcmp(TSL->step, before.step, sizeof before.step));
    a = 0;
    ok = 1;
    btn_down(B_DT); frames(480);
    for (i = 0; i < LY_NT; i++) {
        key_down(white(i)); key_up(white(i)); frame();
        a += TSL->eng_req == eng_vis(i);
        ok &= eng_ok(TSL->eng_req);
    }
    btn_up(B_DT); frame();
    bad += check("  the first 13 engines in PRSTS order have their white keys from 3 (ADPCM, the 14th, only with N; never DTAL)",
                 ok && a == LY_NT && LY_NT == NN_SOWN - LUCCA_ADPCM);
    set_engine_of(TSL, 0);
    lay_combo(B_DT, white(eng_rank(3))); key_up(white(eng_rank(3))); frame();
    turn(N_K2, 1);
    ok = TSL->eng_req == 3u && TSL->preset == 1u;
    turn(N_K3, 1);
    ok &= preset_favorite();
    oct_back();
    ok &= TSL->eng_req == 0u && !memcmp(TSL->step, before.step, sizeof before.step);
    btn_up(B_DT); frame();
    bad += check("  KNOB 2: the engine's next sound, KNOB 3 AV; OCT-: the sound as the layer opened", ok && ui.home);
    btn_down(B_DT); frame(); turn(N_K1, 1);
    ok = TSL->eng_req == eng_step(0, 1);
    btn_up(B_DT); frame();
    bad += check("  KNOB 1: the next engine", ok);
    {                                                   /* #124: SAMPL's alias (1 = PANO) is not a stop on KNOB 2 */
        uint32_t tot, n, c0, c1, c2, seen = 0, alias = 0;
        set_engine_of(TSL, N_SAMPL); go_home(); frame();
        eng_list_pos(&tot);
        btn_down(B_DT); frame();
        c0 = eng_list_pos(&tot);
        turn(N_K2, 1);
        ok = TSL->preset == 2u && user_of(TSL) >= UP_SLOTS;
        c1 = eng_list_pos(&tot);
        turn(N_K2, 1);
        ok &= TSL->preset == 3u;
        c2 = eng_list_pos(&tot);
        ok &= c0 == 0u && c1 == 1u && c2 == 2u && tot >= SMP_NPRSTS - SMP_NALAS;
        apply_preset(0);
        for (n = 0; n < tot; n++) {                     /* right: every sound once, back to the first */
            turn(N_K2, 1);
            seen |= 1u << eng_list_pos(&tot);
            alias |= user_of(TSL) >= UP_SLOTS && TSL->preset == 1u;
        }
        ok &= seen == (1u << tot) - 1u && TSL->preset == 0u && user_of(TSL) >= UP_SLOTS;
        seen = 0;
        for (n = 0; n < tot; n++) {                     /* left: the same, backwards */
            turn(N_K2, -1);
            seen |= 1u << eng_list_pos(&tot);
            alias |= user_of(TSL) >= UP_SLOTS && TSL->preset == 1u;
        }
        ok &= seen == (1u << tot) - 1u && TSL->preset == 0u && !alias;
        btn_up(B_DT); frame();
        bad += check("  #124 SAMPL: KNOB 2 right PANO, LUT, SAX (No. 1 2 3), both ways round the list, never the alias", ok);
    }
    song.playing = 0;
    lay_combo(B_DT, white(LY_NT));
    ok = ui.confirm == C_NT_SOUND;
    frame();
    ok &= !ui.layer;
    key_up(white(LY_NT)); btn_up(B_DT); frame();
    ok &= ui.home && ui.confirm == C_NT_SOUND;
    TSL->p[P_0] = (int16_t)(TSL->p[P_0] + 5);
    press(B_OCTUP);
    bad += check("DT + the key after the engines: NTALZ SOUND? dialog (closes the layer, no tap); OCT+ inits", ok && !ui.confirm &&
                 msg_is("SOUND NT") && TSL->p[P_0] == NNS[eng_step(0, 1)]->presets[0].e[0]);

    /* no layer in the menu or a dialog: LO + a key plays */
    ui_power_on(); hold(B_OM);
    btn_down(B_LO); frame(); key_down(white(3)); frame();
    ok = !ui.layer && gates() > 0 && !kb_layer;
    key_up(white(3)); btn_up(B_LO); frame();
    bad += check("in the menu: no LO layer, LO + a key plays it; LO let go: no page", ok && ui.menu == 1);
    ui_power_on(); ui.confirm = C_CLAR_SQ;
    btn_down(B_SCL); frames(512);
    ok = !ui.layer;
    btn_up(B_SCL); frame();
    bad += check("in a dialog: SCL held shows no map and taps nothing", ok && ui.confirm == C_CLAR_SQ);
    /* one layer at a time: a second layer button is ignored, its keys stay notes after */
    ui_power_on();
    btn_down(B_LO); frame(); btn_down(B_DT); frame(); key_down(white(1)); frame();
    ok = ui.layer == LAYR_LO && TSL->eng_req == trk[0].eng_req && perf_solo == (1u << PROJ_TRACK_DRUMS);
    key_up(white(1)); btn_up(B_LO); frame();
    key_down(white(1)); frame();
    ok &= gates() > 0 && !ui.layer;
    key_up(white(1)); btn_up(B_DT); frame();
    bad += check("LO then DT: LO's layer; DT ignored (no layer, no page, its keys notes)", ok && ui.home);
    return bad;
}

/* bug fixes (U): one regression each */
static int test_bughunt_ui(void)
{
    int bad = 0, ok;
    /* 1: RC in NAM, the menu or a dialog: nothing (PLAY cannot stop the transport there) */
    ui_power_on();
    go_page(R_USR); ui.uslot = 3;
    press(B_OCTUP);                                     /* NAM opens */
    press(B_RC);
    bad += check("RC in NAM does nothing (no arm, no transport start); NAM stays",
                 name_on() && !song.rec && !transport_req && !song.playing);
    ui_power_on(); hold(B_OM); press(B_RC); press(B_PLAY);
    bad += check("RC in the menu does nothing (then PLAY: nothing either)", ui.menu && !song.rec && !transport_req);
    ui_power_on();
    up_ui(2, 5);
    go_page(R_USR); ui.uslot = 5; press(B_OCTUP);
    press(B_RC);
    ok = ui.confirm == C_OVR_USR && !song.rec && !transport_req;
    press(B_OCTUP);
    bad += check("RC in the OVRWRT? dialog does nothing; OCT+ then opens NAM", ok && name_on());
    {   /* 2: UNDO of a sound load on an M6 track: the track's own (edited) patch, not PTC's factory one */
        uint8_t mine[P_SZ + 1u], next[P_SZ + 1u];
        ui_power_on();
        track_select(PROJ_TRACK_DRUMS); frame();
        undo_depth++; set_engine_of(TSL, N_M6); undo_depth--;   /* (no undo copy of this) */
        frame();
        memcpy(mine, fm6_patch[PROJ_TRACK_DRUMS], sizeof mine);
        mine[0] ^= 0x15; mine[5] ^= 0x22; mine[40] ^= 0x07;   /* an edited patch (the editor, a project) */
        fm6_set_patch(1, mine);
        memcpy(mine, fm6_patch[PROJ_TRACK_DRUMS], P_SZ);
        turn(N_PRST, 1);                             /* browse one sound */
        memcpy(next, fm6_patch[PROJ_TRACK_DRUMS], P_SZ);
        hold(B_SAV);                                   /* UNDO */
        frame();
        ok = TSL->eng_req == N_M6 && !memcmp(mine, fm6_patch[PROJ_TRACK_DRUMS], P_SZ);
        hold(B_SAV);                                   /* RDO */
        frame();
        bad += check("UNDO of a sound load on M6: the track's edited patch back; RDO: the load's",
                     ok && memcmp(mine, next, P_SZ) && !memcmp(next, fm6_patch[PROJ_TRACK_DRUMS], P_SZ));
        hold(B_SAV); frame();                          /* (the edited patch again) */
        btn_down(B_DT); frames(500);                  /* DT layer: another engine, then OCT- */
        turn(N_K1, 1);
        ok = ui.layer == LAYR_DT && TSL->eng_req != N_M6;
        oct_back();
        btn_up(B_DT); frame();
        bad += check("  the DT layer's OCT- after an engine pick: M6 with the track's edited patch",
                     ok && TSL->eng_req == N_M6 && !memcmp(mine, fm6_patch[PROJ_TRACK_DRUMS], P_SZ));
    }
    {   /* 2b: a patch the editor sends between two preset loads is a new starting point: UNDO brings it back */
        uint8_t ed[P_SZ + 1u];
        ui_power_on();
        track_select(PROJ_TRACK_DRUMS); frame();
        undo_depth++; set_engine_of(TSL, N_M6); undo_depth--;
        frame();
        turn(N_PRST, 1); frame();                    /* load 1 */
        memcpy(ed, fm6_patch[PROJ_TRACK_DRUMS], sizeof ed);
        ed[0] ^= 0x15; ed[40] ^= 0x07;
        fm6_set_patch(1, ed);                           /* the editor's M6_PUT */
        memcpy(ed, fm6_patch[PROJ_TRACK_DRUMS], P_SZ);
        turn(N_PRST, 1); frame();                    /* load 2 */
        hold(B_SAV); frame();                          /* UNDO */
        bad += check("UNDO after load, editor patch, load: the editor's patch back",
                     !memcmp(ed, fm6_patch[PROJ_TRACK_DRUMS], P_SZ));
    }
    {   /* the ARP button flashes on the beat while an ARP plays (the bar's first beat longer); dark otherwise */
        uint32_t q, b, r[5];
        ui_power_on(); frame();
        b = beat_samples();
        r[0] = arp_led();                               /* no ARP playing */
        trk[2].p[P_AMOD] = 1; trk[2].nheld = 1; trk[2].held[0] = 60;
        beat_n = 1; beat_pos = 0; r[1] = arp_led();
        beat_pos = b / 3u; r[2] = arp_led();
        beat_n = 0; r[3] = arp_led();
        beat_pos = b * 3u / 4u; r[4] = arp_led();
        bad += check("ARP LD: none without an ARP; flashes on the beat, the bar's first beat longer",
                     r[0] == 2u && r[1] == 1u && r[2] == 0u && r[3] == 1u && r[4] == 0u);
        for (q = 0; q < 4u * b / 128u + 4u; q++) events_block(128);
        bad += check("  the beat counter runs (a bar of blocks wraps the beat of the bar)", beat_n < 4u && beat_pos < b);
        trk[2].p[P_AMOD] = 0; trk[2].nheld = 0;
    }
    /* 3: USR RAS asks first (RAS U02?): OCT- keeps the preset, OCT+ erases it */
    ui_power_on();
    go_page(R_USR); ui.uslot = 1;
    up_ui(2, 1);
    turn(N_K1 + 2, 1);                                 /* KNOB 3: RAS picked */
    press(B_OCTUP);
    ok = ui.confirm == C_RAS_USR && ui.confirm_trk == 1u && up_used(1);
    {
        char a[24], b[24];
        confirm_text(a, b);
        ok &= str_eq(a, "RAS U02?") && b[0];
    }
    press(B_OCTDN);
    ok &= !ui.confirm && up_used(1);
    turn(N_K1 + 2, 1); press(B_OCTUP); press(B_OCTUP);
    bad += check("USR RAS: the RAS U02? dialog; OCT- keeps the preset, OCT+ erases it",
                 ok && !ui.confirm && !up_used(1));
    turn(N_K1 + 2, 1); press(B_OCTUP);
    bad += check("  an empty slot: no dialog, MPTY SLOT", !ui.confirm && msg_is("MPTY SLOT"));
    {   /* 4: AUTOMATON (CANC's since 1.2) is not STP: no grid, no key entry, no DT clear (its knobs only) */
        uint32_t before;
        step_t s0;
        ui_power_on();
        track_select(3); frame();                       /* T4 DRUM */
        go_page(R_VNTS); frame();
        before = lane_steps(TSL, ui.lane);
        tap_key(white(2));
        bad += check("AUTOMATON on a DRUM track: no grid (title, LDs), a white key toggles no hit",
                     drum_track(TSL) && !grid_on() && !keys_mode() && lane_steps(TSL, ui.lane) == before);
        ui_power_on(); go_auto_top(); frame();
        my_steps(TSL);
        s0 = TSL->step[0];
        tap_key(white(5)); frame();
        ok = !memcmp(&s0, &TSL->step[0], sizeof s0) && ui.cursor == 0u;
        press(B_DT);
        ok &= !memcmp(&s0, &TSL->step[0], sizeof s0) && !msg_is("STP CLARD");
        ui_power_on(); go_auto_add(V_CANC, 0); frame();
        s0 = TSL->step[0];
        press(B_OCTUP);                                 /* (100 % by default: + ADD CANC, 50 %) */
        bad += check("AUTOMATON on a melodic track: a key writes no step, DT clears none; + ADD CANC the chance",
                     ok && step_chance(&TSL->step[0]) != step_chance(&s0));
        ui_power_on(); go_page(R_ROLL); frame(); song.rec = 1;   /* (#133: armed, stopped) */
        tap_key(white(5)); frame();
        bad += check("  STP still: armed, a key writes the cursor step", step_on(&TSL->step[0]) || TSL->step[0].n);
        song.rec = 0;
    }
    {   /* 5: ALORTM does nothing while a layer's button is held (as PRSTS); after it, the track again */
        int16_t r0;
        ui_power_on();
        r0 = trk[0].p[P_ROOT];
        btn_down(B_SCL); frames(500);
        turn(N_ALO, 1);
        ok = ui.layer == LAYR_SCL && song.sel == 0u;
        key_down(white(1)); frame(); key_up(white(1)); frame();   /* ROOT on T1 */
        ok &= trk[0].p[P_ROOT] != r0;
        oct_back();
        ok &= trk[0].p[P_ROOT] == r0;
        btn_up(B_SCL); frame();
        btn_down(B_DT); turn(N_ALO, 1);             /* armed, not open yet: ignored too */
        ok &= song.sel == 0u;
        btn_up(B_DT); frame(); go_home(); frame();
        turn(N_ALO, 1);
        bad += check("ALORTM ignored with a layer's button held (OCT- puts back all); then Drums",
                     ok && song.sel == PROJ_TRACK_DRUMS);
    }
    /* 6: TOOLS: each column its own ready check; nothing to do says so (not STOP TO DT) */
    ui_power_on();
    go_title("TOOLS"); frame();
    chain_defaults(&chain_config);                      /* no song rows */
    turn(N_K1 + 2, 1);                                 /* DLT ROW */
    press(B_OCTUP);
    ok = !ui.confirm && msg_is("NOTN TO DLT") && text_w(&A_S, ui.msg) <= 236 - 106;   /* (fits the header) */
    turn(N_K1 + 3, 1);                                 /* CLAR SON */
    press(B_OCTUP);
    ok &= !ui.confirm && msg_is("NOTN TO CLAR");
    track_defaults_steps(TSL);
    chain_config.count = 1; chain_config.row[0] = chain_row_of(0, 1);
    turn(N_K1, 1);                                     /* CLAR PAT on an empty track, the song with a row */
    ok &= !act_ready();
    press(B_OCTUP);
    ok &= !ui.confirm && msg_is("NOTN TO CLAR");
    turn(N_K1 + 3, 1);
    ok &= act_ready();
    press(B_OCTUP);
    bad += check("TOOLS: DLT ROW / CLAR SON / CLAR PAT with nothing there: NOTN TO ..; a song: its dialog",
                 ok && ui.confirm == C_CLAR_SON);
    /* 7: RC works in the layers, as PLAY: it arms the track (PLAY starts); the layer stays, no page */
    ok = 1;
    {
        static const uint8_t LB[4] = {B_X, B_LO, B_SCL, B_DT};
        uint32_t i;
        for (i = 0; i < 4u; i++) {
            ui_power_on();
            btn_down(LB[i]); frame();
            press(B_RC);
            ok &= song.rec == 1u && transport_req == 1u && ui.layer != 0u;
            btn_up(LB[i]); frame();
            ok &= ui.home;
        }
    }
    bad += check("RC in every layer: arms the track and starts PLAY; the layer stays, no page", ok);
    /* 8: the OCT- LD lit in the ST layers (OCT- = UNDO), OCT+ dark; X (OLD): the octave as usual */
    ok = 1;
    {
        static const uint8_t LB[3] = {B_LO, B_SCL, B_DT};
        uint32_t i;
        for (i = 0; i < 3u; i++) {
            ui_power_on();
            song.octave = 1;                            /* (outside: OCT+ lit) */
            btn_down(LB[i]); frames(500);
            ok &= layer_set_open() && oct_leds_seen(1) == 1u && oct_leds_seen(0) == 1u;
            btn_up(LB[i]); frame();
            ok &= oct_leds() == 2u;
        }
        ui_power_on();
        btn_down(B_X); frames(500);
        ok &= ui.layer == LAYR_X && oct_leds() == 0u;
        btn_up(B_X); frame();
    }
    bad += check("ST layers: the OCT- LD lit (UNDO), OCT+ dark; after: the octave; X: the octave", ok);
    /* 9: no "OLD [DT] QUCK" over NAM (DT tapped on USR / PROJCT renames) */
    ui_power_on();
    layer_seen = 0;
    up_ui(2, 0);
    go_page(R_USR); ui.uslot = 0; frame();
    ui.msg_t = 0;
    press(B_DT);
    ok = name_on() && !msg_is("OLD [DT] QUCK");
    ui_power_on();
    layer_seen = 0;
    press(B_DT);
    bad += check("DT tap = RNAM on USR: no layer hint over NAM (elsewhere the hint as before)",
                 ok && msg_is("OLD [DT] QUCK"));
    return bad;
}

/* the chord keys on the device (chord.c): SCL tapped again is the CORD page, KNOB 1 CRD, KNOB 2 VOC, the graph
 * names the last chord (MONO gray); a sound load keeps them; the SCL layer's KNOB 3 / 4 are CRD / VOC, OCT-
 * puts them back */
static int test_chord_page(void)
{
    int bad = 0, ok;
    track_t *t;
    ui_power_on();
    t = TSL;
    t->p[P_VOC] = V_POLY;
    go_home(); frame();
    press(B_SCL); frames(400);
    ok = str_eq(cur_page()->title, "SCL");
    press(B_SCL); frames(400);
    ok &= str_eq(cur_page()->title, "CORD") && cur_page()->graph == R_CORD && cur_page()->fam == AM_SCL;
    bad += check("SCL tapped again: the CORD page (CRD VOC, the chord graph)", ok && cur_page()->id[0] == P_CRD &&
                 cur_page()->id[1] == P_VOC);
    memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
    bad += check("  CRD O: the page says what to do, MONO gray", screen_gray());
    turn(N_K1, 1); frame();
    turn(N_K2, 1); frame();
    bad += check("  KNOB 1: CRD DA3, KNOB 2: VOC OPN", t->p[P_CRD] == C_DA3 && t->p[P_VOC] == VC_OPN);
    key_down(7); frame();                                          /* C4 in C (SCAL CR: the major of C) */
    ok = gates() == 3u && chord_last[song.sel].root == 60;
    memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
    ok &= screen_gray();
    key_up(7); frame();
    bad += check("  a key plays the chord, the graph shows it (C), MONO gray", ok && !gates());
    t->p[P_CRD] = C_MN7; t->p[P_VOC] = VC_BASS;
    apply_preset_to(t, 1);
    bad += check("  a sound load keeps CRD and VOC (SCL settings)", t->p[P_CRD] == C_MN7 && t->p[P_VOC] == VC_BASS);
    set_engine_of(t, N_DRUM); t->engine = t->eng_req; frame();
    memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
    bad += check("  a kit (DRUM): the page says so, MONO gray", chord_kit(t) && screen_gray());
    ui_power_on();
    t = TSL;
    t->p[P_CRD] = C_O; t->p[P_VOC] = VC_CLOS;
    go_home(); frame();
    btn_down(B_SCL); frames(800);
    ok = ui.layer == LAYR_SCL;
    turn(N_K3, 2); frame();
    turn(N_K4, 1); frame();
    ok &= t->p[P_CRD] == C_DA7 && t->p[P_VOC] == VC_OPN && t->p[P_QUANT] == 0 && t->p[P_TRANS] == 0;
    turn(N_K1, 2); frame();
    ok &= t->p[P_ROOT] == 2;
    oct_back();
    btn_up(B_SCL); frame();
    bad += check("SCL layer: KNOB 1 ROOT, 3 CRD, 4 VOC (QNT TRN untouched); OCT- puts them back", ok &&
                 t->p[P_CRD] == C_O && t->p[P_VOC] == VC_CLOS && t->p[P_ROOT] == 0 && ui.home);
    btn_down(B_SCL); frames(800);
    memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
    ok = screen_gray();
    btn_up(B_SCL); frame();
    bad += check("  its map and cards MONO gray", ok);
    return bad;
}

/* the STP page's piano roll (ui_graph.c graph_roll), read back from the screen: per column the rows whose centre
 * pixel (the bar's middle, x + 6) is a bar colour, against the notes the step sounds (its own; a T: the note
 * before's; a RST: none) */
static int pr_is_bar(uint32_t x, uint32_t y)
{
    uint16_t c = swap16(host_screen[y * 240u + x]);
    return c == T_TM || c == T_ACCNT || c == T_TXT;
}
static int pr_columns_match(const track_t *t, uint32_t *nbars)
{
    uint32_t i, r, j, len = (uint32_t)t->p[P_SLN], base = ui.bank * 16u;
    int ok = 1;
    for (i = 0; i < 16u && base + i < len; i++) {
        uint32_t want = 0, got = 0, s = pr_src(t, base + i, len);
        for (j = 0; s < NSTP && j < 4u + NLAN; j++) {
            int32_t n = pr_note(&t->step[s], j), rr = (int32_t)proll.lo + PR_ROWS - 1 - n;
            if (n >= 0 && rr >= 0 && rr < PR_ROWS) want |= 1u << rr;
        }
        for (r = 0; r < PR_ROWS; r++)
            if (pr_is_bar((uint32_t)(PR_X0 + (int32_t)i * PR_CW + 6), Y_RAP + PR_Y0 + r * PR_R + 2u)) got |= 1u << r;
        if (got != want) {
            printf("ui:   roll column %u: rows %05x drawn, %05x wanted\n", base + i, got, want);
            ok = 0;
        }
        for (r = 0; r < PR_ROWS; r++) *nbars += (got >> r) & 1u;
    }
    return ok;
}
/* 1.2, Discussion #133: step recording on SQ > STP. Not armed, the keys only play (being on SQ writes nothing);
 * RC there arms step recording without starting the transport; armed and stopped a key (keys held together: a
 * chord) writes the cursor step and letting go moves the cursor on one step, wrapping inside LN; PLAY records live
 * (at the play head, not the cursor). The DRUM grid keeps its own keys (white keys = steps, RC starts PLAY) */
static int test_step_rec(void)
{
    int bad = 0, ok;
    track_t *t;
    step_t before[NSTP];
    ui_power_on();
    t = TSL;
    t->p[P_VOC] = V_POLY;
    track_defaults_steps(t);
    go_page(R_ROLL);
    cursor_set(3);
    frame();
    memcpy(before, t->step, sizeof before);
    key_down(7); frame();
    ok = kb_chn[7] != 0u;                                             /* it sounds */
    key_up(7); frame();
    ok &= !memcmp(before, t->step, sizeof before) && ui.cursor == 3u && !song.rec && !transport_req;
    bad += check("#133 STP, not armed, stopped: a key sounds, writes nothing, the cursor stays", ok);
    song.playing = 1;
    key_down(7); frame(); key_up(7); frame();
    song.playing = 0;
    bad += check("#133 STP, not armed, playing: nothing written either", !memcmp(before, t->step, sizeof before) &&
                 ui.cursor == 3u);
    song.rec = 2u;                                                    /* T2 armed, T1 selected */
    key_down(7); frame(); key_up(7); frame();
    bad += check("#133 another track armed: the selected track's STP writes nothing",
                 !memcmp(before, t->step, sizeof before) && ui.cursor == 3u);
    song.rec = 0;
    press(B_RC);
    bad += check("#133 RC on STP arms step recording: stopped, KYS WRT STPS",
                 song.rec == 1u && !transport_req && !song.playing && !seq_counting() && msg_is("KYS WRT STPS"));
    key_down(7); frame();
    ok = t->step[3].n == 1u && t->step[3].note[0] == kb_map(t, 7) && t->step[3].time == ST_NOT && ui.cursor == 3u;
    key_up(7); frame();
    ok &= ui.cursor == 4u && !memcmp(before, t->step, 3u * sizeof before[0]) &&
          !memcmp(before + 4, t->step + 4, (NSTP - 4u) * sizeof before[0]);
    bad += check("#133 armed, stopped: a key writes its note into the cursor step (only), letting go moves on one", ok);
    key_down(7); frame(); key_down(11); frame(); key_down(14); frame();
    ok = t->step[4].n == 3u && ui.cursor == 4u;
    key_up(7); frame();
    ok &= ui.cursor == 4u;                                            /* (two keys still down: the step stays open) */
    key_up(11); key_up(14); frame();
    ok &= ui.cursor == 5u && t->step[4].note[0] == kb_map(t, 7) && t->step[4].note[1] == kb_map(t, 11) &&
          t->step[4].note[2] == kb_map(t, 14);
    bad += check("#133 keys held together: one chord step (POLY), the cursor moves on once all are up", ok);
    t->p[P_VOC] = V_MONO;
    key_down(7); frame(); key_down(9); frame(); key_up(7); key_up(9); frame();
    bad += check("#133 MONO: one note, the last key", t->step[5].n == 1u && t->step[5].note[0] == kb_map(t, 9) &&
                 ui.cursor == 6u);
    t->p[P_SLN] = 8;
    cursor_set(7);
    frame();
    key_down(9); frame(); key_up(9); frame();
    bad += check("#133 the last step of LN 8: written, the cursor wraps to step 1", t->step[7].n == 1u && ui.cursor == 0u);
    cursor_set(4);                                                    /* (an empty step, away from the play head) */
    step_clear(&t->step[4]);
    frame();
    press(B_PLAY);
    events_block(CTL);
    ok = song.playing && live_rec_sel() && t->seq_idx < 2u;
    key_down(7); frame(); key_up(7); frame();
    ok &= ui.cursor == 4u && !t->step[4].n && !t->step[4].hit && (t->step[0].n || t->step[1].n);
    bad += check("#133 PLAY with the track armed: live recording at the play head (the cursor and its step stay)", ok);
    stop_transport();
    press(B_RC);                                                     /* disarm: the keys only play again */
    memcpy(before, t->step, sizeof before);
    key_down(7); frame(); key_up(7); frame();
    bad += check("#133 RC again disarms: the keys only play, nothing written",
                 !song.rec && !memcmp(before, t->step, sizeof before) && ui.cursor == 4u);
    /* the DRUM grid as before: white keys are the steps (armed or not), RC from stop starts PLAY */
    ui_power_on();
    t = TSL;
    set_engine_of(t, N_DRUM);
    t->engine = t->eng_req;
    go_page(R_ROLL);
    frame();
    tap_key(key_at(0, 4));
    ok = grid_on() && t->step[4].hit != 0u;
    press(B_RC);
    ok &= song.rec == 1u && transport_req == 1u && msg_is("LAN KYS RCORD");
    transport_req = 0;                                                /* (armed, still stopped) */
    tap_key(key_at(0, 6));
    tap_key(key_at(0, 4));
    ok &= t->step[6].hit != 0u && !t->step[4].hit && ui.cursor == 4u;
    bad += check("#133 the DRUM grid unchanged: white keys toggle steps armed or not, RC from stop starts PLAY", ok);
    song.rec = 0;
    return bad;
}

/* 1.2: MNU > CONTROL > STP PRVW (Discussion #169) and CORD NTRY (#155), MNU > DSPLAY > SCOP (#165; its sound
 * path: click_test.c). very new setting 0 by default (today's behaviour), a bit of its own byte */
static uint32_t gated(const track_t *t, uint32_t note)   /* voices of t sounding note with their gate on */
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOC; i++)
        n += t->v[i].active && t->v[i].gate && (note > 127u || t->v[i].note == note);
    return n;
}
static void blocks(uint32_t n) { while (n--) events_block(CTL); }
static void tap_k(uint32_t k) { key_down(k); frame(); key_up(k); frame(); }
static int test_step_preview_chord_entry(void)
{
    int bad = 0, ok;
    track_t *t;
    step_t before[NSTP];
    uint32_t i, rec0, mc0;
    ui_power_on();
    ok = !ui_prefs2 && !menu_get(M_SCOP) && !menu_get(M_PRVW) && !menu_get(M_CADD) && !scope_mix &&
         str_eq(menu_vname(M_SCOP, 0), "OUT") && str_eq(menu_vname(M_SCOP, 1), "MX") &&
         str_eq(menu_vname(M_PRVW, 1), "ON") && str_eq(menu_vname(M_CADD, 0), "OLD") &&
         str_eq(menu_vname(M_CADD, 1), "ADD") && M_TAB[M_SCOP] == MTAB_DSPLAY && M_TAB[M_PRVW] == MTAB_CONTROL &&
         M_TAB[M_CADD] == MTAB_CONTROL;
    menu_put(M_SCOP, 1); ok &= ui_prefs2 == 1u && scope_mix && !ui_prefs && !(ui_rec_prefs & 0x40u);
    menu_put(M_PRVW, 1); menu_put(M_CADD, 1); ok &= ui_prefs2 == 7u;
    menu_put(M_SCOP, 0); menu_put(M_PRVW, 0); menu_put(M_CADD, 0); ok &= !ui_prefs2 && !scope_mix;
    bad += check("1.2 MNU: SCOP OUT / MX, STP PRVW O / ON, CORD NTRY OLD / ADD: 0 by default, a bit each", ok);

    /* STP PRVW */
    t = TSL;
    t->p[P_VOC] = V_POLY;
    track_defaults_steps(t);
    for (i = 0; i < NSTP; i++) step_clear(&t->step[i]);
    t->step[3] = (step_t){{60, 64}, 2, ST_NOT, 0, 100};
    t->step[4] = (step_t){{67}, 1, ST_NOT, 0, 100};
    t->step[4].probability = 101;                       /* (chance 0: the preview plays it all the same) */
    go_page(R_ROLL);
    cursor_set(2);
    frame();
    memcpy(before, t->step, sizeof before);
    rec0 = song.rec; mc0 = motion.count;
    turn(N_K1, 1);
    blocks(2);
    ok = ui.cursor == 3u && !aud_req && !gated(t, 128u);
    bad += check("STP PRVW O (the default): moving the cursor sounds nothing", ok);
    menu_put(M_PRVW, 1);
    turn(N_K1, 1);
    ok = ui.cursor == 4u && aud_req;
    blocks(1);
    ok &= gated(t, 67) == 1u && gated(t, 128u) == 1u && !aud_req;
    turn(N_K1, -1);
    blocks(1);
    ok &= ui.cursor == 3u && gated(t, 60) && gated(t, 64) && !gated(t, 67);
    blocks(div_samples(2) / CTL + 2u);
    ok &= !gated(t, 128u);
    bad += check("STP PRVW ON: KNOB 1 to a step sounds it once on the track (a chord whole; chance not rolled), a 1/16 at AT", ok);
    turn(N_PRST, 1);
    blocks(1);
    ok = ui.cursor == 4u && gated(t, 67) == 1u;
    blocks(div_samples(2) / CTL + 2u);
    turn(N_K1, -3);                                    /* (an empty step: nothing) */
    blocks(1);
    ok &= ui.cursor == 1u && !gated(t, 128u);
    bad += check("STP PRVW: PRSTS moves the cursor too and sounds it; an empty step sounds nothing", ok);
    ok = !memcmp(before, t->step, sizeof before) && song.rec == rec0 && motion.count == mc0 && !song.playing;
    bad += check("STP PRVW never writes: the steps, the arming and the motion as they were", ok);
    song.playing = 1;
    turn(N_K1, 2);
    ok = ui.cursor == 3u && !aud_req;
    aud_req = (uint16_t)(3u << 8 | 1u);                 /* (one asked for just before PLAY: dropped) */
    blocks(1);
    ok &= !aud_req && !gated(t, 60);
    song.playing = 0;
    blocks(div_samples(2) / CTL + 2u);
    song.rec = 1u;                                      /* armed: step recording, stopped: it sounds */
    turn(N_K1, 1);
    blocks(1);
    ok &= ui.cursor == 4u && gated(t, 67) == 1u && !memcmp(before, t->step, sizeof before);
    blocks(div_samples(2) / CTL + 2u);
    tap_k(7);                                           /* step entry's moving on (OLD): no preview */
    blocks(1);
    ok &= ui.cursor == 5u && t->step[4].note[0] == kb_map(t, 7) && !aud_req;
    song.rec = 0;
    bad += check("STP PRVW: not while playing (live recording included); armed and stopped it sounds; step entry's move does not", ok);
    /* the DRUM grid: KNOB 1 STP sounds the step's hits */
    ui_power_on();
    menu_put(M_PRVW, 1);
    t = TSL;
    set_engine_of(t, N_DRUM);
    t->engine = t->eng_req;
    go_page(R_ROLL);
    frame();
    tap_key(key_at(0, 2));                              /* a hit at step 3 (the selected lane) */
    blocks(div_samples(2) / CTL + 2u);
    for (i = 0; i < NVOC; i++) t->v[i].active = 0;
    cursor_set(1);
    memcpy(before, t->step, sizeof before);
    turn(N_K1, 1);
    ok = grid_on() && ui.cursor == 2u && aud_req && t->step[2].hit;
    blocks(1);
    for (i = 0, mc0 = 0; i < NVOC; i++) mc0 += t->v[i].active;
    ok &= mc0 >= 1u && !memcmp(before, t->step, sizeof before);
    bad += check("STP PRVW on the DRUM grid: KNOB 1 to a step sounds its hits, writes nothing", ok);
    menu_put(M_PRVW, 0);

    /* CORD NTRY ADD */
    ui_power_on();
    menu_put(M_CADD, 1);
    t = TSL;
    t->p[P_VOC] = V_POLY;
    track_defaults_steps(t);
    for (i = 0; i < NSTP; i++) step_clear(&t->step[i]);
    t->step[5] = (step_t){{50}, 1, ST_NOT, 0, 100};
    go_page(R_ROLL);
    cursor_set(3);
    frame();
    press(B_RC);
    ok = song.rec == 1u && !transport_req && !song.playing && msg_is("KYS ADD TO STP");
    bad += check("#155 CORD NTRY ADD: RC on STP arms step recording, KYS ADD TO STP", ok);
    tap_k(7);
    ok = t->step[3].n == 1u && t->step[3].note[0] == kb_map(t, 7) && t->step[3].time == ST_NOT && ui.cursor == 3u;
    tap_k(11); tap_k(14);
    ok &= t->step[3].n == 3u && t->step[3].note[1] == kb_map(t, 11) && t->step[3].note[2] == kb_map(t, 14) && ui.cursor == 3u;
    tap_k(16); tap_k(18);
    ok &= t->step[3].n == 4u && t->step[3].note[3] == kb_map(t, 16) && ui.cursor == 3u;   /* (a 5th: no room) */
    bad += check("#155 ADD: keys one after another build the cursor step's chord (up to 4), the cursor stays", ok);
    tap_k(11);
    ok = t->step[3].n == 3u && t->step[3].note[0] == kb_map(t, 7) && t->step[3].note[1] == kb_map(t, 14) &&
         t->step[3].note[2] == kb_map(t, 16) && ui.cursor == 3u;
    tap_k(18);
    ok &= t->step[3].n == 4u && t->step[3].note[3] == kb_map(t, 18);
    bad += check("#155 ADD: a key whose note is there takes it out (the others keep their order); then there is room", ok);
    turn(N_K1, 2);
    tap_k(9);
    ok = ui.cursor == 5u && t->step[5].n == 2u && t->step[5].note[0] == 50u && t->step[5].note[1] == kb_map(t, 9) &&
         t->step[3].n == 4u && !t->step[4].n;
    tap_k(9);
    ok &= t->step[5].n == 1u && t->step[5].note[0] == 50u && t->step[5].time == ST_NOT;
    turn(N_K1, -1);
    tap_k(9); tap_k(9);
    ok &= ui.cursor == 4u && !t->step[4].n && t->step[4].time == ST_RST;
    bad += check("#155 ADD: KNOB 1 moves on; a written step gets notes beside its own; the last one out leaves a RST", ok);
    t->step[6].time = ST_T;
    turn(N_K1, 2);
    tap_k(7);
    ok = ui.cursor == 6u && t->step[6].time == ST_NOT && t->step[6].n == 1u;
    t->p[P_VOC] = V_MONO;
    turn(N_K1, 1);
    tap_k(7); tap_k(9);
    ok &= ui.cursor == 7u && t->step[7].n == 1u && t->step[7].note[0] == kb_map(t, 9);
    tap_k(9);
    ok &= !t->step[7].n;
    bad += check("#155 ADD: a T step becomes a note step; MONO keeps one note (another key replaces it, the same takes it out)", ok);
    t->p[P_VOC] = V_POLY;
    turn(N_K1, 1);
    key_down(7); frame(); key_down(11); frame();       /* keys held together: each adds */
    key_up(7); key_up(11); frame();
    ok = ui.cursor == 8u && t->step[8].n == 2u;
    press(B_DT);
    ok &= !t->step[8].n && ui.cursor == 9u;             /* (DT still clears the step and moves on) */
    bad += check("#155 ADD: keys held together add each; DT clears the step and moves on as before", ok);
    song.rec = 0;
    memcpy(before, t->step, sizeof before);
    tap_k(7);
    bad += check("#155 ADD, not armed: the keys only play, nothing written", !memcmp(before, t->step, sizeof before));
    menu_put(M_CADD, 0);
    return bad;
}

static int test_piano_roll(void)
{
    int bad = 0, ok;
    uint32_t i, nb = 0, lo0, steps = 0;
    track_t *t;
    ui_power_on();
    t = TSL;
    load_pat16(t, PATTRNS[0].note, PATTRNS[0].flags);               /* ACD: A2..A3, ties, accents, slides */
    t->p[P_ROOT] = 9; t->p[P_SCAL] = 2;
    go_page(R_ROLL); ui.cursor = 0; ui.bank = 0;
    memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
    ok = pr_columns_match(t, &nb);
    bad += check("piano roll: ACD's bars drawn at their notes' rows, ties carried, rests empty", ok && nb >= 10u);
    bad += check("  the view holds the page's notes (A2..A3 in 21 rows), MONO gray", proll.lo <= 45 && proll.lo + PR_ROWS - 1 >= 57 &&
                 screen_gray());
    t->p[P_VOC] = V_POLY;                                           /* chords: up to 4 bars in a column */
    for (i = 0; i < 16u; i += 4u) {
        step_t *s = &t->step[i];
        s->time = ST_NOT; s->n = 4; s->note[0] = 57; s->note[1] = 60; s->note[2] = 64; s->note[3] = 67;
        t->step[i + 1u].time = ST_T;
    }
    nb = 0;
    memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
    bad += check("  4-note chords stacked, their ties carry all four", pr_columns_match(t, &nb));
    for (i = 0; i < NSTP; i++) {                                     /* LN 32, page 2 */
        step_clear(&t->step[i]);
        if (i >= 16u && i % 2u == 0u) { t->step[i].time = ST_NOT; t->step[i].n = 1; t->step[i].note[0] = (uint8_t)(72 + i % 7u); }
    }
    t->p[P_SLN] = 32; cursor_set(18);
    nb = 0;
    memset(host_screen, 0, sizeof host_screen); ui.force = 1; ui_draw();
    bad += check("  LN 32, the cursor on page 2: its 16 steps drawn", ui.bank == 1u && pr_columns_match(t, &nb) && nb == 8u);
    lo0 = proll.lo;                                                   /* two octaves up: the view follows in steps */
    for (i = 16; i < 32u; i++) if (t->step[i].n) t->step[i].note[0] += 24;
    for (i = 0; i < 20u && proll.lo != lo0 + 24u; i++) { frame(); steps++; }
    bad += check("  notes moved two octaves: the view follows over frames (not at once), then rests",
                 proll.lo == lo0 + 24u && steps >= 3u && steps < 20u);
    {
        uint32_t sig = ui.graph_sig;
        frame(); frame();
        bad += check("  nothing changed: the graph is not drawn again", ui.graph_sig == sig);
    }
    nb = 0;
    bad += check("  after the follow the bars match again", pr_columns_match(t, &nb));
    song.rec = 1;                                                     /* (#133: armed, the key writes the step) */
    key_down(7); frames(200);                                         /* a key held: its row lit on the strip */
    {
        int32_t r = (int32_t)proll.lo + PR_ROWS - 1 - (int32_t)kb_chord[7][0];
        uint16_t c = r >= 0 && r < PR_ROWS ? swap16(host_screen[(Y_RAP + PR_Y0 + (uint32_t)r * PR_R + 1u) * 240u + PR_KX + 7]) : 0;
        bad += check("  a key held: its row on the keyboard strip is the accent", kb_chn[7] && c == T_ACCNT);
    }
    key_up(7); frames(100);
    song.rec = 0;
    return bad;
}

/* bug fixes, second round (U) */
static uint32_t accent_in(int32_t x0, int32_t y0, int32_t x1, int32_t y1)
{
    uint32_t n = 0;
    int32_t x, y;
    uint16_t a = (uint16_t)((T_ACCNT >> 8) | (T_ACCNT << 8));
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            n += host_screen[y * 240 + x] == a;
    return n;
}
static int test_bughunt_ui2(void)
{
    int bad = 0;
    uint32_t i;
    {   /* 1. a layer button pressed under a dialog and still held after it closes: dead, its keys stay notes */
        static const uint32_t BTN[2] = {B_X, B_LO};
        for (i = 0; i < 2u; i++) {
            uint32_t k = white(0), ok;
            ui_power_on(); TSL->p[P_VOC] = V_POLY;
            go_home(); frame();
            confirm_open(C_CLAR_SQ, 0); frame();
            btn_down(BTN[i]); frame(); frames(100);
            btn_down(B_OCTDN); frame(); btn_up(B_OCTDN); frame();   /* the dialog closes, the button still held */
            frames(800);
            ok = !ui.confirm && (ui.ly_t0 & LY_DAD) && !ui.layer && !kb_mask && !perf_mask;
            key_down(k); frame();
            ok = ok && kb_note[k] != KB_SLNT && gates() == 1u && !((kb_layer >> k) & 1u) && !perf_held && !ui.layer;
            key_up(k); frame();
            btn_up(BTN[i]); frame();
            bad += check(i ? "dead LO held from a dialog: no map, the key plays a note"
                           : "dead X held from a dialog: no map, the key plays a note, no effect", ok);
        }
    }
    {   /* 2. STP entry with CRD on writes what the key sounds, as live recording does */
        static const uint32_t KY[2] = {7u, 8u};                      /* C4, C#4 (out of C major) */
        uint32_t v, j, ok = 1;
        for (v = 0; v < 2u; v++)
            for (j = 0; j < 2u; j++) {
                track_t *t;
                step_t e, r;
                ui_power_on(); t = TSL; t->p[P_VOC] = v ? V_MONO : V_POLY; t->p[P_CRD] = C_DA3; t->p[P_SCAL] = 1;
                track_defaults_steps(t); go_page(R_ROLL); cursor_set(0); frame(); song.rec = 1;   /* (#133: armed) */
                key_down(KY[j]); frame();
                e = t->step[0];
                key_up(KY[j]); frame(); song.rec = 0;
                ok &= e.n == (v ? 1u : 3u) && e.note[0] == 60u && (v || (e.note[1] == 64u && e.note[2] == 67u));
                ui_power_on(); t = TSL; t->p[P_VOC] = v ? V_MONO : V_POLY; t->p[P_CRD] = C_DA3; t->p[P_SCAL] = 1;
                track_defaults_steps(t); go_home(); frame();
                song.rec = 1; song.playing = 1; t->seq_idx = 3; t->seq_pos = 0;
                fm1_in.notes = 1u << KY[j]; keyboard_block();
                r = t->step[3];
                fm1_in.notes = 0; keyboard_block();
                song.rec = 0; song.playing = 0;
                ok &= r.n == e.n && !memcmp(r.note, e.note, e.n);
            }
        bad += check("STP entry with CRD: POLY the chord, MONO its root, as live recording writes", ok);
    }
    {   /* 3. MXR: the knob just turned is the one drawn in the accent (K1 LVL, K2 PAN, K3 RV, K4 the MUT badge) */
        uint32_t k, a[4][4], ok = 1;
        for (k = 0; k < 4u; k++) {
            int32_t X = CARD_X(0), Y = Y_RAP;
            ui_power_on();
            settings.palette = 1; palette_set(1);
            go_page(R_TRK); frame(); frame();
            turn(N_K1 + k, 1);                                       /* (K4 right: MUT on, its badge shown) */
            ui.force = 1; frame();
            a[k][0] = accent_in(X + 4, Y + 37, X + 38, Y + 71);       /* LVL */
            a[k][1] = accent_in(X + 3, Y + 84, X + 28, Y + 115);      /* PAN */
            a[k][2] = accent_in(X + 30, Y + 84, X + 55, Y + 115);     /* RV */
            a[k][3] = accent_in(X + 22, Y + 4, X + 56, Y + 20);       /* the MUT badge */
        }
        for (k = 0; k < 4u; k++) {
            uint32_t j;
            for (j = 0; j < 4u; j++)
                ok &= j == k ? a[k][j] > 0u : a[k][j] == 0u;
        }
        bad += check("MXR: K1..K4 light LVL / PAN / RV / the MUT badge, nothing else", ok);
    }
    {   /* 4. renaming the slot the music came from renames the music: the next SAV prefills the new name */
        char pn[16];
        uint32_t ok;
        ui_power_on();
        go_page(R_SLOTS); song.g[_SLOT] = 2;
        project_save_as(1, "OLD");
        project_save_as(2, "OTR");
        project_load(1); frame();
        ok = str_eq(proj_name, "OLD");
        project_rename(2, "LS");
        ok &= str_eq(proj_name, "OLD");                               /* another slot: the music's name stays */
        press(B_DT);                                                /* rename B on the slot list */
        while (nm.len) { nm_do(NB_DL); }
        nm_white(13); frames(900);
        str_cpy(nm.s, "NW", sizeof nm.s); nm.len = nm.cur = 3; nm.key = 0;
        press(B_OCTUP);
        project_name(1, pn);
        ok &= str_eq(pn, "NW") && str_eq(proj_name, "NW");
        turn(N_K4, 1); press(B_OCTUP);                               /* SAV to B: OVRWRT? */
        press(B_OCTUP);                                               /* YS: NAM */
        ok &= name_on() && str_eq(nm.s, "NW");
        press(B_OCTDN);
        bad += check("rename of the loaded slot: the music's name follows, SAV prefills it", ok);
    }
    {   /* 5. NAM: PLAY stops a transport started meanwhile (so the name can be saved), never starts it; RC ignored */
        uint32_t ok;
        ui_power_on(); go_page(R_USR); ui.uslot = 3; press(B_OCTUP);
        ok = name_on();
        press(B_PLAY); frame();
        ok &= !transport_req && !song.playing && name_on();          /* stopped: PLAY starts nothing */
        press(B_RC); frame();
        ok &= !song.rec && !transport_req && name_on();
        song.playing = 1;                                             /* an external MD Start / the editor */
        press(B_OCTUP);
        ok &= name_on() && msg_is("STOP TO SAV");
        press(B_RC); frame();
        ok &= !song.rec && !transport_req;
        press(B_PLAY); frame();
        ok &= transport_req == 2u && name_on();                       /* PLAY stops it, NAM stays */
        stop_transport();
        press(B_OCTUP);
        ok &= !name_on() && up_used(3);
        bad += check("NAM: PLAY stops a running transport (never starts), RC ignored, then OCT+ saves", ok);
    }
    {   /* 6. the piano roll's lowest C name ("C-1") stays inside the panel: nothing drawn left of x 3 */
        uint32_t p, x, y, out = 0;
        uint16_t bg;
        for (p = 0; p < NPALTTS; p++) {
            track_t *t;
            uint8_t lo = 0, hi = 127;
            ui_power_on(); t = TSL; track_defaults_steps(t); t->p[P_SLN] = 16;
            settings.palette = (uint8_t)p; palette_set(p);
            t->step[0].time = t->step[5].time = ST_NOT; t->step[0].n = t->step[5].n = 1;
            t->step[0].note[0] = lo; t->step[5].note[0] = hi;
            go_page(R_ROLL); cursor_set(0); ui.force = 1; frame(); frame();
            bg = (uint16_t)((T_B >> 8) | (T_B << 8));
            for (y = Y_RAP; y < Y_RAP + _RAP; y++)
                for (x = 0; x < 3u; x++)
                    out += host_screen[y * 240u + x] != bg;
        }
        bad += check("piano roll: the C-1 label stays inside the panel (every palette)", !out);
    }
    {   /* 7. DT: NT is drawn in the cell after the engines, and that cell's white key is the one that inits */
        uint32_t p, ok = LY_NT == 13u + LUCCA_M4 && LY_CLAN < 16u;   /* (layer_edit: NT where it was before 1.8) */
        for (p = LY_NT; p < 16u; p++) {
            ui_power_on(); go_home(); frame();
            btn_down(B_DT); key_down(white(p)); frame(); frames(50);
            ok &= (ui.confirm == C_NT_SOUND) == (p == LY_NT);
            key_up(white(p)); btn_up(B_DT); frame();
        }
        bad += check("DT: NT's map cell (after the engines) and its key agree", ok);
    }
    return bad;
}

#ifndef U_TST_NO_MAN
/* L is a sparse face (tools/gen_aa_font.py L_CARS): every string drawn in it has all its glyphs */
static int test_large_face(void)
{
    static const char *const XD[] = {"LUCCA", "0123456789"};   /* main.c, ui_menu.c; ui_draw.c draw_uboot */
    uint32_t i, missing = 0;
    const char *s;
    for (i = 0; i < NB + N + 2u; i++)                              /* ui_input.c setup_show: the control names */
        for (s = i < NB ? B_NAM[i] : i < NB + N ? _NAM[i - NB] : XD[i - NB - N]; *s; s++)
            missing += glyph_at(&A_L, (uint8_t)*s) < 0;
    return check("the L face holds every glyph of the strings drawn in it", !missing);
}

#if LUCCA_M4
/* The DTAL algorithm charts (ui_graph.c M_CLL / M_MOD) against the DSP: src/eng_digital.c's switch (alg)
 * in digital_render_legacy and digital_render_custom, written out here as "source>destination" routes and the
 * operators mixed to the output. Op 4's feedback is on every algorithm (drawn always). Also: the carriers sit
 * on the bottom row and only they, a modulator one row above what it modulates, no two operators in a cell,
 * every operator heard, and the eight charts distinct. */
static int test_fm_charts(void)
{
    static const char *const DSP[8][2] = {
        {"4>3 3>2 2>1", "1"},          /* o3 = op(o4), o2 = op(o3), s = op(o2) */
        {"3>2 4>2 2>1", "1"},          /* o2 = op((o3 + o4) / 2), s = op(o2) */
        {"3>2 2>1 4>1", "1"},          /* o2 = op(o3), s = op((o2 + o4) / 2) */
        {"4>3 2>1 3>1", "1"},          /* o3 = op(o4), s = op((o2 + o3) / 2) */
        {"4>3 2>1", "13"},             /* o3 = op(o4), o1 = op(o2), s = (o1 + o3) / 2 */
        {"4>1 4>2 4>3", "123"},        /* o1, o2, o3 = op(o4), s = (o1 + o2 + o3) / 3 */
        {"4>3", "123"},                /* o3 = op(o4), s = (o1 + o2 + o3) / 3 */
        {"", "1234"}};                 /* s = (o1 + o2 + o3 + o4) / 4 */
    uint32_t a, b, k, j, routes = 1, layout = 1, distinct = 1;
    for (a = 0; a < 8u; a++) {
        uint32_t want = 0, car = 0, ok = 1;
        const char *s;
        for (s = DSP[a][0]; *s; s++)
            if (*s == '>') want |= 1u << (4u * (uint32_t)(s[1] - '1') + (uint32_t)(s[-1] - '1'));
        for (s = DSP[a][1]; *s; s++) car |= 1u << (*s - '1');
        if (M_MOD[a] != want) { printf("ui: algorithm %u: routes %04x, the DSP %04x\n", a + 1u, M_MOD[a], want); routes = 0; }
        for (k = 0; k < 4u; k++) {
            uint32_t row = M_CLL[a][k] >> 4, outs = 0;
            if ((row == 0u) != ((car >> k) & 1u)) ok = 0;
            for (j = 0; j < 4u; j++) {
                if (j != k && M_CLL[a][j] == M_CLL[a][k]) ok = 0;
                if (M_MOD[a] >> (4u * j + k) & 1u) { outs++; if (row != (M_CLL[a][j] >> 4) + 1u) ok = 0; }
            }
            if (!outs && !((car >> k) & 1u)) ok = 0;
        }
        if (!ok) { printf("ui: algorithm %u: the chart's layout is off\n", a + 1u); layout = 0; }
        for (b = 0; b < a; b++)
            if (M_MOD[a] == M_MOD[b] && !memcmp(M_CLL[a], M_CLL[b], 4)) distinct = 0;
    }
    return check("DTAL charts: the 8 algorithms' routes and carriers equal eng_digital.c's", routes) +
           check("DTAL charts: carriers on the bottom row, modulators a row up, one per cell, distinct", layout && distinct);
}
#endif

/* The M6 algorithm charts (ui_graph.c graph_fm6: M6_CLL, its routes fm6_routes and feedback operator
 * fm6_fb_op read from fm6_core.c M6_AL) against the 32 algorithms of 6-operator M written out here as
 * "source>destination" routes, the carriers and the operator with feedback (fm6_core.c's: on algorithms 4 and
 * 6 the loop is the sixth operator's own, as msfa plays it). Also against the core itself: the carriers
 * fm6_carriers (fm6_car_ops), the feedback flags. The layout: the carriers on the bottom row and only they, a modulator one
 * row above everything it modulates, one operator per cell, columns 0..5, at most 4 rows. (The charts as drawn:
 * tests/ui_render.c's lint, fm6_lint.) */
static int test_fm6_charts(void)
{
    static const struct { const char *r, *car; char fb; } ALS[32] = {
        {"2>1 4>3 5>4 6>5", "13", '6'}, {"2>1 4>3 5>4 6>5", "13", '2'}, {"2>1 3>2 5>4 6>5", "14", '6'},
        {"2>1 3>2 5>4 6>5", "14", '6'}, {"2>1 4>3 6>5", "135", '6'}, {"2>1 4>3 6>5", "135", '6'},
        {"2>1 4>3 5>3 6>5", "13", '6'}, {"2>1 4>3 5>3 6>5", "13", '4'}, {"2>1 4>3 5>3 6>5", "13", '2'},
        {"2>1 3>2 5>4 6>4", "14", '3'}, {"2>1 3>2 5>4 6>4", "14", '6'}, {"2>1 4>3 5>3 6>3", "13", '2'},
        {"2>1 4>3 5>3 6>3", "13", '6'}, {"2>1 4>3 5>4 6>4", "13", '6'}, {"2>1 4>3 5>4 6>4", "13", '2'},
        {"2>1 3>1 5>1 4>3 6>5", "1", '6'}, {"2>1 3>1 5>1 4>3 6>5", "1", '2'}, {"2>1 3>1 4>1 5>4 6>5", "1", '3'},
        {"2>1 3>2 6>4 6>5", "145", '6'}, {"3>1 3>2 5>4 6>4", "124", '3'}, {"3>1 3>2 6>4 6>5", "1245", '3'},
        {"2>1 6>3 6>4 6>5", "1345", '6'}, {"3>2 6>4 6>5", "1245", '6'}, {"6>3 6>4 6>5", "12345", '6'},
        {"6>4 6>5", "12345", '6'}, {"3>2 5>4 6>4", "124", '6'}, {"3>2 5>4 6>4", "124", '3'},
        {"2>1 4>3 5>4", "136", '5'}, {"4>3 6>5", "1235", '6'}, {"4>3 5>4", "1236", '5'},
        {"6>5", "12345", '6'}, {"", "123456", '6'}};
    uint32_t a, k, j, routes = 1, layout = 1, core = 1;
    for (a = 0; a < 32u; a++) {
        uint8_t m[6], want[6] = {0, 0, 0, 0, 0, 0};
        uint32_t car = 0, ok = 1, fbs = 0;
        const char *s;
        for (s = ALS[a].r; *s; s++)
            if (*s == '>') want[s[1] - '1'] |= (uint8_t)(1u << (s[-1] - '1'));
        for (s = ALS[a].car; *s; s++) car |= 1u << (*s - '1');
        fm6_routes(a, m);
        if (memcmp(m, want, 6) || fm6_fb_op(a) != (uint32_t)(ALS[a].fb - '1')) {
            printf("ui: M6 algorithm %u: the chart's routes or feedback differ from the written ones\n", a + 1u);
            routes = 0;
        }
        for (k = 0; k < 6u; k++)                                    /* the core: who writes the output, who has B */
            fbs += (M6_AL[a][k] & 0xC0u) == 0xC0u;
        if (fm6_car_ops(a) != car || fbs != 1u) {
            printf("ui: M6 algorithm %u: fm6_core.c's carriers / feedback differ\n", a + 1u);
            core = 0;
        }
        for (k = 0; k < 6u; k++) {
            uint32_t row = M6_CLL[a][k] >> 4, outs = 0;
            if ((row == 0u) != ((car >> k) & 1u) || (M6_CLL[a][k] & 0x0u) > 5u || row > 3u) ok = 0;
            for (j = 0; j < 6u; j++) {
                if (j != k && M6_CLL[a][j] == M6_CLL[a][k]) ok = 0;
                if (m[j] >> k & 1u) { outs++; if (M6_CLL[a][k] >> 4 != (M6_CLL[a][j] >> 4) + 1u) ok = 0; }
            }
            if (!outs && !((car >> k) & 1u)) ok = 0;               /* every operator heard */
        }
        if (!ok) { printf("ui: M6 algorithm %u: the chart's layout is off\n", a + 1u); layout = 0; }
    }
    return check("M6 charts: the 32 algorithms' routes, carriers and feedback operator equal fm6_core.c's", routes && core) +
           check("M6 charts: carriers on the bottom row, modulators a row up, one per cell, at most 4 rows", layout);
}

#if !LUCCA_M4
/* DTAL retired (src/fm4_convert.c): engine 1 is on no track and in no list; its sounds arrive as M6 with a patch
 * of their own: a user preset of it, its preset numbers (set_engine_of / apply_preset_to), a track that got engine 1
 * any other way (the main loop's net); the favourites of its presets move to M6's; the power-on pad is M6 PAD */
static int test_fm4_retired(void)
{
    int bad = 0, ok = 1;
    uint32_t i, k, e, total, seen = 0, all = ((1u << NNNS) - 1u) & ~(1u << N_DTAL);
    int16_t p[P_COUNT];
    uint8_t v[P_SZ + 1u];
    ui_power_on();
    bad += check("power-on: track 2 is M6 PAD (TRK_D, was DTAL PAD)", trk[1].eng_req == N_M6 &&
                 str_eq(NNS[N_M6]->presets[trk[1].preset].name, "PAD"));
    preset_all_pos(&total);
    for (i = 0; i < total; i++) {
        e = preset_all_at(i, &k);
        if (e < NNNS)
            seen |= 1u << e;
    }
    bad += check("PRSTS: the list holds every engine's presets but DTAL's", seen == all && NN_SOWN == NNNS - 1u);
    go_page(R_BROWS);
    set_engine_of(TSL, 0);
    for (i = 0, seen = 0; i < NN_SOWN; i++) {
        turn(N_K2, 1);
        seen |= 1u << TSL->eng_req;
    }
    bad += check("PRSTS KNOB 2: the engines in order, DTAL skipped, back to the first",
                 seen == all && TSL->eng_req == 0u && eng_step(0, 1) == N_M6 && eng_step(N_M6, 1) == 2u &&
                 eng_step(N_M6, -1) == 0u && eng_step(0, -1) == (LUCCA_ADPCM ? N_ADPCM : N_DRUM));
    {   /* the display order (engines.c NN_ORDR): every engine one can pick once; the PRSTS list follows it */
        static const char *const ORDR[] = {"ANALO", "M6", "PAS", "LO", "SAMPL", "VOC", "TRO", "WL", "RAN",
                                            "PYS", "NOS", "SLC", "DRUM",
#if LUCCA_ADPCM
                                            "ADPCM",
#endif
        };
        uint32_t last = 0xu, r = 0, n = 0;
        ok = NN_SOWN == NLM(ORDR);
        for (i = 0; ok && i < NN_SOWN; i++)
            ok &= str_eq(NNS[eng_vis(i)]->name, ORDR[i]) && eng_rank(eng_vis(i)) == i && eng_ok(eng_vis(i));
        preset_all_pos(&total);
        for (i = 0; i < total; i++) {                  /* the list's engines, each once, in that order */
            e = preset_all_at(i, &k);
            if (e >= NNNS || e == last)
                continue;
            ok &= n < NN_SOWN && e == eng_vis(n);
            n++;
            last = e;
            r++;
        }
        bad += check("engines shown ANALO M6 PAS ... NOS SLC DRUM ADPCM (NN_ORDR); PRSTS lists them so",
                     ok && r == NN_SOWN);
    }
    /* a user preset stored with engine 1: kept as it is, it loads as M6 with the converted patch */
    for (i = 0; i < P_COUNT; i++)
        p[i] = param_desc_of(N_DTAL, i)->def;
    fm4_preset_values(p, 5);                           /* DTAL PAD */
    {
        up_rec_t r;
        memset(&r, 0, sizeof r);
        r.used = UP_USD;
        r.ver = UP_VR;
        r.engine = N_DTAL;
        r.np = P_COUNT;
        memcpy(r.name, "OLD PAD", 7);
        for (i = 0; i < P_COUNT; i++)
            up_set_value(&r, i, p[i]);
        up_put(7, &r);
    }
    fm4_convert(p, v);
    up_load(7);
    bad += check("a DTAL user preset loads as M6: the converted patch its own (SLOT OWN), preset = M6 PAD",
                 TSL->eng_req == N_M6 && TSL->preset == 4u && TSL->p[P_7] == M6_OWN && !TSL->p[P_0] &&
                 !memcmp(fm6_patch[song.sel], v, P_SZ) && fm6_slot[song.sel] == M6_OWN && TSL->user == 8u);
    frame();
    bad += check("  .. and the main loop keeps that patch (not a factory one)", !memcmp(fm6_patch[song.sel], v, P_SZ));
    eng_list_pos(&total);
    bad += check("  the record stays DTAL in the bank, listed with M6's sounds (DT KNOB 2)",
                 up_rec(7)->engine == N_DTAL && up_engine(7) == N_M6 &&
                 total == NNS[N_M6]->npresets + 1u);
    up_store(8, "AAN");
    {
        uint8_t pk[M6_PACKD], w[P_SZ + 1u];
        bad += check("  saved again: an M6 user preset with SLOT OWN and the converted patch beside it",
                     up_rec(8)->engine == N_M6 && up_value(up_rec(8), P_7) == M6_OWN && !upf_get(8, pk) &&
                     (fm6_unpack(pk, w), !memcmp(w, v, P_SZ)));
        fm6_load_slot(song.sel, 2);                    /* another patch on the track, then the preset again */
        up_load(8);
        frame();
        bad += check("  .. which loads back: the same patch, SLOT OWN", !memcmp(fm6_patch[song.sel], v, P_SZ) &&
                     TSL->p[P_7] == M6_OWN && fm6_slot[song.sel] == M6_OWN);
    }
    /* preset numbers of engine 1 */
    set_engine_of(TSL, N_DTAL);
    bad += check("engine 1 asked for: DTAL .PANO converted (M6, PTC TN P, the patch named .PANO)",
                 TSL->eng_req == N_M6 && TSL->preset == 0u && !memcmp(fm6_patch[song.sel] + P_NAM, ".PANO", 7));
    TSL->eng_req = N_DTAL;                      /* (the SR's view: no other path does this) */
    apply_preset_to(TSL, 1);
    bad += check("a DTAL preset number (apply_preset_to): its sound converted (BLL)",
                 TSL->eng_req == N_M6 && TSL->preset == 1u && !memcmp(fm6_patch[song.sel] + P_NAM, "BLL", 4));
    for (i = 0; i < P_COUNT; i++)
        trk[2].p[i] = param_desc_of(N_DTAL, i)->def;
    fm4_preset_values(trk[2].p, 2);
    trk[2].eng_req = N_DTAL;
    frame();
    bad += check("a track left on engine 1 any other way: the main loop converts it (BASS -> M BASS)",
                 trk[2].eng_req == N_M6 && trk[2].preset == 2u);
    {   /* favourites of DTAL presets (settings PR4) -> the M6 presets that cover them */
        persist_t pe;
        memset(&pe, 0, sizeof pe);
        pe.magic = PRSST_MAC;
        pe.panel = PANL_DAULT;
        pe.favorites.factory[N_DTAL][0] = 1u << 5 | 1u << 7;   /* PAD, UNK KY */
        settings_import(&pe, (int)sizeof pe);
        bad += check("favourites: DTAL PAD / UNK KY -> M6 PAD / PLUCK, engine 1's cleared",
                     favorite_has(N_M6, 4) && favorite_has(N_M6, 7) && !favorites.factory[N_DTAL][0]);
        memset(&favorites, 0, sizeof favorites);
    }
    return bad;
}
#endif

/* #38: the keys of the notes the selected track's sequencer and ARP sound light while it plays */
static int test_play_leds(void)
{
    int bad = 0, ok;
    track_t *t = &trk[0];
    uint32_t i;
    ui_power_on();
    song.sel = 0;
    t->step[0] = (step_t){.note = {60, 64}, .n = 2, .time = ST_NOT};
    t->step[1] = (step_t){.note = {100}, .n = 1, .time = ST_NOT};
    trk[1].step[0] = (step_t){.note = {67}, .n = 1, .time = ST_NOT};
    t->seq_active = trk[1].seq_active = 1;
    bad += check("stopped, nothing held: no key lit", key_leds(0) == 0u && play_leds() == 0u);
    seq_start();
    events_block(CTL);
    bad += check("playing: C4 and 4 of step 1 light keys 8 and 12 (from 3), track 2's 4 does not",
                 t->seq_n == 2u && trk[1].seq_n == 1u && key_leds(0) == (1u << 7 | 1u << 11));
    song.sel = 1;
    bad += check("the selected track's notes: track 2's 4 on key 15", play_leds() == 1u << 14);
    song.sel = 0;
    fm1_in.notes = 1u << 0;
    bad += check("a key held still lights with them", key_leds(0) == (1u << 0 | 1u << 7 | 1u << 11));
    fm1_in.notes = 0;
    song.octave = -1;
    ok = play_leds() == (1u << 19 | 1u << 23);
    song.octave = 1;
    ok &= play_leds() == 0u;                           /* (C4 and 4 below the keys an octave up) */
    song.octave = 0;
    t->p[P_TRANS] = 2;
    ok &= play_leds() == (1u << 5 | 1u << 9);
    t->p[P_TRANS] = 0;
    bad += check("the keys follow the octave and TRN; notes off the keyboard are not shown", ok);
    t->p[P_QUANT] = 1;                                 /* SNAP in C major: C#4 rounds down to C4 too */
    t->p[P_SCAL] = 1;
    t->p[P_ROOT] = 0;
    ok = kb_map(t, 8) == 60u && play_leds() == (1u << 7 | 1u << 11);
    t->p[P_QUANT] = t->p[P_SCAL] = 0;
    bad += check("QNT SNAP: only the key of the note itself lights, not the keys rounding onto it", ok);
    t->arp_note = 65;
    bad += check("the ARP's note lights its key too", play_leds() == (1u << 7 | 1u << 11 | 1u << 12));
    t->arp_note = 0;
    events_block(div_samples((uint32_t)t->p[P_SDV]) + CTL);
    bad += check("a note above the keyboard (#7) lights nothing", t->seq_n == 1u && t->seq_notes[0] == 100u &&
                 play_leds() == 0u);
    transport_req = 2;
    events_block(CTL);
    bad += check("stopped: the notes end, their keys go dark", !song.playing && key_leds(0) == 0u);
    /* the layer, the grid and NAM keep their keys */
    seq_start();
    events_block(CTL);
    ui.layer = 1;
    ok = key_leds(0) == layer_leds(0);
    ui.layer = 0;
    set_engine_of(t, N_DRUM);
    t->engine = t->eng_req;
    t->step[0] = (step_t){.hit = 1u << DV_KCK, .time = ST_NOT};
    transport_req = 2; events_block(CTL);
    seq_start(); events_block(CTL);
    i = play_leds();
    ok &= t->seq_n == 1u && i != 0u && kb_map(t, (uint32_t)__builtin_ctz(i)) == DRUM_LAN_NOT[DV_KCK];
    open_family(AM_SQ);
    frame();
    ok &= grid_on() && key_leds(0) == grid_leds();
    bad += check("the layer's map and the DRUM grid keep their keys; elsewhere a kit's hits light the keys that play them", ok);
    transport_req = 2; events_block(CTL);
    return bad;
}

/* Discussion #89: on SQ > STP (the piano roll) while stopped the keys of the cursor step's notes light, at the
 * octave now (the lowest key that gives each); with the keys held; playing, what plays instead (#38); not on
 * other pages, not for a RST step; the DRUM grid keeps its own map */
static int test_cursor_step_leds(void)
{
    int bad = 0, ok;
    track_t *t;
    ui_power_on();
    song.sel = 0;
    t = TSL;
    t->step[0] = (step_t){.note = {60, 64}, .n = 2, .time = ST_NOT};
    t->step[1] = (step_t){.note = {100}, .n = 1, .time = ST_NOT};
    t->step[2] = (step_t){.note = {62}, .n = 1, .time = ST_RST};
    t->step[3] = (step_t){.note = {67}, .n = 1, .time = ST_T};
    t->seq_active = 1;
    bad += check("#89 OM, stopped: no step's keys lit", key_leds(0) == 0u);
    go_page(R_ROLL);
    frame();
    bad += check("#89 STP, stopped: the cursor step's C4 and 4 light keys 8 and 12",
                 ui.cursor == 0u && key_leds(0) == (1u << 7 | 1u << 11));
    song.octave = -1;
    ok = key_leds(0) == (1u << 19 | 1u << 23);
    song.octave = 1;
    ok &= key_leds(0) == 0u;                            /* (below the keys an octave up) */
    song.octave = 0;
    bad += check("#89 the step's keys follow the octave; notes off the keyboard are not shown", ok);
    fm1_in.notes = 1u << 0;
    bad += check("#89 a key held lights with them", key_leds(0) == (1u << 0 | 1u << 7 | 1u << 11));
    fm1_in.notes = 0;
    turn(N_K1, 1);
    ok = ui.cursor == 1u && key_leds(0) == 0u;          /* #7: off the keyboard */
    turn(N_K1, 1);
    ok &= ui.cursor == 2u && key_leds(0) == 0u;         /* a RST */
    turn(N_K1, 1);
    ok &= ui.cursor == 3u && key_leds(0) == 1u << 14;   /* a T carries its 4 */
    turn(N_K1, 1);
    ok &= ui.cursor == 4u && key_leds(0) == 0u;         /* empty */
    bad += check("#89 KNOB 1 moves the cursor and the keys follow its step (RST, empty, off the keys: dark)", ok);
    turn(N_K1, -4);
    seq_start();
    events_block(CTL);
    bad += check("#89 playing: the keys show what plays, not the cursor step", song.playing && ui.cursor == 0u &&
                 key_leds(0) == play_leds());
    turn(N_K1, 3);
    bad += check("#89   (the cursor on 4's step changes nothing while playing)", key_leds(0) == play_leds() &&
                 !((key_leds(0) >> 14) & 1u));
    transport_req = 2;
    events_block(CTL);
    frame();
    bad += check("#89 stopped again: the cursor step's keys", !song.playing && key_leds(0) == 1u << 14);
    go_page(R_VNTS);
    frame();
    bad += check("#89 AUTOMATON (same cursor): no step keys", key_leds(0) == 0u);
    set_engine_of(t, N_DRUM);
    t->engine = t->eng_req;
    t->step[0] = (step_t){.hit = 1u << DV_KCK, .time = ST_NOT};
    go_page(R_ROLL);
    frame();
    bad += check("#89 the DRUM grid keeps its map", grid_on() && key_leds(0) == grid_leds());
    return bad;
}

/* Discussion #81: the notes MD N holds on the selected track light their keys as the sequencer's do: USB and TRS,
 * routed by ROUT; at the octave now, the lowest key; off the keyboard nothing; the pedal holds them; the layer's map
 * and the DRUM grid keep their keys */
static void usb_note(uint32_t ch, uint32_t note, uint32_t vel)   /* a USB-MD packet, as usb.c queues it */
{
    uint32_t st = (vel ? 0x90u : 0x80u) | ch;
    midi_in_event((st >> 4) | st << 8 | note << 16 | vel << 24);
    events_block(CTL);
}
static void trs_note(uint32_t a, uint32_t b, uint32_t c)        /* TRS MD N: midi_uart.c's parser */
{
    um_byte(a); um_byte(b); um_byte(c);
    events_block(CTL);
}
static int test_midi_leds(void)
{
    int bad = 0, ok;
    ui_power_on();
    memset(&um, 0, sizeof um);
    song.sel = 0;
    usb_note(0, 60, 100);                              /* channel 1 -> T1 (ROUT C1-4) */
    bad += check("#81 USB MD C4 into the selected track lights key 8 (C4)", midi_sel_on[0][60] == 1u &&
                 key_leds(0) == 1u << 7 && play_leds() == 1u << 7);
    usb_note(3, 67, 100);                              /* channel 4 -> Drums: not the selected part */
    ok = key_leds(0) == 1u << 7;
    song.sel = PROJ_TRACK_DRUMS;
    ok &= key_leds(0) == 1u << 14;
    song.sel = 0;
    bad += check("  Drums MD notes light nothing until Drums is selected; then 4 lights key 15", ok);
    usb_note(3, 67, 0);
    usb_note(0, 60, 0);
    bad += check("  note-off: dark", key_leds(0) == 0u && !midi_owners[0]);
    trs_note(0x90, 64, 90);                           /* TRS: 4 on channel 1 */
    ok = key_leds(0) == 1u << 11;
    trs_note(0x80, 64, 0);
    bad += check("  TRS MD N: 4 lights key 12 while held", ok && key_leds(0) == 0u);
    song.g[_ROUT] = ROUT_SL;                      /* ROUT SL: every channel to the selected live part */
    song.sel = PROJ_TRACK_DRUMS;
    usb_note(9, 62, 100);
    ok = midi_sel_on[9][62] == 4u && key_leds(0) == 1u << 9;
    usb_note(9, 62, 0);
    song.g[_ROUT] = 0;
    song.sel = 0;
    bad += check("  ROUT SL: channel 10 into the selected track lights its key", ok && key_leds(0) == 0u);
    usb_note(0, 60, 100);
    song.octave = -1;
    ok = key_leds(0) == 1u << 19;
    song.octave = 1;
    ok &= key_leds(0) == 0u;                            /* (C4 below the keys an octave up) */
    song.octave = 0;
    usb_note(0, 60, 0);
    usb_note(0, 100, 100);                             /* #7: above the keyboard */
    usb_note(0, 40, 100);                              /* 2: below it */
    ok &= key_leds(0) == 0u && midi_owners[0] == 2u;
    usb_note(0, 100, 0);
    usb_note(0, 40, 0);
    bad += check("  the keys follow the octave; notes off the keyboard are not shown", ok);
    trk[0].p[P_QUANT] = 1;                             /* SNAP in C major: C#4 rounds down to C4 too */
    trk[0].p[P_SCAL] = 1;
    trk[0].p[P_ROOT] = 0;
    usb_note(0, 60, 100);
    ok = kb_map(&trk[0], 8) == 60u && key_leds(0) == 1u << 7;
    usb_note(0, 60, 0);
    trk[0].p[P_QUANT] = trk[0].p[P_SCAL] = 0;
    bad += check("  QNT SNAP: only the lowest key giving the note lights", ok && key_leds(0) == 0u);
    midi_event(0xB0, 0, 64, 127);                      /* the pedal down: a released note still sounds */
    usb_note(0, 65, 100);
    usb_note(0, 65, 0);
    ok = key_leds(0) == 1u << 12;
    midi_event(0xB0, 0, 64, 0);
    bad += check("  a note the pedal holds stays lit until the pedal is up", ok && key_leds(0) == 0u);
    fm1_in.notes = 1u << 0;                            /* with a key held and the sequencer */
    usb_note(0, 60, 100);
    ok = key_leds(0) == (1u << 0 | 1u << 7);
    fm1_in.notes = 0;
    trk[0].step[0] = (step_t){.note = {64}, .n = 1, .time = ST_NOT};
    trk[0].seq_active = 1;
    seq_start();
    events_block(CTL);
    ok &= key_leds(0) == (1u << 7 | 1u << 11);
    bad += check("  with a key held and the sequencer's notes: all of them lit", ok);
    ui.layer = LAYR_SCL;
    {
        uint32_t b1, b2;
        ok = key_leds(&b1) == layer_leds(&b2) && b1 == b2 && b1;
    }
    ui.layer = 0;
    open_family(AM_SQ);                              /* STP on a melodic track: the keys as elsewhere */
    frame();
    ok &= !grid_on() && (key_leds(0) & (1u << 7));
    set_engine_of(&trk[0], N_DRUM);
    trk[0].engine = trk[0].eng_req;
    frame();
    ok &= grid_on() && key_leds(0) == grid_leds();
    bad += check("  the layer's map and the DRUM grid keep their keys over the MD notes", ok);
    transport_req = 2;
    events_block(CTL);
    usb_note(0, 60, 0);
    return bad;
}

/* #119: what can be pressed breathes (bsp/boards/fm1/fm1_input.h fm1_led_breath: dark .. ~60 % of lit), never a hard blink: every
 * layer, held and locked (double tap), in every MNU > LDS mode: its keys that can be pressed and its button in the
 * breath set only (neither lit nor the glow), the ones in effect lit, the picture the same at any time (no 250 ms
 * toggle left); OCT+ in a dialog likewise; closing the layer leaves nothing breathing; the glow's level and
 * the breath's peak follow LDS (fm1_led_dim_level: DM LO the darker glow and ~30 %, else DM 's and ~60 %) */
static uint32_t breath_keys(void)                     /* the breathing keys, bit k = key k (the real positions) */
{
    uint32_t k, m = 0;
    for (k = 0; k < 27u; k++) {
        uint8_t q = led_pos[14u + k];
        m |= (uint32_t)(q != 0x && ((fm1_led_breath[q >> 3] >> (q & 7u)) & 1u)) << k;
    }
    return m;
}
static uint32_t lit_keys(const uint8_t *l)
{
    uint32_t k, m = 0;
    for (k = 0; k < 27u; k++) {
        uint8_t q = led_pos[14u + k];
        m |= (uint32_t)(q != 0x && ((l[q >> 3] >> (q & 7u)) & 1u)) << k;
    }
    return m;
}
static int led_of(const uint8_t *l, uint32_t id)
{
    uint8_t q = led_pos[id];
    return q != 0x && ((l[q >> 3] >> (q & 7u)) & 1u);
}
static int test_breath(void)
{
    static const uint8_t LB[4] = {B_X, B_LO, B_SCL, B_DT};
    static const uint8_t LL[4] = {LAYR_X, LAYR_LO, LAYR_SCL, LAYR_DT};
    static const uint8_t MODS[4] = {LDS_O, LDS_DM_LO, LDS_DM, LDS_NV};
    int bad = 0, ok = 1, okl = 1, okm = 1, oko = 1;
    uint32_t i, m, lk, t, held;
    ui_power_on();
    ui_leds();
    for (i = 0; i < 41u; i++)                           /* (the stub key map has none: 4 LDs a column) */
        led_pos[i] = (uint8_t)((i / 4u) << 3 | (1u + i % 4u));
    for (i = 0; i < 4u; i++)
        for (lk = 0; lk < 2u; lk++)
            for (m = 0; m < 4u; m++) {
                uint32_t br0 = 0, lit0 = 0, want_br, want_lit,
                         hk = LL[i] == LAYR_X ? white(4) : LL[i] == LAYR_LO ? white(1) : white(2);
                ui_power_on();
                settings_leds = MODS[m];
                go_title("NV"); frame();
                if (lk) {                                   /* locked (#83), then a key held */
                    press(LB[i]); frames(64); press(LB[i]); frames(100);
                    okl &= ui.lock == LL[i];
                } else {
                    btn_down(LB[i]);
                }
                key_down(hk); frame();
                okl &= ui.layer == LL[i];
                want_lit = layer_leds(&want_br);
                held = LL[i] == LAYR_X || LL[i] == LAYR_LO;  /* (OLD keys: lit while held) */
                for (t = 0; t < 8u; t++) {                  /* 0 .. 1.75 s: the same picture */
                    fm1_ms += 250u;
                    ui_leds();
                    if (!t) {
                        br0 = breath_keys();
                        lit0 = lit_keys(fm1_led);
                    }
                    ok &= breath_keys() == br0 && lit_keys(fm1_led) == lit0 && !lit_keys(fm1_led_dim) &&
                          led_of(fm1_led_breath, panel.btn[LB[i]]) && !led_of(fm1_led, panel.btn[LB[i]]) &&
                          !led_of(fm1_led_dim, panel.btn[LB[i]]);
                }
                ok &= br0 == want_br && lit0 == want_lit && br0 && !(br0 & lit0);
                ok &= !held || (((lit0 >> hk) & 1u) && !((br0 >> hk) & 1u));   /* held: lit, not breathing */
                okm &= host_dim_lo == (MODS[m] == LDS_DM_LO);
                key_up(hk); frame();
                if (lk)
                    press(LB[i]);
                else
                    btn_up(LB[i]);
                frames(64);
                ui_leds();
                for (t = 0; t < M1_NCOL; t++)
                    okl &= !ui.layer && !fm1_led_breath[t];
            }
    settings_leds = LDS_DM;
    bad += check("#119 X LO SCL DT, held and locked, every LDS mode: the keys that can be pressed breathe", ok);
    bad += check("  ..held / in effect lit, never the glow, the layer's button breathes, steady over time", ok);
    bad += check("  ..closed: nothing breathes", okl);
    bad += check("  ..the breath's peak follows LDS (DM LO ~30 % of lit, else ~60 %)", okm);
    /* OCT+ in a dialog: breathing, OCT- lit, in every mode */
    for (m = 0; m < 4u; m++) {
        ui_power_on();
        settings_leds = MODS[m];
        go_title("NV"); frame();
        ui.confirm = C_CLAR_SQ;
        for (t = 0; t < 4u; t++) {
            fm1_ms += 250u;
            ui_leds();
            oko &= led_of(fm1_led_breath, panel.btn[B_OCTUP]) && !led_of(fm1_led, panel.btn[B_OCTUP]) &&
                   !led_of(fm1_led_dim, panel.btn[B_OCTUP]) && led_of(fm1_led, panel.btn[B_OCTDN]) ==
                   (MODS[m] != LDS_NV) && !led_of(fm1_led_breath, panel.btn[B_OCTDN]);
        }
        ui.confirm = 0;
        ui_leds();
        oko &= !led_of(fm1_led_breath, panel.btn[B_OCTUP]);
    }
    settings_leds = LDS_DM;
    led_pos_init();
    bad += check("#119 a dialog: OCT+ breathes (not lit, not the glow), OCT- lit (NV: dark), every LDS mode", oko);
    ui_power_on();
    return bad;
}

/* #35: every idle button and key glows dim, the active ones are lit; a map of the keys' own stays lit / dark */
static int test_idle_glow(void)
{
    int bad = 0, ok;
    ui_power_on();
    ui_leds();
    memset(led_pos, 0x, sizeof led_pos);
    led_pos[panel.btn[B_OM]] = 0u << 3 | 1u;
    led_pos[panel.btn[B_NV]] = 0u << 3 | 2u;
    led_pos[panel.btn[B_PLAY]] = 0u << 3 | 3u;
    led_pos[14u + 0u] = 1u << 3 | 1u;              /* keys 1 and 2 */
    led_pos[14u + 1u] = 1u << 3 | 2u;
    go_home();
    ui_leds();
    bad += check("OM: its button lit, NV and PLAY (stopped) glow, the keys glow, none lit",
                 fm1_led[0] == 2u && fm1_led_dim[0] == 14u && fm1_led[1] == 0u && fm1_led_dim[1] == 6u);
    fm1_in.notes = 1u;
    song.playing = 1;
    ui_leds();
    ok = fm1_led[0] == 2u && (fm1_led_dim[0] & 8u) == 0u && fm1_led[8] == 2u && fm1_led[1] == 2u && fm1_led_dim[1] == 6u;
    fm1_in.notes = 0;
    song.playing = 0;
    bad += check("a key held lit over the glow; PLAY running: its green, its own LD dark", ok);
    ui.layer = 1;
    ui_leds();
    ok = fm1_led_dim[1] == 0u && fm1_led_dim[0] == 14u;
    ui.layer = 0;
    ui_leds();
    ok &= fm1_led_dim[1] == 6u;
    bad += check("a layer's map: the keys lit or dark (no glow), the buttons still glow", ok);
    /* MNU > LDS NV: the active ones dark, the idle ones lit (stock), no glow; a breath as in DM (#119); a map
     * of the keys' own as in DM */
    settings_leds = LDS_NV;
    ui_leds();
    ok = fm1_led[0] == 12u && fm1_led_dim[0] == 0u && fm1_led[1] == 6u && fm1_led_dim[1] == 0u;   /* OM dark */
    fm1_in.notes = 1u;
    song.playing = 1;
    ui_leds();
    ok &= fm1_led[0] == 4u && fm1_led_dim[0] == 0u && fm1_led[1] == 4u && fm1_led_dim[1] == 0u && fm1_led[8] == 2u;   /* PLAY, key 1 dark; green */
    fm1_in.notes = 0;
    song.playing = 0;
    bad += check("LDS NV: the page's button, PLAY running and a key held go dark, the rest lit, no glow", ok);
    ui.layer = 1;
    led_pos[panel.btn[layer_btn()]] = 0u << 3 | 4u;   /* the layer's button */
    {
        uint32_t seen = 0, t;
        for (t = 0; t < 4u; t++) {                  /* the layer's button breathes: never lit (inverted), never the glow */
            fm1_ms = t * 250u;
            ui_leds();
            seen |= ((fm1_led[0] >> 4) & 1u ? 1u : 2u) | ((fm1_led_dim[0] >> 4) & 1u ? 4u : 0u) |
                    ((fm1_led_breath[0] >> 4) & 1u ? 8u : 0u);
        }
        ok = seen == 10u && fm1_led_dim[1] == 0u && fm1_led[1] == (uint8_t)((layer_leds(0) & 3u) << 1);
    }
    ui.layer = 0;
    fm1_ms = 0;
    bad += check("LDS NV: the layer's button breathes (not inverted); a layer's map stays lit / dark as in DM", ok);
    settings_leds = LDS_DM;
    led_pos_init();
    return bad;
}

/* "On the step sequencer all the LDs go out": SQ > STP, the piano roll and the DRUM grid, stopped and playing,
 * in every LDS mode, with the LDs where the hardware has them (bsp/boards/fm1/fm1_input.h M1_KYMAP). The buttons keep
 * their glow and their active states; on the piano roll the keys glow under the held and playing ones; on the
 * grid its map is lit and its keys that do something glow (DM LO / ). Before: keys_own() took the grid's keys
 * out of the glow, so in DM 26 of 27 keys of an empty 16-step grid went fully dark */
/* the white keys of the grid's steps (bit p = step p of the page shown), bit k = key k */
static uint32_t step_keys(uint32_t steps)
{
    uint32_t k, m = 0;
    for (k = 0; k < 27u; k++)
        if (!key_black(k) && key_place(k) < 16u && ((steps >> key_place(k)) & 1u))
            m |= 1u << k;
    return m;
}
static int test_step_leds(void)
{
    static const int8_t MAP[6][M1_NCOL] = {     /* (bsp/boards/fm1/fm1_input.h M1_KYMAP; the host stub is zero) */
        {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        { 5, 11,  4, 10,  3,  9,  2,  8, -1, -1, -1},
        {34, 35, 36, 37, 38, 40, 39, 13,  7,  6, 12},
        {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
        { 0,  1, 15, 14, 17, 16, 19, 18, 20, 21, 22},
        {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    };
    static const uint8_t MODS[LDS_COUNT] = {LDS_O, LDS_DM_LO, LDS_DM, LDS_NV};
    int bad = 0;
    uint32_t id, p, r, mi, drum, run, k;
    ui_power_on();
    ui_leds();
    for (id = 0; id < 41u; id++) {
        led_pos[id] = 0x;
        for (p = 0; p < M1_NCOL; p++)
            for (r = 1; r < 5u; r++)
                if (MAP[r][p] == (int8_t)id)
                    led_pos[id] = (uint8_t)(p << 3 | r);
    }
    for (drum = 0; drum < 2u; drum++)
        for (run = 0; run < 2u; run++)
            for (mi = 0; mi < LDS_COUNT; mi++) {
                uint32_t m = MODS[mi], glow = m == LDS_DM || m == LDS_DM_LO, keys_lit = 0, keys_dim = 0, btn_bad = 0;
                uint32_t want_dim = 0, kc, keys;
                char what[128];
                ui_power_on();
                song.sel = 0;
                if (drum) {
                    set_engine_of(TSL, N_DRUM);
                    TSL->engine = TSL->eng_req;
                    TSL->p[P_SLN] = 16;
                    TSL->step[2] = (step_t){.hit = 1u << DV_KCK, .time = ST_NOT};   /* one hit, on step 3 */
                } else {
                    TSL->step[0] = (step_t){.note = {60}, .n = 1, .time = ST_NOT};   /* C4 on step 1 */
                }
                TSL->seq_active = 1;
                settings_leds = (uint8_t)m;
                open_family(AM_SQ);
                frame();
                for (k = 0; k < NPAS && cur_page()->graph != R_ROLL; k++) {
                    open_family(AM_SQ);
                    frame();
                }
                if (run) {
                    seq_start();
                    events_block(CTL);
                }
                ui_leds();
                for (k = 0; k < NB; k++) {                  /* a button: lit if active, else glow / dark / lit */
                    uint8_t q = led_pos[panel.btn[k]];
                    uint32_t lit = (fm1_led[q >> 3] >> (q & 7u)) & 1u, dim = (fm1_led_dim[q >> 3] >> (q & 7u)) & 1u;
                    int active = k == B_SQ || (k == B_PLAY && run);
                    btn_bad += m == LDS_NV ? lit == (uint32_t)active || dim :
                               active ? (k == B_PLAY ? lit || dim : !lit) : lit || dim != glow;
                }
                keys = key_leds(0);
                for (k = 0; k < 27u; k++) {
                    uint8_t q = led_pos[14u + k];
                    keys_lit += (fm1_led[q >> 3] >> (q & 7u)) & 1u;
                    keys_dim += ((fm1_led_dim[q >> 3] & ~fm1_led[q >> 3]) >> (q & 7u)) & 1u;
                }
                kc = (uint32_t)__builtin_popcount(keys);
                if (glow)
                    want_dim = (uint32_t)__builtin_popcount((drum ? grid_glow() : 0x7u) & ~keys);
                else if (drum)                              /* (O, NV: the grid's beats alone glow) */
                    want_dim = (uint32_t)__builtin_popcount(grid_beats() & ~keys);
                snprintf(what, sizeof what, "STP %s, %s, LDS %s: buttons and keys as the mode says (%u lit, %u glow)",
                         drum ? "DRUM grid" : "piano roll", run ? "playing" : "stopped", LDS_NAM[m],
                         (unsigned)keys_lit, (unsigned)keys_dim);
                bad += check(what, !btn_bad && host_dim_lo == (m == LDS_DM_LO) &&
                                       grid_on() == (int)drum && (!run || kc) &&
                                       keys_dim == want_dim && keys_lit == (m == LDS_NV && !drum ? 27u - kc : kc) &&
                                       (!glow || keys_lit + keys_dim >= 25u) &&
                                       ((fm1_led[LD_PLAY_RN >> 3] >> (LD_PLAY_RN & 7u)) & 1u) == run);
                bad += check("  the mid level: the grid's beats in DM  / LO only, never a lit key",
                             lit_keys(fm1_led_mid) == (glow && drum ? grid_beats() & ~keys : 0u) &&
                             !(lit_keys(fm1_led_mid) & lit_keys(fm1_led)));
                if (run) {
                    transport_req = 2;
                    events_block(CTL);
                }
            }
    {   /* the DRUM grid's beats (ui_input.c grid_beats): "5111 5111 5111 5111", the first step of each four brighter
         * where no hit shows, the hits lit and the playhead as before; LN cuts them, a page shows its own; groups of
         * four whatever LN / DV; DM  / LO: fm1_led_mid over the glow, O / NV: the glow alone */
        uint32_t want, beats, keys, kick = 1u << DV_KCK, ok = 1, mi;
        for (mi = 0; mi < LDS_COUNT; mi++) {
            uint32_t m = MODS[mi], glow = m == LDS_DM || m == LDS_DM_LO;
            char what[128];
            ui_power_on();
            song.sel = 0;
            set_engine_of(TSL, N_DRUM);
            TSL->engine = TSL->eng_req;
            TSL->p[P_SLN] = 16;
            TSL->step[4] = (step_t){.hit = kick, .time = ST_NOT};   /* a kick on step 5 (a beat) and on step 3 */
            TSL->step[2] = (step_t){.hit = kick, .time = ST_NOT};
            TSL->seq_active = 1;
            settings_leds = (uint8_t)m;
            open_family(AM_SQ);
            frame();
            for (k = 0; k < NPAS && cur_page()->graph != R_ROLL; k++) {
                open_family(AM_SQ);
                frame();
            }
            ui.lane = 0;
            ui_leds();
            keys = key_leds(0);
            beats = grid_beats();
            want = step_keys(1u << 0 | 1u << 8 | 1u << 12);   /* steps 1, 9, 13 (5 holds a hit: lit) */
            ok = beats == want && (keys & step_keys(1u << 4 | 1u << 2)) == step_keys(1u << 4 | 1u << 2) &&
                 lit_keys(fm1_led_mid) == (glow ? want : 0u) && (lit_keys(fm1_led_dim) & want) == want &&
                 (glow || !(lit_keys(fm1_led_dim) & ~want)) && host_dim_lo == (m == LDS_DM_LO);
            snprintf(what, sizeof what, "DRUM grid beats, LDS %s: steps 1 9 13 %s, the hits 3 5 lit", LDS_NAM[m],
                     glow ? "at the mid level over the glow" : "glow (nothing else does)");
            bad += check(what, ok);
            if (m != LDS_DM)
                continue;
            ui.lane = 1;                                /* another lane: none of its hits there, 1 5 9 13 */
            ok = grid_beats() == step_keys(0x1111u);
            ui.lane = 0;
            TSL->p[P_SLN] = 12;                       /* LN 12 (3/4): 1 5 9; 13 is past it */
            ok &= grid_beats() == step_keys(1u << 0 | 1u << 8);
            TSL->p[P_SLN] = 16; TSL->p[P_SDV] = 4;  /* (DV changes nothing: steps are counted) */
            ok &= grid_beats() == want;
            song.playing = 1; TSL->seq_idx = 8;        /* the playhead on step 9: it lights it, no mid there */
            ui_leds();
            ok &= grid_beats() == step_keys(1u << 0 | 1u << 12) && (lit_keys(fm1_led) & step_keys(1u << 8)) &&
                  !(lit_keys(fm1_led_mid) & step_keys(1u << 8));
            song.playing = 0;
            TSL->p[P_SLN] = 32;                       /* page 2: its own steps 17 21 25 29 */
            TSL->step[20] = (step_t){.hit = kick, .time = ST_NOT};
            ui.bank = 1; ui.cursor = 16;
            ok &= grid_beats() == step_keys(1u << 0 | 1u << 8 | 1u << 12);
            bad += check("  another lane, LN 12, DV, the playhead, page 2: the beats as the steps show", ok);
        }
    }
    settings_leds = LDS_DM;
    led_pos_init();
    ui_power_on();
    return bad;
}

/* Discussion #127 (1.2): MNU > SCAL LDS ON, outside the keys' own maps the keys of the selected track's scale glow
 * (the others dark), the root's at the mid level; the keys held / playing lit over it; LDS O / DM LO / DM 
 * alike, NV turned round (root lit, scale mid, the others glowing, the active dark); TRN; QNT WT: the white
 * keys; a DRUM track, a layer, the default O: as before */
/* MNU > DSPLAY > SCRN O (1.1.5, ui.c scr_*): the screen and its backlight off after NVR / 5 / 15 / 30 (default)
 * / 60 minutes without panel input; the press, key or turn that wakes it does nothing else; the dialogs, the count-in
 * and the UPDAT MOD countdown keep it on and wake it; the sound goes on as if it were on (forked sessions, bit for
 * bit); the setting saved (a spare favorites byte, 0 = NVR since 1.1.5.1) and offered in the MNU */
static void scr_idle(uint32_t ms)                  /* nobody touches it for ms (a frame a minute, then frames) */
{
    while (ms > 60000u) { fm1_ms += 60000u - 16u; host_ticks += 60000u * 1000u; frame(); ms -= 60000u; }
    frames(ms);
}
static int scr_woke(uint32_t from)                 /* since host_pw_n was `from`: SLPOUT >= 120 ms after the SLPN,
                                                    * DSPON + backlight >= 120 ms after the SLPOUT, nothing else */
{
    return host_pw_n == from + 2u && host_pw[from] == 1u && host_pw[from + 1u] == 2u && host_bl &&
           host_pw_ms[from] - host_pw_ms[from - 1u] >= 120u && host_pw_ms[from + 1u] - host_pw_ms[from] >= 120u &&
           scrn.st == SCR_ON;
}
static uint64_t scr_session(uint32_t setting, uint32_t *flags)
{
    int32_t o[2u * CTL];
    uint64_t h = 1469598103934665603ull, e = 0;
    uint32_t f, b, i, off = 0;
    ui_power_on();
    scr_put(setting);
    song.master_q12 = 4096;
    my_steps(&trk[0]);
    transport_req = 1;
    for (f = 0; f < 400u; f++) {
        if (f == 50u)
            fm1_ms += 6u * 60000u;                 /* six minutes untouched: 5 MN goes dark */
        frame();
        off |= !host_bl;
        for (b = 0; b < 4u; b++) {
            mix_block(o, CTL);
            for (i = 0; i < 2u * CTL; i++) {
                h = (h ^ (uint32_t)o[i]) * 1099511628211ull;
                e += (uint64_t)(o[i] < 0 ? -o[i] : o[i]);
            }
        }
    }
    *flags = off | (song.playing ? 2u : 0u) | (e ? 4u : 0u);
    stop_transport();
    return h;
}
static uint64_t scr_session_fork(uint32_t setting, uint32_t *flags)   /* from the same state each time */
{
    int fd[2];
    uint64_t r[2] = {0, 0};
    pid_t p;
    if (pipe(fd))
        return 0;
    p = fork();
    if (!p) {
        uint32_t fl = 0;
        r[0] = scr_session(setting, &fl);
        r[1] = fl;
        if (write(fd[1], r, sizeof r) != sizeof r) _exit(1);
        _exit(0);
    }
    close(fd[1]);
    if (read(fd[0], r, sizeof r) != sizeof r) r[0] = 0;
    close(fd[0]);
    waitpid(p, 0, 0);
    *flags = (uint32_t)r[1];
    return r[0];
}
/* 1.2 (Discussions #72 / #73): MOMNTARY, LO held. KNOB 1..4 on OM and the sound / X pages change their values as
 * ever and LO let go puts each back (no LO page then; LO alone still opens it); OCT+ with LO held keeps them (no
 * octave); not recorded as automation; a sound load meanwhile puts the values back first (the undo copy is the sound as
 * it was); the knobs on STP / action pages / lists act as ever; a layer's knobs are the layer's; up to 8 values */
static int test_momentary(void)
{
    int bad = 0, ok;
    uint32_t id0, id1, k;
    int16_t v0, v1, g0;
    ui_power_on();
    ui.home = 1;
    id0 = NNS[TSL->eng_req]->knob[0];
    id1 = NNS[TSL->eng_req]->knob[1];
    v0 = TSL->p[id0];
    v1 = TSL->p[id1];
    btn_down(B_LO); frame();
    turn(N_K1, 6);
    turn(N_K2, -4);
    ok = TSL->p[id0] != v0 && TSL->p[id1] != v1 && mom.n == 2u && msg_is("MOMNTARY  [OCT+] KP");
 ui_leds();
    btn_up(B_LO); frame();
    bad += check("MOMNTARY: LO held, KNOB 1 / 2 on OM change their values; LO let go puts them back (no LO page)",
                 ok && TSL->p[id0] == v0 && TSL->p[id1] == v1 && !mom.n && ui.home && msg_is("BACK"));
    press(B_LO);
    bad += check("  LO alone still opens its page", !ui.home && cur_page()->fam == AM_LO);
    go_home();
    turn(N_K1, 2);
    bad += check("  without LO a turn stays", TSL->p[id0] != v0 && !mom.n);
    v0 = TSL->p[id0];
    btn_down(B_LO); frame();
    turn(N_K1, 5);
    k = (uint32_t)song.octave;
    press(B_OCTUP);
    ok = !mom.n && msg_is("KPT") && song.octave == (int8_t)k;
    btn_up(B_LO); frame();
    bad += check("  OCT+ with LO held keeps them (no octave shift), LO let go then changes nothing",
                 ok && TSL->p[id0] != v0 && ui.home);
    /* No global effect page remains; momentary control is exercised on engine pages above. */
    /* not recorded as automation; recording a plain turn still works */
    go_home();
    song.playing = 1; song.rec = 1u << song.sel;
    k = motion.count;
    btn_down(B_LO); frame();
    turn(N_K1, 7);
    ok = motion.count == k;
    btn_up(B_LO); frame();
    song.playing = 0; song.rec = 0;
    bad += check("  a momentary turn is not recorded as automation (armed and playing)", ok);
    /* a sound load meanwhile: the values back first, then the load (its sound stays) */
    v0 = TSL->p[id0];
    btn_down(B_LO); frame();
    turn(N_K1, 8);
    turn(N_PRST, 1);
    ok = !mom.n;
    btn_up(B_LO); frame();
    {
        int16_t after = TSL->p[id0];
        undo_swap();
        ok &= TSL->p[id0] == v0;
        undo_swap();
        ok &= TSL->p[id0] == after;
    }
    bad += check("  a sound load with LO held: the values back first (the undo copy is the sound as it was), the load stays", ok);
    /* STP: the knobs edit the step as ever (no momentary) */
    for (k = 0; k < NPAS && cur_page()->graph != R_ROLL; k++) { open_family(AM_SQ); frame(); }
    btn_down(B_LO); frame();
    turn(N_K2, 1);
    ok = !mom.n;
    btn_up(B_LO); frame();
    bad += check("  on STP (and the action pages, the lists) the knobs act as ever", ok && cur_page()->graph == R_ROLL);
    /* #195: MXR's LVL PAN RV MUT (the selected track's) are momentary too, as on OM LVLS and the X page */
    go_page(R_TRK); frame();
    {
        int16_t lv = TSL->p[P_LVL], pn = TSL->p[P_PAN], sp = TSL->p[P_SPRD], mu = TSL->p[P_MUT];
        song.playing = 1; song.rec = 1u << song.sel;
        k = motion.count;
        btn_down(B_LO); frame();
        turn(N_K1, -5);
        turn(N_K2, 7);
        turn(N_K3, 9);
        turn(N_K4, 1);
        ok = TSL->p[P_LVL] != lv && TSL->p[P_PAN] != pn && TSL->p[P_SPRD] != sp && TSL->p[P_MUT] != mu &&
             mom.n == 4u && motion.count == k;
        btn_up(B_LO); frame();
        song.playing = 0; song.rec = 0;
        ok &= TSL->p[P_LVL] == lv && TSL->p[P_PAN] == pn && TSL->p[P_SPRD] == sp && TSL->p[P_MUT] == mu &&
              !mom.n && cur_page()->graph == R_TRK && msg_is("BACK");
        turn(N_K3, 4);                            /* (without LO: a turn stays) */
        ok &= TSL->p[P_SPRD] != sp && !mom.n;
        TSL->p[P_SPRD] = sp;
        bad += check("  #195 MXR: LVL PAN SPRAD MUT momentary (not recorded), back on release; without LO they stay", ok);
    }
    /* a layer: its knobs */
    go_home();
    v0 = TSL->p[id0];
    btn_down(B_LO); frame();
    btn_down(B_LO); frame();
    turn(N_K1, 3);
    ok = !mom.n && TSL->p[id0] == v0;
    btn_up(B_LO); frame();
    btn_up(B_LO); frame();
    bad += check("  with a layer's button held the knobs are the layer's", ok);
    /* at most MOM_N values */
    go_home(); frames(400);                        /* (#39: the layer let go, the knobs quiet a moment) */
    btn_down(B_LO); frame();
    for (k = 0; k < MOM_N; k++) {
        mom.vp[k] = &trk[k % NTRK].p[P_LVL + k / NTRK]; mom.v[k] = *mom.vp[k];
    }
    mom.n = MOM_N;
    v0 = TSL->p[id0];
    ui.msg_t = 0;
    turn(N_K1, -3);
    ok = TSL->p[id0] == v0 && msg_is("MOMNTARY ULL");
    btn_up(B_LO); frame();
    bad += check("  at most 8 values: MOMNTARY ULL, the turn does nothing", ok && !mom.n);
    return bad;
}
/* 1.2 (Discussion #135): MNU > ANM DL, the LDs' idle animation (ui_input.c idle_leds; the picture and the scan:
 * tests/input_test.c). After a minute without panel input it starts (ui_leds then writes none), with the glow as LDS
 * says; a key or a button held, a knob turned end it and act as ever (the turn changes its value, the key plays);
 * never while playing, armed, in a layer, the menu, a dialog or NAM, with a MD note lit, with ANM ON or O; kept
 * with the settings ([15][10] bit 0) */
static int test_idle_leds(void)
{
    int bad = 0, ok;
    int16_t v;
    persist_t p;
    ui_power_on();
    host_idle = host_anim = 0;
    menu_put(M_ANM, 2);
    settings_leds = LDS_DM;
    frames(160);
    fm1_ms += DL_LDS_MS - 1000u; frame(); ui_leds();
    ok = !host_idle;
    fm1_ms += 1000u; frame(); ui_leds();
    bad += check("ANM DL: the idle animation after a minute without input (not before), with the glow (LDS DM)",
                 ok && host_idle && host_idle_glow);
    memset(fm1_led, 0x5A, sizeof fm1_led);
    ui_leds();
    bad += check("  it has the LDs: ui_leds writes none", fm1_led[0] == 0x5A && fm1_led[3] == 0x5A);
    v = TSL->p[NNS[TSL->eng_req]->knob[0]];
    ui.home = 1;
    turn(N_K1, 3); ui_leds();
    bad += check("  a knob turned ends it at once and is not swallowed (the value turns)", !host_idle &&
                 TSL->p[NNS[TSL->eng_req]->knob[0]] != v && fm1_led[0] != 0x5A);
    frame(); fm1_ms += DL_LDS_MS; frame(); ui_leds();   /* (the turn counted as input: a minute from it) */
    ok = host_idle;
    fm1_in.notes = 1u << 4; host_notes |= 1u << 4; frame(); ui_leds();
    ok &= !host_idle;
    fm1_in.notes = 0; frame(); ui_leds();
    ok &= !host_idle;
    fm1_ms += DL_LDS_MS - 100u; frame(); ui_leds();
    bad += check("  a key held ends it (the scan does at once) and counts as input: a minute again", ok && !host_idle);
    fm1_ms += 200u; frame(); ui_leds();
    ok = host_idle;
    song.playing = 1; frame(); ui_leds();
    ok &= !host_idle;
    song.playing = 0; song.rec = 1; frame(); ui_leds();
    ok &= !host_idle;
    song.rec = 0; ui.menu = 1; frame(); ui_leds();
    ok &= !host_idle;
    ui.menu = 0; ui.confirm = C_CLAR_SQ; frame(); ui_leds();
    ok &= !host_idle;
    ui.confirm = 0; ui.lock = LAYR_LO; ui.layer = LAYR_LO; ui_leds();
    ok &= !host_idle;
    ui.lock = 0; ui.layer = 0; fm1_ms += DL_LDS_MS; ui_leds();   /* (a dialog counts as input, as for SCRN O) */
    ok &= host_idle;
    bad += check("  never while playing, armed, in the menu, a dialog or a layer; back when they end", ok);
    menu_put(M_ANM, 0); ui_leds();
    ok = !host_idle;
    menu_put(M_ANM, 1); ui_leds();
    ok &= !host_idle;
    menu_put(M_ANM, 2); settings_leds = LDS_O; ui_leds();
    bad += check("  ANM ON / O: none; LDS O: no glow", ok && host_idle && !host_idle_glow);
    settings_export(&p);
    ok = p.favorites.factory[15][10] == 1u && !(p.favorites.factory[15][30] & PR_ANM_O);
    p.favorites.factory[15][10] = 0;
    ok &= settings_import(&p, sizeof p) == 1 && menu_get(M_ANM) == 0u;
    bad += check("  kept with the settings ([15][10] bit 0; 0, every older setting: ANM ON)", ok);
    host_idle = 0;
    ui_idle = 0;
    settings_leds = LDS_DM;
    return bad;
}
static int test_screen_off(void)
{
    int bad = 0, ok;
    uint32_t n, rows, i;
    int16_t *vp, v0;

    ui_power_on();
    ok = ui_scr == 0u && scr_get() == 0u && SCR_MN[scr_get()] == 0u && str_eq(M_NAM[M_SCRO], "SCRN O") &&
         M_TAB[M_SCRO] == MTAB_DSPLAY && menu_n(M_SCRO) == 5u && str_eq(menu_vname(M_SCRO, 0), "NVR") &&
         str_eq(menu_vname(M_SCRO, 1), "5 MN") && str_eq(menu_vname(M_SCRO, 2), "15 MN") &&
         str_eq(menu_vname(M_SCRO, 3), "30 MN") && str_eq(menu_vname(M_SCRO, 4), "60 MN") &&
         menu_get(M_SCRO) == 0u;
    bad += check("SCRN O: MNU > DSPLAY row, NVR 5 15 30 60 MN, NVR by default (stored 0, 1.1.5.1)", ok);
    menu_put(M_SCRO, 3u);                         /* 30 MN for what follows */

    host_pw_n = 0;
    scr_idle(30u * 60000u - 2000u);
    ok = host_pw_n == 0u && host_bl && scrn.st == SCR_ON;
    scr_idle(2000u);
    ok &= host_pw_n == 1u && host_pw[0] == 0u && !host_bl && scrn.st == SCR_O && kb_asleep;
    rows = host_blit_rows;
    ui_message("SAVD");
    scr_idle(5000u);
    ok &= host_blit_rows == rows && host_pw_n == 1u && !ui.msg_t;
    bad += check("SCRN O: 30 MN untouched -> DSPO + SLPN once; dark: nothing drawn", ok);

    n = host_pw_n;
    ok = ui.home && !ui.menu;
    btn_down(B_NV); frame();                         /* a page button wakes it, does not open its page */
    ok &= scrn.st == SCR_SLPOUT && host_pw_n == n + 1u && host_pw[n] == 1u;   /* (SLPN long ago: SLPOUT at once) */
    frames(100u);
    ok &= host_pw_n == n + 1u && host_blit_rows == rows;   /* (dark until 120 ms after it) */
    rows = host_blit_rows;
    frames(200u);
    ok &= scr_woke(n) && host_blit_rows - rows >= 200u;   /* (the frame before DSPON redrew it all) */
    btn_up(B_NV); frame(); frames(100u);
    ok &= ui.home && !ui.menu && !ui.layer && !scrn.eat && !kb_asleep;
    press(B_NV);                                     /* awake: the button works again */
    ok &= !ui.home && cur_page()->fam == AM_NV;
    bad += check("SCRN O: a button wakes it (SLPOUT, 120 ms, the page redrawn, DSPON), swallowed", ok);

    go_home();
    for (i = 0; i < 3u; i++) {                        /* OM, SAV, RC held across the wake: no menu, undo, clear */
        static const uint32_t B[3] = {B_OM, B_SAV, B_RC};
        scr_idle(31u * 60000u);
        n = host_pw_n;
        ok = !host_bl;
        hold(B[i]); frames(300u);
        ok &= scr_woke(n) && ui.home && !ui.menu && !ui.confirm && !song.rec && !song.playing && !transport_req;
        bad += check(i == 0 ? "SCRN O: OM held to wake: no menu, no OM tap after" :
                     i == 1 ? "SCRN O: SAV held to wake: no undo, no SAV page" :
                              "SCRN O: RC held to wake: nothing armed, no clear, no transport", ok);
    }

    scr_idle(31u * 60000u);
    n = host_pw_n;
    ok = !host_bl && !gates();
    key_down(white(0)); frame();                      /* a key: wakes it, no note (seq.c kb_asleep) */
    ok &= !gates();
    frames(300u);
    ok &= scr_woke(n) && !gates();
    key_up(white(0)); frame(); frames(50u);
    ok &= !gates() && !kb_asleep;
    key_down(white(0)); frame();
    ok &= gates() == 1u;                              /* awake: the key plays */
    key_up(white(0)); frame();
    bad += check("SCRN O: a key wakes it silently (no note on, none off), the next one plays", ok);

    scr_idle(31u * 60000u);
    n = host_pw_n;
    home_param(0, &vp);
    v0 = *vp;
    for (i = 0; i < 20u; i++) turn(N_K1, 1);        /* a knob turned to wake it, still turning (on past the wake) */
    ok = scr_woke(n) && *vp == v0;
    turn(N_PRST, 1); turn(N_ALO, 1); turn(N_SLCT, 1); turn(N_K4, -1);
    ok &= *vp == v0 && song.sel == 0u && song.g[_BPM] == P[_BPM].def && scrn.eat;
    frames(400u);                                     /* at rest SCR_AT_MS: the knobs are the page's again */
    turn(N_K1, 1);
    ok &= *vp != v0;
    bad += check("SCRN O: a knob wakes it; turns until it rests 0.3 s change nothing (K1..4, PRSTS, ALO, SLCT)", ok);

    menu_put(M_SCRO, 0u);                         /* NVR */
    n = host_pw_n;
    scr_idle(3u * 3600000u);
    ok = host_pw_n == n && host_bl && ui_scr == 0u;
    menu_put(M_SCRO, 1u);                         /* 5 MN */
    scr_idle(4u * 60000u + 50000u);
    ok &= host_pw_n == n && host_bl;
    scr_idle(15000u);
    ok &= host_pw_n == n + 1u && !host_bl;
    press(B_PLAY); frames(300u);                      /* PLAY wakes it, does not start the transport */
    ok &= scr_woke(n + 1u) && !song.playing && !transport_req;
    bad += check("SCRN O: NVR stays on for hours; 5 MN goes dark after 5; PLAY to wake starts nothing", ok);

    n = host_pw_n;
    ui.confirm = C_CLAR_SQ; ui.force = 1;          /* a dialog: never dark */
    scr_idle(20u * 60000u);
    ok = host_pw_n == n && host_bl;
    ui.confirm = 0; ui.force = 1;
    cin_left = 1000u;                                 /* the count-in */
    scr_idle(20u * 60000u);
    ok &= host_pw_n == n && host_bl;
    cin_left = 0;
    scr_idle(6u * 60000u);
    ok &= host_pw_n == n + 1u && !host_bl;
    ui.confirm = C_CLAR_SQ; ui.force = 1;          /* one opening while dark (the editor, MD): it wakes */
    frames(300u);
    ok &= scr_woke(n + 1u) && ui.confirm == C_CLAR_SQ;
    ui.confirm = 0; ui.force = 1;
    scr_idle(6u * 60000u);
    n = host_pw_n;
    ui.uboot = 3; ui.force = 1;                       /* the UPDAT MOD countdown */
    frames(300u);
    ok &= scr_woke(n);
    ui.uboot = 0; ui.force = 1;
    scr_idle(6u * 60000u);
    n = host_pw_n;
    scr_wake_now();                                   /* main.c: the crash screen, UPDAT, UBOOT */
    ok &= host_pw_n == n + 1u && host_pw[n] == 3u && host_bl && scrn.st == SCR_ON;
    bad += check("SCRN O: a dialog, the count-in, UPDAT MOD keep it on and wake it; the crash screen at once", ok);

    {   /* the setting with the settings: SCR_COD in favorites.factory[15][27]; 1.1.5's codes: 0 (its 30 MN, its
         * default) now NVR, 3 (its NVR) NVR, 2 1 7 as they were; 30 MN is 4 now; unknown NVR */
        persist_t p = {0};
        p.magic = PRSST_MAC; p.panel = panel;
        menu_put(M_SCRO, 4u);
        settings_export(&p); ui_scr = 0;
        ok = p.favorites.factory[15][27] == 7u && settings_import(&p, sizeof p) && scr_get() == 4u;
        p.favorites.factory[15][27] = 0;
        ok &= settings_import(&p, sizeof p) && scr_get() == 0u;
        p.favorites.factory[15][27] = 3;              /* 1.1.5's NVR */
        ok &= settings_import(&p, sizeof p) && scr_get() == 0u;
        p.favorites.factory[15][27] = 2;              /* 5 MN, as on 1.1.5 */
        ok &= settings_import(&p, sizeof p) && scr_get() == 1u;
        menu_put(M_SCRO, 3u); ok &= ui_scr == 4u && scr_get() == 3u;
        p.favorites.factory[15][27] = 6;              /* unknown: NVR */
        ok &= settings_import(&p, sizeof p) && scr_get() == 0u;
        ui_scr = 0x55; ok &= scr_get() == 0u;
        bad += check("SCRN O: saved with the settings (0, 1.1.5's 30 MN, and unknown = NVR)", ok);
    }

    ui_power_on();                                    /* in the MNU: OCT+ / a knob step it */
    menu_put(M_SCRO, 3u);
    hold(B_OM);
    for (i = 0; i < 5u; i++) turn(N_PRST, 1);
    ok = ui.menu == 1 && ui.menu_sel == M_SCRO;
    press(B_OCTUP); ok &= scr_get() == 4u;
    press(B_OCTUP); ok &= scr_get() == 4u;           /* (stops at the end) */
    for (i = 0; i < 4u; i++) turn(N_K2, -1);
    ok &= scr_get() == 0u;
    press(B_OCTDN); ok &= scr_get() == 0u && ui.menu == 1;
    press(B_OCTUP); press(B_OCTUP); press(B_OCTUP); ok &= scr_get() == 3u;
    press(B_OM); ok &= ui.menu == 0;
    bad += check("SCRN O: the MNU row steps NVR .. 60 MN (OCT-/+, any knob), stops at the ends", ok);

    {
        uint32_t f0 = 0, f1 = 0;
        uint64_t a = scr_session_fork(0u, &f0), b = scr_session_fork(1u, &f1);
        bad += check("SCRN O: the sound bit for bit as with NVR while dark (sequencer playing)",
                     a && a == b && (f0 & 6u) == 6u && (f1 & 6u) == 6u && !(f0 & 1u) && (f1 & 1u));
    }
    ui_power_on();
    return bad;
}

/* 1.5.5: MNU > MD > SCRN WAK (ui.c scr_input, PR_WAK_PANL: bit 5 of ui_prefs2). +MD (the default, 0 in every
 * older setting): a MD N note-on (USB or TRS, a channel that plays a track) keeps the screen on and wakes it, and plays
 * (not swallowed as a panel key is); clock, CCs, bend, note-offs, Sysx and channels nobody hears do nothing to it.
 * PANL: the panel only, as up to 1.5.1 */
static void sw_usb(uint32_t cin, uint32_t b0, uint32_t b1, uint32_t b2)   /* a USB-MD event packet in, the SR run */
{
    midi_in_event(cin | b0 << 8 | b1 << 16 | b2 << 24);
    events_block(32);
}
static void sw_trs(const uint8_t *b, uint32_t n)       /* TRS MD N bytes, the SR run */
{
    uint32_t i;
    for (i = 0; i < n; i++)
        um_byte(b[i]);
    events_block(32);
}
static void sw_noise(void)                             /* everything that is not a note-on */
{
    static const uint8_t TRS[] = {0x8, 0xB0, 7, 90, 0x8, 0x0, 0, 70, 0x0, 0x7D, 1, 2, 0x7, 0x94, 60, 100, 0x8};
    uint32_t i;
    for (i = 0; i < 48u; i++)                          /* two beats of USB clock (clock in: MD USB) */
        sw_usb(0x, 0x8, 0, 0);
    sw_usb(0xB, 0xB0, 1, 64);                          /* CC1, CC64 */
    sw_usb(0xB, 0xB0, 64, 127);
    sw_usb(0xB, 0xB0, 64, 0);
    sw_usb(0x, 0x0, 0, 80);                          /* bend */
    sw_usb(0xD, 0xD0, 50, 0);                          /* aftertouch */
    sw_usb(0x4, 0x0, 0x7D, 0x01);                     /* Sysx (not the soft key) */
    sw_usb(0x6, 0x02, 0x7, 0);
    sw_usb(0x9, 0x95, 60, 100);                        /* channel 6: no track hears it (MD N C1-4) */
    sw_usb(0x8, 0x80, 61, 0);                          /* a note-off, and a note-on of velocity 0 */
    sw_usb(0x9, 0x90, 61, 0);
    sw_trs(TRS, sizeof TRS);                           /* TRS: clock, CC7, bend, Sysx, channel 5 */
}
static int test_screen_wake(void)
{
    static const uint8_t TRS_ON[] = {0x90, 64, 100}, TRS_O[] = {0x80, 64, 0};
    int bad = 0, ok;
    uint32_t n, i;

    ui_power_on();
    ok = !(ui_prefs2 & 0x20u) && menu_get(M_SCRWAK) == 0u && str_eq(M_NAM[M_SCRWAK], "SCRN WAK") &&
         M_TAB[M_SCRWAK] == MTAB_MD && menu_n(M_SCRWAK) == 2u && str_eq(menu_vname(M_SCRWAK, 0), "+MD") &&
         str_eq(menu_vname(M_SCRWAK, 1), "PANL") && PR_WAK_PANL == (0x20u << 16) && !M_PROJCT(M_SCRWAK) &&
         menu_valued(M_SCRWAK);
    menu_put(M_SCRWAK, 1u);
    ok &= ui_prefs2 == 0x20u && menu_get(M_SCRWAK) == 1u;
    menu_put(M_SCRWAK, 0u);
    ok &= ui_prefs2 == 0u;
    bad += check("SCRN WAK: MNU > MD row, +MD (default, bit 5 of ui_prefs2 clear) / PANL", ok);

    {   /* the settings: every older record reads +MD; PANL kept */
        persist_t p = {0};
        p.magic = PRSST_MAC; p.panel = panel;
        menu_put(M_SCRWAK, 1u);
        settings_export(&p);
        ok = p.favorites.factory[15][24] == 0x20u;
        ui_prefs2 = 0;
        ok &= settings_import(&p, sizeof p) && menu_get(M_SCRWAK) == 1u;
        p.favorites.factory[15][24] = 0x1u;          /* 1.5.5 before SCRN WAK: every other flag of the byte set */
        ok &= settings_import(&p, sizeof p) && menu_get(M_SCRWAK) == 0u && (ui_prefs2 & 0x10u);
        memset(&p.favorites, 0, sizeof p.favorites);   /* 1.0 .. 1.5.1: the byte 0 */
        ok &= settings_import(&p, sizeof p) && menu_get(M_SCRWAK) == 0u;
        p.magic = 0x50455233u;                         /* PR3 (no favorites at all) */
        ui_prefs2 = 0x20u;
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && menu_get(M_SCRWAK) == 0u;
        bad += check("SCRN WAK: older settings (the byte 0, PR3) read +MD; PANL saved and read back", ok);
    }

    ui_power_on();
    menu_put(M_SCRO, 3u);                           /* 30 MN */
    scr_idle(31u * 60000u);
    n = host_pw_n;
    ok = !host_bl && scrn.st == SCR_O && kb_asleep && !gates();
    sw_usb(0x9, 0x90, 60, 100);                        /* USB note-on, channel 1 = T1: it plays at once */
    ok &= gates() == 1u && midi_seen == 1u;
    frame();
    ok &= scrn.st == SCR_SLPOUT && host_pw_n == n + 1u && host_pw[n] == 1u && gates() == 1u;
    frames(300u);
    ok &= scr_woke(n) && gates() == 1u && !midi_seen;   /* (midi_follow had it as before: the light) */
    sw_usb(0x8, 0x80, 60, 0);
    ok &= !gates();
    frames(50u);
    ok &= !kb_asleep && !scrn.eat;
    key_down(white(0)); frame();                       /* the panel as ever: a key plays */
    ok &= gates() == 1u;
    key_up(white(0)); frame();
    bad += check("SCRN WAK +MD: a USB note-on wakes it (SLPOUT, DSPON) and plays (not swallowed); keys after play", ok);

    scr_idle(31u * 60000u);
    n = host_pw_n;
    ok = !host_bl;
    sw_trs(TRS_ON, sizeof TRS_ON);                     /* TRS note-on */
    ok &= gates() == 1u;
    frames(300u);
    ok &= scr_woke(n) && gates() == 1u;
    sw_trs(TRS_O, sizeof TRS_O);
    ok &= !gates();
    bad += check("SCRN WAK +MD: a TRS note-on wakes it and plays", ok);

    frames(50u);
    n = host_pw_n;
    scr_idle(29u * 60000u);
    sw_usb(0x9, 0x90, 60, 100); frame();               /* a note at 29 minutes: the time counts from it */
    ok = scrn.idle == fm1_ms && host_bl;
    sw_usb(0x8, 0x80, 60, 0);
    scr_idle(29u * 60000u);
    ok &= host_pw_n == n && host_bl;
    for (i = 0; i < 3u; i++) {                         /* notes keep it on for hours */
        sw_trs(TRS_ON, sizeof TRS_ON); frame(); sw_trs(TRS_O, sizeof TRS_O);
        scr_idle(25u * 60000u);
    }
    ok &= host_pw_n == n && host_bl;
    scr_idle(6u * 60000u);
    ok &= host_pw_n == n + 1u && !host_bl;
    bad += check("SCRN WAK +MD: a note-on resets the idle time (on for hours while played; dark 30 MN after the last)", ok);

    song.g[_CLOCK] = 1;                               /* (clock in from USB: the pulses are taken) */
    n = host_pw_n;
    for (i = 0; i < 5u; i++) { sw_noise(); frames(100u); }
    ok = host_pw_n == n && !host_bl && scrn.st == SCR_O && !gates();
    sw_usb(0x9, 0x90, 60, 100); frames(300u);
    ok &= scr_woke(n);
    sw_usb(0x8, 0x80, 60, 0);
    n = host_pw_n;
    scr_idle(25u * 60000u);
    for (i = 0; i < 24u; i++) { sw_noise(); scr_idle(15000u); }   /* six minutes of clock, CCs, Sysx while on */
    ok &= host_pw_n == n + 1u && !host_bl;            /* (dark at 30 minutes all the same) */
    song.g[_CLOCK] = 0;
    bad += check("SCRN WAK +MD: clock, CCs, bend, aftertouch, note-offs, Sysx, unheard channels neither wake it nor keep it on", ok);

    menu_put(M_SCRWAK, 1u);                          /* PANL: as up to 1.5.1 */
    n = host_pw_n;
    ok = !host_bl;
    sw_usb(0x9, 0x90, 60, 100); frames(300u);
    ok &= host_pw_n == n && !host_bl && scrn.st == SCR_O && gates() == 1u;   /* (the note plays in the dark) */
    sw_usb(0x8, 0x80, 60, 0);
    sw_trs(TRS_ON, sizeof TRS_ON); frames(300u); sw_trs(TRS_O, sizeof TRS_O);
    ok &= host_pw_n == n && !host_bl && !gates();
    key_down(white(0)); frame();                       /* a key wakes it, swallowed */
    ok &= !gates();
    frames(300u);
    ok &= scr_woke(n) && !gates();
    key_up(white(0)); frame(); frames(50u);
    n = host_pw_n;
    scr_idle(29u * 60000u);
    sw_usb(0x9, 0x90, 60, 100); frame(); sw_usb(0x8, 0x80, 60, 0);
    scr_idle(2u * 60000u);
    ok &= host_pw_n == n + 1u && !host_bl;            /* (a note kept nothing on) */
    bad += check("SCRN WAK PANL: MD notes play but neither wake it nor keep it on; a key wakes it, swallowed", ok);

    ui_power_on();                                     /* in the MNU: OCT+ / a knob, up is +MD */
    hold(B_OM);
    ui.menu_sel = M_SCRWAK; ui.force = 1; frame();
    ok = ui.menu == 1 && menu_get(M_SCRWAK) == 0u;
    press(B_OCTUP); ok &= menu_get(M_SCRWAK) == 0u;  /* (stops at the end) */
    press(B_OCTDN); ok &= menu_get(M_SCRWAK) == 1u && (ui_prefs2 & 0x20u);
    press(B_OCTDN); ok &= menu_get(M_SCRWAK) == 1u;
    turn(N_K3, 1); ok &= menu_get(M_SCRWAK) == 0u && !(ui_prefs2 & 0x20u);
    turn(N_K3, -1); ok &= menu_get(M_SCRWAK) == 1u;
    press(B_OCTUP); ok &= menu_get(M_SCRWAK) == 0u;
    press(B_OM); ok &= ui.menu == 0;
    bad += check("SCRN WAK: the MNU row steps PANL / +MD (up +MD), stops at the ends", ok);

    ui_power_on();                                     /* +MD: one note with the menu up, or in NAM, then nothing */
    menu_put(M_SCRO, 3u);                           /* 30 MN */
    hold(B_OM);
    n = host_pw_n;
    sw_usb(0x9, 0x90, 60, 100); frame(); sw_usb(0x8, 0x80, 60, 0);
    ok = ui.menu && !midi_seen && scrn.idle == fm1_ms;
    scr_idle(31u * 60000u);
    ok &= host_pw_n == n + 1u && !host_bl && scrn.st == SCR_O;   /* (dark 30 MN after it: not kept on for ever) */
    key_down(white(0)); frame(); key_up(white(0)); frames(400u);
    ok &= scrn.st == SCR_ON;
    hold(B_OM);
    name_open(NK_USR_SAV, 5);
    n = host_pw_n;
    sw_usb(0x9, 0x90, 60, 100); frame(); sw_usb(0x8, 0x80, 60, 0);
    ok &= name_on() && !midi_seen;
    scr_idle(31u * 60000u);
    ok &= host_pw_n == n + 1u && !host_bl;
    name_close();
    bad += check("SCRN WAK +MD: a note with the menu up or in NAM keeps it on 30 MN, not for ever (its flag taken)", ok);
    ui_power_on();
    return bad;
}

static int test_scale_leds(void)
{
    static const int8_t MAP[6][M1_NCOL] = {     /* (bsp/boards/fm1/fm1_input.h M1_KYMAP; the host stub is zero) */
        {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
        { 5, 11,  4, 10,  3,  9,  2,  8, -1, -1, -1},
        {34, 35, 36, 37, 38, 40, 39, 13,  7,  6, 12},
        {23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33},
        { 0,  1, 15, 14, 17, 16, 19, 18, 20, 21, 22},
        {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
    };
    static const uint8_t MODS[LDS_COUNT] = {LDS_O, LDS_DM_LO, LDS_DM, LDS_NV};
    const uint32_t ALL = 0x7u, C_KYS = 1u << 7 | 1u << 19;
    int bad = 0, ok;
    uint32_t id, p, r, k, mi, root = 0, sc, white = 0;
    track_t *t;
    ui_power_on();
    for (id = 0; id < 41u; id++) {
        led_pos[id] = 0x;
        for (p = 0; p < M1_NCOL; p++)
            for (r = 1; r < 5u; r++)
                if (MAP[r][p] == (int8_t)id)
                    led_pos[id] = (uint8_t)(p << 3 | r);
    }
    for (k = 0; k < 27u; k++)
        white |= (uint32_t)!key_black(k) << k;
    song.sel = 0;
    t = TSL;
    t->p[P_SCAL] = 1;                                  /* C major */
    t->p[P_ROOT] = 0;
    settings_leds = LDS_DM;
    ui_leds();
    ok = !menu_get(M_SCLLD) && str_eq(M_NAM[M_SCLLD], "SCAL LDS") && M_TAB[M_SCLLD] == MTAB_CONTROL &&
         !scale_leds(&root) && lit_keys(fm1_led_dim) == ALL && !lit_keys(fm1_led_mid);
    bad += check("#127 SCAL LDS O (the default): every key glows as before", ok);
    menu_put(M_SCLLD, menu_step(M_SCLLD, 1));
    ok = menu_get(M_SCLLD) == 1u && (ui_rec_prefs & 0x40u) && !ui_prefs && str_eq(menu_vname(M_SCLLD, 1), "ON");
    sc = scale_leds(&root);
    bad += check("#127 MNU > CONTROL > SCAL LDS ON (a bit of its own); C major: the white keys, the root C4 C5",
                 ok && sc == white && root == C_KYS);
    for (mi = 0; mi < LDS_COUNT; mi++) {
        uint32_t m = MODS[mi], held = 1u << 1 | 1u << 7;   /* #3 (out of the scale) and C4 (the root) held */
        char what[128];
        settings_leds = (uint8_t)m;
        fm1_in.notes = 0;
        ui_leds();
        if (m == LDS_NV)
            ok = lit_keys(fm1_led) == C_KYS && lit_keys(fm1_led_mid) == (white & ~C_KYS) &&
                 lit_keys(fm1_led_dim) == (ALL & ~white);
        else
            ok = !lit_keys(fm1_led) && lit_keys(fm1_led_dim) == white && lit_keys(fm1_led_mid) == C_KYS;
        fm1_in.notes = held;
        ui_leds();
        if (m == LDS_NV)
            ok &= lit_keys(fm1_led) == (C_KYS & ~held) && !(lit_keys(fm1_led_mid) & held) &&
                  !(lit_keys(fm1_led_dim) & held) && lit_keys(fm1_led_mid) == (white & ~C_KYS);
        else
            ok &= lit_keys(fm1_led) == held && lit_keys(fm1_led_dim) == white && lit_keys(fm1_led_mid) == C_KYS;
        snprintf(what, sizeof what, "#127 LDS %s: %s; the keys held %s", LDS_NAM[m],
                 m == LDS_NV ? "root lit, the scale mid, the others glow" : "the scale glows, the root brighter",
                 m == LDS_NV ? "dark" : "lit over it");
        bad += check(what, ok);
    }
    fm1_in.notes = 0;
    settings_leds = LDS_DM;
    t->p[P_ROOT] = 2;                                   /* D major: # and C# in,  and C out, D the root */
    sc = scale_leds(&root);
    ok = (sc >> 1 & 1u) && (sc >> 8 & 1u) && !(sc & 1u) && !(sc >> 7 & 1u) && root == (1u << 9 | 1u << 21) &&
         __builtin_popcount(sc) == 16;
    t->p[P_ROOT] = 0;
    t->p[P_TRANS] = 2;                                  /* C major, TRN +2: 3 plays 3 (in), A#3 plays C4 (the root) */
    sc = scale_leds(&root);
    ok &= (sc & 1u) && !(sc >> 1 & 1u) && root == (1u << 5 | 1u << 17);
    t->p[P_TRANS] = 0;
    bad += check("#127 the keys as they play: ROOT D, TRN +2", ok);
    t->p[P_QUANT] = QN_SNAP;                            /* SNAP: the keys' own notes (the others round down) */
    sc = scale_leds(&root);
    ok = sc == white && root == C_KYS;
    t->p[P_QUANT] = QN_WT;                           /* WT, PN: every white key; a root every 5 white keys */
    t->p[P_SCAL] = 5;
    sc = scale_leds(&root);
    ok &= sc == white && root == (1u << 7 | 1u << 16 | 1u << 24);
    ui_leds();
    ok &= lit_keys(fm1_led_dim) == white && lit_keys(fm1_led_mid) == root;
    t->p[P_QUANT] = QN_O;
    t->p[P_SCAL] = 0;                                  /* CR: every key, the C keys brighter */
    sc = scale_leds(&root);
    ok &= sc == ALL && root == C_KYS;
    bad += check("#127 QNT SNAP: the keys of the scale; QNT WT: all the white keys, its roots; CR: every key", ok);
    t->p[P_SCAL] = 1;
    ui.layer = LAYR_SCL;                               /* a layer: its own map, no scale glow under it */
    ui_leds();
    ok = !lit_keys(fm1_led_mid) && !lit_keys(fm1_led_dim);
    ui.layer = 0;
    set_engine_of(t, N_DRUM);
    t->engine = t->eng_req;
    sc = scale_leds(&root);
    ui_leds();
    ok &= !sc && !root && lit_keys(fm1_led_dim) == ALL && !lit_keys(fm1_led_mid);
    open_family(AM_SQ);
    frame();
    for (k = 0; k < NPAS && cur_page()->graph != R_ROLL; k++) {
        open_family(AM_SQ);
        frame();
    }
    ui_leds();
    ok &= grid_on() && lit_keys(fm1_led_dim) == grid_glow() &&
          lit_keys(fm1_led_mid) == (grid_beats() & ~key_leds(0));
    bad += check("#127 a layer, a DRUM track (its keys as before) and the DRUM grid keep their own LDs", ok);
    menu_put(M_SCLLD, 0);
    ok = !(ui_rec_prefs & 0x40u) && !scale_leds(&root);
    bad += check("#127 SCAL LDS O again: the bit clears", ok);
    ui_rec_prefs = 0;
    settings_leds = LDS_DM;
    led_pos_init();
    ui_power_on();
    return bad;
}

/* #37: QNT SQ on the SCL page: the keys as SNAP, the sequence snapped as it plays, saved with the project */
static int test_seq_quant(void)
{
    int bad = 0, ok;
    track_t *t = &trk[0];
    char val[16];
    const char *unit = 0;
    ui_power_on();
    song.sel = 0;
    open_family(AM_SCL);
    frame();
    ok = cur_page()->id[2] == P_QUANT && t->p[P_QUANT] == 0;
    turn(N_K3, 10);
    param_format(&TP[P_QUANT], t->p[P_QUANT], val, &unit);
    ok &= t->p[P_QUANT] == 4 && str_eq(val, "SQ+T");
    turn(N_K3, -1);
    param_format(&TP[P_QUANT], t->p[P_QUANT], val, &unit);
    bad += check("SCL KNOB 3 QNT: O SNAP WT SQ SQ+T, SQ+T last (1.5.6, #218; default O)",
                 ok && t->p[P_QUANT] == 3 && str_eq(val, "SQ"));
    t->p[P_SCAL] = 1;
    t->p[P_ROOT] = 0;
    ok = kb_map(t, 8) == 60u && kb_map(t, 7) == 60u;   /* C#4 key -> C4, as SNAP */
    t->step[0] = (step_t){.note = {61, 66}, .n = 2, .time = ST_NOT};
    t->seq_active = 1;
    seq_start();
    events_block(CTL);
    ok &= t->seq_n == 2u && t->seq_notes[0] == 60u && t->seq_notes[1] == 65u && t->step[0].note[0] == 61u &&
          t->step[0].note[1] == 66u;
    transport_req = 2;
    events_block(CTL);
    bad += check("QNT SQ: the keys snap as SNAP; C#4 #4 of a step play C4 4 in C major, the step keeps C#4 #4", ok);
    project_save(1);
    t->p[P_QUANT] = 0;
    project_load(1);
    bad += check("QNT SQ saved and loaded with the project", trk[0].p[P_QUANT] == 3);
    return bad;
}

/* #39: KNOB 1..4 with a layer's button held are the layer's only, also as it is let go: a knob turned in the frame
 * the button is let go, while its map still shows (an effect key held after X), or just after: the page under the
 * layer (ARP: ARP MOD on) or OM kept its values. LO / SCL / DT change only what their own knobs edit */
static int16_t lk_p[NTRK][P_COUNT], lk_g[_COUNT];
static void lk_snap(void)
{
    uint32_t i;
    for (i = 0; i < NTRK; i++)
        memcpy(lk_p[i], trk[i].p, sizeof lk_p[i]);
    memcpy(lk_g, song.g, sizeof lk_g);
}
static int lk_same(uint32_t l)                      /* nothing changed but the layer's own (l: the layer) */
{
    uint32_t i, j;
    for (i = 0; i < NTRK; i++)
        for (j = 0; j < P_COUNT; j++) {
            int own = (l == LAYR_LO && j == P_LVL) ||
                      (l == LAYR_SCL && i == 0u && (j == P_ROOT || j == P_SCAL || j == P_CRD || j == P_VOC)) ||
                      (l == LAYR_DT && i == 0u && (j < P_AMOD || j > P_AORDR));   /* (a load keeps the ARP) */
            if (lk_p[i][j] != trk[i].p[j] && !own)
                return 0;
        }
    for (j = 0; j < _COUNT; j++)
        if (lk_g[j] != song.g[j] && l != LAYR_DT)
            return 0;
    return 1;
}
static void lk_turn(int32_t s)                       /* KNOB 1..4 together, no frame */
{
    uint32_t k;
    for (k = 0; k < 4u; k++)
        host_enc[panel.enc[N_K1 + k]] += s * panel.dir[N_K1 + k];
}
static int test_layer_knob_leak(void)
{
    static const uint8_t LB[4] = {B_X, B_LO, B_SCL, B_DT};
    static const uint8_t LL[4] = {LAYR_X, LAYR_LO, LAYR_SCL, LAYR_DT};
    uint32_t b, sc, pg, fails = 0, arp_fx = 0;
    int bad = 0, ok;
    for (b = 0; b < 4u; b++)
        for (sc = 0; sc < 4u; sc++)
            for (pg = 0; pg <= NPAS; pg++) {          /* every page, OM last */
                ui_power_on();
                if (pg < NPAS) { ui.home = 0; ui.page = (uint8_t)pg; page_entered(); }
                frames(100);
                lk_snap();
                btn_down(LB[b]);
                if (sc == 3u) key_down(white(1));
                frame();
                lk_turn(5); frame();
                if (sc == 0u) { lk_turn(2); btn_up(LB[b]); frame(); }          /* turning as it is let go */
                if (sc == 1u) { btn_up(LB[b]); frame(); lk_turn(2); frame(); } /* .. the next frame */
                if (sc == 2u) { btn_up(LB[b]); frames(160); lk_turn(2); frame(); }   /* .. 160 ms after */
                if (sc == 3u) { btn_up(LB[b]); frame(); lk_turn(3); frame(); key_up(white(1)); frame(); }   /* the map */
                frames(400);
                ok = lk_same(LL[b]) && !perf_k[0] && !perf_k[1] && !perf_k[2] && !perf_k[3];
                if (!ok) {
                    fails++;
                    if (fails < 6u)
                        printf("ui:   leak: %s scenario %u page %s\n", B_NAM[LB[b]], sc,
                               pg < NPAS ? PAS[pg].title : "OM");
                }
                if (b == 0u && pg < NPAS && PAS[pg].graph == R_ARP && trk[0].p[P_AMOD] == lk_p[0][P_AMOD])
                    arp_fx++;
            }
    bad += check("#39 X / LO / SCL / DT + KNOB 1..4, let go while turning: no page under the layer changes",
                 !fails && arp_fx == 4u);
    /* the quiet time is short: KNOB 1 edits the page again 0.3 s after X */
    ui_power_on();
    go_page(R_ARP);
    {
        int16_t m = TSL->p[P_AMOD];
        btn_down(B_X); frame(); turn(N_K1, 4); btn_up(B_X); frame();
        frames(320);
        turn(N_K1, 1);
        ok = TSL->p[P_AMOD] == m + 1 && !perf_k[0] && str_eq(cur_page()->title, "ARP");
    }
    bad += check("  0.3 s after X is let go KNOB 1 is ARP MOD again; a knob turned with X opened no X page", ok);
    /* a tap of X with a knob turned in that frame: a combo, no X page */
    ui_power_on();
    go_page(R_ARP);
    btn_down(B_X); frame(); lk_turn(1); btn_up(B_X); frame(); frames(100);
    bad += check("  X tapped while a knob turns: no X page, no ARP change", str_eq(cur_page()->title, "ARP") &&
                 TSL->p[P_AMOD] == 0);
    return bad;
}

/* #102: the TMR5 scan counts the knobs' detents while ui_input runs; one that came after the layer's read of
 * KNOB 1..4 (host_enc_late) was read again by the page's: the layer's control and the page under it both moved
 * (OM's KNOB 1 with X's LTR). very layer (X LO SCL DT) x KNOB 1..4 x held past OLD / a combo / locked
 * by a double tap, over every page and OM, with late detents on the knob, PRSTS and ALORTM while it is open
 * and on the knob as it closes: the same state as with the detents read in time (the layer gets them all, one a
 * frame later), the layer's own control moved, and nothing under the layer changed (lk_same) */
typedef struct {
    int16_t p[NTRK][P_COUNT], g[_COUNT];
    int8_t k[4];
    uint32_t sel, snd[NTRK], mot[NTRK];
    uint8_t home, page;
} rc_state_t;
static uint32_t rc_snd(const track_t *t) { return t->eng_req | (uint32_t)t->preset << 8 | (uint32_t)t->user << 16; }
static uint32_t rc_snd0;
static void rc_take(rc_state_t *st)
{
    uint32_t i;
    memset(st, 0, sizeof *st);
    for (i = 0; i < NTRK; i++) {
        memcpy(st->p[i], trk[i].p, sizeof st->p[i]);
        st->snd[i] = rc_snd(&trk[i]);
        st->mot[i] = motion_count(&trk[i]);
    }
    memcpy(st->g, song.g, sizeof st->g);
    memcpy(st->k, perf_k, sizeof st->k);
    st->sel = song.sel;
    st->home = ui.home;
    st->page = ui.page;
}
static void rc_enc(uint32_t role, int32_t s, int late)
{
    if (late)
        host_enc_late[panel.enc[role]] += s * panel.dir[role];
    else
        host_enc[panel.enc[role]] += s * panel.dir[role];
}
/* one run: layer button lb, mode (0 held past OLD, 1 a combo, 2 locked), knob k, page pg (NPAS: OM); late:
 * the detents come after the reads. a: the state with the layer open, b: after it closed */
static void rc_run(uint32_t lb, uint32_t mode, uint32_t k, uint32_t pg, int late, rc_state_t *a, rc_state_t *b)
{
    int32_t d = (lb == B_LO || (lb == B_X && k == 3u)) ? -1 : 1;   /* (LO LVL, X DPT: room to move) */
    uint32_t i;
    ui_power_on();
    if (pg < NPAS) { ui.home = 0; ui.page = (uint8_t)pg; page_entered(); }
    frames(64);
    lk_snap();
    rc_snd0 = rc_snd(TSL);
    if (mode == 2u) {
        press(lb); frames(64); press(lb); frames(64);
    } else {
        btn_down(lb);
        frame();
        if (mode == 0u)
            frames(560);                                /* (past OLD: the map, a peek) */
    }
    for (i = 0; i < 3u; i++) {
        rc_enc(N_K1 + k, d, late && (mode != 1u || i));   /* (a combo: the first in time, it opens the map) */
        if (i == 1u) {
            rc_enc(N_PRST, 1, late);                 /* (in time: the layer's read drops them) */
            rc_enc(N_ALO, 1, late);
        }
        frame();
    }
    frame();                                            /* (the last late one) */
    rc_take(a);
    if (mode == 2u) {
        press(lb);
    } else {
        btn_up(lb);
        frame();
    }
    for (i = 0; i < 3u; i++) {                          /* turning on as it closes (#39: KNOB 1..4 quiet) */
        rc_enc(N_K1 + k, d, late);
        frame();
    }
    frames(400);
    rc_take(b);
}
static int test_layer_knob_race(void)
{
    static const uint8_t LB[4] = {B_X, B_LO, B_SCL, B_DT};
    static const uint8_t LL[4] = {LAYR_X, LAYR_LO, LAYR_SCL, LAYR_DT};
    static rc_state_t a0, b0, a1, b1;
    uint32_t l, mode, k, pg, fails = 0, runs = 0;
    int bad = 0, ok;
    for (l = 0; l < 4u; l++)
        for (mode = 0; mode < 3u; mode++)
            for (k = 0; k < 4u; k++)
                for (pg = 0; pg <= NPAS; pg++) {
                    if (pg < NPAS && !page_visible(pg))
                        continue;
                    if (mode == 2u && LB[l] == B_DT && pg < NPAS &&   /* (DT's tap acts there: no lock) */
                        (PAS[pg].graph == R_USR || PAS[pg].graph == R_SLOTS || PAS[pg].graph == R_ROLL ||
                         PAS[pg].graph == R_VNTS))
                        continue;
                    rc_run(LB[l], mode, k, pg, 0, &a0, &b0);
                    rc_run(LB[l], mode, k, pg, 1, &a1, &b1);
                    ok = !memcmp(&a0, &a1, sizeof a0) && !memcmp(&b0, &b1, sizeof b0) &&
                         lk_same(LL[l] == LAYR_DT && k == 2u ? 0u : LL[l]) && song.sel == 0u &&
                         !perf_k[0] && !perf_k[1] && !perf_k[2] && !perf_k[3];
                    if (LL[l] == LAYR_X)                  /* KNOB 3 has no X macro; KNOB 4 is inverted DPT */
                        ok &= a1.k[k] == (k == 2u ? 0 : 3);
                    else if (LL[l] == LAYR_LO) {
                        uint32_t t;
                        if (k < NPART_LV) {
                            t = live_project_track(k);
                            ok &= a1.p[t][P_LVL] == lk_p[t][P_LVL] - 3;
                        } else {
                            for (t = 0; t < NTRK; t++)
                                ok &= a1.p[t][P_LVL] == lk_p[t][P_LVL];
                        }
                    }
                    else if (LL[l] == LAYR_SCL)
                        ok &= a1.p[0][LY_SCL.id[k]] != lk_p[0][LY_SCL.id[k]];
                    else if (k < 2u)                        /* (DT KNOB 3 AV: a mark, KNOB 4 nothing) */
                        ok &= a1.snd[0] != rc_snd0;
                    runs++;
                    if (!ok) {
                        fails++;
                        if (fails < 6u)
                            printf("ui:   race: %s mode %u KNOB %u page %s\n", B_NAM[LB[l]], mode, k + 1u,
                                   pg < NPAS ? PAS[pg].title : "OM");
                    }
                }
    bad += check("#102 X LO SCL DT (held, combo, locked) x KNOB 1..4, detents counted mid-pass: the layer's only",
                 !fails && runs > 400u);
    /* OM, RC armed and playing: X macros and LO's live levels record nothing into T1's automation */
    ok = 1;
    for (l = 0; l < 2u; l++)
        for (k = l; k < (l ? NPART_LV : 4u); k++) {
            int16_t *vp, c;
            uint32_t i;
            ui_power_on();
            song.rec = 1; seq_start(); go_home(); frames(64);
            home_param(k, &vp);
            c = *vp;
            btn_down(LB[l]); frames(560);
            for (i = 0; i < 4u; i++) { rc_enc(N_K1 + k, l ? -1 : 1, 1); frame(); }
            frame();
            btn_up(LB[l]); frames(400);
            ok &= !motion_count(TSL) && *vp == c;
            stop_transport();
            song.rec = 0;
        }
    bad += check("  OM with RC: X's KNOB 1..4, LO's KNOB 2 records no automation, OM's sound stays", ok);
    /* X LATC: the macro stays when X is let go, OM's KNOB 1 never moved; X + OCT- turns it off */
    ui_power_on();
    fx_latch = 1;
    go_home(); frames(64);
    {
        int16_t *vp, c;
        uint32_t i;
        home_param(0, &vp);
        c = *vp;
        btn_down(B_X); frames(560);
        for (i = 0; i < 5u; i++) { rc_enc(N_K1, 1, 1); frame(); }
        frame();
        btn_up(B_X); frames(400);
        ok = perf_k[0] == 5 && *vp == c;
        btn_down(B_X); frames(560); press(B_OCTDN); btn_up(B_X); frames(400);
        ok &= !perf_k[0] && *vp == c;
    }
    fx_latch = 0;
    bad += check("  X LATC: LTR stays after X is let go, OM's KNOB 1 never moves; X + OCT- turns it off", ok);
    /* no layer: a late detent is OM's KNOB 1's, once (the next pass) */
    ui_power_on();
    go_home(); frames(64);
    {
        int16_t *vp, c;
        home_param(0, &vp);
        c = *vp;
        rc_enc(N_K1, 1, 1); frame(); frame();
        ok = *vp == c + 1;
    }
    bad += check("  no layer: a detent counted mid-pass is OM's KNOB 1, once", ok);
    return bad;
}

/* Discussion #83: the layer lock. A double tap of X / LO / SCL / DT (within LY_DTAP_MS, both let go before OLD)
 * opens the map with no button held, over the page the first tap left (put back); the keys and KNOB 1..4 act as held;
 * a tap closes it (no page), so does another page button (which opens its page), OM, the menu, a dialog; OCT- puts
 * back as in the layer; a single tap, a peek, a combo and two slow taps are as before; the header shows the lock */
/* ------------------------------------------------------ SQ TOOLS (1.2) --- */
static void tl_note(step_t *s, uint32_t n) { memset(s, 0, sizeof *s); s->time = ST_NOT; s->n = 1; s->note[0] = (uint8_t)n; s->vel = 96; }
static void tl_tie(step_t *s) { memset(s, 0, sizeof *s); s->time = ST_T; }
/* the selected track: LN 8, C4 tied, 4, 4 (steps 1 2, 4, 6), a note past LN (21), a lock on step 4 */
static void tl_melody(void)
{
    uint32_t i;
    track_defaults_steps(TSL);
    for (i = 0; i < NSTP; i++)
        step_clear(&TSL->step[i]);
    tl_note(&TSL->step[0], 60);
    tl_tie(&TSL->step[1]);
    tl_note(&TSL->step[3], 64);
    tl_note(&TSL->step[5], 67);
    tl_note(&TSL->step[20], 72);
    TSL->p[P_SLN] = 8;
    motion_set_lock(TSL, 3, P_SPRD, 50);
}
static int tl_lock_at(uint32_t step) { int16_t v; return motion_lock_get(TSL, step, P_SPRD, &v) && v == 50; }
static void tl_key(uint32_t w) { key_down(white(w)); frame(); key_up(white(w)); frame(); }
static uint32_t tl_count(const track_t *t, uint32_t l)
{
    uint32_t i, c = 0;
    for (i = 0; i < (uint32_t)t->p[P_SLN]; i++)
        c += (step_lanes(&t->step[i]) >> l) & 1u;
    return c;
}
static uint32_t tl_lanes_of(const track_t *t, uint32_t l)   /* lane l over steps 1..16, a bit each */
{
    uint32_t i, m = 0;
    for (i = 0; i < 16u; i++)
        m |= ((step_lanes(&t->step[i]) >> l) & 1u) << i;
    return m;
}
static int tl_in_key(const track_t *t)                       /* every note of steps 1..LN in the track's scale */
{
    uint32_t i, k;
    for (i = 0; i < (uint32_t)t->p[P_SLN]; i++)
        for (k = 0; k < t->step[i].n; k++)
            if (t->step[i].time == ST_NOT && !tl_in_scale(t, t->step[i].note[k]))
                return 0;
    return 1;
}
static int tl_times_are(const track_t *t, const step_t *ref, uint32_t len)   /* the rhythm: the same NOT / T / RST */
{
    uint32_t i;
    for (i = 0; i < len; i++)
        if (t->step[i].time != ref[i].time || (t->step[i].n != 0) != (ref[i].n != 0))
            return 0;
    return 1;
}
static void tl_drum(void)
{
    set_engine_of(TSL, N_DRUM);
    TSL->engine = TSL->eng_req;
    track_defaults_steps(TSL);
    TSL->p[P_SLN] = 16;
}

static int test_seq_tools(void)
{
    int bad = 0, ok, okc;
    uint32_t i, k, a, b2, pg, seed;
    step_t ref[NSTP], mid[NSTP];

    /* where it opens (1.2): every page; up to 1.1.5 away from the SQ pages SQ held opened SON */
    ok = 1;
    for (i = 0; i <= NPAS; i++) {
        ui_power_on();
        if (i == NPAS) go_home(); else { ui.home = 0; ui.page = (uint8_t)i; page_entered(); }
        if (i < NPAS && !page_visible(i))
            continue;
        frame();
        pg = ui.page;
        btn_down(B_SQ); frames(500);
        ok &= ui.layer == LAYR_SQ && ui.page == pg && !ui.confirm;
        btn_up(B_SQ); frame();
        ok &= !ui.layer && ui.page == pg && ui.home == (i == NPAS);
    }
    bad += check("1.2: SQ held opens SQ TOOLS on every page and OM (no SON, the page stays)", ok);
    ui_power_on();
    go_page(R_ROLL); frame();
    press(B_SQ); frames(320);
    ok = str_eq(cur_page()->title, "DTAL") && msg_is("OLD [SQ] QUCK");   /* (1.5.1, #199) */
    press(B_SQ); frames(320);
    ok &= cur_page()->graph == R_VNTS && str_eq(cur_page()->title, "AUTOMATON");
    press(B_SQ); frames(320);
    ok &= cur_page()->graph == R_MARBLS && str_eq(cur_page()->title, "MARBLS");
    press(B_SQ); frames(320);
    ok &= cur_page()->graph == R_ROLL && str_eq(cur_page()->title, "STP");
    press(B_SQ); frames(320);
    ok &= cur_page()->title && str_eq(cur_page()->title, "DTAL");
    press(B_SQ); frames(320);
    ok &= cur_page()->graph == R_VNTS && str_eq(cur_page()->title, "AUTOMATON");
    bad += check("SQ tap cycle: STP, DTAL, AUTOMATON, MARBLS, STP, DTAL, AUTOMATON", ok);
    go_title("NV"); frame();
    press(B_SQ); frames(320);
    ok = cur_page()->graph == R_VNTS;                /* (the SQ page shown last) */
    go_home(); frame();
    for (k = 0; k < NPAS; k++)                        /* a remembered page that is no SQ page any more: STP */
        if (PAS[k].graph == R_SON) ui.fam_last[AM_SQ] = (uint8_t)k;
    press(B_SQ); frames(320);
    ok &= cur_page()->graph == R_ROLL;
    bad += check("  from elsewhere the SQ page shown last; one remembered that left SQ: STP", ok);

    /* the whole sequence: RVRS (a note's ties stay after it), ST, CLAR, locks, LN, silent keys, undo */
    ui_power_on();
    tl_melody();
    memcpy(ref, TSL->step, sizeof ref);
    go_page(R_ROLL); frame();
    usb.config = 1;
    {
        uint32_t mo = mo_w;
        btn_down(B_SQ); frame();
        tl_key(1);                                      /* 3: RVRS */
        ok = ui.layer == LAYR_SQ && !gates() && mo_w == mo && msg_is("RVRSD");
    }
    usb.config = 0;
    ok &= TSL->step[6].time == ST_NOT && TSL->step[6].note[0] == 60 && TSL->step[7].time == ST_T &&
          TSL->step[4].note[0] == 64 && TSL->step[2].note[0] == 67 && TSL->step[0].time == ST_RST &&
          TSL->step[20].note[0] == 72 && tl_lock_at(4) && !tl_lock_at(3);
    bad += check("  3 RVRS: steps 1..LN mirrored, C4 + its tie as C4 then the tie, the lock moves with 4", ok);
    btn_up(B_SQ); frame();
    hold(B_SAV);
    bad += check("  SAV held: the reverse undone (steps and the lock)", !memcmp(TSL->step, ref, sizeof ref) && tl_lock_at(3));
    btn_down(B_SQ); frame();
    tl_key(3);                                          /* B3: ST > */
    ok = TSL->step[1].note[0] == 60 && TSL->step[2].time == ST_T && TSL->step[4].note[0] == 64 && tl_lock_at(4) &&
         msg_is("STD RT");
    tl_key(3);
    tl_key(2); tl_key(2);                               /* A3: ST < twice */
    ok &= !memcmp(TSL->step, ref, sizeof ref) && tl_lock_at(3);
    TSL->p[P_SLN] = 6;
    tl_key(2);
    ok &= TSL->step[5].note[0] == 60 && TSL->step[2].note[0] == 64 && TSL->step[6].time == ST_RST &&
          TSL->step[20].note[0] == 72;                 /* (inside LN 6: step 7 and 21 stay) */
    tl_key(3);
    TSL->p[P_SLN] = 8;
    ok &= !memcmp(TSL->step, ref, sizeof ref);
    bad += check("  B3 / A3 ST > <: one step round inside LN (the lock with it); back again: as it was", ok);
    tl_key(0);                                          /* 3: CLAR */
    for (ok = msg_is("SQUNC CLARD"), i = 0; i < 8u; i++)
        ok &= TSL->step[i].time == ST_RST && !TSL->step[i].n;
    ok &= TSL->step[20].note[0] == 72 && !motion_lock_count(TSL);
    bad += check("  3 CLAR: steps 1..LN empty (no dialog), past LN kept, the locks of the steps cleared go", ok);
    oct_back();
    ok = !memcmp(TSL->step, ref, sizeof ref) && tl_lock_at(3) && TSL->p[P_SLN] == 8 && msg_is("SQUNC PUT BACK") &&
         ui.layer == LAYR_SQ && song.octave == 0;
    turn(N_K1, -2);
    ok &= TSL->p[P_SLN] == 6;                         /* KNOB 1: LN (the PATTRN page's four) */
    oct_back();
    ok &= TSL->p[P_SLN] == 8;
    btn_up(B_SQ); frame();
    hold(B_SAV);                                       /* (OCT-'s put back is one undo too: the tools again) */
    ok &= TSL->step[0].time == ST_RST;
    hold(B_SAV);
    ok &= !memcmp(TSL->step, ref, sizeof ref);
    bad += check("  OCT-: the track as the layer opened (steps, locks, LN); KNOB 1..4 LN DV SWN AT", ok);

    /* RANDOM / COOK on a melodic track (fixed seeds): the rhythm stays, the notes in the scale, near the middle */
    ok = okc = 1;
    for (seed = 1; seed <= 40u; seed++) {
        ui_power_on();
        tl_melody();
        TSL->p[P_ROOT] = 2; TSL->p[P_SCAL] = 2;
        memcpy(ref, TSL->step, sizeof ref);
        go_page(R_ROLL); frame();
        rng_state = 0x93779B9u * seed;
        btn_down(B_SQ); frame();
        tl_key(4);                                      /* C4: RANDOM */
        ok &= msg_is("RANDOM NOTS") && tl_times_are(TSL, ref, NSTP) && tl_in_key(TSL) && TSL->step[20].note[0] == 72;
        for (i = 0; i < 8u; i++)
            if (TSL->step[i].n)
                ok &= TSL->step[i].note[0] >= 54 && TSL->step[i].note[0] <= 72;
        for (k = 0; k < 12u; k++) {                     /* D4: COOK, again and again */
            memcpy(mid, TSL->step, sizeof mid);
            tl_key(5);
            okc &= tl_times_are(TSL, ref, NSTP) && tl_in_key(TSL) && TSL->step[20].note[0] == 72 &&
                   memcmp(mid, TSL->step, sizeof mid) != 0;
        }
        okc &= msg_is("COOKD 12");
        btn_up(B_SQ); frame();
    }
    bad += check("  C4 RANDOM (melodic): the rhythm kept, new notes in the scale near the middle (40 seeds)", ok);
    bad += check("  D4 COOK x12: each press changes it, the rhythm and the scale kept, \"COOKD 12\"", okc);
    hold(B_SAV);
    bad += check("  SAV held after COOKs: the last one undone only", !memcmp(TSL->step, mid, sizeof mid));
    ui_power_on();
    track_defaults_steps(TSL);
    TSL->p[P_SLN] = 16;
    go_page(R_ROLL); frame();
    rng_state = 12345u;
    btn_down(B_SQ); frame();
    tl_key(5);
    ok = msg_is("NOTN TO COOK") && !undo.trk;
    tl_key(4);
    for (k = 0, i = 0; i < 16u; i++) {
        ok &= i % 2u ? TSL->step[i].time == ST_RST : 1;
        k += (uint32_t)tl_gate(&TSL->step[i]);
    }
    ok &= tl_gate(&TSL->step[0]) && k >= 3u && tl_in_key(TSL);
    btn_up(B_SQ); frame();
    bad += check("  an empty pattern: COOK says NOTN TO COOK; RANDOM writes 8ths with rests, in the scale", ok);

    /* DRUM: RANDOM (kick 3..5 with one on step 1, snare 2 .. 3 on 2 and 4, closed hat 8..12), COOK keeps the 1 */
    ok = okc = 1;
    for (seed = 1; seed <= 60u; seed++) {
        ui_power_on();
        tl_drum();
        go_page(R_ROLL); frame();
        rng_state = 0x2545491u * seed;
        btn_down(B_SQ); frame();
        tl_key(4);
        a = tl_count(TSL, DV_KCK); b2 = tl_count(TSL, DV_SNAR);
        ok &= msg_is("RANDOM BAT") && a >= 3u && a <= 5u && (tl_lanes_of(TSL, DV_KCK) & 1u) && b2 >= 2u && b2 <= 3u &&
              (tl_lanes_of(TSL, DV_SNAR) & 0x1010u) == 0x1010u && tl_count(TSL, DV_ATC) >= 8u &&
              tl_count(TSL, DV_ATC) <= 12u;
        for (k = 0; k < 10u; k++) {
            memcpy(mid, TSL->step, sizeof mid);
            tl_key(5);
            okc &= (tl_lanes_of(TSL, DV_KCK) & 1u) && memcmp(mid, TSL->step, sizeof mid) != 0 && tl_count(TSL, DV_ATC);
        }
        btn_up(B_SQ); frame();
    }
    bad += check("  DRUM RANDOM: kick 3..5 (one on 1), snare on 2 and 4 (+ a ghost), hat 8..12; 60 seeds", ok);
    bad += check("  DRUM COOK x10: each press changes it, the kick on 1 stays", okc);
    ui_power_on();
    tl_drum();
    go_page(R_ROLL); frame();
    btn_down(B_SQ); frame();
    tl_key(6);                                          /* 4: BAT */
    ok = msg_is("BASC BAT") && tl_lanes_of(TSL, DV_KCK) == 0x1111u && tl_lanes_of(TSL, DV_SNAR) == 0x1010u &&
         tl_lanes_of(TSL, DV_ATC) == 0x5555u;
    key_down(black(2)); frame(); key_up(black(2)); frame();   /* black key 3: the CLAP lane */
    ok &= ui.lane == DV_CLAP && !gates();
    tl_key(10);                                         /* B4: LL, four times round */
    ok &= tl_lanes_of(TSL, DV_CLAP) == 0xu && msg_is("CLAP VRY STP");
    tl_key(10);
    ok &= tl_lanes_of(TSL, DV_CLAP) == 0x5555u;
    tl_key(10);
    ok &= tl_lanes_of(TSL, DV_CLAP) == 0x1111u;
    tl_key(10);
    ok &= !tl_lanes_of(TSL, DV_CLAP) && msg_is("CLAP CLARD") && tl_lanes_of(TSL, DV_KCK) == 0x1111u;
    bad += check("  4 BAT: four on the floor, 2 and 4, 8th hats; black key 3 the lane, B4 LL 1 / 2 / 4 / none", ok);
    ui.lane = DV_SNAR;
    grid_acc(TSL, 4, DV_SNAR, 1);
    tl_key(9);                                          /* A4: RVRS the lane */
    ok = tl_lanes_of(TSL, DV_SNAR) == 0x0808u && ((step_accents(&TSL->step[11]) >> DV_SNAR) & 1u) &&
         !((step_accents(&TSL->step[3]) >> DV_SNAR) & 1u) && tl_lanes_of(TSL, DV_KCK) == 0x1111u;
    tl_key(8);                                          /* 4: CLAR the lane */
    ok &= !tl_lanes_of(TSL, DV_SNAR) && tl_lanes_of(TSL, DV_ATC) == 0x5555u && msg_is("SNAR CLARD");
    ui.lane = DV_TOM;
    rng_state = 77u;
    tl_key(11);                                         /* C5: RANDOM the lane: at least one hit */
    ok &= tl_count(TSL, DV_TOM) >= 1u && tl_lanes_of(TSL, DV_KCK) == 0x1111u;
    bad += check("  A4 / 4 / C5: the lane reversed (its accents with it), cleared, at random; the others stay", ok);
    a = leds_at(0); b2 = leds_at(250);
    ok = ((a ^ b2) >> white(0)) & 1u && ((a ^ b2) >> white(11)) & 1u && ((a ^ b2) >> white(7)) & 1u &&   /* (4 UCLD) */
         ((a & b2) >> black(DV_TOM)) & 1u && ((a ^ b2) >> black(0)) & 1u && !(((a | b2) >> black(8)) & 1u);
    btn_up(B_SQ); frame();
    ui_power_on();
    tl_melody();
    go_page(R_ROLL); frame();
    btn_down(B_SQ); frames(500);                       /* (the map: a peek) */
    memcpy(ref, TSL->step, sizeof ref);
    a = leds_at(0); b2 = leds_at(250);
    ok &= ((a ^ b2) >> white(5)) & 1u && !(((a | b2) >> white(6)) & 1u) && !(((a | b2) >> black(0)) & 1u) &&
          ((a ^ b2) >> white(7)) & 1u;                  /* (1.5.5: 4 UCLD on every track) */
    tl_key(6); tl_key(10);
    key_down(black(2)); frame(); key_up(black(2)); frame();
    ok &= !memcmp(TSL->step, ref, sizeof ref) && ui.lane == 0u && !gates();
    btn_up(B_SQ); frame();
    bad += check("  LDs: the tools breathe, the lane lit (DRUM); a melodic track: no BAT, no lane keys", ok);

    /* the lock (a double tap), a song playing */
    ui_power_on();
    tl_melody();
    go_page(R_ROLL); frame();
    pg = ui.page;
    press(B_SQ); frames(64); press(B_SQ); frames(500);
    ok = ui.lock == LAYR_SQ && ui.layer == LAYR_SQ && ui.page == pg;
    tl_key(1);
    ok &= TSL->step[6].note[0] == 60;
    press(B_SQ); frames(16);
    ok &= !ui.lock && !ui.layer && ui.page == pg;
    bad += check("  double tapped on STP: locked over STP, the keys act; a tap closes it", ok);
    chain.running = 1;
    memcpy(ref, TSL->step, sizeof ref);
    btn_down(B_SQ); frame();
    tl_key(4);
    ok = msg_is("STOP TO DT") && !memcmp(TSL->step, ref, sizeof ref);
    btn_up(B_SQ); frame();
    chain.running = 0;
    bad += check("  while a song plays: STOP TO DT, nothing changes", ok);
    return bad;
}

static int test_layer_lock(void)
{
    static const uint8_t LB[4] = {B_X, B_LO, B_SCL, B_DT};
    static const uint8_t LL[4] = {LAYR_X, LAYR_LO, LAYR_SCL, LAYR_DT};
    int bad = 0, ok, okk;
    uint32_t i, pg;
    ok = 1; okk = 1;
    for (i = 0; i < 4u; i++) {                          /* double tap on NV: locked, NV under it */
        ui_power_on();
        go_title("NV"); frame();
        pg = ui.page;
        press(LB[i]);
        ok &= !ui.lock && !ui.layer;                    /* the first tap: its page at once */
        frames(64);
        press(LB[i]);
        frames(500);                                    /* (no button held, long past OLD) */
        ok &= ui.lock == LL[i] && ui.layer == LL[i] && layer_locked() && !ui.home && ui.page == pg &&
              !fm1_in.buttons && ((layer_seen >> LL[i]) & 1u) && !msg_is("OLD [LO] QUCK");
        draw_head();
        okk &= layer_locked();
        press(LB[i]);                                   /* a tap: closed, no page */
        frames(16);
        okk &= !ui.lock && !ui.layer && !ui.home && ui.page == pg;
    }
    bad += check("#83 X LO SCL DT double tapped: the map stays open with no button held, over the page as it was", ok);
    bad += check("  a tap of the button closes it, no page opens", okk);
    {   /* #183: in every lock PLAY starts and stops (LO's lock no RSTART: that needs LO held) */
        static const uint8_t PB[6] = {B_X, B_LO, B_SCL, B_DT, B_SQ, B_RC};
        static const uint8_t PL[6] = {LAYR_X, LAYR_LO, LAYR_SCL, LAYR_DT, LAYR_SQ, LAYR_RC};
        ok = 1;
        for (i = 0; i < 6u; i++) {
            uint32_t k;
            ui_power_on();
            go_title("NV"); frame();
            press(PB[i]); frames(64); press(PB[i]); frames(100);
            transport_req = 0;
            okk = ui.lock == PL[i];
            press(B_PLAY);                              /* stopped: PLAY */
            okk &= transport_req == 1u;
            events_block(CTL);
            okk &= song.playing != 0;
            for (k = 0; k < 2u; k++) {                  /* playing: PLAY stops, twice over */
                press(B_PLAY);
                okk &= transport_req == 2u;
                events_block(CTL);
                okk &= !song.playing && ui.lock == PL[i];
                press(B_PLAY);
                okk &= transport_req == 1u;
                events_block(CTL);
                okk &= song.playing != 0;
            }
            stop_transport();
            transport_req = 0;
            if (!okk)
                printf("    #183: %s locked, PLAY does not start / stop\n", LAYRS[PL[i]].head);
            ok &= okk;
        }
        bad += check("#183 X LO SCL DT SQ RC locked: PLAY starts and stops (no RSTART without LO held)", ok);
    }
    /* the keys and KNOB 1..4 act as held */
    ui_power_on();
    go_title("NV"); frame();
    press(B_LO); press(B_LO); frames(100);
    usb.config = 1;
    {
        uint32_t mo = mo_w;
        int16_t l0 = trk[PROJ_TRACK_RNS].p[P_LVL];
        key_down(black(1)); frame(); key_up(black(1)); frame();
        ok = trk[PROJ_TRACK_DRUMS].p[P_MUT] == 1 && !gates() && mo_w == mo;
        turn(N_K1, 3);
        ok &= trk[PROJ_TRACK_RNS].p[P_LVL] == l0 + 3 && str_eq(cur_page()->title, "NV");
        press(B_OCTDN);                                 /* OCT-: the mix put back, still locked */
        ok &= !trk[PROJ_TRACK_DRUMS].p[P_MUT] && trk[PROJ_TRACK_RNS].p[P_LVL] == l0 && msg_is("MX PUT BACK") && ui.lock == LAYR_LO;
    }
    bad += check("  LO locked: black key 2 mutes Drums, KNOB 1 Rings LVL, OCT- restores both, still locked", ok);
    ui_power_on();
    go_title("NV"); frame();
    press(B_X); press(B_X); frames(100);
    key_down(white(4)); frame();                        /* C4: LP while held */
    ok = (perf_held & P_BT(P_LP)) && !gates();
    key_up(white(4)); frame();
    ok &= !(perf_held & P_BT(P_LP));
    turn(N_K2, 20);
    ok &= perf_k[1] == 20;
    press(B_X); frames(16);
    ok &= !ui.lock && !perf_k[1];                      /* (closed: the macros snap back, as X let go) */
    bad += check("  X locked: a key's effect while held, KNOB 2 CRUS; closed: the macros snap back", ok);
    ui_power_on();
    go_title("NV"); frame();
    press(B_SCL); press(B_SCL); frames(100);
    key_down(white(1)); frame(); key_up(white(1)); frame();   /* 3: ROOT  */
    ok = TSL->p[P_ROOT] == 7 && !gates();
    turn(N_K2, 1);
    ok &= TSL->p[P_SCAL] == 1 && str_eq(cur_page()->title, "NV");
    bad += check("  SCL locked: a key sets ROOT, KNOB 2 SCL, the page stays NV", ok);
    ui_power_on();
    go_title("NV"); frame();
    press(B_DT); press(B_DT); frames(100);
    turn(N_K1, 1);
    ok = TSL->eng_req != trk[1].eng_req || TSL->eng_req != TRK_D[0][0];
    ok &= str_eq(cur_page()->title, "NV") && ui.lock == LAYR_DT;
    key_down(white(LY_NT)); frame(); key_up(white(LY_NT)); frame();   /* NT: the dialog closes it */
    ok &= ui.confirm == C_NT_SOUND && !ui.lock && !ui.layer;
    press(B_OCTDN);
    bad += check("  DT locked: KNOB 1 the engine; NT's dialog closes the lock", ok);
    /* closing: another page button opens its page, OM goes home, another layer's tap its page, the menu */
    ui_power_on();
    go_title("NV"); frame();
    press(B_LO); press(B_LO); frames(100);
    press(B_LO);
    ok = !ui.lock && !ui.layer && str_eq(cur_page()->title, "LO");
    press(B_SCL); press(B_SCL); frames(100);
    ok &= ui.lock == LAYR_SCL && str_eq(cur_page()->title, "LO");
    press(B_OM); frames(16);
    ok &= !ui.lock && !ui.layer && ui.home;
    press(B_LO); press(B_LO); frames(100);
    press(B_SCL); frames(400);
    ok &= !ui.lock && !ui.layer && cur_page()->fam == AM_SCL;
    press(B_X); press(B_X); frames(100);
    hold(B_OM);
    ok &= ui.menu && !ui.lock && !ui.layer;
    hold(B_OM);
    bad += check("  LO, OM, another layer's button, the menu close it (and act as always)", ok);
    ui_power_on();
    go_title("NV"); frame();
    press(B_LO); press(B_LO); frames(100);
    btn_down(B_LO); frames(500);                       /* its button held: the map stays (a peek), let go: closed */
    ok = !ui.lock && ui.layer == LAYR_LO;
    btn_up(B_LO); frame();
    ok &= !ui.layer && str_eq(cur_page()->title, "NV");
    frames(400);
    {
        int16_t a = TSL->p[P_ATK];
        turn(N_K1, 1);
        ok &= TSL->p[P_ATK] == a + 1;                  /* (the page's knobs again after the quiet time) */
    }
    bad += check("  its button held after the lock: a peek, let go closes it; KNOB 1 is NV's again", ok);
    /* Marbles extends the SQ page cycle; a tap and a peek still never enter a parameter lock. */
    ui_power_on();
    go_page(R_TRK); frame();
    press(B_SQ); frames(400);
    ok = str_eq(cur_page()->title, "STP") && !ui.lock;
    press(B_SQ); frames(400);
    ok &= str_eq(cur_page()->title, "DTAL") && !ui.lock && !ui.layer;
    press(B_SQ); frames(400);
    ok &= str_eq(cur_page()->title, "AUTOMATON") && !ui.lock && !ui.layer;
    press(B_SQ); frames(400);
    ok &= str_eq(cur_page()->title, "MARBLS") && !ui.lock && !ui.layer;
    /* A tap advances once; a subsequent hold is only a peek and must not advance again. */
    press(B_SQ);
    ok &= str_eq(cur_page()->title, "STP") && !ui.lock && !ui.layer;
    btn_down(B_SQ); frames(500);
    ok &= ui.layer == LAYR_SQ && !ui.lock;
    btn_up(B_SQ); frame();
    ok &= !ui.layer && !ui.lock && str_eq(cur_page()->title, "STP");
    /* The final page also supports a direct peek without changing the selected page. */
    for (i = 0; i < NPAS && PAS[i].graph != R_MARBLS; i++)
        ;
    if (i < NPAS) {
        ui.page = (uint8_t)i;
        page_entered();
    }
    btn_down(B_SQ); frames(500);
    ok &= ui.layer == LAYR_SQ && !ui.lock;
    btn_up(B_SQ); frame();
    ok &= !ui.layer && !ui.lock && str_eq(cur_page()->title, "MARBLS");
    press(B_LO); frames(400);
    ok &= str_eq(cur_page()->title, "SON") && !ui.lock;
    press(B_LO);
    btn_down(B_LO); frames(500);
    ok &= ui.layer == LAYR_LO && !ui.lock;
    btn_up(B_LO); frame();
    ok &= !ui.layer && !ui.lock && str_eq(cur_page()->title, "SON");
    press(B_SCL);
    lay_combo(B_SCL, white(2));
    key_up(white(2)); btn_up(B_SCL); frame(); frames(400);
    ok &= !ui.layer && !ui.lock && TSL->p[P_ROOT] == 9 && cur_page()->fam == AM_SCL;
    bad += check("  unchanged: a tap opens the page, slow taps cycle, a tap then a peek or a combo: no lock", ok);
    ui_power_on();
    go_page(R_TRK); frame();
    press(B_LO); frames(16);
    press(B_LO); frames(16);
    press(B_LO); frames(400);
    ok = !ui.lock && str_eq(cur_page()->title, "SON");   /* (another button between the taps: two taps) */
    ui_power_on();
    go_title("NV"); frame();
    press(B_X); press(B_X); frames(100);
    press(B_PLAY);
    ok &= song.playing || transport_req;
    ok &= ui.lock == LAYR_X;
    stop_transport();
    bad += check("  another button between the taps: no lock; PLAY in a locked layer plays, the lock stays", ok);
    {   /* DT on STP clears a step: two quick taps clear two (no lock) */
        track_t *t;
        ui_power_on();
        t = TSL;
        my_steps(t);
        go_page(R_ROLL); frame();
        ui.cursor = 0;
        press(B_DT); press(B_DT); frames(100);
        bad += check("  DT on STP (it clears the step): two quick taps clear two steps, no lock",
                     !ui.lock && !ui.layer && ui.cursor == 2u && t->step[0].time == ST_RST);
    }
    return bad;
}

/* 1.1.5: the RC layer (ui_layer.c). RC held past OLD on any page opens it (up to 1.1.4 RC held on SQ asked "CLAR Tn
 * SQUNC?", Discussion #91: gone, and its "OLD: CLAR" hint and the footer's RC + trash with it); a tap still
 * arms / disarms. 3 CLAR (no dialog, SAV held undoes it), 3 CLCK, A3 COUNT-N, B3 CLCK LVL (each the next
 * value, the same store as MNU > AUDO, saved when the layer closes), KNOB 1..3 the same; OCT- puts back; the LDs;
 * the double-tap lock (the arming as before the taps); RC in another layer still arms */
static void rec_down(void) { btn_down(B_RC); }
static void rec_up(void) { btn_up(B_RC); frame(); }
static uint32_t menu_rec(uint32_t r) { return menu_get(r == 0u ? M_CLCK : r == 1u ? M_COUNTN : M_CLKLVL); }
static int test_rec_layer(void)
{
    static const uint8_t [8] = {R_ROLL, R_VNTS, R_USR, R_PATS, R_SON, R_TOOLS, R_ADSR, R_TRK};
    int bad = 0, ok = 1;
    uint32_t k, i, n;
    step_t before[NSTP];
    for (k = 0; k < 9u; k++) {                          /* every page (and OM): held, the layer; let go, nothing */
        ui_power_on();
        song.sel = 1;
        my_steps(&trk[1]);
        if (k < 8u)
            go_page([k]);
        frame();
        memcpy(before, trk[1].step, sizeof before);
        n = ui.page;
        rec_down(); frames(512);
        ok &= ui.layer == LAYR_RC && ui.ly == LAYR_RC && !ui.confirm && song.rec == 0u && !transport_req &&
              !str_eq(ui.msg, "OLD: CLAR");
        rec_up();
        ok &= !ui.layer && !ui.confirm && song.rec == 0u && !transport_req && ui.page == n && (k < 8u ? !ui.home : ui.home) &&
              !memcmp(trk[1].step, before, sizeof before);
    }
    bad += check("RC layer: RC held on STP AUTOMATON USR PRASS SON TOOLS NV MXR OM opens it", ok);
    bad += check("  no CLAR dialog any more, nothing armed, cleared or started (#91's hold replaced)", ok);
    ok = 1;
    for (k = 0; k < 4u; k++) {                          /* the menu's OLD time, as the other layers */
        ui_power_on();
        settings_hold = (uint8_t)k;
        rec_down();
        for (i = 0; i < 40u && !ui.layer; i++)
            frame();
        ok &= ui.layer == LAYR_RC && i * 16u >= OLD_MS[k] && i * 16u <= OLD_MS[k] + 32u;
        rec_up();
    }
    bad += check("  it opens after MNU > OLD (0.3 .. 0.6 s), not the old 0.7 s", ok);
    ui_power_on();
    press(B_RC);
    ok = ui.home && song.rec == 1u && transport_req == 1u && !ui.layer;
    frames(400); transport_req = 0; song.playing = 1;
    press(B_RC);
    ok &= song.rec == 0u && !ui.layer && song.playing;
    song.playing = 0;
    go_page(R_ROLL); frame(); frames(400);
    press(B_RC);
    ok &= song.rec == 1u && transport_req == 0u && msg_is("KYS WRT STPS");
    bad += check("  a tap still arms / disarms when let go (OM starts PLAY, STP: step recording)", ok);
    ui_power_on();
    rec_down(); frame();
    press(B_PLAY);                                      /* RC + PLAY: PLAY plays, RC let go arms (no map) */
    ok = transport_req == 1u && !ui.layer;
    song.playing = 1; transport_req = 0;
    rec_up();
    ok &= song.rec == 1u && !ui.layer && song.playing;
    bad += check("  RC held + PLAY: plays, and RC let go before OLD still arms (no combo)", ok);
    ui_power_on();
    song.sel = 2;
    chain.running = 1;
    press(B_RC);
    ok = song.rec == 0u && msg_is("STOP TO RCORD");
    chain.running = 0;
    frames(400);
    btn_down(B_LO); frame();
    press(B_RC);                                       /* RC in LO's layer: a tap, armed */
    ok &= song.rec == 4u && ui.ly == LAYR_LO;
    btn_up(B_LO); frame();
    frames(400);
    btn_down(B_LO); frames(512); press(B_RC);
    ok &= song.rec == 0u && ui.layer == LAYR_LO;
    btn_up(B_LO); frame();
    bad += check("  a song playing: STOP TO RCORD; RC in another layer still arms / disarms", ok);

    /* 3 CLAR: no dialog, SAV held undoes it; an empty track: NOTN TO CLAR; a song playing: STOP TO DT */
    ui_power_on();
    song.sel = 1;
    my_steps(&trk[1]);
    go_page(R_ROLL); frame();
    memcpy(before, trk[1].step, sizeof before);
    rec_down(); frame();
    key_down(white(0)); frame();                        /* a combo: the map at once, cleared */
    ok = ui.layer == LAYR_RC && seq_is_empty(&trk[1]) && !ui.confirm && msg_is("SQUNC CLARD") && !gates() &&
         str_eq(ui.msg2, "[SAV] OLD TO UNDO");
    key_up(white(0)); frame();
    rec_up();
    ok &= !ui.layer && song.rec == 0u && !transport_req && seq_is_empty(&trk[1]);
    bad += check("RC + 3: CLAR T2's sequence at once (no dialog, the key silent), nothing armed", ok);
    frames(400);
    hold(B_SAV);
    bad += check("  SAV held undoes the clear", !memcmp(trk[1].step, before, sizeof before));
    rec_down(); frame(); key_down(white(0)); frame(); key_up(white(0)); frame(); rec_up();
    track_defaults_steps(&trk[1]);
    rec_down(); frame(); key_down(white(0)); frame();
    ok = msg_is("NOTN TO CLAR");
    key_up(white(0)); frame(); rec_up();
    my_steps(&trk[1]);
    chain.running = 1;
    rec_down(); frame(); key_down(white(0)); frame();
    ok &= msg_is("STOP TO DT") && !seq_is_empty(&trk[1]);
    key_up(white(0)); frame(); rec_up();
    chain.running = 0;
    song.playing = 1; song.rec = 2u;                    /* recording live: a retake, the arming and PLAY stay */
    rec_down(); frame(); key_down(white(0)); frame();
    ok &= seq_is_empty(&trk[1]) && song.rec == 2u && song.playing;
    key_up(white(0)); frame(); rec_up();
    song.playing = 0;
    bad += check("  empty: NOTN TO CLAR; a song playing: STOP TO DT; armed and playing: clears, records on", ok);

    /* 3 A3 B3: the settings, the next value each press, MNU > AUDO's values; KNOB 1..3 */
    ui_power_on();
    ui_rec_prefs = 0;
    rp_apply();
    ok = 1;
    rec_down(); frames(512);
    for (k = 0; k < 3u; k++) {
        static const char *const NM[3][3] = {{"CLCK RC", "CLCK ON", "CLCK O"},
                                             {"COUNT-N 1 BAR", "COUNT-N 2 BARS", "COUNT-N O"},
                                             {"CLCK LVL ", "CLCK LVL LOW", "CLCK LVL MD"}};
        static const uint32_t WANT[3][3] = {{1, 2, 0}, {1, 2, 0}, {2, 0, 1}};
        for (i = 0; i < 3u; i++) {
            key_down(white(k + 1u)); frame(); key_up(white(k + 1u)); frame();
            ok &= menu_rec(k) == WANT[k][i] && msg_is(NM[k][i]) && !gates() &&
                  str_eq(menu_vname(k == 0u ? M_CLCK : k == 1u ? M_COUNTN : M_CLKLVL, menu_rec(k)),
                         rl_name(k, rp_get(RL_[k])));
        }
    }
    ok &= ui_rec_prefs == 0u;                           /* (round: as it was) */
    bad += check("RC + 3 CLCK O>RC>ON, A3 COUNT-N O>1 BAR>2 BARS, B3 LVL MD>>LOW: MNU's values", ok);
    key_down(white(1)); frame(); key_up(white(1)); frame();        /* CLCK RC */
    key_down(white(2)); frame(); key_up(white(2)); frame();        /* COUNT-N 1 BAR */
    key_down(white(3)); frame(); key_up(white(3)); frame();        /* LVL  */
    ok = click_mode == 1u && cin_bars == 1u && click_lvl == 2u && lys.rp_dirty;
    rec_up();
    ok &= !ui.layer && !lys.rp_dirty;                  /* (closed: settings_save) */
    {
        persist_t p = {0};
        uint8_t was = ui_rec_prefs;
        p.magic = PRSST_MAC; p.panel = panel;
        settings_export(&p); ui_rec_prefs = 0;
        ok &= settings_import(&p, sizeof p) && ui_rec_prefs == was && menu_get(M_CLCK) == 1u &&
              menu_get(M_COUNTN) == 1u && menu_get(M_CLKLVL) == 2u;
    }
    bad += check("  applied at once (click.c, seq.c), saved when the layer closes, kept with the settings", ok);
    rec_down(); frames(512);
    turn(N_K1, 1);                                     /* CLCK RC -> ON */
    turn(N_K2, -1);                                    /* COUNT-N 1 BAR -> O */
    turn(N_K3, -5);                                    /* LVL  -> LOW (stops at the end) */
    turn(N_K4, 3);                                     /* nothing */
    ok = menu_get(M_CLCK) == 2u && menu_get(M_COUNTN) == 0u && menu_get(M_CLKLVL) == 0u && ui.home;
    rec_up();
    bad += check("  KNOB 1..3 CLCK COUNT-N LVL, stopping at the ends; KNOB 4 nothing; the page untouched", ok);

    /* OCT- puts back the settings and the track as the layer opened */
    ui_power_on();
    ui_rec_prefs = 0; rp_apply();
    song.sel = 1;
    my_steps(&trk[1]);
    memcpy(before, trk[1].step, sizeof before);
    rec_down(); frames(512);
    key_down(white(1)); frame(); key_up(white(1)); frame();
    key_down(white(0)); frame(); key_up(white(0)); frame();
    ok = seq_is_empty(&trk[1]) && click_mode == 1u;
    press(B_OCTDN);
    ok &= !memcmp(trk[1].step, before, sizeof before) && ui_rec_prefs == 0u && click_mode == 0u &&
          msg_is("RC PUT BACK") && song.octave == 0 && ui.layer == LAYR_RC;
    rec_up();
    bad += check("  OCT- puts back CLCK and the cleared track; no octave shift", ok);

    /* the LDs: CLAR breathes when there is something; a setting on lit (LVL: with the click on), else breathing */
    ui_power_on();
    ui_rec_prefs = 0; rp_apply();
    my_steps(TSL);
    rec_down(); frames(512);
    {
        uint32_t a = leds_at(0), b = leds_at(250), w0 = 1u << white(0), w1 = 1u << white(1), w2 = 1u << white(2),
                 w3 = 1u << white(3);
        ok = ((a ^ b) & (w0 | w1 | w2 | w3)) == (w0 | w1 | w2 | w3) && !(a & b) && !((a | b) & ~(w0 | w1 | w2 | w3));
        rp_put(RP_CLCK, 2); rp_put(RP_COUNTN, 2);
        a = leds_at(0); b = leds_at(250);
        ok &= (a & b) == (w1 | w2 | w3) && (a ^ b) == w0;
        track_defaults_steps(TSL);
        a = leds_at(0); b = leds_at(250);
        ok &= !((a | b) & w0);
    }
    rec_up();
    bad += check("  LDs: CLAR breathes (dark when empty), CLCK / COUNT-N lit when on, LVL with the click", ok);

    /* the double-tap lock: the arming as before the taps, the keys and knobs as held, a tap of RC closes it */
    ui_power_on();
    ui_rec_prefs = 0; rp_apply();
    go_title("NV"); frame();
    n = ui.page;
    press(B_RC);
    ok = song.rec == 1u && transport_req == 1u && msg_is("OLD [RC] QUCK");   /* (until it has been opened once) */
    frames(64);
    press(B_RC);
    frames(500);
    ok &= ui.lock == LAYR_RC && ui.layer == LAYR_RC && layer_locked() && song.rec == 0u && transport_req == 0u &&
          ui.page == n && !fm1_in.buttons && !msg_is("OLD [RC] QUCK") && ((layer_seen >> LAYR_RC) & 1u);
    key_down(white(1)); frame(); key_up(white(1)); frame();
    turn(N_K2, 1);
    ok &= click_mode == 1u && cin_bars == 1u && !gates() && ui.lock == LAYR_RC;
    press(B_PLAY);                                      /* PLAY works in it */
    ok &= transport_req == 1u && ui.lock == LAYR_RC;
    transport_req = 0;
    press(B_RC);                                       /* a tap: closed, nothing armed */
    frames(16);
    ok &= !ui.lock && !ui.layer && song.rec == 0u && ui.page == n && !lys.rp_dirty;
    bad += check("#83 RC double tapped: locked, the arming as before; keys, knobs, PLAY; a RC tap closes it", ok);
    ui_power_on();
    song.playing = 1;
    press(B_RC); frames(64); press(B_RC); frames(100);
    ok = ui.lock == LAYR_RC && song.rec == 0u && song.playing && transport_req == 0u;
    press(B_RC); frames(16);
    song.playing = 0;
    press(B_LO); press(B_LO); frames(100);            /* another layer locked: RC still arms, the lock stays */
    press(B_RC);
    ok &= ui.lock == LAYR_LO && song.rec == 1u;
    bad += check("  playing: the transport stays; in LO's lock a RC tap arms, LO stays locked", ok);
    return bad;
}

/* The compact X layer maps only LP, P, LANR and PASR; retired effect codes remain unreadable. */
static int test_fx_map(void)
{
    int bad = 0, ok;
    uint32_t b4 = white(10), p, snd;
    ui_power_on();
    memset(fx_keys, 0, 10);
    frame();
    for (ok = 1, p = 0; p < P_KYS; p++)
        ok &= perf_map[p] == P_D[p];
    bad += check("X map: old or empty settings load the compact defaults (LP, P, LANR, PASR)", ok);
    snd = TSL->preset | (uint32_t)TSL->eng_req << 8;
    btn_down(B_X); key_down(b4); frame();
    ok = perf_held == P_BT(P_L) && ui.layer == LAYR_X;
    turn(N_PRST, 1); keyboard_block();
    ok &= perf_map[10] == P_PS && perf_held == P_BT(P_PS) && msg_is("B4 PASR");
    turn(N_PRST, 1); keyboard_block();
    ok &= perf_map[10] == P_N && !perf_held && msg_is("B4 NON");
    turn(N_PRST, 1); keyboard_block();
    ok &= perf_map[10] == P_LP && perf_held == P_BT(P_LP) && msg_is("B4 LP");
    turn(N_PRST, 1); keyboard_block();
    ok &= perf_map[10] == P_P && perf_held == P_BT(P_P) && msg_is("B4 P");
    turn(N_PRST, 1); keyboard_block();
    ok &= perf_map[10] == P_L && perf_held == P_BT(P_L) && msg_is("B4 LANR");
    ok &= (TSL->preset | (uint32_t)TSL->eng_req << 8) == snd && !gates();
    bad += check("X + held key + PRSTS cycles LANR / PASR / NON / LP / P; no sound load", ok);
    btn_down(B_DT); frame(); btn_up(B_DT); frame(); keyboard_block();
    ok = perf_map[10] == P_L && perf_held == P_BT(P_L) && msg_is("B4 LANR (D)") && ui.layer == LAYR_X;
    bad += check("DT with a key held restores its compact default", ok);
    key_up(b4); frame();
    turn(N_PRST, 1);
    ok = !perf_held && perf_map[10] == P_L && msg_is("OLD A KY: ASSN");
    btn_up(B_X); frame();
    bad += check("PRSTS without a held key changes nothing; X exit saves the map", ok && !ui.layer && !lys.rp_dirty);
    {
        persist_t pp;
        settings_export(&pp);
        memset(fx_keys, 0, 10);
        frame();
        ok = perf_map[10] == P_L;
        ok &= settings_import(&pp, (int)sizeof pp) == 1;
        frame();
        ok &= perf_map[10] == P_L;
        for (p = 0; p < P_KYS; p++)
            ok &= p == 10u || perf_map[p] == P_D[p];
        memset(&pp.favorites, 0, sizeof pp.favorites);
        pp.magic = 0x50455233u;
        ok &= settings_import(&pp, (int)(sizeof pp - sizeof pp.favorites)) == 2;
        frame();
        for (p = 0; p < P_KYS; p++)
            ok &= perf_map[p] == P_D[p];
        bad += check("compact X map survives settings export/import; older settings restore defaults", ok);
    }
    /* The lock leaves the same compact map editable with one hand. */
    ui_power_on();
    memset(fx_keys, 0, 10);
    go_title("NV"); frame();
    press(B_X); press(B_X); frames(100);
    ok = ui.lock == LAYR_X;
    key_down(b4); frame();
    turn(N_PRST, 1); keyboard_block();
    ok &= perf_map[10] == P_PS && perf_held == P_BT(P_PS) && msg_is("B4 PASR");
    btn_down(B_DT); frame(); btn_up(B_DT); frame(); keyboard_block();
    ok &= perf_map[10] == P_L && perf_held == P_BT(P_L) && ui.lock == LAYR_X && ui.layer == LAYR_X &&
          str_eq(cur_page()->title, "NV");
    key_up(b4); frame();
    press(B_DT);
    ok &= !ui.lock && !perf_held;
    bad += check("X double-tap lock: PRSTS remaps a held key, DT restores default, then closes the lock", ok);
    ok = str_eq(P_CLL[perf_map[10]], "LN") && str_eq(P_CLL[perf_map[11]], "PSR") &&
         perf_map[12] == P_N;
    bad += check("compact map cells show LANR / PASR and leave other keys empty", ok);
    memset(fx_keys, 0, 10);
    frame();
    return bad;
}

/* #40: KNOB 4's DPT rises to the right (it fell); MNU > X LATC ON: a key with X turns its effect on, again off,
 * nothing held needed; the macros stay after X; X + OCT- all off; the menu turns them off; X's LD shows them;
 * O (the default, and every older setting): as before */
static int test_fx_latch(void)
{
    int bad = 0, ok;
    uint32_t lpf = white(4), m1 = black(0);
    ui_power_on();
    btn_down(B_X); frame();
    turn(N_K4, 5);  ok = perf_k[3] == 0;                         /* DPT 100 %: right stays at 100 */
    turn(N_K4, -30); ok &= perf_k[3] == 30;                      /* left: 70 % */
    turn(N_K4, 10); ok &= perf_k[3] == 20;                       /* right: 80 % */
    key_down(white(10)); frame(); perf_begin(CTL);                /* LANR: KNOB 4 is DPT, right is more */
    turn(N_K4, 10); ok &= perf_k[3] == 10;
    key_up(white(10)); frame(); btn_up(B_X); frame();
    bad += check("#40 X + KNOB 4: DPT rises to the right and falls to the left; LANR depth increases to the right",
                 ok && !perf_k[3]);
    /* O (the default; a byte older settings leave 0) */
    ui_power_on();
    ok = !(fx_latch & 1u);
    btn_down(B_X); key_down(lpf); frame(); key_up(lpf); frame(); btn_up(B_X); frame();
    ok &= !perf_latched && !perf_held;
    bad += check("  X LATC O by default: a key's effect ends when it is let go", ok);
    /* ON */
    ui_power_on();
    fx_latch = 1;
    frame();                                                      /* (ui_input hands the setting to the SR) */
    btn_down(B_X); key_down(lpf); frame(); key_up(lpf); frame();
    turn(N_K2, 30);
    ok = perf_latched == P_BT(P_LP) && !perf_held && ui.layer == LAYR_X && str_eq(layer_head(), "[X] LATC") &&
         (layer_leds(0) >> lpf) & 1u;
    btn_up(B_X); frame();
    ok &= perf_latched == P_BT(P_LP) && perf_k[1] == 30 && !ui.layer;
    ok &= perf_begin(CTL) && (perf_act & P_BT(P_LP));                 /* it runs with nothing held */
    bad += check("  X LATC ON: X + C4 latches LP, CRUS stays at 30 after X is let go", ok);
    ui_leds();
    memset(led_pos, 0x, sizeof led_pos);
    led_pos[panel.btn[B_X]] = 0u << 3 | 1u;
    go_home(); ui_leds();
    ok = (fm1_led[0] & 2u) != 0u;
    btn_down(B_X); key_down(m1); frame(); key_up(m1); frame();   /* a mute latches too */
    ok &= perf_latched == (P_BT(P_LP) | P_BT(P_M1));
    key_down(lpf); frame(); key_up(lpf); frame();                 /* C4 again: LP off */
    ok &= perf_latched == P_BT(P_M1);
    btn_up(B_X); frame();
    bad += check("  the X LD lit while something is on; a mute key latches; C4 again: LP off", ok);
    btn_down(B_X); frame(); turn(N_K1, -40);
    ok = song.octave == 0 && oct_leds() == 1u;
    btn_down(B_OCTDN); frame(); btn_up(B_OCTDN); frame();
    ok &= !perf_latched && !perf_k[0] && !perf_k[1] && song.octave == 0 && msg_is("X ALL O");
    btn_up(B_X); frame();
    bad += check("  X + OCT-: every latched effect and macro off (no octave)", ok);
    /* the quick combo: X down and OCT- before OLD, nothing else touched (it was nobody's: no ALL O, no octave) */
    btn_down(B_X); key_down(lpf); frame(); key_up(lpf); frame(); turn(N_K2, 20); btn_up(B_X); frame();
    frames(400);
    ok = perf_latched == P_BT(P_LP) && perf_k[1] == 20 && !ui.layer;
    btn_down(B_X); frame(); btn_down(B_OCTDN); frame();
    ok &= ui.layer == LAYR_X && song.octave == 0;               /* (a combo: the map at once) */
    btn_up(B_OCTDN); frame();
    ok &= !perf_latched && !perf_k[1] && song.octave == 0 && msg_is("X ALL O");
    {   uint32_t h = ui.home, pg = ui.page;
        btn_up(B_X); frame();
        ok &= !ui.layer && ui.home == h && ui.page == pg && !ui.lock;   /* (no tap: no page) */
    }
    bad += check("  X LATC: X + OCT- quick (before OLD): all off, no octave, no page", ok);
    btn_down(B_X); key_down(lpf); frame(); key_up(lpf); frame(); btn_up(B_X); frame();
    frames(400);
    btn_down(B_X); btn_down(B_OCTDN); frame(); btn_up(B_OCTDN); frame();   /* (both in one frame) */
    ok = !perf_latched && song.octave == 0 && msg_is("X ALL O");
    btn_up(B_X); frame();
    btn_down(B_X); frame(); frames(800);                         /* held past OLD, then OCT- */
    ok &= ui.layer == LAYR_X;
    press(B_OCTDN);
    ok &= song.octave == 0;
    btn_up(B_X); frame();
    press(B_OCTDN);                                               /* no X: the octave as always */
    ok &= song.octave == -1 && !ui.layer;
    press(B_OCTUP);
    ok &= song.octave == 0;
    bad += check("  X LATC: X + OCT- in one frame / held: no octave; OCT- alone: the octave", ok);
    fx_latch = 0;
    frame();
    btn_down(B_X); frame(); btn_down(B_OCTDN); frame(); btn_up(B_OCTDN); frame();
    ok = song.octave == -1 && ui.layer == LAYR_X;               /* LATC O: X's OLD layer, OCT- is the octave */
    {   uint32_t h = ui.home, pg = ui.page;
        btn_up(B_X); frame();
        ok &= !ui.layer && ui.home == h && ui.page == pg;
    }
    btn_down(B_X); frame(); frames(800); press(B_OCTUP); btn_up(B_X); frame();
    ok &= song.octave == 0;
    btn_down(B_X); frame(); btn_up(B_X); frame();               /* X tap: its page still */
    ok &= !ui.home && cur_page()->fam == AM_X;
    go_home();
    frames(400);
    btn_down(B_LO); frame(); btn_down(B_OCTDN); frame();          /* a ST layer the same: LO + OCT- quick */
    ok &= ui.layer == LAYR_LO;
    btn_up(B_OCTDN); frame();
    ok &= song.octave == 0 && msg_is("MX PUT BACK");
    btn_up(B_LO); frame();
    ok &= ui.home && !ui.layer;
    bad += check("  X LATC O: X + OCT- quick / held shifts the octave (no page); X tap: the X page; "
                 "LO + OCT- quick: put back, no octave", ok);
    fx_latch = 1;
    frame();
    btn_down(B_X); key_down(lpf); frame(); key_up(lpf); frame(); btn_up(B_X); frame();
    hold(B_OM);
    ok = ui.menu && !perf_latched;
    ui.menu_sel = M_LATC;
    press(B_OCTDN); ok &= !(fx_latch & 1u) && ui.menu;
    press(B_OCTUP); ok &= (fx_latch & 1u) && ui.menu;
    turn(N_K1, -1); ok &= !(fx_latch & 1u);
    turn(N_K1, 1); ok &= (fx_latch & 1u) != 0u;
    turn(N_K1, -1); ok &= !(fx_latch & 1u);
    press(B_OM);
    bad += check("  the menu turns the latched effects off; MNU > X LATC: OCT+ / KNOB 1 right ON, OCT- / left O",
                 ok && !ui.menu);
    {   /* kept with the settings, in the favorites record (an older one: O) */
        persist_t p;
        fx_latch = 1;
        settings_export(&p);
        fx_latch = 0;
        ok = settings_import(&p, (int)sizeof p) == 1 && (fx_latch & 1u);
        memset(&p.favorites, 0, sizeof p.favorites);
        p.magic = 0x50455233u;                                    /* PR3: no favorites */
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && !(fx_latch & 1u);
        bad += check("  X LATC saved with the settings; settings from before it: O", ok);
    }
    fx_latch = 0;
    return bad;
}

/* #48: the note divisions step by their length, longest first (triplets between their neighbours), on every list
 * that has them (SQ DV, ARP RAT, the supported sequencer and arp divisions); the stored values and their sound stay */
static int test_div_order(void)
{
    int bad = 0, ok = 1;
    uint32_t id, c, k, found = 0;
    static const param_desc_t *const LSTS[] = {&TP[P_SDV], &TP[P_ARAT]};
    ui_power_on();
    for (k = 0; k < NLM(LSTS); k++) {           /* left end -> right end: each one shorter than the one before */
        const param_desc_t *d = LSTS[k];
        int32_t v = d->def, n, seen = 0;
        uint32_t prev = 0xu, len;
        for (n = 0; n < 40; n++) v = param_turn(d, v, -1);
        for (n = 0; n <= d->max - d->min; n++) {
            len = div_samples((uint32_t)v);
            if (!(len < prev && enum_rank(d, v) == d->min + n && !((seen >> v) & 1))) {
                printf("  %s: %s (value %d, place %d, length %u) after %u\n", d->label, d->names[v], (int)v,
                       (int)enum_rank(d, v), len, prev);
                ok = 0;
            }
            seen |= 1 << v;
            prev = len;
            v = param_turn(d, v, 1);
        }
        ok &= seen == (1 << (d->max - d->min + 1)) - 1;
    }
    ok &= str_eq(N_DV[2], "1/16") && str_eq(N_DV[4], "8T") && str_eq(N_DV[9], "4BAR") && TP[P_SDV].def == 2;
    ok &= param_turn(&TP[P_SDV], 2, 1) == 5 && param_turn(&TP[P_SDV], 2, -1) == 4 &&   /* 1/16: right 16T, left 8T */
          param_turn(&TP[P_SDV], 3, 1) == 3 && param_turn(&TP[P_SDV], 9, -1) == 9 &&   /* the ends hold */
          param_turn(&TP[P_SDV], 2, -6) == 8 && param_turn(&TP[P_SDV], 2, 40) == 3;    /* 6 left: 2BAR; far: clamped */
    bad += check("#48 DV / ARP RAT step longest -> shortest, every value once, the ends hold", ok);
    ok = 1;                                         /* the real knob on the pages that show them, the gauge follows */
    for (id = 0; id < NPAS; id++)
        for (c = 0; c < 4u; c++) {
            int16_t *vp;
            const param_desc_t *d;
            ui_power_on();
            ui.home = 0; ui.page = (uint8_t)id; page_entered();
            if (!page_visible(id) || !(d = page_desc(cur_page(), c, &vp)) || !vp || !enum_order(d))
                continue;
            found++;
            *vp = 2;                                 /* 1/16 */
            turn(N_K1 + c, 1);
            ok &= *vp == 5;                         /* 16T */
            turn(N_K1 + c, -2);
            ok &= *vp == 4;                         /* 8T */
        }
    ui_power_on();                                  /* SQ's DV: SQ TOOLS' KNOB 2 (1.2: the PATTRN page is gone) */
    go_page(R_ROLL); frame();
    btn_down(B_SQ); frames(500);
    TSL->p[P_SDV] = 2;
    turn(N_K2, 1);
    printf("  #48 SQ DV after +1: layer=%u armed=%u state=%u div=%d page=%u\n", ui.layer, ui.ly, ui.ly_t0, TSL->p[P_SDV], ui.page);
    ok &= ui.layer == LAYR_SQ && TSL->p[P_SDV] == 5;
    turn(N_K2, -2);
    printf("  #48 SQ DV after -2: layer=%u armed=%u state=%u div=%d page=%u\n", ui.layer, ui.ly, ui.ly_t0, TSL->p[P_SDV], ui.page);
    ok &= TSL->p[P_SDV] == 4;
    btn_up(B_SQ); frame();
    bad += check("#48 the pages' knobs step their divisions by length (ARP; SQ TOOLS tested separately)", ok && found >= 1u);
    return bad;
}

/* #52 MNU > KNOB ACCL (O by default, #23): ON, a sustained fast turn of a wide value goes x2..x4 (x8 over a range
 * above 64, #126); a slow turn, the start of a turn, a lone quick detent and a reversal are one step per detent; the
 * sign is always the detents' */
static uint32_t acc_ms(uint32_t role, const uint16_t *gaps, uint32_t n, int32_t dir, int32_t range, int32_t *out)
{
    uint32_t k, sum = 0;
    for (k = 0; k < n; k++) {
        fm1_ms += gaps[k];
        out[k] = accel(role, dir, range);
        sum += (uint32_t)(out[k] < 0 ? -out[k] : out[k]);
    }
    return sum;
}
static int test_knob_accel(void)
{
    int bad = 0, ok;
    uint32_t k, seed = 12345u;
    int32_t o[16];
    static const uint16_t SLOW[8] = {500, 60, 60, 45, 41, 60, 80, 60}, MD[8] = {500, 30, 30, 30, 26, 30, 30, 30},
                          20[8] = {500, 20, 20, 20, 20, 20, 20, 20}, 10[8] = {500, 10, 10, 10, 10, 10, 10, 10},
                          BOUNC[8] = {500, 2, 300, 1, 300, 3, 300, 2};
    ui_power_on();
    ok = acc_ms(N_K1, 10, 8, 1, 127, o) == 8u;                  /* O (the default) */
    ui_prefs = PR_ACCL;
    memset(ui.enc_t, 0, sizeof ui.enc_t);
    ok &= acc_ms(N_K1, SLOW, 8, 1, 127, o) == 8u && acc_ms(N_K2, MD, 8, -1, 127, o) == 8u && o[7] == -1;
    ok &= acc_ms(N_K3, BOUNC, 8, 1, 127, o) == 8u;
    bad += check("#52 KNOB ACCL: O by default; ON, slow (>= 26 ms a detent) and lone quick detents: 1 step each", ok);
    fm1_ms += 1000;
    acc_ms(N_K1, 20, 8, 1, 64, o);
    ok = o[0] == 1 && o[1] == 1 && o[2] == 2 && o[7] == 2;          /* 20 ms a detent: x2 from the third */
    acc_ms(N_K1, 10, 8, 1, 64, o);                               /* (a pause of 500 ms first: a new turn) */
    ok &= o[0] == 1 && o[1] == 1 && o[2] == 4 && o[7] == 4;         /* 10 ms: x4 (the cap of a range <= 64) */
    fm1_ms += 15; ok &= accel(N_K1, 1, 64) == 3;                  /* 15 ms: x3 */
    fm1_ms += 10; ok &= accel(N_K1, -1, 64) == -1;                /* reversed: one step, the right sign */
    fm1_ms += 10; ok &= accel(N_K1, -1, 64) == -1;                /* (the turn starts again) */
    fm1_ms += 10; ok &= accel(N_K1, -1, 64) == -4;
    fm1_ms += 30; ok &= accel(N_K1, -3, 64) == -12;               /* 3 detents in one read (10 ms each): x4 */
    bad += check("#52 KNOB ACCL ON: 20 ms a detent x2, 15 ms x3, 10 ms x4 from a turn's third detent; reversal x1", ok);
    {   /* #126 a range above 64: 10 ms x5, 8 ms x6, 6 ms and less x8; a flick of 12 detents in ~120 ms, faster in
         * the middle, moves a -100..100 value ~50 (was 38); 12 even ones 52 */
        static const uint16_t LCK[12] = {500, 16, 12, 10, 8, 7, 7, 8, 10, 12, 16, 20}, 6[8] = {500, 6, 6, 5, 4, 6, 6, 6};
        uint32_t f;
        fm1_ms += 1000;
        f = acc_ms(N_K2, LCK, 12, 1, 200, o);
        ok = f == 47u && o[0] == 1 && o[1] == 1;
        fm1_ms += 1000;
        ok &= acc_ms(N_K2, 10, 8, -1, 200, o) == 2u + 6u * 5u && o[7] == -5;
        fm1_ms += 1000;
        ok &= acc_ms(N_K2, 6, 8, 1, 127, o) == 2u + 6u * 8u;
        fm1_ms += 1000;
        ok &= acc_ms(N_K2, 6, 8, 1, 64, o) == 2u + 6u * 4u;      /* (a range <= 64: x4 at most) */
        fm1_ms += 1000;
        ok &= acc_ms(N_K2, 6, 8, 1, 0, o) == 8u;                  /* (a list) */
        printf("  #126 a flick of 12 detents over %u ms on -100..100: %u steps\n", 126u, (unsigned)f);
        bad += check("#126 KNOB ACCL ON over a range above 64: 10 ms x5 .. 6 ms x8; a 12-detent flick ~120 ms: 47", ok);
    }
    fm1_ms += 1000; acc_ms(N_K4, 10, 8, 1, 32, o);
    ok = o[7] == 1;                                                /* a narrow range (<= 32): never */
    fm1_ms += 1000; acc_ms(N_K4, 10, 8, 1, 0, o);
    ok &= o[7] == 1;                                               /* a list of names (range 0 at the callers) */
    for (k = 0; k < 20000u && ok; k++) {                           /* random turns: the sign is the detents', at */
        int32_t s, r, gap;                                         /* most x8, a slow detent exactly one step */
        seed = seed * 1103515245u + 12345u;
        s = (int32_t)((seed >> 16) % 7u) - 3;
        gap = (int32_t)((seed >> 8) % 90u);
        fm1_ms += (uint32_t)gap;
        r = accel(N_K1 + (seed & 3u), s, 127);
        ok &= s ? (r > 0) == (s > 0) && r * s <= 8 * s * s && r * s >= s * s : r == 0;
        if (gap >= 40 * (s < 0 ? -s : s) && r != s) ok = 0;
    }
    bad += check("#52 KNOB ACCL: never on narrow values or lists; 20000 random reads keep the sign, x1..x8, slow = x1", ok);
    {   /* the real knob: LVL on MXR, a detent a frame (16 ms): 1 + 1 + 3 x 6 = 20 for 8 detents; O: 8 */
        int16_t v0;
        ui_power_on(); ui_prefs = PR_ACCL;
        go_title("MXR");
        TSL->p[P_LVL] = 40; v0 = TSL->p[P_LVL];
        fm1_ms += 1000;
        for (k = 0; k < 8u; k++) turn(N_K1, 1);
        ok = TSL->p[P_LVL] - v0 == 20;
        ui_prefs = 0; TSL->p[P_LVL] = 40; fm1_ms += 1000;
        for (k = 0; k < 8u; k++) turn(N_K1, 1);
        ok &= TSL->p[P_LVL] == 48;
        bad += check("#52 KNOB ACCL on MXR LVL: a fast turn of 8 detents moves 20 (O: 8)", ok);
    }
    {   /* #126 the X layer's KNOB 1 (LTR -100..100): a flick of 12 detents 10 ms apart ~52 (was 12: the layer's
         * knobs went round accel); O: 12; slow (60 ms): 12; 6 right then 6 left fast: back to 0; LO's LVL too */
        static const uint32_t AP[4] = {10u, 10u, 60u, 10u};
        static const uint32_t ON[4] = {1u, 0u, 1u, 1u};
        int32_t got[4], g;
        uint32_t c;
        for (c = 0; c < 4u; c++) {
            ui_power_on();
            ui_prefs = ON[c] ? PR_ACCL : 0u;
            go_home(); frames(64);
            btn_down(B_X); frames(560);
            for (k = 0; k < 12u; k++) {
                host_enc[panel.enc[N_K1]] += (c == 3u && k >= 6u ? -1 : 1) * panel.dir[N_K1];
                fm1_ms += AP[c] - 16u;                         /* (frame() adds 16) */
                frame();
            }
            got[c] = perf_k[0];
            btn_up(B_X); frames(400);
        }
        printf("  #126 X LTR, 12 detents: ON 10 ms %d, O %d, ON 60 ms %d, ON 6 right 6 left %d\n", (int)got[0],
               (int)got[1], (int)got[2], (int)got[3]);
        ok = got[0] >= 35 && got[0] <= 60 && got[1] == 12 && got[2] == 12 && got[3] == 0;
        ui_power_on(); ui_prefs = PR_ACCL;
        go_home(); frames(64);
        trk[PROJ_TRACK_DRUMS].p[P_LVL] = 0;
        btn_down(B_LO); frames(560);
        for (k = 0; k < 12u; k++) {
            host_enc[panel.enc[N_K2]] += panel.dir[N_K2];
            fm1_ms -= 6u;
            frame();
        }
        g = trk[PROJ_TRACK_DRUMS].p[P_LVL];
        btn_up(B_LO); frames(400);
        ok &= g > 12 + 12;
        bad += check("#126 KNOB ACCL on the X layer (LTR: a 12-detent flick >= 35, O 12, slow 12) and LO LVL", ok);
    }
    {   /* saved with the settings; settings from before it: O */
        persist_t p;
        ui_prefs = PR_ACCL;
        settings_export(&p);
        ui_prefs = 0;
        ok = settings_import(&p, (int)sizeof p) == 1 && ui_prefs == PR_ACCL;
        memset(&p.favorites, 0, sizeof p.favorites);
        p.magic = 0x50455233u;
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && !ui_prefs;
        bad += check("#52 KNOB ACCL saved with the settings; settings from before it: O", ok);
    }
    ui_prefs = 0;
    return bad;
}

/* #51 ("a melody appears when  change presets"): browsing every sound in the list (every engine's presets, then user
 * presets, one of them holding a pattern), on OM and the PRSTS page, stopped and playing, on an empty track: no
 * step is written, the ARP stays off, nothing is held, the transport is not started, no message about a pattern. (n
 * 0.9 a preset carried a 16-step pattern and replaced the steps; since 1.0 only SQ > PRASS loads one.) */
static int test_browse_no_pattern(void)
{
    int bad = 0, ok = 1;
    uint32_t pass, n, total, loads = 0, pat_hints = 0;
    track_t *t;
    for (pass = 0; pass < 4u; pass++) {
        ui_power_on();
        t = TSL;
        my_steps(t); t->p[P_SDV] = 2;
        up_store(3, "MN");                          /* a user preset that holds a pattern */
        up_store(5, "PLAN");
        track_defaults_steps(t);
        ok &= seq_is_empty(t) && up_has_pat(3);
        if (pass & 1u) song.playing = 1;              /* playing: the other tracks run, this one is empty */
        if (pass & 2u) go_page(R_BROWS);
        preset_pos(&total);
        for (n = 0; n < total + 2u; n++) {
            turn(N_PRST, 1);
            loads++;
            pat_hints += preset_pat_hint() >= 0;
            if (!seq_is_empty(t) || t->p[P_AMOD] || t->nheld || (!(pass & 1u) && (song.playing || transport_req))) {
                printf("  pass %u, sound %u (%s %u): steps %d ARP %d held %u playing %d\n", pass, n,
                       NNS[t->eng_req % NNNS]->name, t->preset, !seq_is_empty(t), t->p[P_AMOD], t->nheld,
                       song.playing);
                ok = 0;
                break;
            }
        }
    }
    if (!ok || loads < 200u || pat_hints <= 10u) printf("  ok %d loads %u hints %u\n", ok, loads, pat_hints);
    bad += check("#51 every sound browsed (OM, PRSTS; stopped, playing): no step, ARP off, nothing held, no start",
                 ok && loads >= 200u && pat_hints > 10u);
    return bad;
}

/* MNU > USB LVL: MASTR (the default, every older setting) / XD; the audio follows at once (audio_test: the levels) */
static int test_usb_level(void)
{
    int bad = 0, ok;
    ui_power_on();
    frame();
    ok = !fx_usb_fixed && str_eq(M_NAM[M_USB], "USB LVL") && str_eq(menu_flag(M_USB)->name[0], "MASTR");
    hold(B_OM);
    ui.menu_sel = M_USB;
    ui.force = 1; ui_draw();
    turn(N_K1, 1); ok &= (ui_prefs & PR_USB_XD) && fx_usb_fixed;      /* right: XD */
    turn(N_K1, -1); ok &= !(ui_prefs & PR_USB_XD) && !fx_usb_fixed;   /* left: MASTR */
    press(B_OCTUP); ok &= (ui_prefs & PR_USB_XD) && fx_usb_fixed && ui.menu;
    press(B_OCTDN); ok &= !(ui_prefs & PR_USB_XD) && !fx_usb_fixed && ui.menu;
    press(B_OCTUP);
    press(B_OM);
    ok &= !ui.menu && fx_usb_fixed;
    {
        persist_t p;
        settings_export(&p);
        ui_prefs = 0;
        ok &= settings_import(&p, (int)sizeof p) == 1 && ui_prefs == PR_USB_XD;
        memset(&p.favorites, 0, sizeof p.favorites);
        p.magic = 0x50455233u;
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && !ui_prefs;
        frame();
        ok &= !fx_usb_fixed;
    }
    bad += check("MNU > USB LVL: MASTR by default, KNOB 1 / OCT+ XD, left / OCT- MASTR, saved, the audio follows", ok);
    ui_prefs = 0;
    frame();
    return bad;
}

/* 1.1 (Discussion #131) MNU > AUDO CLCK (O RC ON), CLCK LVL (LOW MD ), COUNT-N (O 1 BAR 2 BARS): O / MD /
 * O by default and in every older setting; a knob applies at once (click.c, seq.c); saved and read back, a stored 3
 * (no value) the default. The count-in from the U: RC while stopped arms and counts in, the screen counts 4 3 2 1 (the
 * beat's cell moves), PLAY's green LD on each beat (its own dark), the STP keys' entry paused, PLAY stops it (the page
 * back); at its end the sequencer plays and the page is back */
static uint16_t px_at(uint32_t x, uint32_t y) { return host_screen[y * 240u + x]; }
static void cin_beat(void)                       /* the audio until the count-in's next beat (or its end) */
{
    uint32_t left = cin_left, k;
    for (k = 0; k < 4000u && cin_left == left && seq_counting(); k++)
        events_block(CTL);
}
static int test_click_menu(void)
{
    int bad = 0, ok;
    uint32_t i;
    ui_power_on();
    frame();
    ok = !ui_rec_prefs && click_mode == CLCK_O && click_lvl == 1u && !cin_bars &&
         str_eq(M_NAM[M_CLCK], "CLCK") && str_eq(M_NAM[M_CLKLVL], "CLCK LVL") && str_eq(M_NAM[M_COUNTN], "COUNT-N") &&
         M_TAB[M_CLCK] == MTAB_AUDO && M_TAB[M_CLKLVL] == MTAB_AUDO && M_TAB[M_COUNTN] == MTAB_AUDO &&
         menu_get(M_CLCK) == 0u && menu_get(M_CLKLVL) == 1u && menu_get(M_COUNTN) == 0u;
    for (i = 0; i < 3u; i++)
        ok &= str_eq(menu_vname(M_CLCK, i), (const char *[]){"O", "RC", "ON"}[i]) &&
              str_eq(menu_vname(M_CLKLVL, i), (const char *[]){"LOW", "MD", ""}[i]) &&
              str_eq(menu_vname(M_COUNTN, i), (const char *[]){"O", "1 BAR", "2 BARS"}[i]);
    bad += check("MNU > AUDO: CLCK O / RC / ON, CLCK LVL LOW / MD / , COUNT-N O / 1 BAR / 2 BARS; O MD O by default", ok);
    hold(B_OM);
    ui.menu_sel = M_LOWCUT; ui.force = 1; ui_draw();
    turn(N_PRST, 1); turn(N_PRST, 1);
    ok = ui.menu_sel == M_CLCK;
    turn(N_K1, 1); ok &= click_mode == CLCK_RC;
    turn(N_K2, 1); ok &= click_mode == CLCK_ON;
    turn(N_K2, 1); ok &= click_mode == CLCK_ON;      /* (stops at the end) */
    turn(N_PRST, 1); ok &= ui.menu_sel == M_CLKLVL;
    press(B_OCTDN); ok &= click_lvl == 0u;
    press(B_OCTUP); press(B_OCTUP); ok &= click_lvl == 2u;
    turn(N_PRST, 1); ok &= ui.menu_sel == M_COUNTN;
    turn(N_K4, 1); ok &= cin_bars == 1u;
    turn(N_K4, 1); ok &= cin_bars == 2u;
    turn(N_PRST, 1); ok &= ui.menu_sel == M_TUN;     /* (1.2: TUN, AUDO's last) */
    turn(N_PRST, 1); ok &= ui.menu_sel == M_LOWCUT;   /* (wraps within AUDO) */
    press(B_OM);
    ok &= !ui.menu;
    bad += check("MNU > AUDO: PRSTS to CLCK, CLCK LVL, COUNT-N, TUN; knobs / OCT step them, applied at once", ok);
    {
        persist_t p;
        settings_export(&p);
        ui_rec_prefs = 0; frame();
        ok = settings_import(&p, (int)sizeof p) == 1 && (frame(), click_mode == CLCK_ON && click_lvl == 2u && cin_bars == 2u);
        p.favorites.factory[15][28] = 3u | 3u << 2 | 1u << 4;   /* CLCK and LVL no value, COUNT-N 1 BAR */
        ok &= settings_import(&p, (int)sizeof p) == 1 && p.favorites.factory[15][28] == 1u << 4;
        frame();
        ok &= click_mode == CLCK_O && click_lvl == 1u && cin_bars == 1u;
        memset(&p.favorites, 0, sizeof p.favorites);   /* settings from before the favorites (PR3): the defaults */
        p.magic = 0x50455233u;
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && !ui_rec_prefs;
        frame();
        ok &= click_mode == CLCK_O && click_lvl == 1u && !cin_bars;
    }
    bad += check("CLCK / CLCK LVL / COUNT-N saved and read back; a stored 3 the default; older settings O / MD / O", ok);

    /* the count-in from the U */
    ui_power_on();
    menu_put(M_COUNTN, 1u);
    go_page(R_ROLL);
    frame();
    press(B_RC);                                       /* (#133: on STP RC arms step recording, stopped) */
    ok = (song.rec & 1u) && transport_req == 0u && !live_rec_sel();
    press(B_PLAY);
    ok &= transport_req == 1u;
    events_block(CTL);
    ok &= seq_counting() && !song.playing && cin_left == 4u && live_rec_sel();
    frame();
    {
        uint16_t now0 = px_at(16, C_Y + 4), next0 = px_at(16 + 56, C_Y + 4);
        ok &= now0 != next0;                            /* the first beat's cell lit, the next not */
        ui_leds();
        ok &= (fm1_led[8] & 2u) != 0u;                  /* PLAY's green: on the beat */
        for (i = 0; i < 400u; i++) events_block(CTL);    /* (~0.3 s: past the first quarter of the beat) */
        ui_leds();
        ok &= !(fm1_led[8] & 2u);
        cin_beat();
        frame();
        ok &= cin_left == 3u && px_at(16 + 56, C_Y + 4) == now0 && px_at(16, C_Y + 4) == next0;   /* the cell moved */
        ui_leds();
        ok &= (fm1_led[8] & 2u) != 0u;
    }
    bad += check("count-in from the U: RC on STP arms, PLAY counts in (STP entry paused); 4 3 2 1 on screen; PLAY's green on the beats", ok);
    press(B_PLAY);
    ok = transport_req == 2u;
    events_block(CTL);
    frame();
    ok &= !seq_counting() && !song.playing && (song.rec & 1u) && px_at(16, C_Y + 4) == px_at(16 + 56, C_Y + 4);
    bad += check("PLAY while counting in stops it: nothing plays, still armed, the page back", ok);
    press(B_PLAY);
    events_block(CTL);
    ok = seq_counting() && cin_left == 4u;
    for (i = 0; i < 4u; i++) cin_beat();
    frame();
    ok &= !seq_counting() && song.playing && trk[0].seq_idx == 0u && px_at(16, C_Y + 4) == px_at(16 + 56, C_Y + 4);
    bad += check("PLAY armed and stopped: the count-in again; at its end the sequencer plays from step 1, the page back", ok);
    press(B_PLAY);
    events_block(CTL);
    menu_put(M_COUNTN, 0u);
    stop_transport();
    return bad;
}

/* #67 MNU > USB SRAL: ON by default (and in every older setting): the console presented, the descriptors as
 * before. O: audio + MD only, device class 0, bcdUSB 1.10 (C_DSC_PLAN: a LUCCA_CDC=0 build's bytes), applied
 * when the menu closes (one re-enumeration); saved; at boot the saved choice before USB starts (never on then off) */
static int dev_class(void)                              /* the device class T_DSCRPTOR sends now (-1: none) */
{
    const uint8_t *d;
    uint16_t n;
    return get_desc(0x0100, &d, &n) && n == 18u ? d[4] : -1;
}
static int dev_is(const uint8_t *want)                  /* the device descriptor sent now = want */
{
    const uint8_t *d;
    uint16_t n;
    return get_desc(0x0100, &d, &n) && n == 18u && !memcmp(d, want, 18);
}
static int plain_desc(void)                             /* device + configuration = the console-less bytes */
{
    const uint8_t *d, *c;
    uint16_t n, m;
    return get_desc(0x0100, &d, &n) && get_desc(0x0200, &c, &m) && n == 18u && !memcmp(d, DV_DSC_PLAN, 18) &&
           m == sizeof C_DSC_PLAN && !memcmp(c, C_DSC_PLAN, m);
}
static int test_usb_serial(void)
{
    int bad = 0, ok;
    ui_power_on();
    usb.up = 0;                                          /* (no S here: usb_cdc_switch only flips the descriptors) */
    frame();
    ok = usb_cdc_on && dev_class() == 0x && !(ui_prefs & PR_SRAL_O) && str_eq(M_NAM[M_SRAL], "USB SRAL") &&
         str_eq(menu_flag(M_SRAL)->name[0], "ON") && str_eq(menu_flag(M_SRAL)->name[1], "O");
    ok &= dev_is(DV_DSC);
    bad += check("#67 MNU > USB SRAL: ON by default, the console presented (misc / AD, as before)", ok);
    hold(B_OM);
    ui.menu_sel = M_SRAL;
    ui.force = 1; ui_draw();
    turn(N_K1, -1);
    ok = (ui_prefs & PR_SRAL_O) && usb_cdc_on;    /* left: O; applied when the menu closes */
    turn(N_K1, 1); ok &= !(ui_prefs & PR_SRAL_O);   /* right: ON (the switch's knob right) */
    press(B_OCTDN); ok &= (ui_prefs & PR_SRAL_O) && ui.menu && usb_cdc_on;   /* OCT-: O */
    press(B_OM);
    ok &= ui.menu == 0 && usb_cdc_on;                 /* (OM acts as it is let go: closed this frame) */
    frame();
    ok &= !ui.menu && !usb_cdc_on && !usb.config && plain_desc() && dev_class() == 0;
    bad += check("  KNOB 1 left / OCT- O, right ON; the menu closed (OM): audio + MD only, class 0", ok);
    {
        persist_t p;
        settings_export(&p);
        ui_prefs = 0;
        ok = settings_import(&p, (int)sizeof p) == 1 && ui_prefs == PR_SRAL_O;
        ok &= settings_import(&p, (int)sizeof p) == 1 && ui_prefs == PR_SRAL_O;     /* (again: the same) */
        /* boot (main.c): the settings, usb_serial_apply, then usb_start: the console-less descriptors from the start */
        usb_cdc_on = 1;
        usb.up = 0;
        usb_serial_apply();
        ok &= !usb_cdc_on && !usb.up && plain_desc();
        memset(&p.favorites, 0, sizeof p.favorites);   /* settings from before it (PR3): ON */
        p.magic = 0x50455233u;
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && !(ui_prefs & PR_SRAL_O);
        usb_serial_apply();
        ok &= usb_cdc_on && dev_is(DV_DSC);
    }
    bad += check("  saved with the settings (older ones: ON); at boot the device enumerates with the saved choice", ok);
    {   /* O: the soft key and the update frames still come in (USB-MD Sysx, P1) */
        static const uint8_t KY[8] = {0x04, 0x0, 0x22, 0x24, 0x07, 0x35, 0x7D, 0x7};
        ui_prefs = PR_SRAL_O;
        frame();
        usb.uboot_req = 0;
        ok = !usb_cdc_on && ep1_take(KY, sizeof KY) && usb.uboot_req;
        usb.uboot_req = 0;
        bad += check("  O: the soft key (Sysx on the MD endpoint) still asks for UPDAT MOD", ok);
    }
    ui_prefs = 0;
    frame();
    return bad;
}

/* #58 MNU > BPM LOCK: O by default (and in every older setting): SLCT sets the tempo on every page. ON: SLCT
 * leaves it on the pages ("BPM LOCKD" once per turn burst); OM > CLOCK's BPM knob, LO + SLCT (a combo: the map
 * opens, no LO page; OCT- puts it back) and LO's 4 TAP still set it; the menu never takes SLCT as the tempo */
static int test_bpm_lock(void)
{
    int bad = 0, ok;
    int16_t b0;
    uint32_t i, page;
    ui_power_on();
    ui_prefs = 0;
    frame();
    b0 = song.g[_BPM];
    turn(N_SLCT, 2);
    ok = song.g[_BPM] == b0 + 2 && !msg_is("BPM LOCKD") && str_eq(menu_flag(M_BPMLOCK)->name[0], "O");
    bad += check("#58 BPM LOCK O (the default): SLCT sets the tempo as before", ok);

    hold(B_OM);
    ui.menu_sel = M_BPMLOCK;
    ui.force = 1; ui_draw();
    b0 = song.g[_BPM];
    turn(N_SLCT, 3);
    ok = str_eq(M_NAM[M_BPMLOCK], "BPM LOCK") && ui.menu == 1u && song.g[_BPM] == b0;   /* (the menu: no tempo) */
    turn(N_K1, 1); ok &= (ui_prefs & PR_BPM_LOCK) != 0u;          /* right: ON */
    turn(N_K1, -1); ok &= !(ui_prefs & PR_BPM_LOCK);              /* left: O */
    press(B_OCTUP); ok &= (ui_prefs & PR_BPM_LOCK) && ui.menu;      /* OCT+: ON */
    press(B_OCTDN); ok &= !(ui_prefs & PR_BPM_LOCK) && ui.menu;     /* OCT-: O */
    press(B_OCTUP);
    ok &= ui_prefs == PR_BPM_LOCK;                                  /* (no other setting moved) */
    press(B_OM);
    bad += check("#58 MNU > BPM LOCK: KNOB 1 right / OCT+ ON, left / OCT- O; SLCT in the menu is no tempo", ok && !ui.menu);

    /* ON: no tempo from SLCT on OM and the pages; "BPM LOCKD" once per burst */
    ok = 1;
    for (i = 0; i < 3u; i++) {
        if (i == 1u) go_title("NV");
        if (i == 2u) go_title("STP");
        frame();
        ui.msg_t = 0; fm1_ms += 1200u;
        b0 = song.g[_BPM];
        turn(N_SLCT, 1);
        ok &= song.g[_BPM] == b0 && msg_is("BPM LOCKD") && !ui.bpm_t;
        ui.msg_t = 0;
        turn(N_SLCT, -4);                                          /* (the same burst: said once) */
        ok &= song.g[_BPM] == b0 && !ui.msg_t;
    }
    fm1_ms += 1200u;
    turn(N_SLCT, 1);
    ok &= msg_is("BPM LOCKD");                                       /* (a new burst: said again) */
    ok &= text_w(&A_S, "BPM LOCKD") <= 236 - 106;                   /* (fits the header's message zone) */
    bad += check("#58 BPM LOCK ON: SLCT leaves the tempo on OM and the pages, \"BPM LOCKD\" once per turn burst", ok);

    /* ON: OM > CLOCK's BPM knob (up to 1.1.5 LO > LOBAL's) */
    go_home(); press(B_OM); press(B_OM); frame();   /* (OM > MXR > CLOCK) */
    b0 = song.g[_BPM];
    turn(N_K1, 1);
    ok = str_eq(cur_page()->title, "CLOCK") && cur_page()->id[0] == _BPM && song.g[_BPM] == b0 + 1;
    bad += check("#58 BPM LOCK ON: OM > CLOCK KNOB 1 still sets the tempo", ok);

    /* ON: LO + SLCT (a quick turn: a combo, no LO page), OCT- puts it back, 4 TAP */
    go_title("NV"); frame();
    page = ui.page;
    b0 = song.g[_BPM];
    ui.msg_t = 0;
    btn_down(B_LO); frame();
    turn(N_SLCT, 3);
    ok = song.g[_BPM] == b0 + 3 && ui.bpm_t && !msg_is("BPM LOCKD") && ui.layer == LAYR_LO;
    btn_up(B_LO); frame();
    ok &= ui.page == page && !ui.home;                                /* (no tap: still NV) */
    btn_down(B_LO); frame();
    turn(N_SLCT, -5);
    ok &= song.g[_BPM] == b0 - 2;
    oct_back();
    ok &= song.g[_BPM] == b0 + 3;                                    /* (OCT-: the tempo as this layer opened) */
    btn_up(B_LO); frame();
    bad += check("#58 BPM LOCK ON: LO + SLCT sets the tempo (a combo: the map, no LO page; OCT- puts it back)",
                 ok && ui.page == page);
    song.g[_BPM] = 100;
    btn_down(B_LO); frame();
    for (i = 0; i < 3u; i++) { key_down(white(7)); frame(); key_up(white(7)); frames(480); }
    ok = song.g[_BPM] == 120;
    btn_up(B_LO); frame();
    bad += check("#58 BPM LOCK ON: LO + 4 TAP still sets the tempo", ok);

    {   /* saved with the settings; settings from before it: O (and so again: idempotent) */
        persist_t p, q;
        settings_export(&p);
        ui_prefs = 0;
        ok = settings_import(&p, (int)sizeof p) == 1 && ui_prefs == PR_BPM_LOCK;
        q = p;
        ok &= settings_import(&q, (int)sizeof q) == 1 && ui_prefs == PR_BPM_LOCK && !memcmp(&p, &q, sizeof p);
        memset(&p.favorites, 0, sizeof p.favorites);
        p.magic = 0x50455233u;                                        /* (PR3: before the favorites record) */
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && !ui_prefs;
        q = p;
        ok &= settings_import(&q, (int)sizeof q) == 1 && !ui_prefs;
        frame();
        b0 = song.g[_BPM];
        go_home(); frame();
        turn(N_SLCT, 1);
        ok &= song.g[_BPM] == b0 + 1;
        bad += check("#58 BPM LOCK saved with the settings; settings from before it: O (idempotent)", ok);
    }
    ui_prefs = 0;
    ui_power_on(); frame();
    return bad;
}

/* #15 / Discussion #80 MNU > LAR: O by default (and in every older setting); KNOB 1 right ON / left O, OCT+
 * toggles, nothing else moves. ON: OM and the value pages draw tall cards (a K1..K4 pill over each knob's column,
 * the value in L) and the strip under them; the list / graph pages and the layers keep the layout (their labels in
 * M); the footer stays; a knob turned redraws its own card only; saved with the settings, older settings O
 * (idempotent) */
static uint16_t lg_px(int32_t x, int32_t y) { return swap16(host_screen[y * 240 + x]); }
static int lg_value_rows(uint32_t c)                    /* rows of card c's value band holding the value's colour */
{
    int32_t x, y, n = 0;
    for (y = Y_LABL + 40; y < Y_LABL + 76; y++)
        for (x = CARD_X(c); x < CARD_X(c) + CARD_W; x++)
            if (lg_px(x, y) == T_TM) { n++; break; }
    return n;
}
static int test_large(void)
{
    int bad = 0, ok;
    uint32_t c;
    static uint16_t off[240 * 240];
    ui_power_on();
    song.playing = 0;
    frame();
    ok = !(ui_prefs & PR_LAR) && large_kind() == LK_O && card_h() == CARD_ && graph_y() == Y_RAP;
    ok &= M_LAR == M_STYL + 1u && str_eq(M_NAM[M_LAR], "LAR") && menu_flag(M_LAR) &&
          str_eq(menu_flag(M_LAR)->name[0], "O") && str_eq(menu_flag(M_LAR)->name[1], "ON");
    ui.force = 1; frame();
    memcpy(off, host_screen, sizeof off);
    hold(B_OM); ui.menu_sel = M_LAR;
    ok &= ui.menu == 1u;
    turn(N_K1, 1); ok &= (ui_prefs & PR_LAR) != 0u;          /* right: ON */
    turn(N_K1, -1); ok &= !(ui_prefs & PR_LAR);              /* left: O */
    press(B_OCTUP); ok &= (ui_prefs & PR_LAR) && ui.menu;     /* OCT+: ON */
    press(B_OCTDN); ok &= !(ui_prefs & PR_LAR) && ui.menu;    /* OCT-: O */
    press(B_OCTUP);
    ok &= ui_prefs == PR_LAR && ui_style == ST_LAT;          /* (no other setting moved) */
    press(B_OM);
    bad += check("#15 MNU > LAR: O by default, under STYL; KNOB 1 right / OCT+ ON, left / OCT- O", ok && !ui.menu);

    /* OM: tall cards (rows 28..132) and the strip (136..198); the footer as it was */
    frame();
    ok = ui.home && large_kind() == LK_TALL && card_h() == L_CARD_ && graph_y() == L_Y_RAP && strip_kind() == SK_SCOP;
    ok &= lg_px(30, Y_SP_ND + 1) == T_SUR && off[(Y_SP_ND + 1) * 240 + 30] == swap16(T_B);     /* a card where the gap was */
    ok &= lg_px(30, L_Y_RAP - 2) == T_B && off[(L_Y_RAP - 2) * 240 + 30] == swap16(T_SUR);   /* a gap in the panel */
    ok &= lg_px(30, L_Y_RAP + 1) == T_SUR;
    for (c = 0; c < 4u; c++)                                      /* each column's K pill, over its knob */
        ok &= lg_px(CARD_X(c) + 8, Y_LABL + L_MY + L_M / 2) == T_KY;
    ok &= !memcmp(off + Y_OOT * 240, host_screen + Y_OOT * 240, 240u * _OOT * sizeof *off);
    bad += check("#15 LAR ON: OM's cards tall (a K1..K4 pill over each column), the scope a strip, the footer kept", ok);

    /* the value in L: CLOCK's BPM 124 stands about twice as tall as in M */
    go_title("CLOCK"); frame();
    ok = large_kind() == LK_TALL && strip_kind() == SK_TTL && cur_page()->id[0] == _BPM && lg_value_rows(0) >= A_L_CAP_ - 3;
    ui_prefs = 0; ui.force = 1; frame();
    ok &= lg_value_rows(0) <= A_M_CAP_ + 2;
    ui_prefs = PR_LAR; ui.force = 1; frame();
    bad += check("#15 LAR: a card value in L (CLOCK's BPM 120: about 21 rows of figures, M's 11)", ok);

    /* a knob turned: its own card redrawn, the other three not */
    go_title("NV"); frame(); frames(600);
    memcpy(off, host_screen, sizeof off);
    turn(N_K2, 3);
    {
        int32_t x, y, diff[4] = {0, 0, 0, 0};
        for (y = Y_LABL; y < Y_LABL + L_CARD_; y++)
            for (c = 0; c < 4u; c++)
                for (x = CARD_X(c); x < CARD_X(c) + CARD_W; x++)
                    diff[c] += off[y * 240 + x] != host_screen[y * 240 + x];
        ok = large_kind() == LK_TALL && strip_kind() == SK_ADSR && diff[1] && !diff[0] && !diff[2] && !diff[3];
    }
    bad += check("#15 LAR: NV tall with its ADSR in the strip; KNOB 2 turned redraws card 2 only", ok);

    /* per page type: lists and rolls keep the layout, the layers too; MXR's tracks in the strip */
    go_page(R_BROWS); frame();
    ok = large_kind() == LK_LABL && card_h() == CARD_ && graph_y() == Y_RAP && graph_h() == _RAP;
    go_page(R_ROLL); frame();
    ok &= large_kind() == LK_LABL;
    go_page(R_TRK); frame();
    ok &= large_kind() == LK_TALL && strip_kind() == SK_TRK && lg_px(CARD_X(0) + 8, L_Y_RAP + 56) == T_SUR;
    go_title("NV"); frame();
    btn_down(B_LO); frames(800);
    ok &= ui.layer && large_kind() == LK_LABL && card_h() == CARD_;
    btn_up(B_LO); frame(); frame();
    ok &= !ui.layer && large_kind() == LK_TALL && lg_px(30, L_Y_RAP - 2) == T_B;
    bad += check("#15 LAR: PRSTS and the roll keep the layout (labels in M), the layers too; MXR tall, its tracks in the strip", ok);

    {   /* saved with the settings; settings from before it: O (and so again: idempotent) */
        persist_t p, q;
        settings_export(&p);
        ui_prefs = 0;
        ok = settings_import(&p, (int)sizeof p) == 1 && ui_prefs == PR_LAR;
        q = p;
        ok &= settings_import(&q, (int)sizeof q) == 1 && ui_prefs == PR_LAR && !memcmp(&p, &q, sizeof p);
        memset(&p.favorites, 0, sizeof p.favorites);
        p.magic = 0x50455233u;                                    /* (PR3: before the favorites record) */
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && !ui_prefs;
        q = p;
        ok &= settings_import(&q, (int)sizeof q) == 1 && !ui_prefs;
        ui.force = 1; frame();
        ok &= large_kind() == LK_O && lg_px(30, Y_SP_ND + 1) == T_B;
        bad += check("#15 LAR saved with the settings; settings from before it: O (idempotent)", ok);
    }
    ui_prefs = 0;
    ui_power_on(); frame();
    return bad;
}

/* MNU (1.0.5: in tabs): every row reachable with ALORTM and PRSTS, each tab its own page; #46 MNU > ANM: ON by
 * default (and in every older setting), O snaps the rolling digits, the piano roll and the menu's tabs */
static int test_menu_prefs(void)
{
    int bad = 0, ok = 1;
    uint32_t k, j;
    uint64_t seen = 0;                               /* (1.5.5: more than 32 rows) */
    static uint16_t shot[MTAB_COUNT][240 * 240];
    ui_power_on();
    ui_prefs = 0;
    hold(B_OM);
    ui.menu_sel = 0;
    for (k = 0; k < MTAB_COUNT; k++) {              /* ALORTM right through the tabs, PRSTS through each one's rows */
        ok &= menu_tab() == k && ui.menu_sel == mtab_first(k);
        for (j = 0; j < mtab_rows(k); j++) {
            seen |= 1ull << ui.menu_sel;
            turn(N_PRST, 1);
        }
        ok &= ui.menu_sel == mtab_first(k);         /* (round the tab, back at its first row) */
        ui.force = 1; ui_draw();
        memcpy(shot[k], host_screen, sizeof shot[k]);
        for (j = 0; j < k; j++) ok &= memcmp(shot[j], shot[k], sizeof shot[k]) != 0;
        turn(N_ALO, 1);
    }
    ok &= seen == (1ull << M_COUNT) - 1u && ui.menu_sel == 0u;
    bad += check("MNU: ALORTM and PRSTS reach every row, each tab a page of its own", ok);
    /* ANM */
    ui.menu_sel = M_ANM;
    ok = str_eq(M_NAM[M_ANM], "ANM") && !(ui_prefs & PR_ANM_O);
    turn(N_K1, 1); ok &= !(ui_prefs & PR_ANM_O) && (ui_idle & 1u) && menu_get(M_ANM) == 2u;   /* right: DL (1.2) */
    turn(N_K1, 1); ok &= (ui_idle & 1u) && str_eq(menu_vname(M_ANM, menu_get(M_ANM)), "DL");  /* (the end) */
    turn(N_K1, -1); ok &= !(ui_prefs & PR_ANM_O) && !ui_idle && menu_get(M_ANM) == 0u;      /* left: ON */
    turn(N_K1, -1); ok &= (ui_prefs & PR_ANM_O) != 0 && !ui_idle;                             /* left: O */
    turn(N_K1, -1); ok &= (ui_prefs & PR_ANM_O) != 0;                                         /* (the end) */
    turn(N_K1, 1); ok &= !(ui_prefs & PR_ANM_O) && !ui_idle;                                  /* right: ON */
    press(B_OCTDN); ok &= (ui_prefs & PR_ANM_O) && ui.menu;  /* OCT-: O */
    ok &= !(ui_prefs & ~(uint32_t)PR_ANM_O);                 /* (no other setting moved) */
    press(B_OM);
    bad += check("#46 MNU > ANM: ON by default, KNOB 1 / OCT steps O ON DL (1.2), the values 0 ON 1 O 2 DL",
                 ok && !ui.menu && str_eq(ANM_N[0], "ON") && str_eq(ANM_N[1], "O"));
    ui_prefs = 0;
    ui_idle = 0;
    ui_power_on(); roll_settle();
    turn(N_K4, 1);
    ok = song.g[_TUN] == 1 && ui.roll[3].from[0];              /* ON: TUN 0 -> 1 rolls */
    ui_power_on(); ui_prefs = PR_ANM_O; roll_settle();      /* (ui_power_on clears the favorites record) */
    turn(N_K4, 1);
    ok &= song.g[_TUN] == 1 && !ui.roll[3].from[0] && roll_static_now();   /* O: the value at once, static */
    turn(N_SLCT, 1);
    ok &= !ui.roll[ROLL_BPM].from[0];
    bad += check("#46 ANM O: the card values and the header BPM snap (no rolling digits), the frame is static", ok);
    {   /* the piano roll's view: ON glides toward the notes over frames, O jumps there at once */
        track_t *t = TSL;
        uint32_t lo_on;
        ui_power_on();
        for (k = 0; k < NSTP; k++) step_clear(&t->step[k]);
        t->step[0].n = 1; t->step[0].note[0] = 30; t->step[0].time = ST_NOT;
        ui.force = 0;
        proll.init = 0; pr_follow(t); ui.frame++;
        t->step[0].note[0] = 90; pr_follow(t); lo_on = proll.lo;
        ui_prefs = PR_ANM_O;
        proll.init = 0; t->step[0].note[0] = 30; pr_follow(t); ui.frame++;
        t->step[0].note[0] = 90; pr_follow(t);
        ok = proll.moving == 0 && proll.lo > lo_on && lo_on != 0u;
        if (!ok) printf("  piano roll view: ON %u, O %u (moving %u)\n", lo_on, proll.lo, proll.moving);
        bad += check("#46 ANM O: the piano roll's view jumps to the notes (ON: it glides)", ok);
    }
    {   /* saved with the settings; settings from before it: ON */
        persist_t p;
        ui_prefs = PR_ANM_O;
        settings_export(&p);
        ui_prefs = 0;
        ok = settings_import(&p, (int)sizeof p) == 1 && (ui_prefs & PR_ANM_O);
        memset(&p.favorites, 0, sizeof p.favorites);
        p.magic = 0x50455233u;
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && !ui_prefs;
        bad += check("#46 ANM saved with the settings; settings from before it: ON", ok);
    }
    ui_prefs = 0;
    return bad;
}

/* MNU > STYL (ui_menu.c, gfx.c ST_*): LAT by default; KNOB 1 right LN, left LAT (stops at the ends), OCT+
 * toggles; drawn so from the next frame (ux.style, the tokens: LN has no SUR, a rule under the header); saved in a
 * spare byte of the settings and read back; settings from before it, and an unknown value, read as LAT; 2, the
 * retired PXL (1.0.1), as LN (again on a second import: idempotent) */
static int test_style(void)
{
    int bad = 0, ok;
    const uint32_t rule = 26u * 240u + 120u;           /* (the rule under the header: ui_draw.c draw_rules) */
    ui_power_on();
    frame();
    ok = ui_style == ST_LAT && ux.style == ST_LAT && ux.surf != ux.bg;
    ui.force = 1; frame();
    ok &= host_screen[rule] == swap16(T_B);
    hold(B_OM); ui.menu_sel = M_STYL;
    ok &= ui.menu == 1u && str_eq(M_NAM[M_STYL], "STYL");
    turn(N_K1, 1); ok &= ui_style == ST_LN && ux.style == ST_LN && ux.surf == ux.bg;
    turn(N_K1, 1); ok &= ui_style == ST_LN;
    turn(N_K1, -1); ok &= ui_style == ST_LAT;
    turn(N_K1, -1); ok &= ui_style == ST_LAT;
    press(B_OCTUP); ok &= ui_style == ST_LN && ui.menu == 1u;
    press(B_OCTUP); ok &= ui_style == ST_LN;
    press(B_OCTDN); ok &= ui_style == ST_LAT && ux.style == ST_LAT && ux.surf != ux.bg && ui.menu == 1u;
    press(B_OCTUP); ok &= ui_style == ST_LN;
    ok &= !(ui_prefs & 0xu) && settings_leds == LDS_DM;   /* (no other setting moved) */
    hold(B_OM);
    ok &= !ui.menu && ux.style == ST_LN && host_screen[rule] == swap16(T_RUL);
    bad += check("MNU > STYL: LAT by default, KNOB 1 / OCT-+ LAT / LN, LN drawn (rules, no SUR)", ok);
    {
        persist_t p, q;
        settings_export(&p);
        ui_style = ST_LAT; frame();
        ok = settings_import(&p, (int)sizeof p) == 1 && ui_style == ST_LN;
        frame();
        ok &= ux.style == ST_LN;
        p.favorites.factory[15][29] = 7;                /* unknown: LAT, and so again */
        ok &= settings_import(&p, (int)sizeof p) == 1 && ui_style == ST_LAT && !p.favorites.factory[15][29];
        q = p;
        ok &= settings_import(&q, (int)sizeof q) == 1 && ui_style == ST_LAT && !memcmp(&p, &q, sizeof p);
        p.favorites.factory[15][29] = 2;                /* the retired PXL: LN, and so again */
        ok &= settings_import(&p, (int)sizeof p) == 1 && ui_style == ST_LN && p.favorites.factory[15][29] == ST_LN;
        q = p;
        ok &= settings_import(&q, (int)sizeof q) == 1 && ui_style == ST_LN && !memcmp(&p, &q, sizeof p);
        frame();
        ok &= ux.style == ST_LN;
        ui_style = 2; frame();                          /* (a live PXL byte, a restore: LN) */
        ok &= ui_style == ST_LN && ux.style == ST_LN;
        ui_style = ST_LN;
        settings_export(&p);
        memset(&p.favorites, 0, sizeof p.favorites);
        p.magic = 0x50455233u;                          /* settings from before STYL (PR3) */
        ok &= settings_import(&p, (int)(sizeof p - sizeof p.favorites)) == 2 && ui_style == ST_LAT;
        frame();
        ok &= ux.style == ST_LAT && ux.surf != ux.bg;
        bad += check("  STYL saved with the settings and read back; older settings and unknown values: LAT, PXL: LN (idempotent)", ok);
    }
    ui_power_on(); frame();
    return bad;
}

/* the header (ui_draw.c draw_head, 1.2's three slots): its elements measured in the render (every pixel off B; an
 * element is a run of inked columns, split at 2 empty columns and at the battery's cell), each one's ink centred on row
 * 12 (top + bottom + 1 within 1 px of _AD); the track cushion's ink from x 4; the battery's in 214..236, nothing
 * between 208 and it; with the centre shown the BPM's ink within 2 px of x 120; a message / a label centred on x 120
 * (its ink between 40 and 205, within 3 px); LO with the tempo turned: the label right of the BPM and its lock, no
 * battery. very state of the header, LAT and LN, every palette */
#define AD_L 32
static int32_t hel[AD_L][4], nhel;                  /* x0 x1 (last inked column) top bot */
static int head_centres(const char *what, int print)
{
    uint16_t bg = swap16(T_B);
    int32_t x = 0, ok = 1;
    nhel = 0;
    while (x < 240) {
        int32_t x0, x1, top = 99, bot = -1, gap = 0, y, ink;
        for (; x < 240; x++) {                        /* the next inked column */
            for (y = 0, ink = 0; y < _AD; y++) ink |= host_screen[(Y_AD + y) * 240 + x] != bg;
            if (ink) break;
        }
        if (x >= 240) break;
        x0 = x1 = x;
        for (; x < 240 && gap < 2; x++) {
            if (x == AD_BAT_X && x != x0) break;     /* the battery's cell ends the element */
            for (y = 0, ink = 0; y < _AD; y++)
                if (host_screen[(Y_AD + y) * 240 + x] != bg) {
                    ink = 1;
                    if (y < top) top = y;
                    if (y > bot) bot = y;
                }
            gap = ink ? 0 : gap + 1;
            if (ink) x1 = x;
        }
        x = x1 + 1;
        if (print) printf("    head %-10s x %3d..%3d ink rows %2d..%2d centre %4.1f (%+.1f)\n", what, x0, x1, top, bot,
                          (top + bot + 1) / 2.0, (top + bot + 1) / 2.0 - _AD / 2);
        ok &= top + bot + 1 >= _AD - 2 && top + bot + 1 <= _AD + 2;
        if (nhel < AD_L) { hel[nhel][0] = x0; hel[nhel][1] = x1; hel[nhel][2] = top; hel[nhel][3] = bot; nhel++; }
    }
    return ok;
}
/* the elements inside columns a .. b as one span (x0 .. x1): 2 x its centre, 0 none */
static int32_t head_span2(int32_t a, int32_t b, int32_t *x0, int32_t *x1)
{
    int32_t i;
    *x0 = 999; *x1 = -1;
    for (i = 0; i < nhel; i++)
        if (hel[i][0] >= a && hel[i][1] <= b) {
            if (hel[i][0] < *x0) *x0 = hel[i][0];
            if (hel[i][1] > *x1) *x1 = hel[i][1];
        }
    return *x1 < 0 ? 0 : *x0 + *x1 + 1;
}
enum { S_STOPPD, S_PLAY_RC, S_SON, S_MS, S_OCT, S_USB, S_KYCAP, S_RC_OTR, S_BPM_TURN, S_BPM_LOCK,
       S_NOL, S_RC_LAYR, S_LAYR_LOCK, S_LO_TURN, S_MS2, S_BAT2, S_COUNTN, S_BATT1, S_BATT0, S_BPM90,
       S_N };
static const char *const S_NAM[S_N] = {"stopped", "play+RC", "song", "message", "OCT", "USB", "keycap", "RC other",
    "BPM turn", "BPM LOCK", "NO SAMPL", "RC layer", "DT lock", "LO turn", "msg2", "beat 2", "count-in", "battery 1",
    "battery 0", "BPM 90"};
static void head_state(uint32_t s)
{
    song.playing = s == S_PLAY_RC || s == S_SON || s == S_BAT2 || s == S_OCT;
    song.rec = s == S_PLAY_RC || s == S_COUNTN ? 1u << song.sel : s == S_RC_OTR ? 1u << ((song.sel + 1u) % NTRK) : 0u;
    clk_pos = 0; clk_step = s == S_BAT2 ? 4u : 8u;    /* (the 2nd beat: the metronome mirrored; else the 3rd) */
    if (s == S_SON) { chain.running = 1; chain.row = 2; }
    if (s == S_MS) ui_message("SAVD 03 BASS");
    if (s == S_MS2) ui_say("LOADD ", "07 A VRY LON PATTRN NAM");
    if (s == S_OCT) song.octave = 2;
    usb.config = s == S_USB; usb.suspended = 0;
    song.batt_raw = s == S_BATT1 ? 540 : s == S_BATT0 ? 500 : 600;
    if (s == S_KYCAP) ui_message("[OCT+] SAV");
    if (s == S_BPM_TURN || s == S_LO_TURN) ui.bpm_t = 40;
    if (s == S_BPM_LOCK || s == S_LO_TURN) ui_prefs |= PR_BPM_LOCK;
    if (s == S_NOL) ui_message(MS_NO_SAMPL);
    if (s == S_RC_LAYR) { song.rec = 1u << song.sel; ui.layer = LAYR_RC; }
    if (s == S_LAYR_LOCK) ui.layer = ui.lock = LAYR_DT;
    if (s == S_LO_TURN) ui.layer = LAYR_LO;
    if (s == S_COUNTN) { cin_total = 4; cin_left = 3; }
    song.g[_BPM] = s == S_BPM90 ? 90 : 124;
    ui.roll_bpm = song.g[_BPM];
}
static void head_clear(void)
{
    chain.running = 0; ui.msg_t = 0; song.octave = 0; usb.config = 0; song.playing = 0; song.rec = 0; ui.bpm_t = 0;
    ui_prefs &= ~PR_BPM_LOCK; ui.layer = ui.lock = 0; cin_total = cin_left = 0; song.batt_raw = 600;
}
static int test_head_centres(void)
{
    int bad = 0, ok = 1, place = 1;
    uint32_t st, p, s;
    for (st = ST_LAT; st <= ST_LN; st++)
        for (p = 0; p < NPALTTS; p++)
            for (s = 0; s < S_N; s++) {
                int32_t a, b, c2, msg = s == S_MS || s == S_KYCAP || s == S_NOL || s == S_RC_LAYR ||
                                        s == S_LAYR_LOCK || s == S_MS2;
                int pr = !st && !p, okp;
                ui_power_on();
                ui_style = (uint8_t)st; style_apply();
                settings.palette = p; palette_set(p);
                head_state(s);
                memset(host_screen, 0, sizeof host_screen);
                ui.force = 1; draw_head(); ui.force = 0;
                ok &= head_centres(S_NAM[s], pr);
                okp = nhel > 0 && hel[0][0] == 4;      /* the track cushion first, its ink from x 4 */
                if (s != S_LO_TURN) {                /* the battery last, in its cell; nothing between 208 and it */
                    okp &= head_span2(AD_BAT_X, 239, &a, &b) && a >= 214 && b <= 236;
                    okp &= !head_span2(AD_RP_R, AD_BAT_X - 1, &a, &b);
                } else {                               /* LO, the tempo turned: the BPM, its lock, the label after */
                    head_geo_t g;
                    head_geo(&g, "124");
                    okp &= head_span2(g.bx + g.b[2] + 20, 239, &a, &b) && a >= 142;
                }
                if (!msg) {                            /* 1.5.6: the group's ink on x 120 (the play state .. the BPM /
                                                        * its lock; a song's disc 4 px wider than the slot: -2.5) */
                    head_geo_t g;
                    head_geo(&g, s == S_BPM90 ? "90" : "124");
                    c2 = head_span2(g.gx0 - 6, g.gx1 - 1, &a, &b);
                    okp &= s == S_SON ? c2 >= 234 && c2 <= 242 : c2 >= 238 && c2 <= 242;
                    okp &= a >= 40 && b < (s == S_OCT ? 160 : 180);   /* (clear of the RC mark, the octave) */
                } else {                               /* the message centred on x 120 */
                    c2 = head_span2(40, 205, &a, &b);
                    okp &= c2 >= 234 && c2 <= 246 && a >= 40 && b <= 205;
                }
                if (pr && !okp) printf("    head %s: misplaced\n", S_NAM[s]);
                place &= okp;
                head_clear();
            }
    ui_style = ST_LAT; style_apply();
    bad += check("header: every element's ink centred on row 12 (+-1 px), every state, LAT and LN, every palette", ok);
    bad += check("header: three slots: track at 4, BPM / message on x 120, octave to 208, battery 214..236 (LO with "
                 "the tempo turned: the label right of the BPM and its lock)", place);
    ui_power_on();
    return bad;
}

/* the header's metronome (ui_draw.c head_metro): it swings on the beats the click is on (seq.c click_beat_now): the
 * bar's 2nd and 4th beats mirrored, the 1st the accent's, the 3rd as stopped; a beat redraws its ink only (the rest
 * of the screen untouched, the header's signature kept) */
static int test_head_metronome(void)
{
    static uint16_t shot[4][_AD * 240], still[_AD * 240];
    head_geo_t g;
    int bad = 0, ok = 1, only = 1, b;
    int32_t x, y, w;
    ui_power_on();
    settings.palette = 0; palette_set(0);
    song.g[_BPM] = 124; ui.roll_bpm = 124;
    head_geo(&g, "124");
    w = g.mx1 - g.mx0;
    ui.force = 1; draw_head(); ui.force = 0;           /* stopped */
    memcpy(still, host_screen, sizeof still);
    song.playing = 1; clk_pos = 0;
    for (b = 0; b < 4; b++) {
        uint32_t sig;
        clk_step = (uint32_t)b * 4u + (b & 1u) * 2u;   /* (inside the beat: its 1st or 3rd 1/16) */
        ui.force = 1; draw_head(); ui.force = 0;
        memcpy(shot[b], host_screen, sizeof shot[b]);
        sig = ui.head_sig;
        clk_step = (uint32_t)((b + 1) % 4) * 4u;       /* the next beat: only the metronome's ink changes */
        draw_head();
        only &= ui.head_sig == sig;
        for (y = 0; y < _AD; y++)
            for (x = 0; x < 240; x++)
                if (host_screen[y * 240 + x] != shot[b][y * 240 + x]) only &= x >= g.mx0 && x < g.mx1;
    }
    for (b = 0; b < 4; b++)                            /* 1.1.5: no swing: every beat as stopped */
        for (y = 0; y < _AD; y++)
            for (x = 0; x < w; x++)
                ok &= shot[b][y * 240 + g.mx0 + x] == still[y * 240 + g.mx0 + x];
    bad += check("header metronome: still on every beat, as stopped", ok);
    bad += check("header metronome: a beat changes nothing in the header", only);
    song.playing = 0;
    ui_power_on();
    return bad;
}

/* 1.5.6: the header's centre group (ui_draw.c head_geo): the ink from the play state's left to the BPM's (or its
 * lock's) right centred on x 120 within +-1 px, 2- and 3-digit tempi, stopped and playing, BPM LOCK off and on; the
 * group (the play state, the metronome) stays put on PLAY and while the tempo changes within a digit count */
static int test_head_group(void)
{
    static const int16_t T[] = {40, 60, 88, 99, 100, 120, 124, 188, 200, 240};
    int bad = 0, ok = 1, still = 1;
    int32_t m0[2][2] = {{-1, -1}, {-1, -1}};
    uint32_t i, pl, lk;
    for (lk = 0; lk < 2u; lk++)
        for (i = 0; i < sizeof T / sizeof T[0]; i++)
            for (pl = 0; pl < 2u; pl++) {
                int32_t a, b, c2, j, play = -1, metro = -1;
                head_geo_t g;
                char s[8];
                ui_power_on();
                settings.palette = 0; palette_set(0);
                if (lk) ui_prefs |= PR_BPM_LOCK;
                song.playing = (uint8_t)pl; clk_pos = 0; clk_step = 8u;
                song.g[_BPM] = T[i]; ui.roll_bpm = T[i];
                fmt_int(s, T[i]);
                head_geo(&g, s);
                memset(host_screen, 0, sizeof host_screen);
                ui.force = 1; draw_head(); ui.force = 0;
                head_centres("group", 0);
                c2 = head_span2(g.gx0 - 6, g.gx1 + 2, &a, &b);
                ok &= c2 >= 238 && c2 <= 242;
                for (j = 0; j < nhel; j++) {           /* the play state, the metronome: their ink's left */
                    if (hel[j][0] >= a && play < 0) play = hel[j][0];
                    else if (hel[j][0] > a && metro < 0) metro = hel[j][0];
                }
                still &= metro == g.mx0 && play >= g.px0 && play <= g.px0 + 2;
                if (m0[lk][T[i] >= 100] < 0) m0[lk][T[i] >= 100] = metro;
                still &= m0[lk][T[i] >= 100] == metro; /* (the same for every tempo of as many digits) */
                if (!lk && (T[i] == 60 || T[i] == 120 || T[i] == 200))
                    printf("    head group %3d BPM %-7s ink x %3d..%3d centre %5.1f (play state %3d.., metronome %3d..)\n",
                           T[i], pl ? "playing" : "stopped", a, b, c2 / 2.0, play, metro);
                ui_prefs &= ~PR_BPM_LOCK;
                song.playing = 0;
            }
    bad += check("header: the group (play state .. BPM / lock) centred on x 120 (+-1 px): 2 and 3 digits, stopped and "
                 "playing, BPM LOCK off and on", ok);
    bad += check("header: the play state and the metronome stay put on PLAY / STOP and while the tempo changes", still);
    ui_power_on();
    return bad;
}

/* SON lanes (1.2, song_chain.c): a section names a slot per track ("-": silent). The rows of before (one slot each)
 * play bit for bit as before lanes (tests/song_probe.h, against the firmware before); each lane plays its own slot's
 * steps, LN / DV, QUANTZ and automation; "-" plays nothing and releases; the section's length is its clock
 * track's loop (the first lane not silent; every lane silent: a 4/4 bar); all four restart together; STOP restores */
#include "song_probe.h"
static uint32_t lanes_until(uint32_t row, uint32_t max)   /* blocks of 32 until the section changes (or the song ends) */
{
    uint32_t n = 0;
    while (n < max && chain.running && chain.row == row) {
        events_block(32);
        n++;
    }
    return n;
}
static int lanes_near(uint32_t blocks, uint32_t samples) { return blocks * 32u + 32u >= samples && blocks * 32u <= samples + 32u; }   /* (to a block) */
static int test_song_lanes(void)
{
    int bad = 0, ok;
    uint32_t n = 0, n2 = 0, h, h2, k, i, st, rev[NTRK];
    int16_t spread;
    h = song_probe(&n);
    h2 = song_probe(&n2);
    bad += check("SON of rows (one slot each): deterministic block-by-block playback (song_probe.h)",
                 h == h2 && n == n2 && n == SON_PROB_BLOCKS);
    seq_stop();
    ui_power_on();
    for (k = 0; k < NTRK; k++) rev[k] = (uint32_t)trk[k].p[P_DST];
    /* A: notes 60 + k, LN 4; Drums A has SPRAD 100 automation. B: Rings LN 8, Drums LN 2 of 1/8, QUANTZ O. */
    for (st = 0; st < 2u; st++) {
        static const int16_t LN[2][NTRK] = {{4, 4, 4, 4}, {8, 6, 4, 2}};
        for (k = 0; k < NTRK; k++) {
            track_t *t = &trk[k];
            track_defaults_steps(t);
            motion_clear(t);
            for (i = 0; i < 16u; i++) {
                t->step[i].note[0] = (uint8_t)((st ? 72u : 60u) + k);
                t->step[i].n = 1;
                t->step[i].time = ST_NOT;
                t->step[i].vel = 100;
            }
            t->p[P_SLN] = LN[st][k];
            t->p[P_SDV] = st && k == PROJ_TRACK_DRUMS ? 1 : 2;
            t->p[P_SSWN] = 0;
            t->p[P_SAT] = 120;
            t->p[P_SQNT] = !(st && k == PROJ_TRACK_DRUMS);
        }
        if (!st) {
            motion_set_enabled(&trk[PROJ_TRACK_DRUMS], 1);
            motion_set_event(&trk[PROJ_TRACK_DRUMS], 0, P_SPRD, 100);
        }
        project_save(st);
    }
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        motion_clear(t);
        for (i = 0; i < 16u; i++) t->step[i].note[0] = (uint8_t)(48u + k);
        t->p[P_SLN] = 3;
        t->p[P_SDV] = 2;
        t->p[P_SQNT] = 1;
    }
    spread = trk[PROJ_TRACK_DRUMS].p[P_SPRD];
    chain_config.count = 4;
    chain_config.row[0] = (chain_row_t){{0, CAN_SLNT, CAN_SLNT, 1}, 1}; /* Rings A, Drums B */
    chain_config.row[1] = (chain_row_t){{CAN_SLNT, CAN_SLNT, CAN_SLNT, 0}, 2}; /* Rings -, Drums A */
    chain_config.row[2] = (chain_row_t){{CAN_SLNT, CAN_SLNT, CAN_SLNT, CAN_SLNT}, 1};
    chain_config.row[3] = (chain_row_t){{1, CAN_SLNT, CAN_SLNT, 1}, 1}; /* Rings B, Drums B */
    bad += check("SON lanes prepare: only Rings and Drums name sources; retired lanes stay silent", chain_prepare() == 0);
    events_block(32);
    ok = chain.running && chain.row == 0u && chain.clk == PROJ_TRACK_RNS;
    ok &= seq_steps(&trk[PROJ_TRACK_RNS])[0].note[0] == 60 &&
          seq_steps(&trk[PROJ_TRACK_DRUMS])[0].note[0] == 75;
    ok &= seq_steps(&trk[1]) == chain_silent && !trk[1].seq_n &&
          seq_steps(&trk[2]) == chain_silent && !trk[2].seq_n;
    ok &= trk[PROJ_TRACK_RNS].seq_n == 1 && trk[PROJ_TRACK_RNS].seq_notes[0] == 60 &&
          trk[PROJ_TRACK_DRUMS].seq_n == 1 && trk[PROJ_TRACK_DRUMS].seq_notes[0] == 75;
    ok &= trk[PROJ_TRACK_RNS].p[P_SLN] == 4 && trk[PROJ_TRACK_DRUMS].p[P_SLN] == 2;
    bad += check("SON lanes: Rings A and Drums B use their own slots; retired tracks stay silent", ok);
    n = 1u + lanes_until(0, 4000);
    bad += check("  section 1 lasts Rings' loop (A: 4 x 1/16)", chain.row == 1u && lanes_near(n, 4u * div_samples(2)));
    ok = chain.clk == PROJ_TRACK_DRUMS && !trk[PROJ_TRACK_RNS].seq_n &&
         trk[PROJ_TRACK_DRUMS].seq_notes[0] == 63;
    for (k = 0; k < NTRK; k++) if (project_track_is_live(k)) ok &= trk[k].seq_idx == 0u;
    ok &= trk[PROJ_TRACK_DRUMS].p[P_SPRD] == 100 &&
          trk[PROJ_TRACK_DRUMS].p[P_SLN] == 4 && trk[PROJ_TRACK_DRUMS].p[P_SQNT] == 1;
    bad += check("SON lanes: Rings silent; Drums plays A with its automation", ok);
    ok = 1;
    n = 0;
    while (n < 8000u && chain.running && chain.row == 1u) {
        events_block(32);
        n++;
        ok &= chain.row != 1u || (!trk[1].seq_n && !trk[2].seq_n);
    }
    bad += check("SON lanes: Drums A x 2 counts the section; retired lanes stay silent",
                 ok && chain.row == 2u && lanes_near(n, 8u * div_samples(2)));
    ok = chain.clk == PROJ_TRACK_RNS && trk[PROJ_TRACK_DRUMS].p[P_SPRD] == spread;
    n = 0;
    while (n < 8000u && chain.running && chain.row == 2u) {
        events_block(32);
        n++;
        for (k = 0; k < NTRK; k++) ok &= chain.row != 2u || !trk[k].seq_n;
    }
    bad += check("SON lanes: both live lanes silent for a 4/4 bar; Drums automation back",
                 ok && chain.row == 3u && lanes_near(n, 16u * div_samples(2)));
    ok = trk[PROJ_TRACK_RNS].seq_notes[0] == 72 && trk[PROJ_TRACK_DRUMS].seq_notes[0] == 75;
    ok &= trk[PROJ_TRACK_RNS].p[P_SLN] == 8 && trk[PROJ_TRACK_DRUMS].p[P_SLN] == 2 &&
          trk[PROJ_TRACK_DRUMS].p[P_SDV] == 1 && !trk[PROJ_TRACK_DRUMS].p[P_SQNT];
    bad += check("SON lanes: Rings B and Drums B retain their own LN, DV and QUANTZ", ok);
    n = lanes_until(3, 8000);
    ok = !chain.running && !song.playing && lanes_near(n + 1u, 8u * div_samples(2));
    for (k = 0; k < NTRK; k++)
        ok &= trk[k].p[P_SLN] == 3 && trk[k].p[P_SDV] == 2 && trk[k].p[P_SQNT] == 1 &&
              trk[k].step[0].note[0] == 48u + k && trk[k].p[P_DST] == (int16_t)rev[k] && !trk[k].seq_n;
    bad += check("SON lanes: end restores all working patterns, timing and record state", ok);
    chain_config.count = 1;
    chain_config.row[0] = (chain_row_t){{CAN_SLNT, CAN_SLNT, CAN_SLNT, 2}, 1};
    ok = chain_prepare() == 3u + 2u && !chain.armed;
    chain_config.row[0].slot[PROJ_TRACK_DRUMS] = CAN_SLNT;
    memset(proj_slot, 0, sizeof proj_slot);
    ok &= chain_prepare() == 0 && chain.armed;
    events_block(32);
    ok &= chain.running && seq_steps(&trk[PROJ_TRACK_DRUMS]) == chain_silent;
    seq_stop();
    bad += check("SON lanes: empty Drums slot refuses; a silent two-part song needs no source", ok);
    chain_config.row[0].slot[PROJ_TRACK_RNS] = 5;
    bad += check("SON lanes: a slot past \"-\" is no section", !chain_valid(&chain_config));
    chain_defaults(&chain_config);
    return bad;
}

/* SON's lanes drawn (ui_graph.c graph_song): a run of one slot merges into one block (no gap at the boundary), "-" is a
 * gap, the cell selected is TM (only its section), the playhead crosses all four lanes */
static int test_song_lanes_drawn(void)
{
    song_lay_t L;
    int bad = 0, ok;
    int32_t xb, y0, y1;
    uint32_t k;
    ui_power_on();
    trk[0].p[P_SLN] = 16; trk[0].p[P_SDV] = 2;
    project_save(0); project_save(1);
    fm1_ms += 1000u;
    chain_config.count = 3;
    chain_config.row[0] = (chain_row_t){{0, CAN_SLNT, CAN_SLNT, 1}, 1};
    chain_config.row[1] = (chain_row_t){{1, CAN_SLNT, CAN_SLNT, 1}, 1};
    chain_config.row[2] = (chain_row_t){{1, CAN_SLNT, CAN_SLNT, CAN_SLNT}, 1};
    ui.song_row = 1; ui.song_trk = PROJ_TRACK_RNS;
    ui_prefs |= PR_ANM_O;
    go_page(R_SON); frames(100);
    song_layout(&L);
    xb = S_X0 + L.x[1] - 1;
    y0 = S_LY(0) + S_L - 1;
    y1 = S_LY(1) + S_L - 1;
    ok = sg_px(xb, y1) == T_RAS;
    ok &= sg_px(xb, y0) != T_RAS && sg_px(xb, y0) != T_TM;
    bad += check("SON lanes drawn: Rings A/B separate, Drums B/B one block, retired lanes absent", ok);
    ok = sg_px(S_X0 + L.x[1] + 2, y0) == T_TM &&
         sg_px(S_X0 + L.x[0] + 2, y0) == T_RAS;
    bad += check("SON lanes drawn: selected Rings cell TM, the rest of its block RAS", ok);
    ui.song_trk = PROJ_TRACK_DRUMS; ui.song_row = 2; frames(100);
    ok = sg_px(S_X0 + L.x[2] + 4, S_LY(1)) == T_TM &&
         sg_px(S_X0 + L.x[2], S_LY(1) + 4) == T_TM &&
         sg_px(S_X0 + L.x[2] + 4, S_LY(1) + 4) != T_TM;
    bad += check("SON lanes drawn: Drums cursor on a silent cell is outline only", ok);
    chain_prepare(); events_block(32);
    for (k = 0; k < 600u; k++) events_block(32);
    ui.song_row = 2; frames(50);
    ok = 1;
    {
        int32_t sp = S_X0 + song_playx(&L) - sgv.off;
        for (k = 0; k < NPART_LV; k++) ok &= sg_px(sp, S_LY(k) + 1) == T_ACCNT;
        ok &= sp > S_X0 + 4 && sg_px(sp, S_Y + S_) == T_ACCNT && sg_px(sp, S_RY + 3) == T_ACCNT;
    }
    bad += check("SON lanes drawn: the playhead crosses both live lanes to the ruler (ACCNT)", ok);
    seq_stop(); frames(50);
    ui_prefs &= ~PR_ANM_O;
    chain_defaults(&chain_config);
    ui.song_row = ui.song_trk = 0;
    return bad;
}

/* SON's pictures (project.c proj_density, ui_graph.c sg_picture): a slot's picture is that track's steps there (a
 * cell a step at LN 16: rest 0, tie 1, note or hit 2, accent 3; at LN 32 two steps a cell, their mean rounded up),
 * the other tracks' their own; drawn in its lane as bars that high (TM on RAS, NK in the cell selected), RPS
 * passes notched; a slot saved again is read again. (The panel's text in its bands: tests/ui_render.c song_bands) */
static uint32_t sg_bar(int32_t x, int32_t k)          /* lane k's bar height at column x (TM or NK pixels) */
{
    uint32_t n = 0;
    int32_t y;
    for (y = S_LY(k) + S_PAD; y < S_LY(k) + S_PAD + S_P; y++)
        n += sg_px(x, y) == T_TM || sg_px(x, y) == T_NK;
    return n;
}
static int test_song_pictures(void)
{
    song_lay_t L;
    int bad = 0, ok;
    uint32_t i, d, want, lv[16] = {0};
    int32_t sx, wt;
    ui_power_on();
    for (i = 0; i < NTRK; i++) {                     /* every track empty, 1/16, LN 16 */
        memset(trk[i].step, 0, sizeof trk[i].step);
        for (d = 0; d < NSTP; d++) trk[i].step[d].time = ST_RST;
        trk[i].p[P_SLN] = 16; trk[i].p[P_SDV] = 2;
    }
    trk[PROJ_TRACK_DRUMS].step[5] = (step_t){{60}, 1, ST_NOT, S_ACCNT, 100, 0, 0, 0};   /* Drums: an accent, its tie, a note, a hit */
    trk[PROJ_TRACK_DRUMS].step[6].time = ST_T;
    trk[PROJ_TRACK_DRUMS].step[8] = (step_t){{62}, 1, ST_NOT, 0, 100, 0, 0, 0};
    trk[PROJ_TRACK_DRUMS].step[12] = (step_t){{0}, 0, ST_NOT, 0, 100, 1, 0, 0};
    trk[PROJ_TRACK_DRUMS].step[14] = (step_t){{64}, 1, ST_NOT, 0, 100, 0, 0, 101};      /* (CANC 0: silent, none) */
    trk[0].step[0] = (step_t){{40}, 1, ST_NOT, 0, 100, 0, 0, 0};         /* Rings: step 1 only */
    project_save(1);
    fm1_ms += 1000u;
    chain_config.count = 1;
    chain_config.row[0] = (chain_row_t){{CAN_SLNT, CAN_SLNT, CAN_SLNT, 1}, 1}; /* Drums alone: it clocks */
    ui.song_row = 0; ui.song_trk = 0;
    ui_prefs |= PR_ANM_O;
    go_page(R_SON); frames(100);
    lv[5] = 3; lv[6] = 1; lv[8] = 2; lv[12] = 2;
    for (want = 0, i = 0; i < 16u; i++) want |= lv[i] << (2u * i);
    ok = graph_pcell[1][PROJ_TRACK_DRUMS] == 16u && graph_pden[1][PROJ_TRACK_DRUMS] == want && graph_pden[1][0] == 2u && !graph_pden[1][1] &&
         !graph_pden[1][2];
    bad += check("SON pictures: a slot's picture is that track's steps (rest 0, tie 1, note / hit 2, accent 3), "
                 "the others their own", ok);
    song_layout(&L);
    sx = S_X0 + L.x[0]; wt = L.x[1] - L.x[0] - S_AP;
    ok = 1;
    for (i = 4; i < 16u; i++) {                      /* (cells 0..3 hold the letter) */
        int32_t x = sx + (int32_t)((2u * i + 1u) * (uint32_t)wt / 32u);
        ok &= sg_bar(x, 1) == lv[i] * S_P / 3u && sg_px(x, S_LY(1) + S_L - 2) == T_RAS;
    }
    bad += check("SON pictures: drawn in the lane, a bar a cell as high as its level (TM on RAS)", ok);
    ui.song_trk = PROJ_TRACK_DRUMS; frames(100);                     /* the cell selected: NK bars on TM */
    ok = 1;
    for (i = 4; i < 16u; i++) {
        int32_t x = sx + (int32_t)((2u * i + 1u) * (uint32_t)wt / 32u), y;
        uint32_t n = 0;
        for (y = S_LY(1) + S_PAD; y < S_LY(1) + S_PAD + S_P; y++) n += sg_px(x, y) == T_NK;
        ok &= n == lv[i] * S_P / 3u && sg_px(x, S_LY(1) + S_L - 2) == T_TM;
    }
    bad += check("SON pictures: in the cell selected NK bars on TM", ok);
    chain_config.row[0].repeat = 2;                  /* x2: the pattern twice, a notch between */
    ui.song_trk = 0; frames(100);
    song_layout(&L);
    sx = S_X0 + L.x[0]; wt = L.x[1] - L.x[0] - S_AP;
    ok = sg_bar(sx + wt / 2 + (int32_t)(5u * (uint32_t)wt / 32u + (uint32_t)wt / 64u), 1) == S_P &&
         sg_px(sx + wt / 2, S_LY(1) + S_PAD + 1) == T_SUR && sg_px(sx + wt / 2, S_LY(1) + 1) == T_RAS;
    bad += check("SON pictures: RPS 2 draws the pattern twice, notched between (the block whole)", ok);
    trk[PROJ_TRACK_DRUMS].p[P_SLN] = 32;                           /* LN 32: two steps a cell, the mean rounded up */
    memset(trk[PROJ_TRACK_DRUMS].step, 0, sizeof trk[PROJ_TRACK_DRUMS].step);
    for (d = 0; d < NSTP; d++) trk[PROJ_TRACK_DRUMS].step[d].time = ST_RST;
    trk[PROJ_TRACK_DRUMS].step[0].time = trk[PROJ_TRACK_DRUMS].step[1].time = ST_NOT; trk[PROJ_TRACK_DRUMS].step[0].n = trk[PROJ_TRACK_DRUMS].step[1].n = 1;   /* 2+2: 2 */
    trk[PROJ_TRACK_DRUMS].step[2].time = ST_NOT; trk[PROJ_TRACK_DRUMS].step[2].n = 1;                                             /* 2+0: 1 */
    trk[PROJ_TRACK_DRUMS].step[4].time = ST_NOT; trk[PROJ_TRACK_DRUMS].step[4].n = 1; trk[PROJ_TRACK_DRUMS].step[4].flags = S_ACCNT;         /* 3+0: 2 */
    trk[PROJ_TRACK_DRUMS].step[6].time = ST_NOT; trk[PROJ_TRACK_DRUMS].step[6].hit = 2; trk[PROJ_TRACK_DRUMS].step[6].acc = 2;                 /* 3+1: 2 */
    trk[PROJ_TRACK_DRUMS].step[7].time = ST_T;
    project_save(1);
    fm1_ms += 1000u; frames(100);
    bad += check("SON pictures: LN 32, two steps a cell (their mean rounded up); saved again: read again",
                 graph_pcell[1][PROJ_TRACK_DRUMS] == 16u && graph_pden[1][PROJ_TRACK_DRUMS] == (2u | 1u << 2 | 2u << 4 | 2u << 6));
    trk[PROJ_TRACK_DRUMS].p[P_SLN] = 5;
    project_save(1);
    fm1_ms += 1000u; frames(100);
    bad += check("SON pictures: LN 5, a cell a step", graph_pcell[1][PROJ_TRACK_DRUMS] == 5u && graph_pden[1][PROJ_TRACK_DRUMS] == (2u | 2u << 2 | 2u << 4 | 3u << 8));
    ui_prefs &= ~PR_ANM_O;
    chain_defaults(&chain_config);
    ui.song_row = ui.song_trk = 0;
    return bad;
}

/* the header's slot letter (ui_draw.c head_slot): the PROJCT slot of the selected track's pattern; "A*" edited since;
 * none at power-on and after a PRASS pattern; a song playing: its section's slot ("-" silent); a message hides it */
static uint32_t head_ink_cols(int32_t x0, int32_t x1)  /* header columns x0..x1 with anything not B */
{
    uint32_t n = 0;
    for (int32_t x = x0; x <= x1; x++)
        for (int32_t y = 2; y < 22; y++)
            if (swap16(host_screen[(uint32_t)y * 240u + (uint32_t)x]) != T_B) { n++; break; }
    return n;
}
static int head_is(const char *s)
{
    char b[3];
    int on = head_slot(b);
    return s ? on && b[0] == s[0] && b[1] == s[1] : !on;
}
static int test_head_slot(void)
{
    int bad = 0, ok;
    ui_power_on();
    frames(50);
    ok = head_is(0) && !head_ink_cols(23, 32);
    project_save(1); ui.msg_t = 0; frames(50);
    ok &= head_is("B") && head_ink_cols(23, 32) > 4;
    bad += check("header: no letter at power-on; \"1 B\" after PROJCT SAV to B", ok);
    trk[0].step[0].note[0] = 70; trk[0].step[0].n = 1; frames(50);
    ok = head_is("B*");
    song.sel = PROJ_TRACK_DRUMS; ok &= head_is("B");
    song.sel = 0;
    bad += check("header: an edit since marks it (\"B*\"), on that track only", ok);
    project_load(1);
    ok = head_is("B");
    project_save(0);
    ok &= head_is("A");
    {
        int16_t len = trk[0].p[P_SLN];
        trk[0].p[P_SLN] = (int16_t)(len == 7 ? 8 : 7); ok &= head_is("A*");
        trk[0].p[P_SLN] = len; ok &= head_is("A");
    }
    motion_set_enabled(&trk[0], 1); motion_set_event(&trk[0], 3, P_SPRD, 90); ok &= head_is("A*");
    motion_clear(&trk[0]); motion_set_enabled(&trk[0], 0);
    bad += check("header: a load of B \"B\", a save to A \"A\"; LN and automation edits mark it, undone clear it",
                 ok && head_is("A"));
    pat_load(&trk[0], 2);
    ok = head_is(0);
    undo_swap();
    bad += check("header: a PRASS pattern shows none, SAV held (undo) brings the letter back", ok && head_is("A"));
    chain_config.count = 1;
    chain_config.row[0] = (chain_row_t){{1, CAN_SLNT, CAN_SLNT, CAN_SLNT}, 4};
    chain_prepare(); events_block(32); frames(50);
    ok = chain.running && head_is("B");
    song.sel = PROJ_TRACK_DRUMS; ok &= head_is("-");
    song.sel = PROJ_TRACK_RNS;
    ui_message("SAVD"); frames(20);
    ok &= !head_ink_cols(23, 32);
    seq_stop(); ui.msg_t = 0; frames(50);
    bad += check("header: a song playing: its section's slot (\"1 B\", T2 \"-\"); a message hides it; STOP: \"A\"", ok &&
                 head_is("A"));
    chain_defaults(&chain_config);
    return bad;
}

/* M6's operator pages (DT > OPRATOR, OP NV, OPRATOR 2: ui_fm6op.c, Discussion #76): in an M6 track's DT cycle
 * only; KNOB 1 the operator (shared by the three pages), KNOB 2..4 one byte each of the track's patch: every operator's
 * 14 bytes, each detent exactly that byte, SLOT OWN; the sound follows (a modulator's LVL brightens, a carrier's
 * lowers it, COARS doubles the pitch, a slower attack, XD); a gesture is one undo (SAV held: the patch and SLOT
 * back, held again: redone); projects and user presets keep the edited patch; the macros stay on top of it */
typedef struct { double e, early, hf; uint32_t zc; } fm6_snd_t;
static fm6_snd_t fm6_sound(void)                    /* the selected track's C4 at velocity 100, 128 blocks held */
{
    track_t *t = TSL;
    fm6_snd_t r = {0, 0, 0, 0};
    int32_t o[2u * CTL], prev = 0;
    uint32_t b, i, n = 0, mq = song.master_q12;
    song.master_q12 = 4096;
    for (b = 0; b < 256u && (b < 1u || t->xf_on || t->eng_req != t->engine); b++)
        mix_block(o, CTL);                           /* (a block first: a pending panic_req, as SAV held's, done) */
    trk_note_on(t, 60, 100);
    for (b = 0; b < 128u; b++) {
        memset(o, 0, sizeof o);
        mix_block(o, CTL);
        for (i = 0; i < CTL; i++, n++) {
            double x = o[2u * i], d = x - prev;
            r.e += x * x;
            r.hf += d * d;
            if (n < 2048u) r.early += x * x;
            if (n && ((prev < 0) != (o[2u * i] < 0))) r.zc++;
            prev = o[2u * i];
        }
    }
    trk_note_off(t, 60);
    for (b = 0; b < 400u; b++)                       /* (the release, the voice ends: the next note from silence) */
        mix_block(o, CTL);
    r.hf = r.e > 0 ? r.hf / r.e : 0;
    song.master_q12 = mq;
    return r;
}
static int fm6_same(const fm6_snd_t *a, const fm6_snd_t *b)   /* the same sound (the reverb's and LO's state aside) */
{
    double d = a->e > b->e ? a->e - b->e : b->e - a->e;
    if (d > 0.002 * a->e || a->zc + 1u < b->zc || b->zc + 1u < a->zc)
        printf("    not the same: energy %.6g / %.6g, zero crossings %u / %u\n", a->e, b->e, a->zc, b->zc);
    return d <= 0.002 * a->e && a->zc + 1u >= b->zc && b->zc + 1u >= a->zc;
}
static int patch_diff(const uint8_t *a, const uint8_t *b, uint32_t *at)   /* bytes that differ (the last at *at) */
{
    int n = 0;
    uint32_t i;
    for (i = 0; i < P_SZ; i++)
        if (a[i] != b[i]) { n++; *at = i; }
    return n;
}
static void fop_pick(uint32_t opn)                   /* KNOB 1: OP opn (1..6) */
{
    turn(N_K1, -6);
    turn(N_K1, (int32_t)opn - 1);
}
/* #309: the footer's sound name on M6: the preset's on a factory slot and on its edited patch (OWN), the bank voice's
 * on B1..B32 (in upper case), and the bank voice's again on OWN once it is the track's own patch (a load) */
static int ft_bank_read(uint32_t k, uint8_t *pk)
{
    memcpy(pk, M6_ACTORY[(k + 2u) % M6_NACTORY], M6_PACKD);
    memcpy(pk + 118, "Bank Voice", 10);
    return 0;
}
static int test_fm6_foot_name(void)
{
    char b[16];
    int bad = 0, ok;
    uint32_t tr;
    ui_power_on();
    song.sel = 1;                                    /* T2: M6 PAD (SLOT 5) */
    tr = song.sel;
    sound_name(TSL, b);
    ok = TSL->eng_req == N_M6 && fm6_slot[tr] == 4u && str_eq(b, "PAD");
    fm6_patch[tr][3u * P_OP + P_OL] ^= 1u;         /* the factory patch edited: SLOT OWN, the name stays */
    fm6_adopt(tr);
    sound_name(TSL, b);
    ok &= fm6_slot[tr] == M6_OWN && str_eq(b, "PAD");
    bad += check("#309 M6 footer: the preset's name on 5 and on its edited patch (OWN)", ok);
    fm6_bank_used = 1u;
    fm6_bank_read = ft_bank_read;
    TSL->p[P_7] = (int16_t)(M6_OWN + 1u);
    fm6_poll();
    sound_name(TSL, b);
    ok = fm6_slot[tr] == M6_OWN + 1u && str_eq(b, "BANK VOC");
    fm6_adopt(tr);                                   /* as a project load or a power-on puts the patch in */
    sound_name(TSL, b);
    ok &= fm6_slot[tr] == M6_OWN && TSL->p[P_7] == (int16_t)M6_OWN && str_eq(b, "BANK VOC");
    bad += check("#309 M6 footer: the bank voice's name on B1, and on OWN after a load", ok);
    TSL->p[P_7] = 4;
    fm6_poll();
    sound_name(TSL, b);
    bad += check("#309 M6 footer: back on 5, the preset's name", fm6_slot[tr] == 4u && str_eq(b, "PAD"));
    fm6_bank_used = 0;
    fm6_bank_read = 0;
    return bad;
}
static int slot_own(void) { return TSL->p[P_7] == M6_OWN && fm6_slot[song.sel] == M6_OWN; }
static int test_fm6_ops(void)
{
    static const char *const CYC_[] = {"DT 1", "DT 2", "OPRATOR", "OP NV", "OPRATOR 2", "VOC", "VOC 2", "VOC 3", "DT 1"};
    static const struct { const char *page; uint32_t k, off; } [] = {
        {"OPRATOR", N_K2, P_C}, {"OPRATOR", N_K3, P_}, {"OPRATOR", N_K4, P_OL},
        {"OPRATOR 2", N_K2, P_MOD}, {"OPRATOR 2", N_K3, P_DT}, {"OPRATOR 2", N_K4, P_KVS},
        {"OP NV", N_K3, P_R1}, {"OP NV", N_K4, P_L1}};
    int bad = 0, ok;
    uint32_t opn, f, s, at, n = 0, tr;
    uint8_t before[P_SZ + 1u], v[P_SZ + 1u], mine[P_SZ + 1u];
    fm6_snd_t s0, s1;
    ui_power_on();
    song.sel = 1;                                    /* T2: M6 PAD (SLOT 5) */
    tr = song.sel;
    bad += check("M6 ops: M6's DT cycle DT 1 DT 2 OPRATOR OP NV OPRATOR 2 VOC VOC 2 DT 1",
                 TSL->eng_req == N_M6 && engine_cycle(CYC_, NLM(CYC_)));
    ok = TSL->p[P_7] == 4 && fm6_slot[tr] == 4u;
    go_title("OPRATOR"); frame();
    fop_pick(3);
    memcpy(before, fm6_patch[tr], P_SZ);
    turn(N_K4, -5);                                 /* OP 3 LVL, one gesture of two turns */
    turn(N_K4, -2);
    ok &= patch_diff(before, fm6_patch[tr], &at) == 1 && at == 3u * P_OP + P_OL &&
          fm6_patch[tr][at] == before[at] - 7u && slot_own() && fop_op == 2u;
    bad += check("M6 ops: OPRATOR KNOB 4 on OP 3: its LVL byte only; 5 -> SLOT OWN", ok);
    hold(B_SAV);
    ok = !memcmp(before, fm6_patch[tr], P_SZ) && TSL->p[P_7] == 4 && fm6_slot[tr] == 4u && msg_is("UNDO/RDO T2 SOUND");
    hold(B_SAV);
    ok &= fm6_patch[tr][3u * P_OP + P_OL] == before[3u * P_OP + P_OL] - 7u && slot_own();
    frames(1600);
    turn(N_K3, 4);                                  /* another gesture: its own copy */
    hold(B_SAV);
    ok &= fm6_patch[tr][3u * P_OP + P_OL] == before[3u * P_OP + P_OL] - 7u &&
          fm6_patch[tr][3u * P_OP + P_] == before[3u * P_OP + P_] && slot_own();
    bad += check("M6 ops: SAV held undoes the gesture (patch and SLOT 5 back), again redoes; one undo per gesture", ok);

    ok = 1;                                          /* every operator, every byte the pages edit: that byte only */
    for (opn = 1; opn <= 6u; opn++)
        for (f = 0; f < NLM(); f++)
            for (s = 0; s < ([f].off == P_R1 || [f].off == P_L1 ? 4u : 1u); s++) {
                uint32_t b = (6u - opn) * P_OP + [f].off + s, max = fm6_max(b);
                int32_t d;
                go_title([f].page); frame();
                fop_pick(opn);
                if ([f].off == P_R1 || [f].off == P_L1) { turn(N_K2, -4); turn(N_K2, (int32_t)s); }
                memcpy(v, fm6_patch[tr], P_SZ);
                d = v[b] < max ? 1 : -1;
                frames(1600);
                turn([f].k, d);
                if (patch_diff(v, fm6_patch[tr], &at) != 1 || at != b || fm6_patch[tr][b] != (uint8_t)(v[b] + d) || !slot_own()) {
                    printf("ui: M6 ops: OP %u %s KNOB %u stage %u: byte %u, not %u\n", opn, [f].page, [f].k - N_K1 + 1u,
                           s + 1u, at, b);
                    ok = 0;
                }
                turn([f].k, 200);                   /* the range: never past the byte's highest, nor below 0 */
                ok &= fm6_patch[tr][b] == max;
                turn([f].k, -200);
                ok &= fm6_patch[tr][b] == 0u;
                n++;
            }
    bad += check("M6 ops: 6 operators x 14 bytes, each knob writes its byte only (+-1, 0..its highest), SLOT OWN", ok && n == 84u);

    /* the sound: the init voice (AL 1: OP 1 the carrier at 99, OP 2 its modulator at 0), the track's other sends off */
    TSL->p[P_DST] = 0;
    TSL->p[P_LD_PT] = TSL->p[P_LD_LT] = TSL->p[P_LD_SP] = TSL->p[P_LD_AMP] = 0;
    TSL->p[P_M1SRC] = TSL->p[P_M2SRC] = TSL->p[P_M3SRC] = TSL->p[P_M4SRC] = 0;
    for (f = 0; f < 7u; f++) TSL->p[P_0 + f] = 0;
    fm6_unpack(M6_NT, v);
    fm6_set_patch(tr, v);
    fm6_adopt(tr);
    s0 = fm6_sound();
    go_title("OPRATOR"); frame();
    fop_pick(2);
    turn(N_K4, 80);                                 /* OP 2 LVL 0 -> 80: M, brighter */
    s1 = fm6_sound();
    ok = s1.hf > 2.0 * s0.hf && fm6_patch[tr][4u * P_OP + P_OL] == 80u;
    printf("    OP 2 LVL 80:  share %.4f -> %.4f\n", s0.hf, s1.hf);
    turn(N_K4, -80);
    s1 = fm6_sound();
    ok &= fm6_same(&s0, &s1);
    bad += check("M6 ops: the sound: a modulator's LVL brightens it; back to 0 the same sound again", ok);
    fop_pick(1);
    turn(N_K4, -20);                                /* OP 1 (the carrier) LVL 99 -> 79 */
    s1 = fm6_sound();
    ok = s1.e < 0.2 * s0.e && s1.e > 0;
    printf("    OP 1 LVL 79: energy x%.3f", s1.e / s0.e);
    turn(N_K4, 20);
    turn(N_K2, 1);                                  /* OP 1 COARS 1 -> 2: an octave up */
    s1 = fm6_sound();
    ok &= s1.zc > 1.8 * s0.zc && s1.zc < 2.2 * s0.zc;
    printf("; COARS 2: zero crossings %u -> %u", s0.zc, s1.zc);
    turn(N_K2, -1);
    go_title("OP NV"); frame();
    turn(N_K2, -4);
    turn(N_K3, -70);                                /* stage 1 (ATK) RAT 99 -> 29: a slow attack */
    s1 = fm6_sound();
    ok &= s1.early < 0.5 * s0.early;
    printf("; ATK RAT 29: the first 2048 samples' energy x%.3f", s1.early / s0.early);
    turn(N_K3, 70);
    go_title("OPRATOR 2"); frame();
    turn(N_K2, 1);                                  /* OP 1 MOD XD (COARS 1: 10 z x 10 ^ N / 100) */
    s1 = fm6_sound();
    ok &= s1.zc < s0.zc / 4u;
    printf("; XD: zero crossings %u\n", s1.zc);
    turn(N_K2, -1);
    s1 = fm6_sound();
    ok &= fm6_same(&s0, &s1);
    bad += check("M6 ops: a carrier's LVL lowers it, COARS 2 an octave up, ATK RAT 29 slower, XD 10 z; undone: as before",
                 ok);

    /* the macros on top: MRAT / MLVL move the edited patch as they move any (the patch itself stays) */
    go_title("OPRATOR"); frame();
    fop_pick(2);
    turn(N_K4, 70);                                 /* OP 2 LVL 70, COARS 1 -> 3 */
    turn(N_K2, 2);
    memcpy(mine, fm6_patch[tr], P_SZ);
    TSL->p[P_3] = 2;                               /* MRAT +2 */
    s1 = fm6_sound();
    ok = fm6_eff[tr].p[4u * P_OP + P_C] == 5u && !memcmp(mine, fm6_patch[tr], P_SZ);
    turn(N_K2, 1);                                  /* an edit under MRAT: the macro still adds to it */
    s1 = fm6_sound();
    ok &= fm6_eff[tr].p[4u * P_OP + P_C] == 6u && fm6_patch[tr][4u * P_OP + P_C] == 4u;
    TSL->p[P_3] = 0;
    s0 = fm6_sound();
    TSL->p[P_2] = -64;                             /* MLVL -64: the modulators down, darker */
    s1 = fm6_sound();
    ok &= s1.hf < 0.5 * s0.hf && fm6_patch[tr][4u * P_OP + P_OL] == 70u;
    TSL->p[P_2] = 0;
    bad += check("M6 ops: the macros apply on top of the edited patch (MRAT adds to COARS, MLVL darker); the patch stays", ok);

    /* kept: a project and a user preset hold the edited patch (SLOT OWN) */
    memcpy(mine, fm6_patch[tr], P_SZ);
    stop_transport();
    project_save(2);
    f = (uint32_t)up_store(9, "OPS");
    ok = f == 0u || f == 3u;                         /* (3: the host has no flash, kept in RAM) */
    TSL->p[P_7] = 0;                               /* SLOT 1: another patch */
    fm6_poll();
    ok &= memcmp(mine, fm6_patch[tr], P_SZ) != 0;
    project_load(2);
    ok &= !memcmp(mine, fm6_patch[tr], P_SZ) && slot_own();
    TSL->p[P_7] = 1; fm6_poll();
    up_load(9);
    ok &= !memcmp(mine, fm6_patch[tr], P_SZ) && slot_own();
    bad += check("M6 ops: the edited patch round-trips through a project and a user preset (SLOT OWN)", ok);

    /* nothing else: not on other engines, not automatable */
    ok = 1;
    song.sel = 0;                                    /* T1 ANALO: no operator page */
    for (f = 0; f < NPAS; f++)
        if (PAS[f].graph >= R_MOP && PAS[f].graph <= R_MNV) ok &= !page_visible(f);
    song.sel = 1;
    go_title("OPRATOR"); frame();
    song.rec = 2u; song.playing = 1;
    f = motion.count;
    turn(N_K3, 3);
    ok &= motion.count == f;
    stop_transport(); song.rec = 0;
    bad += check("M6 ops: the pages on M6 only; a turn while recording writes no automation", ok);
    return bad;
}

/* 1.3 (Discussions #112, #134): MNU > DSPLAY > OM SCOP / TRACKS (ui.c ui_home_view, settings byte [15][26]) and
 * OM > TRACKS (ui_graph.c draw_home_tracks): the setting (its default, names, tab, byte, the other settings' bytes
 * untouched, an unknown value as SCOP, the menu's knob, the settings record); the rows read from the screen: a note's
 * bar, an empty step's stub, a T carried on from its note, an accent taller, the step playing on its raised cell,
 * LN > 16 on the play head's page (stopped: the selected track's cursor page, the others' first) with its pips, DRUM
 * hits as pads (two for two hits), MUT (its badge, the steps DM), the selected row TM, the meter; OM's knobs
 * still edit the selected track, ALORTM moves the selection, OM's tap still goes OM > MXR > CLOCK > OM;
 * MNU > LAR: the cards as on a list page, the rows in the panel */
static uint16_t tr_px(int32_t x, int32_t y) { return swap16(host_screen[(uint32_t)y * 240u + (uint32_t)x]); }
static int32_t tr_y(uint32_t c) { return Y_RAP + (int32_t)c * TR_PTC * 2; }
static int32_t tr_x(uint32_t i) { return 3 + tr_bx(i) + TR_BW / 2; }   /* a step's bar, its middle column */
/* 1.5 (#173): the X map's columns light / dark in turn (ui_layer.c LS_ALT): an idle cell's fill, read inside its top
 * edge, the same in columns 1 and 3 and in 2 and 4 and different between them, every row, LAT and LN (LN: the
 * 1st / 3rd unfilled, the panel's colour); MONO (its one grey) all alike */
static int test_fx_map_columns(void)
{
    int bad = 0, ok = 1;
    uint32_t st, pal, r, c;
    for (pal = 0; pal < 2u; pal++)
        for (st = ST_LAT; st <= ST_LN; st++) {
            ui_power_on();
            settings.palette = (uint8_t)(pal ? U_BW_NDX : U_RY_NDX);
            ui_style = (uint8_t)st;
            style_apply();
            palette_set(settings.palette);
            ui.home = 1; ui.layer = LAYR_X; ui.force = 1;
            draw_layer();
            for (r = 0; r < 4u; r++) {
                uint16_t px[4];
                for (c = 0; c < 4u; c++)
                    px[c] = tr_px(LC_X(c) + 27, Y_RAP + 4 + (L_ + 4) * (int32_t)r + 1);
                ok &= px[0] == px[2] && px[1] == px[3] && (pal ? px[0] == px[1] : px[0] != px[1]);
                ok &= !st || pal || px[0] == T_SUR;
            }
            ui.layer = 0;
        }
    ui_style = ST_LAT; style_apply(); settings.palette = U_RY_NDX; palette_set(U_RY_NDX);
    bad += check("1.5 #173: the X map's columns alternate light / dark (LAT, LN; MONO: one grey)", ok);
    return bad;
}

/* 1.5 (Discussion #156): LP. MNU > SYSTM > LP (O by default, bit 3 of ui_prefs2 alone); every page a button
 * reaches (DTAL's retired OP pages aside), OM, OM LVLS, the DRUM grid and every layer has a hint of 2..3 key
 * hints that fits its footer row with every word (cv_key_row drops none); ON: a page entered shows its hint ~2 s, then
 * the footer as before; O: none */
static int help_fits(const char *s)
{
    khint_t kh[3];
    char b[48];
    uint32_t n = help_parse(s, kh, b, sizeof b), i;
    int32_t w = 6 * ((int32_t)n - 1);
    int ok = n >= 2u && n <= 3u;
    for (i = 0; i < n; i++) {
        ok &= kh[i].key < KC_COUNT && kh[i].act[0] != 0;
        w += kh_w(kh[i].key, kh[i].act);
    }
    if (!ok || w > 224) printf("  help: \"%s\" %u hints, %d px of 224\n", s, n, w);
    return ok && w <= 224;
}
static int test_help(void)
{
    int bad = 0, ok;
    uint8_t before[32];
    uint32_t i, l;
    ui_power_on();
    memcpy(before, favorites.factory[15], 32);
    ok = !help_on() && menu_get(M_LP) == 0u && str_eq(M_NAM[M_LP], "LP") && M_TAB[M_LP] == MTAB_SYSTM &&
         M_LP < M_VALUS && str_eq(menu_vname(M_LP, 1), "ON");
    menu_put(M_LP, 1);
    ok &= help_on() && menu_get(M_LP) == 1u && favorites.factory[15][24] == (uint8_t)(before[24] | 8u);
    for (i = 0; i < 32u; i++)
        ok &= i == 24u || favorites.factory[15][i] == before[i];
    bad += check("1.5 MNU > SYSTM > LP: O by default, ON a bit of its own (ui_prefs2 bit 3)", ok);

    ok = 1;
    for (i = 0; i < NPAS; i++) {                     /* every page but DTAL's OP1..4 NV / OP LVL (M4 only) */
        uint8_t h = ui.home, pg = ui.page;
        if (PAS[i].fam == AM_DT && PAS[i].id[0] >= P_M1_ATK && PAS[i].id[0] <= P_M4_LVL)
            continue;
        ui.home = 0; ui.page = (uint8_t)i;
        if (!help_page()) { printf("  help: no hint for %s\n", PAS[i].title); ok = 0; }
        else ok &= help_fits(help_page());
        ui.home = h; ui.page = pg;
    }
    ok &= help_fits(_OM) && help_fits(_LVLS) && help_fits(_RD);
    for (l = LAYR_X; l < LAYR_N; l++)
        ok &= help_fits(LP_LAYR[l]);
    bad += check("1.5 LP: a hint for every page, OM, LVLS, the grid and every layer; each fits its row, no word dropped", ok);

    ui_power_on();
    menu_put(M_LP, 1);
    press(B_NV);
    ok = ui.help_t > 0u && str_eq(help_page(), "[K1-4]A D S R[NV]NV DST");
    frames(2200);
    ok &= ui.help_t == 0u;
    press(B_SAV);
    ok &= ui.help_t > 0u && cur_page()->graph == R_USR && str_eq(help_page(), "[K1]SLOT[OCT+]SAV[SAV]PRSTS");
    press(B_OM);
    ok &= ui.home && ui.help_t > 0u && str_eq(help_page(), _OM);
    menu_put(M_OM, V_LVLS);
    ok &= str_eq(help_page(), _LVLS);
    menu_put(M_OM, V_SCOP);
    menu_put(M_LP, 0);
    press(B_NV);
    ok &= ui.help_t == 0u;
    bad += check("1.5 LP ON: a page entered (a button, OM) shows its hint ~2 s, then not; O: never", ok);
    return bad;
}

static int test_home_tracks(void)
{
    int bad = 0, ok;
    uint8_t before[32];
    persist_t p;
    track_t *t;
    uint32_t i, id;
    int16_t v0;
    ui_power_on();
    memcpy(before, favorites.factory[15], 32);
    ok = ui_home_view == 0u && !home_tracks() && menu_get(M_OM) == 0u && menu_n(M_OM) == 3u &&
         str_eq(M_NAM[M_OM], "OM") && str_eq(menu_vname(M_OM, 0), "SCOP") &&
         str_eq(menu_vname(M_OM, 1), "TRACKS") && str_eq(menu_vname(M_OM, 2), "LVLS") &&   /* (1.5: LVLS) */
         M_TAB[M_OM] == MTAB_DSPLAY && M_OM < M_VALUS;
    menu_put(M_OM, 1);
    ok &= ui_home_view == 1u && home_tracks() && menu_get(M_OM) == 1u;
    for (i = 0; i < 32u; i++)                           /* (byte 26 only: SCRN O, the 1.2 flags, the X keys kept) */
        ok &= i == 26u || favorites.factory[15][i] == before[i];
    memset(&p, 0, sizeof p);
    settings_export(&p);
    ok &= p.favorites.factory[15][26] == 1u;
    menu_put(M_OM, 0);
    ok &= settings_import(&p, (int)sizeof p) == 1 && ui_home_view == 1u;   /* (back from the record) */
    ui_home_view = 9;                                   /* a later firmware's view: SCOP here, kept as saved */
    ok &= !home_tracks() && menu_get(M_OM) == 0u;
    settings_export(&p);
    ok &= settings_import(&p, (int)sizeof p) == 1 && ui_home_view == 9u;
    bad += check("1.3 MNU > DSPLAY > OM: SCOP (0, the default) / TRACKS, its own settings byte, saved; unknown = SCOP", ok);

    ui_power_on();
    hold(B_OM);                                       /* the menu: DSPLAY, down to OM, K1 right */
    for (i = 0; i < 7u; i++) turn(N_PRST, 1);
    ok = ui.menu == 1 && ui.menu_sel == M_OM;
    turn(N_K1, 1); ok &= home_tracks() && !home_levels();
    turn(N_K3, 1); ok &= home_levels();               /* (1.5: LVLS, the last) */
    turn(N_K3, 1); ok &= home_levels();               /* (stops there) */
    press(B_OCTDN); ok &= home_tracks() && !home_levels();
    press(B_OCTDN); ok &= !home_tracks();
    press(B_OCTUP); ok &= home_tracks();
    press(B_OM); frame();
    ok &= !ui.menu && ui.home;
    bad += check("1.3 MNU: OM's row (any knob, OCT+ / OCT-: SCOP TRACKS LVLS), the menu closed: OM", ok);
\n");
    /* 1.5 (#134): OM LVLS: the rows of TRACKS, KNOB 1..4 the LVL of T1..T4 (the selected track's engine untouched),
     * MOMNTARY on any of them. And ANM no longer sets
     * OM (up to 1.4.1 its MNU row fell through into OM's) */
\n");
    ui_power_on();
\n");
    menu_put(M_OM, V_LVLS);
\n");
    song.sel = 0;
1\n");
    go_home();
2\n");
    frame();
3\n");
    {
        int16_t lv[NTRK], e0[NTRK][P_COUNT];
        uint32_t k;
        const param_desc_t *d;
        int16_t *vp;
\n");
        for (k = 0; k < NTRK; k++) { lv[k] = trk[k].p[P_LVL]; memcpy(e0[k], trk[k].p, sizeof e0[k]); }
\n");
        turn(N_K1, -5);
        turn(N_K2, 3);
        turn(N_K3, 3);
        turn(N_K4, 3);
        ok = home_tracks() && home_levels() && trk[PROJ_TRACK_RNS].p[P_LVL] < lv[PROJ_TRACK_RNS] &&
             trk[PROJ_TRACK_DRUMS].p[P_LVL] > lv[PROJ_TRACK_DRUMS] &&
             trk[1].p[P_LVL] == lv[1] && trk[2].p[P_LVL] == lv[2];
        for (k = 0; k < P_COUNT; k++)                   /* (nothing else of any track) */
            ok &= (k == P_LVL || (trk[0].p[k] == e0[0][k] && trk[1].p[k] == e0[1][k] && trk[2].p[k] == e0[2][k] &&
                                    trk[3].p[k] == e0[3][k]));
\n");
        d = home_param(LV_PART_DRUMS, &vp);
\n");
        ok &= vp == &trk[PROJ_TRACK_DRUMS].p[P_LVL] && d == &TP[P_LVL] &&
              home_trk(LV_PART_DRUMS) == &trk[PROJ_TRACK_DRUMS];
\n");
        d = home_param(2, &vp);
\n");
        ok &= !d && !vp && !home_trk(2);
        bad += check("1.5 OM LVLS: KNOB 1 / 2 Rings / Drums LVL; retired knobs 3 / 4 inactive", ok);
        k = (uint32_t)trk[PROJ_TRACK_DRUMS].p[P_LVL];
        btn_down(B_LO); frame();
        turn(N_K2, -6);
        ok = trk[PROJ_TRACK_DRUMS].p[P_LVL] < (int16_t)k && mom.n == 1u;
        btn_up(B_LO); frame();
        bad += check("1.5 OM LVLS: MOMNTARY (LO held) on Drums LVL, back when LO is let go",
                     ok && trk[PROJ_TRACK_DRUMS].p[P_LVL] == (int16_t)k && !mom.n);
        menu_put(M_OM, V_TRACKS);
        lv[0] = trk[PROJ_TRACK_RNS].p[P_LVL];
        turn(N_K2, 4);
        bad += check("1.5 OM TRACKS (not LVLS): KNOB 2 the selected track's engine again, no level",
                     trk[PROJ_TRACK_RNS].p[P_LVL] == lv[0] && !home_levels());
        menu_put(M_OM, V_LVLS);
        menu_put(M_ANM, 1u);
        ok = home_levels() && menu_get(M_ANM) == 1u;
        menu_put(M_ANM, 0u);
        ok &= home_levels() && menu_get(M_ANM) == 0u;
        menu_put(M_OM, V_SCOP);
        menu_put(M_ANM, 2u);
        ok &= !home_tracks() && menu_get(M_ANM) == 2u;
        menu_put(M_ANM, 0u);
        bad += check("1.5 MNU ANM leaves OM as it is (it fell through into OM up to 1.4.1)", ok);
    }

    /* the rows: Rings (not selected) and Drums selected; only two live parts */
    ui_power_on();
    ui_home_view = V_TRACKS;
    song.sel = PROJ_TRACK_DRUMS;
    t = &trk[PROJ_TRACK_RNS];
    track_defaults_steps(t);
    t->p[P_SLN] = 16;
    for (i = 0; i < NSTP; i++) step_clear(&t->step[i]);
    t->step[0] = (step_t){{60}, 1, ST_NOT, 0, 100};
    t->step[4] = (step_t){{62}, 1, ST_NOT, 0, 100};
    t->step[5] = (step_t){{62}, 0, ST_T, 0, 100};     /* (carried on from step 4's note) */
    t->step[6] = (step_t){{62}, 0, ST_T, 0, 100};
    t->step[8] = (step_t){{64}, 1, ST_NOT, S_ACCNT, 100};
    t->step[10] = (step_t){{0}, 0, ST_T, 0, 100};     /* (a T after an empty step: nothing to carry) */
    go_home(); frame();
    {
        int32_t y = tr_y(0);
        ok = tr_px(tr_x(0), y + TR_SB - 3) == T_TM && tr_px(tr_x(0), y + TR_SB - 9) == T_SUR &&   /* a note */
             tr_px(tr_x(1), y + TR_SB - 1) == T_RAS && tr_px(tr_x(1), y + TR_SB - 4) == T_SUR &&   /* empty */
             tr_px(tr_x(5), y + TR_SB - 3) == T_TM && tr_px(tr_x(6), y + TR_SB - 3) == T_TM &&  /* tied */
             tr_px(3 + tr_bx(5) - 1, y + TR_SB - 3) == T_TM &&                                    /* .. joined */
             tr_px(3 + tr_bx(4) - 1, y + TR_SB - 3) == T_SUR &&                                     /* (not before its note) */
             tr_px(tr_x(8), y + TR_SB - 9) == T_ACCNT &&                                             /* accented */
             tr_px(tr_x(10), y + TR_SB - 1) == T_MD && tr_px(tr_x(10), y + TR_SB - 3) == T_SUR &&   /* a lone T */
             tr_px(3 + 22, y + 1) == T_SUR && tr_px(3 + 22, tr_y(1) + 1) == T_TM &&               /* Drums selected */
             home_tracks() && large_kind() == LK_O;
        bad += check("1.3 OM > TRACKS: a row's steps: notes, empty stubs, Ts carried on (joined), accents, a lone T", ok);
    }
    song.playing = 1;                                   /* the play head on step 3 (empty), then on the note 4 */
    t->seq_idx = 3;
    frame();
    ok = tr_px(3 + tr_bx(3), tr_y(0) + 20) == T_RAS && tr_px(tr_x(3), tr_y(0) + TR_SB - 1) == T_MD &&
         tr_px(3 + tr_bx(2), tr_y(0) + 20) == T_SUR;
    t->seq_idx = 4;
    frame();
    ok &= tr_px(tr_x(4), tr_y(0) + TR_SB - 3) == T_TXT && tr_px(3 + tr_bx(3), tr_y(0) + 20) == T_SUR &&
          tr_px(3 + tr_bx(4) - 1, tr_y(0) + 20) == T_RAS;
    bad += check("1.3 OM > TRACKS: the step playing on a raised cell, its bar bright; it moves with the play head", ok);

    t->p[P_SLN] = 40;                                  /* LN 40: 3 pages; step 20 a note, step 16 empty */
    t->step[20] = (step_t){{65}, 1, ST_NOT, 0, 100};
    t->seq_idx = 21;
    frame();
    ok = tr_px(tr_x(4), tr_y(0) + TR_SB - 3) == T_TM && tr_px(tr_x(0), tr_y(0) + TR_SB - 3) == T_SUR &&
         tr_px(3 + tr_bx(5), tr_y(0) + 20) == T_RAS &&                                    /* playing 21 = its 6th */
         tr_px(3 + TR_PX + 1, tr_y(0) + TR_SB - 5) == T_TM &&                            /* the 2nd of 3 pips */
         tr_px(3 + TR_PX + 1, tr_y(0) + TR_SB - 8) == T_RAS && tr_px(3 + TR_PX + 1, tr_y(0) + TR_SB - 2) == T_RAS;
    t->seq_idx = 36;                                   /* the last page: 8 steps, the rest blank */
    frame();
    ok &= tr_px(tr_x(7), tr_y(0) + TR_SB - 1) == T_RAS && tr_px(tr_x(8), tr_y(0) + TR_SB - 1) == T_SUR &&
          tr_px(3 + TR_PX + 1, tr_y(0) + TR_SB - 2) == T_TM;
    song.playing = 0;                                   /* stopped: T1 not selected, its first page */
    frame();
    ok &= tr_px(tr_x(0), tr_y(0) + TR_SB - 3) == T_TM && tr_px(tr_x(4), tr_y(0) + TR_SB - 3) == T_TM &&
          tr_px(3 + TR_PX + 1, tr_y(0) + TR_SB - 8) == T_TM;
    song.sel = PROJ_TRACK_RNS;                       /* .. selected: its cursor's page (NK on TM) */
    ui.cursor = 20; ui.bank = 1;
    frame();
    ok &= tr_px(tr_x(0), tr_y(0) + TR_SB - 3) == T_TM && tr_px(tr_x(4), tr_y(0) + TR_SB - 3) == T_NK &&
          tr_px(3 + TR_PX + 1, tr_y(0) + TR_SB - 5) == T_NK;
    bad += check("1.3 OM > TRACKS: LN > 16: the play head's page (stopped: the cursor's, selected), pips, past LN blank", ok);

    song.sel = PROJ_TRACK_DRUMS;
    t = &trk[PROJ_TRACK_DRUMS];                       /* Drums: one hit, two hits, an accented hit */
    ok = drum_track(t);
    for (i = 0; i < NSTP; i++) step_clear(&t->step[i]);
    t->p[P_SLN] = 16;
    t->step[0].time = t->step[2].time = t->step[4].time = ST_NOT;
    t->step[0].hit = 1; t->step[2].hit = 1 | 8; t->step[4].hit = 2; t->step[4].acc = 2;
    t->p[P_MUT] = 0;
    frame();
    {
        int32_t y = tr_y(1);
        ok &= tr_px(tr_x(0), y + TR_SB - 2) == T_TM && tr_px(tr_x(0), y + TR_SB - 7) == T_SUR &&
              tr_px(tr_x(2), y + TR_SB - 2) == T_TM && tr_px(tr_x(2), y + TR_SB - 7) == T_TM &&
              tr_px(tr_x(4), y + TR_SB - 2) == T_ACCNT && tr_px(tr_x(1), y + TR_SB - 1) == T_RAS;
    }
    bad += check("1.3 OM > TRACKS: DRUM hits as pads (two for two hits or more), an accented hit the accent", ok);

    t = &trk[PROJ_TRACK_RNS];                       /* Rings muted: the MUT badge, its steps DM, no meter */
    for (i = 0; i < NSTP; i++) step_clear(&t->step[i]);
    t->p[P_SLN] = 16;
    t->step[0] = (step_t){{60}, 1, ST_NOT, 0, 100};
    t->p[P_MUT] = 1;
    trk[PROJ_TRACK_DRUMS].peak = 20000;
    frame();
    ok = tr_px(tr_x(0), tr_y(0) + TR_SB - 3) == T_DM && tr_px(3 + 222 - kc_w(KC_MUT) + 2, tr_y(0) + TR_NY(0) + 4) == T_KY &&
         tr_px(3 + 222 - kc_w(KC_MUT) + 2, tr_y(1) + TR_NY(0) + 4) != T_KY &&
         tr_px(3 + TR_MX + 1, tr_y(1) + TR_MY + TR_M - 2) == T_MD && tr_px(3 + TR_MX + 1, tr_y(0) + TR_MY + TR_M - 2) == T_RAS;
    t->p[P_MUT] = 0;
    frame();
    ok &= tr_px(tr_x(0), tr_y(0) + TR_SB - 3) == T_TM && tr_px(3 + 222 - kc_w(KC_MUT) + 2, tr_y(0) + TR_NY(0) + 4) != T_KY;
    bad += check("1.3 OM > TRACKS: MUT: its badge, the steps DM; unmuted again: as before; the output meter", ok);

    /* OM's knobs: the selected track's; ALORTM moves the selection; OM tapped: MXR, CLOCK, OM */
    song.sel = PROJ_TRACK_RNS; ui.force = 1; frame();
    id = NNS[trk[PROJ_TRACK_RNS].eng_req % NNNS]->knob[0];
    v0 = trk[PROJ_TRACK_RNS].p[id];
    {
        int16_t o3 = trk[PROJ_TRACK_DRUMS].p[id];
        turn(N_K1, 3);
        if (trk[PROJ_TRACK_RNS].p[id] == v0) turn(N_K1, -6);
        ok = trk[PROJ_TRACK_RNS].p[id] != v0 && trk[PROJ_TRACK_DRUMS].p[id] == o3 && ui.home && home_tracks();
    }
    turn(N_ALO, 1);
    frame();
    ok &= song.sel == PROJ_TRACK_DRUMS && tr_px(3 + 22, tr_y(1) + 1) == T_TM && tr_px(3 + 22, tr_y(0) + 1) == T_SUR;
    id = NNS[trk[PROJ_TRACK_DRUMS].eng_req % NNNS]->knob[1];
    v0 = trk[PROJ_TRACK_DRUMS].p[id];
    turn(N_K2, -2);
    if (trk[PROJ_TRACK_DRUMS].p[id] == v0) turn(N_K2, 4);
    ok &= trk[PROJ_TRACK_DRUMS].p[id] != v0;
    bad += check("1.3 OM > TRACKS: K1..K4 edit the selected part, ALORTM moves between Rings and Drums", ok);
    press(B_OM); ok = !ui.home && cur_page()->graph == R_TRK;
    press(B_OM); ok &= !ui.home && str_eq(cur_page()->title, "CLOCK");
    press(B_OM); ok &= ui.home;
    frame();
    ok &= tr_px(3 + 22, tr_y(1) + 1) == T_TM;
    bad += check("1.3 OM > TRACKS: OM tapped still goes OM > MXR > CLOCK > OM (the rows back)", ok);

    ui_prefs |= PR_LAR;                             /* MNU > LAR: the cards as on a list page, the rows */
    ui.force = 1; frame();
    ok = large_kind() == LK_LABL && card_h() == CARD_ && graph_y() == Y_RAP && tr_px(3 + 22, tr_y(1) + 1) == T_TM &&
         tr_px(tr_x(4), tr_y(1) + TR_SB - 2) == T_NK;
    ui_home_view = V_SCOP; ui.force = 1; frame();
    ok &= large_kind() == LK_TALL;
    ui_prefs = 0;
    bad += check("1.3 OM > TRACKS with LAR: cards with M labels, the rows kept (SCOP: the tall cards as before)", ok);
    ui_power_on();
    return bad;
}

/* #181: a sound load (PRSTS) or another track (ALORTM) draws the page again (ui.force) with no blank frame on the
 * way: MXR cleared its panel to the background before its four columns landed (OM > TRACKS its rows), a flash on
 * every detent. very pixel goes from what it showed straight to what it shows next (host_fl_*), on MXR, OM (the
 * scope), OM > TRACKS and NV, LAT and LN, MNU > LAR off and on; a full redraw still covers the screen */
static int test_no_flash(void)
{
    static const char *const VW[4] = {"MXR", "OM", "OM TRACKS", "NV"};
    static const uint8_t KN[2] = {N_PRST, N_ALO};
    int bad = 0, ok = 1;
    uint32_t v, st, lg, k, n, miss;
    for (v = 0; v < 4u; v++)
        for (st = 0; st < 2u; st++)
            for (lg = 0; lg < 2u; lg++)
                for (k = 0; k < 2u; k++) {
                    ui_power_on();
                    ui_style = st ? ST_LN : ST_LAT;
                    ui_prefs = lg ? PR_LAR : 0u;
                    ui_home_view = v == 2u;
                    if (v == 1u || v == 2u) {
                        ui.home = 1;
                        ui.force = 1;
                    } else {
                        go_title(VW[v]);
                    }
                    frames(100);
                    miss = song.sel * 65536u + TSL->eng_req * 256u + TSL->preset;
                    host_fl_begin();
                    turn(KN[k], 1);                     /* (a sound loaded / the next track: the page drawn again) */
                    n = host_fl_end(0, 240);
                    ok &= miss != song.sel * 65536u + TSL->eng_req * 256u + TSL->preset;
                    if (n)
                        printf("    #181 %s %s%s, %s: %u pixels flashed\n", VW[v], st ? "LN" : "LAT",
                               lg ? " LAR" : "", k ? "ALORTM" : "PRSTS", n);
                    ok &= n == 0u && ui.force == 0;
                    for (n = 0; n < 240u * 240u; n++)    /* and the redraw still covers the whole screen */
                        host_screen[n] = 0x5A5A;
                    ui.force = 1;
                    frame();
                    for (n = miss = 0; n < 240u * 240u; n++)
                        miss += host_screen[n] == 0x5A5A;
                    if (miss)
                        printf("    #181 %s %s%s: %u pixels not drawn\n", VW[v], st ? "LN" : "LAT", lg ? " LAR" : "", miss);
                    ok &= miss == 0u;
                }
    ui_style = ST_LAT;
    ui_prefs = 0;
    ui_home_view = 0;
    bad += check("#181 PRSTS / ALORTM on MXR, OM, OM > TRACKS, NV (LAT, LN, LAR): redrawn, no blank frame", ok);
    return bad;
}

/* 1.4.1 NN QUCK ACTONS (ui_layer.c QA): the DT layer's black keys are the selected track's engine's. DRUM:
 * black keys 1..8 MUT its lanes (eng_drum.c drum_mute). qa_beat: T4's own output (track_render) of a beat whose hits
 * strike the lanes of `lanes` (trk_note_on: the keys', MD's and the sequencer's way in), 16 steps of 8 blocks; its
 * hash and the energy under ~150 z (a one-pole low-pass: the kick's) */
static uint64_t qa_beat(uint32_t lanes, double *low)
{
    static const uint8_t NOT[NLAN] = {36, 38, 39, 42, 46, 45, 37, 56};
    track_t *t = &trk[3];
    int32_t o[CTL];
    uint32_t s, b, i, l, p;
    uint64_t h = 1469598103934665603ull;
    double lp = 0;
    for (p = 0; p < NPART; p++)
        memset(trk[p].v, 0, sizeof trk[p].v);
    memset(eng_mem, 0, sizeof eng_mem);
    *low = 0;
    for (s = 0; s < 16u; s++) {
        uint32_t hit = (s % 4u == 0u ? 1u : 0u) | (s % 8u == 4u ? 2u : 0u) | (s == 14u ? 4u : 0u) |
                       (s % 2u == 0u ? 8u : 0u) | (s == 6u ? 16u : 0u) | (s == 11u ? 32u : 0u) | (s == 3u ? 64u : 0u) |
                       (s == 9u ? 128u : 0u);
        for (l = 0; l < NLAN; l++)
            if (((hit & lanes) >> l) & 1u)
                trk_note_on(t, NOT[l], s == 0u ? 120u : 100u);
        for (b = 0; b < 8u; b++) {
            track_render(t, o, CTL);
            for (i = 0; i < CTL; i++) {
                h = (h ^ (uint32_t)o[i]) * 1099511628211ull;
                lp += ((double)o[i] - lp) * 0.02;       /* (~150 z at 48 kz) */
                *low += lp * lp;
            }
        }
        for (l = 0; l < NLAN; l++)
            if (((hit & lanes) >> l) & 1u)
                trk_note_off(t, NOT[l]);
    }
    return h;
}
static int test_edit_quick_actions(void)
{
    int bad = 0, ok;
    uint32_t i, a, b2, n;
    uint64_t h_all, h_nokick, h_mute, h_again;
    double e_all, e_nokick, e_mute, e_again;
    int32_t o[2u * CTL];

    /* the map per engine: DRUM 8 actions (the lanes), every other engine none */
    ui_power_on();
    ok = 1;
    for (i = 0; i < NNNS; i++) {
        trk[0].eng_req = (uint8_t)i;
        n = eqa_count(&trk[0]);
        ok &= i == N_DRUM ? n == NLAN : n == 0u;
        ok &= !eqa_of(&trk[0], i == N_DRUM ? NLAN : 0u);
    }
    ui_power_on();
    bad += check("1.4.1 DT quick actions: DRUM 8 (black keys 1..8), every other engine none", ok);

    /* DRUM (T4): DT held, a black key toggles its lane's mute (ST, latched); LDs lit = sounding, dark = muted */
    ui_power_on();
    track_select(3); go_home(); frame();
    ok = drum_track(TSL) && !drum_mute[3];
    btn_down(B_DT); frames(500);
    a = leds_at(0); b2 = leds_at(250);
    for (i = 0; i < 11u; i++)                         /* 1..8 lit, steady; 9..11 dark */
        ok &= (((a & b2) >> black(i)) & 1u) == (i < NLAN) && !(((a ^ b2) >> black(i)) & 1u);
    key_down(black(0)); frame(); key_up(black(0)); frame();
    key_down(black(5)); frame(); key_up(black(5)); frame();
    ok &= drum_mute[3] == (1u | 32u) && msg_is("TOM MUTD") && !gates() && ui.layer == LAYR_DT;
    a = leds_at(0); b2 = leds_at(250);
    ok &= !(((a | b2) >> black(0)) & 1u) && !(((a | b2) >> black(5)) & 1u) && ((a & b2) >> black(1)) & 1u;
    key_down(black(5)); frame(); key_up(black(5)); frame();
    ok &= drum_mute[3] == 1u && msg_is("TOM ON");
    btn_up(B_DT); frame();
    ok &= drum_mute[3] == 1u && ui.home && !ui.layer;
    bad += check("  DRUM: DT + black key 1 / 6: KCK / TOM muted (latched; LDs dark), again: on (lit); 9..11 dark", ok);
    ok = undo.trk != 4u && motion_count(TSL) == 0u && !lys.loaded;
    bad += check("  the mutes take no undo copy, record nothing (no sound load)", ok);

    /* the white keys as before (an engine pick from DRUM: the sound load clears the mutes) */
    btn_down(B_DT); frames(500);
    key_down(white(0)); frame(); key_up(white(0)); frame();
    ok = TSL->eng_req == eng_vis(0) && !drum_mute[3] && eqa_count(TSL) == 0u;
    a = leds_at(0); b2 = leds_at(250);
    for (i = 0; i < 11u; i++)                         /* (ANALO: no actions, the black keys dark and inert) */
        ok &= !(((a | b2) >> black(i)) & 1u);
    {
        track_t before = *TSL;
        uint8_t m[NPART];
        memcpy(m, drum_mute, sizeof m);
        ui.msg_t = 0;
        for (i = 0; i < 11u; i++) {
            key_down(black(i)); frame(); key_up(black(i)); frame();
        }
        ok &= !memcmp(m, drum_mute, sizeof m) && !ui.msg_t && !gates() && before.eng_req == TSL->eng_req &&
              !memcmp(before.p, TSL->p, sizeof before.p) && ui.layer == LAYR_DT;
    }
    oct_back();                                       /* OCT-: DRUM back, the mutes as the layer opened (KCK) */
    btn_up(B_DT); frame();
    ok &= TSL->eng_req == N_DRUM && drum_mute[3] == 1u;
    bad += check("  a white key loads its engine (the mutes go with the sound); ANALO's black keys dark, inert; OCT- back", ok);

    /* OCT-: the mutes as the layer opened */
    btn_down(B_DT); frames(500);
    key_down(black(0)); frame(); key_up(black(0)); frame();   /* KCK on */
    key_down(black(2)); frame(); key_up(black(2)); frame();   /* CLAP muted */
    key_down(black(7)); frame(); key_up(black(7)); frame();   /* BLL muted */
    ok = drum_mute[3] == (4u | 128u);
    oct_back();
    ok &= drum_mute[3] == 1u && msg_is("MUTS PUT BACK") && ui.layer == LAYR_DT;
    btn_up(B_DT); frame();
    bad += check("  OCT- in the layer: the lanes' mutes as it opened (KCK muted, CLAP BLL not)", ok && drum_mute[3] == 1u);

    /* locked (a double tap), and while playing */
    go_title("NV"); frame();
    press(B_DT); frames(64); press(B_DT); frames(500);
    ok = ui.lock == LAYR_DT;
    key_down(black(1)); frame(); key_up(black(1)); frame();
    ok &= drum_mute[3] == 3u && str_eq(cur_page()->title, "NV") && !gates();
    oct_back();
    ok &= drum_mute[3] == 1u && ui.lock == LAYR_DT;
    press(B_DT); frames(16);
    ok &= !ui.lock && !ui.layer && drum_mute[3] == 1u;
    bad += check("  DT locked: a black key toggles its lane, OCT- puts it back; closed: kept", ok);
    song.playing = 1;
    btn_down(B_DT); frames(500);
    key_down(black(3)); frame(); key_up(black(3)); frame();
    ok = drum_mute[3] == (1u | 8u) && song.playing && msg_is("ATCL MUTD");
    btn_up(B_DT); frame();
    song.playing = 0;
    bad += check("  while playing: ATCL muted at once", ok && drum_mute[3] == 9u);

    /* the kit's own names: KT 66 plays a conga on TOM */
    TSL->p[P_0] = 6;                                /* (DK_66) */
    ok = str_eq(eqa_of(TSL, 5)->name(TSL, 5), "C") && str_eq(eqa_of(TSL, 0)->name(TSL, 0), "BD");
    btn_down(B_DT); frames(500);
    key_down(black(5)); frame(); key_up(black(5)); frame();
    ok &= msg_is("CONA MUTD") && drum_mute[3] == (9u | 32u);
    btn_up(B_DT); frame();
    TSL->p[P_0] = 0;
    bad += check("  a model kit: the cells and messages its lanes' names (C, CONA MUTD)", ok);

    /* the grid shows them (its signature changes: redrawn) */
    go_page(R_ROLL); frame();
    {
        uint32_t s0 = graph_signature();
        drum_mute[3] ^= 2u;
        ok = graph_signature() != s0;
        drum_mute[3] ^= 2u;
        ok &= graph_signature() == s0;
    }
    bad += check("  the DRUM grid redraws when a lane is muted / unmuted", ok);

    /* not saved: a sound load into the track and a project load clear them */
    go_home(); frame();
    turn(N_PRST, 1); frame();
    ok = !drum_mute[3];
    {
        int r = project_save(0);
        drum_mute[3] = 5u;
        project_load(0);
        ok &= r == 0 && !drum_mute[3];
    }
    bad += check("  not saved: a sound load into the track and a project load clear them", ok);

    /* the sound: KCK muted = the beat without its kicks, bit for bit; unmuted: bit for bit as never muted */
    ui_power_on();
    track_select(3); go_home(); frame();
    song.master_q12 = 4096;
    for (i = 0; i < 256u && (trk[3].xf_on || trk[3].eng_req != trk[3].engine); i++)
        mix_block(o, CTL);
    h_all = qa_beat(0xu, &e_all);
    h_nokick = qa_beat(0xu, &e_nokick);
    drum_mute[3] = 1u;
    h_mute = qa_beat(0xu, &e_mute);
    drum_mute[3] = 0u;
    h_again = qa_beat(0xu, &e_again);
    ok = h_mute == h_nokick && h_all != h_mute && h_again == h_all && e_mute == e_nokick && e_all > e_mute;
    {   /* the kick struck alone: its energy, none muted */
        double ek, ekm;
        (void)qa_beat(1u, &ek);
        drum_mute[3] = 1u;
        (void)qa_beat(1u, &ekm);
        drum_mute[3] = 0u;
        ok &= ek > 0.0 && ekm == 0.0;
        printf("    low band energy: the beat %.4g, KCK muted %.4g (%.1f dB); the kicks alone %.4g, muted %.4g\n", e_all,
               e_mute, 10.0 * log10(e_mute / e_all), ek, ekm);
    }
    bad += check("  KCK muted: the beat as with no kick struck, the kicks alone silent; unmuted: as before (bit for bit)", ok);
    drum_mute[3] = 0xu;
    (void)qa_beat(0xu, &e_mute);
    drum_mute[3] = 0u;
    bad += check("  every lane muted: silent", e_mute == 0.0);
    {   /* muted mid-ring and unmuted: the lane rang on unheard (its voice, its state), as never muted after */
        static const uint8_t NOT2[2] = {36, 46};
        uint64_t hm = 0, hu = 0;
        uint32_t r, j, k;
        for (r = 0; r < 2u; r++) {
            uint64_t h = 1469598103934665603ull;
            for (k = 0; k < NPART; k++)
                memset(trk[k].v, 0, sizeof trk[k].v);
            memset(eng_mem, 0, sizeof eng_mem);
            for (j = 0; j < 2u; j++)
                trk_note_on(&trk[3], NOT2[j], 100);
            for (j = 0; j < 64u; j++) {
                drum_mute[3] = (uint8_t)(r && j >= 8u && j < 24u ? 16u : 0u);   /* (ATOP muted 8 .. 23) */
                track_render(&trk[3], o, CTL);
                if (j >= 24u)
                    for (k = 0; k < CTL; k++)
                        h = (h ^ (uint32_t)o[k]) * 1099511628211ull;
            }
            *(r ? &hm : &hu) = h;
        }
        drum_mute[3] = 0;
        bad += check("  ATOP muted mid-ring, unmuted: it sounds on bit for bit as if never muted (a channel mute)", hm == hu);
    }
    ui_power_on();
    return bad;
}

/* 1.8 (the UX audit): steps edited by hand are undone themselves (not the load before them), PLAY stops from the menu
 * and a dialog, DLT SCTON names the section, an external clock lost says so */
static int test_ux18(void)
{
    int bad = 0, ok;
    char qa[24], qb[24];
    track_t *t;
    ui_power_on();
    song.sel = 0; t = TSL;
    go_home(); frame();
    turn(N_PRST, 1);                              /* a sound load: the undo's copy */
    {
        uint8_t eng = t->eng_req, pr = t->preset;
        go_title("STP");
        ui.cursor = 2;
        t->step[2].time = ST_NOT; t->step[2].n = 1; t->step[2].note[0] = 60;
        turn(N_K2, 2); turn(N_K2, 1);              /* NOT, one gesture */
        ok = t->step[2].note[0] == 63;
        hold(B_SAV);
        ok &= t->step[2].note[0] == 60 && t->eng_req == eng && t->preset == pr && msg_is("UNDO/RDO T1 STPS");
        hold(B_SAV);
        ok &= t->step[2].note[0] == 63;
        bad += check("1.8 STP: KNOB 2 on a step, SAV held: the note back (not the sound loaded before), again redoes", ok);
    }
    ui_power_on();
    song.sel = 0; t = TSL;
    go_title("STP");
    song.rec = 1u; ui.cursor = 0;                    /* armed, stopped: step entry */
    tap_key(white(3));
    ok = step_on(&t->step[0]) && ui.cursor == 1u;
    hold(B_SAV);
    ok &= !step_on(&t->step[0]) && msg_is("UNDO/RDO T1 STPS");
    song.rec = 0;
    bad += check("1.8 STP: a step entered by the keys, SAV held takes it out", ok);
    ui_power_on();
    song.sel = 3; t = TSL;                          /* T4: DRUM */
    go_title("STP");
    ok = drum_track(t);
    {
        uint32_t i, was = 0;
        for (i = 0; i < 4u; i++)
            was |= step_lanes(&t->step[i]) & (1u << ui.lane);
        tap_key(white(1)); tap_key(white(2));        /* two hits on one lane in a row: one undo */
        ok &= !was && ((step_lanes(&t->step[1]) | step_lanes(&t->step[2])) >> ui.lane & 1u);
        hold(B_SAV);
        ok &= !((step_lanes(&t->step[1]) >> ui.lane) & 1u) && !((step_lanes(&t->step[2]) >> ui.lane) & 1u);
    }
    bad += check("1.8 DRUM grid: hits put in a row, SAV held takes them out together", ok);

    ui_power_on();
    ui.menu = 1; song.playing = 1; transport_req = 0;
    press(B_PLAY);
    ok = transport_req == 2u && ui.menu;
    song.playing = 0; transport_req = 0;
    press(B_PLAY);
    ok &= transport_req == 0u && ui.menu;
    ui.menu = 0; ui.confirm = C_CLAR_SON; song.playing = 1;
    press(B_PLAY);
    ok &= transport_req == 2u && ui.confirm == C_CLAR_SON;
    ui.confirm = 0; song.playing = 0; transport_req = 0;
    bad += check("1.8 PLAY stops from the menu and a dialog (they stay), starts nothing there", ok);

    ui_power_on();
    chain_config.count = 2;
    chain_config.row[1].slot[0] = 0; chain_config.row[1].slot[1] = 0;
    chain_config.row[1].slot[2] = 1; chain_config.row[1].slot[3] = CAN_SLNT;
    chain_config.row[1].repeat = 4;
    ui.confirm = C_DL_ROW; ui.confirm_trk = 1;
    confirm_text(qa, qb);
    ok = str_eq(qa, "DLT SCTON 2?") && str_eq(qb, "A A B - X4");
    ui.confirm = C_NT_SOUND; ui.confirm_trk = 2;
    confirm_text(qa, qb);
    ok &= str_eq(qa, "NTALZ T3 SOUND?");
    ui.confirm = 0; chain_defaults(&chain_config);
    bad += check("1.8 dialogs: DLT SCTON 2? with its slots and repeats; NTALZ T3 SOUND?", ok);

    ui_power_on();
    clock_lost = 2; frame();
    ok = msg_is("NO CLOCK (TRS)") && !clock_lost;
    bad += check("1.8 an external clock lost: NO CLOCK (TRS)", ok);
    return bad;
}

int main(void)
{
    setvbuf(stdout, NULL, _ONB, 0);
    int bad = 0;
    bad += test_large_face();
    bad += test_sound_loads();
    bad += test_patterns();
    bad += test_rec();
    bad += test_step_rec();
    bad += test_step_rec();
    bad += test_step_preview_chord_entry();
    bad += test_presets_knob();
    bad += test_midi();
    bad += test_save();
    bad += test_actions();
    bad += test_tracks();
    bad += test_grid();
    bad += test_screen();
    bad += test_favorites();
    bad += test_categories();
    bad += test_display_preferences();
    bad += test_menu_tabs();
    bad += test_menu_project_rows();
    bad += test_information();
    bad += test_chain();
    bad += test_song_timeline();
    bad += test_song_lanes();
    bad += test_song_lanes_drawn();
    bad += test_song_pictures();
    bad += test_head_slot();
    bad += test_product_ux();
    bad += test_page_cycles();
    bad += test_mono_screens();
    bad += test_roll();
    bad += test_soak_cards();
    bad += test_panel();
    bad += test_layer();
    bad += test_layer_knob_leak();
    bad += test_layer_knob_race();
    bad += test_fx_latch();
    bad += test_fx_map();
    bad += test_layer_lock();
    bad += test_rec_layer();
    bad += test_seq_tools();
    bad += test_edit_quick_actions();
    bad += test_menu_prefs();
    bad += test_style();
    bad += test_head_centres();
    bad += test_head_metronome();
    bad += test_head_group();
    bad += test_div_order();
    bad += test_knob_accel();
    bad += test_usb_level();
    bad += test_click_menu();
    bad += test_usb_serial();
    bad += test_bpm_lock();
    bad += test_large();
    bad += test_browse_no_pattern();
    bad += test_name();
    bad += test_edit_cycle();
#if LUCCA_SLC
    bad += test_slices();
#endif
    bad += test_sample_alert();
    bad += test_quick_layers();
    bad += test_chord_page();
    bad += test_bughunt_ui();
    bad += test_bughunt_ui2();
    bad += test_piano_roll();
    bad += test_play_leds();
    bad += test_cursor_step_leds();
    bad += test_midi_leds();
    bad += test_seq_quant();
    bad += test_idle_glow();
    bad += test_breath();
    bad += test_step_leds();
    bad += test_scale_leds();
    bad += test_screen_off();
    bad += test_screen_wake();
    bad += test_idle_leds();
    bad += test_momentary();
    bad += test_fm6_charts();
    bad += test_fm6_ops();
    bad += test_fm6_foot_name();
    bad += test_home_tracks();
    bad += test_fx_map_columns();
    bad += test_help();
    bad += test_no_flash();
    bad += test_ux18();
#if LUCCA_M4
    bad += test_fm_charts();                        /* (DTAL's charts: built with LUCCA_M4=1 only) */
#else
    bad += test_fm4_retired();
#endif

    if (getenv("U_SCRN_DR")) chain_screens(getenv("U_SCRN_DR"));
    printf(bad ? "ui: %d ALD\n" : "ui: all passed\n", bad);
    return bad ? 1 : 0;
}
#endif
