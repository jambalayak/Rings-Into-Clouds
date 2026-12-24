/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Engine table (order = PRESETS browsing order and the engine numbers of the editor protocol), the
 * factory patterns (SAVE > PHRASES) and the parts' sounds at power-on. */
#include "../engines/src/dsp.c"   /* Felucca-Engines (MIT): the shared DSP blocks */

/* The parts' engine memory (1.5): a part plays one engine at a time, so the engines with large per-part state
 * (engine_t.mem: PHYS's slots, GRAIN's grains and index, DRUM's lanes, FM6's notes, SLICE's reverse windows)
 * keep it in one region per part instead of an array each. The region holds the state of the engine that
 * last claimed it (eng_mem_owner); a switch to another such engine zeroes its engine_t.mem bytes, which is
 * the state each had at power-on, so a switch sounds as it did with the arrays (tests/union_test.c). State
 * that runs on across notes and switches stays outside (WHEEL's wheels, GRAIN's random numbers).
 * Sized by the largest, ADPCM when it is built (else PHYS, 3 x SYMP's slot); one region per live part in Rings Into Clouds,
 * four in the legacy build. Zero-initialised pool section: main.c fm1_cstart clears it. */
#if FELUCCA_ADPCM
#define ENG_MEM_PART 13344u    /* ADPCM: its 192 ms echo line, 8 voices and the DSP (13288 B; the host's pointers 13320) */
#else
#define ENG_MEM_PART 12888u
#endif
#if FELUCCA_RIC_RUNTIME
#define ENG_MEM_SLOTS NPART_LIVE
#else
#define ENG_MEM_SLOTS NPART
#endif
_Static_assert(ENG_MEM_SLOTS == (FELUCCA_RIC_RUNTIME ? NPART_LIVE : NPART), "engine-memory slots follow runtime profile");
static union {
    uint64_t align;
    uint8_t b[ENG_MEM_PART];
} eng_mem[ENG_MEM_SLOTS] __attribute__((section(".pool")));
static uint8_t eng_mem_owner[ENG_MEM_SLOTS];       /* engine index + 1 whose state is in the region, 0 = none (zeros) */
#define ENG_MEM(p) ((void *)eng_mem[p].b)  /* memory slot p (p < ENG_MEM_SLOTS) */
#define ENG_MEM_FITS(name, size) _Static_assert((size) <= ENG_MEM_PART, name " state over ENG_MEM_PART")
/* Resolve a track's engine-memory slot without changing the four-region allocation. */
static inline uint32_t eng_mem_index(const track_t *t)
{
    uint32_t project_track = (uint32_t)(t - trk);
    return project_track < NPART ? project_engine_mem_slot(project_track) : NPART;
}

#include "../engines/src/eng_analog.c"   /* Felucca-Engines (MIT): ANALOG LOFI TRIO WHEEL NOISE */
#include "../engines/src/eng_phase.c"   /* Felucca-Engines (MIT): PHASE */
#include "../engines/src/eng_lofi.c"
#include "eng_sample.c"
#include "eng_formant.c"
#include "../engines/src/eng_trio.c"
#include "../engines/src/eng_wheel.c"
#if FELUCCA_RIC_RUNTIME
static void grain_silent_note_on(track_t *t, voice_t *v) { (void)t; (void)v; }
static void grain_silent_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m) { (void)t; (void)v; (void)out; (void)n; (void)m; }
static const engine_t ENG_GRAIN = { .name = "RESERVED", .note_on = grain_silent_note_on, .render = grain_silent_render, .poly = 0, .mem = 0 };
#else
#include "eng_grain.c"
#endif
#include "eng_phys.c"           /* PHYS: DaisySP physical models (phys_dsp.c, MIT) */
#include "eng_drum.c"           /* DRUM: the 8-lane kit (drum_voice.c) */
#include "../engines/src/eng_noise.c"
#include "eng_fm6.c"            /* FM6: 6-operator FM, msfa ported (fm6_core.c, Apache-2.0) */
#include "fm4_convert.c"        /* DIGITAL's tables, and its sounds -> FM6 */
#if FELUCCA_FM4
#include "eng_digital.c"        /* DIGITAL: four-operator FM (retired; FELUCCA_FM4=1 builds it) */
#endif
#if FELUCCA_SLICE
#include "eng_slice.c"
#endif
#if FELUCCA_ADPCM
#include "eng_adpcm.c"           /* ADPCM: BRR waves and an FIR echo, its DSP ported from snes_spc (adpcm_dsp.c, LGPL-2.1+) */
#endif

/* Fixed descriptors keep optional engine IDs valid in every build profile. */
static void reserved_note_on(track_t *t, voice_t *v) { (void)t; (void)v; }
static void reserved_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{ (void)t; (void)v; (void)out; (void)n; (void)m; }
static const engine_t ENG_RESERVED = {
    .name = "RESERVED", .page_title = {"", ""},
    .note_on = reserved_note_on, .render = reserved_render,
    .poly = 0, .mem = 0
};
#if FELUCCA_RIC_RUNTIME
static const char *const RINGS_MODEL_NAMES[] = {
    "MODAL", "SYMP STR", "INHARM", "FM VOICE", "QUANT SYM"
};
static const char *const RINGS_STRUM_NAMES[] = {"OFF", "ON"};
static const engine_t ENG_RINGS = {
    .name = "RINGS",
    .page_title = {"RINGS", "RINGS"},
    .edit = {
        {"MODEL",  F_ENUM, 0, 4, 0, RINGS_MODEL_NAMES, 0},
        {"PITCH",  F_SEMI, -24, 24, 0, 0, "st"},
        {"STRUCT", F_PCT, 0, 127, 64, 0, 0},
        {"BRIGHT", F_PCT, 0, 127, 64, 0, 0},
        {"DAMP",   F_PCT, 0, 127, 64, 0, 0},
        {"POS",    F_PCT, 0, 127, 64, 0, 0},
        {"STRUM",  F_ENUM, 0, 1, 1, RINGS_STRUM_NAMES, 0},
        {"FM",     F_PCT, 0, 127, 0, 0, 0}
    },
    .knob = {P_E2, P_E3, P_E4, P_E1},
    .note_on = reserved_note_on,
    .render = reserved_render,
    .poly = 0, .mem = 0
};
#endif

/* the editor protocol, user presets and projects store these indices: append, never reorder */
#if FELUCCA_RIC_RUNTIME
static const engine_t *const ENGINES[NENGINES] = {
    &ENG_RESERVED, &ENG_RESERVED, &ENG_RESERVED, &ENG_RESERVED,
    &ENG_RESERVED, &ENG_RESERVED, &ENG_RESERVED, &ENG_RESERVED,
    &ENG_RESERVED, &ENG_RESERVED, &ENG_DRUM, &ENG_RESERVED,
    &ENG_RESERVED, &ENG_RESERVED, &ENG_RESERVED, &ENG_RINGS
};
#else
static const engine_t *const ENGINES[NENGINES] = {
    &ENG_ANALOG,                 /* 0 */
#if FELUCCA_FM4
    &ENG_DIGITAL,                /* 1 (ENGI_DIGITAL) */
#else
    &ENG_FM4_GONE,               /* 1: reserved; legacy imports may convert it to FM6 */
#endif
    &ENG_PHASE,                  /* 2 */
    &ENG_LOFI,                   /* 3 */
    &ENG_SAMPLE,                 /* 4 */
    &ENG_FORMANT,                /* 5 VOICE (eng_formant.c: "voice" is a sounding note in voice.c) */
    &ENG_TRIO,                   /* 6 */
    &ENG_WHEEL,                  /* 7 */
    &ENG_GRAIN,                  /* 8 */
    &ENG_PHYS,                   /* 9 (ENGI_PHYS) */
    &ENG_DRUM,                   /* 10 (ENGI_DRUM) */
    &ENG_NOISE,                  /* 11 */
    &ENG_FM6,                    /* 12 (ENGI_FM6) */
#if FELUCCA_SLICE
    &ENG_SLICE,                  /* 13 */
#else
    &ENG_RESERVED,               /* 13: stable SLICE ID, implementation not built */
#endif
#if FELUCCA_ADPCM
    &ENG_ADPCM,                  /* 14 */
#else
    &ENG_RESERVED,               /* 14: stable ADPCM ID, implementation not built */
#endif
#if FELUCCA_RIC_RUNTIME
    &ENG_RINGS,                  /* 15: live Rings product engine */
#else
    &ENG_RESERVED,               /* 15: Rings is unavailable outside the live product runtime */
#endif
};
#endif

/* a track's engine number as an index (the audio paths: a compare, cheaper than % NENGINES; a bad number: 0) */
static inline uint32_t eng_idx(uint32_t e) { return e < NENGINES ? e : 0u; }

/* part t's engine memory goes to its engine (t->engine; voice.c engine_block, once a block: on a switch, after
 * the old engine's fade, before any note on the new one): zeroed (its engine_t.mem bytes) when another
 * engine's state is in it. An engine without memory leaves it as it is: a switch back finds its state. */
static void eng_mem_claim(const track_t *t)
{
    uint32_t p = eng_mem_index(t), e, k, n;
    uint32_t *w;
    if (p >= ENG_MEM_SLOTS)
        return;
    if (!project_track_engine_is_live((uint32_t)(t - trk), t->engine))
        return;
    e = eng_idx(t->engine);
    n = ENGINES[e]->mem;
    if (!n || eng_mem_owner[p] == e + 1u)
        return;
    w = (uint32_t *)ENG_MEM(p);
    for (k = 0; k < (n + 3u) / 4u; k++)
        w[k] = 0;
    eng_mem_owner[p] = (uint8_t)(e + 1u);
}

/* the sample source a track's sound plays that has no data (SAMPLE's SET, GRAIN's SRC, SLICE's SRC: an empty or
 * invalid user slot, a set or PIANO this build lacks): its name (it plays a sine: eng_sample.c smp_sine), 0 = none;
 * *code a small number for it (1.., per engine and source) so the UI says it once (ui_input.c sample_notice) */
static uint8_t snd_said[NTRK];   /* per track: the code last said, 0 = none (a project load clears them: said again) */
#if FELUCCA_RIC_RUNTIME
static const char *snd_missing(const track_t *t, uint32_t *code) { (void)t; (void)code; return 0; }
#else
static const char *snd_missing(const track_t *t, uint32_t *code)
{
    const engine_t *e = ENGINES[eng_idx(t->eng_req)];
    uint32_t si = (uint32_t)t->p[P_E0] % SMP_NALL;
#if FELUCCA_SLICE
    if (e == &ENG_SLICE) {
        si = slc_src_of(t->p);
        *code = 64u + si;
        return slc_get(si) ? 0 : N_SLC_SRC[si];
    }
#endif
    if (e != &ENG_SAMPLE && e != &ENG_GRAIN)
        return 0;
    *code = (e == &ENG_GRAIN ? 32u : 1u) + si % 32u;
    return smp_set_missing(si) ? SMP_ALL_NAMES[si] : 0;
}
#endif

/* The RIC runtime exposes exactly one engine per live track. Track 1 is
 * Rings; Track 2 is Drums. Legacy builds retain the full engine browser. */
#if FELUCCA_RIC_RUNTIME
static const uint8_t ENGINE_ORDER[NENG_SHOWN] = {ENGI_RINGS};
static int eng_ok(uint32_t e)
{
    return e == (song.sel == PROJ_TRACK_DRUMS ? ENGI_DRUM : ENGI_RINGS);
}
static uint32_t eng_vis(uint32_t n)
{
    (void)n;
    return song.sel == PROJ_TRACK_DRUMS ? ENGI_DRUM : ENGI_RINGS;
}
static uint32_t eng_rank(uint32_t e) { (void)e; return 0u; }
static uint32_t eng_step(uint32_t e, int32_t dir)
{
    (void)e;
    (void)dir;
    return eng_vis(0u);
}
#else
/* the order the engines are shown in (PRESETS browsing and its ENG knob, the EDIT layer's keys, the editor's list):
 * engine indices, never DIGITAL's reserved 1 (with FELUCCA_FM4 it follows FM6). The indices stay as they are (the
 * stores and the protocol hold them); only this table orders them */
static const uint8_t ENGINE_ORDER[NENG_SHOWN] = {
    0, 12,
#if FELUCCA_FM4
    1,
#endif
    2, 3, 4, 5, 6, 7, 8, 9, 11,
#if FELUCCA_SLICE
    13,
#endif
    10,
#if FELUCCA_ADPCM
    14,
#endif
};

/* The legacy engine browser retains its historical order and compatibility rules. */
static int eng_ok(uint32_t e) { return project_engine_id_valid(e) && !project_engine_is_retired(e) && (FELUCCA_FM4 || e != ENGI_DIGITAL); }
static uint32_t eng_vis(uint32_t n) { return ENGINE_ORDER[n % NENG_SHOWN]; }
static uint32_t eng_rank(uint32_t e)
{
    uint32_t n;
    if (!eng_ok(e))
        e = ENGI_FM6;
    for (n = 0; n < NENG_SHOWN && ENGINE_ORDER[n] != e; n++)
        ;
    return n < NENG_SHOWN ? n : 0u;
}
static uint32_t eng_step(uint32_t e, int32_t dir)
{
    return eng_vis((eng_rank(e % NENGINES) + (dir > 0 ? 1u : NENG_SHOWN - 1u)) % NENG_SHOWN);
}
#endif

/* factory sequence patterns: SAVE > PHRASES loads one into the selected track (ui.c pat_load); a preset
 * only suggests one with PAT(n), loading a sound never touches the steps. Absolute notes, loaded as they
 * are (DRUM plays them as GM drums, SLICE as slices; SCL TRANS and OCT transpose): 0 = rest;
 * flags 1 = accent, 2 = slide, 4 = tie (holds the previous note). Names: at most 8 characters */
#define T_ 4
static const struct {
    const char *name;
    uint8_t note[16], flags[16];
} PATTERNS[] = {
    {"ACID", {45, 45, 57, 45, 0, 48, 45, 55, 45, 0, 57, 52, 45, 48, 0, 50},          /* 1 */
     {1, 0, 2, 0, 0, 0, 1, 2, 0, 0, 1, 0, 0, 2, 0, 1}},
    {"OFFBEAT", {0, 36, 0, 36, 0, 36, 0, 48, 0, 36, 0, 36, 0, 39, 0, 43},          /* 2 bass */
     {0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0}},
    {"MELODY", {60, 0, 67, 0, 72, 67, 0, 64, 62, 0, 69, 0, 74, 69, 0, 67},         /* 3 pluck */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    {"LEAD", {72, 0, 0, 74, 0, 0, 76, 0, 79, 0, 76, 0, 74, 0, 0, 0},               /* 4 */
     {1, T_, 0, 2, T_, 0, 0, 0, 1, 0, 2, 0, 0, T_, T_, 0}},
    {"PAD", {60, 0, 0, 0, 0, 0, 0, 0, 57, 0, 0, 0, 55, 0, 0, 0},                   /* 5 long notes */
     {0, T_, T_, T_, T_, T_, T_, 0, 0, T_, T_, 0, 0, T_, T_, 0}},
    {"KEYS", {0, 0, 60, 0, 0, 63, 0, 0, 0, 0, 60, 0, 0, 65, 0, 63},                /* 6 offbeat stabs */
     {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0}},
    {"BELL", {72, 0, 0, 79, 0, 0, 84, 0, 0, 0, 76, 0, 0, 0, 0, 0},                 /* 7 sparse */
     {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
    {"SUB", {36, 0, 0, 0, 0, 0, 0, 36, 0, 0, 34, 0, 0, 0, 0, 0},                   /* 8 low, held */
     {1, T_, T_, T_, 0, 0, 0, 0, 0, 0, 0, T_, T_, T_, 0, 0}},
    /* SLICE (eng_slice.c): note = C4 + slice */
    {"CHOP", {60, 61, 62, 67, 64, 65, 60, 69, 68, 70, 62, 67, 72, 72, 74, 64},     /* 9 16 slices re-ordered */
     {1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}},
    {"STUTTER", {60, 60, 61, 61, 62, 0, 63, 63, 64, 65, 65, 0, 66, 66, 66, 67},    /* 10 8 slices, repeats */
     {1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0}},
    {"SLICES", {60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75},   /* 11 in order */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    /* DRUM (General MIDI: 36 kick, 38 snare, 42 closed / 46 open hi-hat) */
    {"BEAT", {36, 42, 42, 42, 38, 42, 36, 42, 36, 42, 42, 36, 38, 42, 46, 42},     /* 12 */
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
    /* 16ths up a C minor arpeggio, twice: the line the ARP presets (RAVE, ARP 8BIT, ARP LEAD) suggest
     * now that the arpeggiator is the track's and a preset no longer switches it on */
    {"ARP", {48, 51, 55, 60, 63, 67, 72, 75, 48, 51, 55, 60, 63, 67, 72, 75},       /* 13 */
     {1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0}},
    /* MIST: sparse C-minor phrase for the MINIMALIST sympathetic-string preset. */
    {"MIST", {48, 0, 55, 0, 51, 0, 58, 0, 60, 0, 55, 0, 51, 0, 48, 0},
     {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}},
};
#undef T_
#define NPATTERNS (sizeof PATTERNS / sizeof PATTERNS[0])

/* The serialized project remains four slots; only legacy Track 1 (Rings) and
 * Track 4 (Drums) are live in the RIC runtime. */
#if FELUCCA_RIC_RUNTIME
static const uint8_t TRK_DEF[NPART][3] = {
    {ENGI_RINGS, 0, 0}, {ENGI_RESERVED_12, 0, 0},
    {ENGI_RESERVED_12, 0, 0}, {ENGI_DRUM, 0, 0}
};
#else
static const uint8_t TRK_DEF[NPART][3] = {{0, 4, 0}, {ENGI_FM6, 4, 0}, {3, 0, 0}, {ENGI_DRUM, 0, 0}};
#endif
static uint32_t trk_def_engine(uint32_t i) { return TRK_DEF[i % NPART][0]; }
