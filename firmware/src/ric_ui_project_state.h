/* SPDX-License-Identifier: GPL-3.0-only
 * Main-context RIC state and project capture/restore, shared by panel and host persistence tests.
 * Included after core/track and legacy UI definitions, once per translation unit.
 */
#ifndef RIC_UI_PROJECT_STATE_H
#define RIC_UI_PROJECT_STATE_H
#include "ric_ui_state.h"
#include "ric_effects_project_codec.h"
#include "rings_clouds_abi.h"
#include "rings_parameter_adapter.h"
#include "rings_stereo_reverb.h"
#include "marbles_control.h"

typedef struct {
    uint8_t page;
    uint8_t active_track;
    uint8_t clouds_bank;
    uint8_t drums_bank;
    uint8_t effects_bank;
    uint8_t sequencer_edit;
    uint8_t project_pending;
    uint8_t project_pending_slot;
    uint8_t project_pending_used;
    uint8_t project_pending_dirty;
    uint8_t rings_model;
    uint8_t rings_dirty;
    uint8_t clouds_dirty;
    uint8_t reverb_bypass;
    uint8_t draw_dirty;
    uint16_t reverb_feedback;
    uint16_t reverb_damping;
    uint16_t reverb_mix;
    ric_rings_performance_t performance;
    ric_rings_patch_t patch;
    ric_clouds_params_t clouds;
} ric_ui_state_t;

static ric_ui_state_t ric_ui;

static track_t *ric_ui_rings_track(void) { return &trk[PROJ_TRACK_RINGS]; }
static track_t *ric_ui_drums_track(void) { return &trk[PROJ_TRACK_DRUMS]; }
static track_t *ric_ui_active_track(void)
{
    return ric_ui.active_track ? ric_ui_drums_track() : ric_ui_rings_track();
}

static void ric_ui_rings_load_track(void)
{
    track_t *t = ric_ui_rings_track();
    ric_rings_parameter_defaults(&ric_ui.performance, &ric_ui.patch);
    if (t->eng_req == ENGI_RINGS) {
        uint32_t model = 0u;
        (void)ric_rings_parameter_model_from_slot((uint32_t)t->p[P_E0], &model);
        (void)ric_rings_parameter_patch_from_slots(
            &ric_ui.patch, (uint32_t)t->p[P_E2], (uint32_t)t->p[P_E3],
            (uint32_t)t->p[P_E4], (uint32_t)t->p[P_E5]);
        (void)ric_rings_parameter_performance_from_slots(
            &ric_ui.performance, t->p[P_E1], (uint32_t)t->p[P_E6],
            (uint32_t)t->p[P_E7]);
        ric_ui.rings_model = (uint8_t)model;
    } else {
        ric_ui.rings_model = 0u;
    }
    ric_ui.performance.chord = 0;
    ric_ui.rings_dirty = 1u;
}

static void ric_ui_publish(void)
{
    track_t *t;
    if (ric_ui.rings_dirty) {
        t = ric_ui_rings_track();
        t->p[P_E0] = ric_ui.rings_model;
        t->p[P_E1] = (int16_t)ric_ui.performance.tonic;
        t->p[P_E2] = (int16_t)(ric_ui.patch.structure * 127.0f + 0.5f);
        t->p[P_E3] = (int16_t)(ric_ui.patch.brightness * 127.0f + 0.5f);
        t->p[P_E4] = (int16_t)(ric_ui.patch.damping * 127.0f + 0.5f);
        t->p[P_E5] = (int16_t)(ric_ui.patch.position * 127.0f + 0.5f);
        t->p[P_E6] = (int16_t)(ric_ui.performance.internal_strum != 0u);
        t->p[P_E7] = (int16_t)(ric_ui.performance.fm * 127.0f + 0.5f);
        if (ric_rings_publish_controls(ric_ui.rings_model,
                                       &ric_ui.performance, &ric_ui.patch) == 0)
            ric_ui.rings_dirty = 0u;
    }
#if !FELUCCA_RIC_RINGS_ONLY
    if (ric_ui.clouds_dirty && ric_clouds_set_params(&ric_ui.clouds) == 0)
        ric_ui.clouds_dirty = 0u;
#endif
}

static void ric_ui_clouds_apply(void)
{
#if !FELUCCA_RIC_RINGS_ONLY
    if (ric_clouds_set_params(&ric_ui.clouds) == 0) {
        ric_ui.clouds_dirty = 0u;
    } else {
        ric_ui.clouds_dirty = 1u;
    }
#endif
}

static void ric_ui_reverb_apply(void)
{
    (void)ric_reverb_set_params(ric_ui.reverb_feedback, ric_ui.reverb_damping,
                                ric_ui.reverb_mix, ric_ui.reverb_bypass);
}

static uint16_t ric_ui_effect_word(float v)
{
    if (!(v >= 0.0f)) return 0;
    if (v >= 1.0f) return 65535u;
    return (uint16_t)(v * 65535.0f + 0.5f);
}
static void ric_ui_effects_capture(uint8_t *dst)
{
    uint32_t sends = ric_reverb_get_sends();
    uint16_t w[16] = {
        ric_ui_effect_word(ric_ui.clouds.position), ric_ui_effect_word(ric_ui.clouds.size),
        ric_ui_effect_word(ric_ui.clouds.density), ric_ui_effect_word(ric_ui.clouds.texture),
        ric_ui_effect_word(ric_ui.clouds.dry_wet), ric_ui_effect_word(ric_ui.clouds.stereo_spread),
        ric_ui_effect_word(ric_ui.clouds.feedback), (uint16_t)((int32_t)ric_ui.clouds.pitch + 48),
        (uint16_t)(ric_ui.clouds.playback_mode | (ric_ui.clouds.freeze ? 4u : 0u) | (ric_ui.clouds.bypass ? 8u : 0u)),
        ric_ui.reverb_feedback, ric_ui.reverb_damping, ric_ui.reverb_mix, ric_ui.reverb_bypass,
        (uint16_t)sends, (uint16_t)(sends >> 16), (uint16_t)ric_ui.performance.chord
    };
    ric_effects_project_encode(dst, w);
}
static void ric_ui_effects_restore(const uint8_t *src)
{
    uint16_t w[16] = {32768,32768,32768,32768,32768,32768,0,48,8,24576,12000,8192,0,0,0,0};
    (void)ric_effects_project_decode(src, w);
#if !FELUCCA_RIC_RINGS_ONLY
    uint32_t old_mode = ric_ui.clouds.playback_mode;
#endif
    ric_ui.clouds.position = w[0]/65535.0f;
    ric_ui.clouds.size = w[1]/65535.0f;
    ric_ui.clouds.density = w[2]/65535.0f;
    ric_ui.clouds.texture = w[3]/65535.0f;
    ric_ui.clouds.dry_wet = w[4]/65535.0f;
    ric_ui.clouds.stereo_spread = w[5]/65535.0f;
    ric_ui.clouds.feedback = w[6]/65535.0f;
    ric_ui.clouds.pitch = (float)((int32_t)clamp(w[7],0,96)-48);
    ric_ui.clouds.playback_mode = w[8]&3u;
    ric_ui.clouds.freeze = !!(w[8]&4u);
    ric_ui.clouds.bypass = !!(w[8]&8u);
    ric_ui.clouds.reverb = 0.0f;
    ric_ui.reverb_feedback = clamp(w[9],0,RIC_REVERB_MAX_FEEDBACK_Q15);
    ric_ui.reverb_damping = clamp(w[10],0,32767);
    ric_ui.reverb_mix = clamp(w[11],0,32767);
    ric_ui.reverb_bypass = !!w[12];
    (void)ric_reverb_set_sends(clamp(w[13],0,32767),clamp(w[14],0,32767));
    ric_ui_rings_load_track();
    ric_ui.performance.chord = clamp(w[15],0,10);
    ric_ui.active_track = song.sel == PROJ_TRACK_DRUMS;
    ric_ui.clouds_dirty = ric_ui.draw_dirty = 1u;
    ric_ui_reverb_apply();
    ric_ui_publish();
#if !FELUCCA_RIC_RINGS_ONLY
    if (!ric_ui.clouds_dirty && old_mode != ric_ui.clouds.playback_mode)
        ric_clouds_prepare();
#endif
}

/* Marbles project settings, never its transient generated sequence or transport.
 * Restore all destinations in one main-context IRQ guard so the audio block
 * cannot observe only part of the loaded routing/control snapshot. */
_Static_assert(MARBLES_PARAM_COUNT + 2u == RIC_MARBLES_PROJECT_WORDS, "Marbles project schema");
static void ric_ui_marbles_capture(uint8_t *dst)
{
    uint16_t w[RIC_MARBLES_PROJECT_WORDS];
    marbles_ui_init();
    for (unsigned i = 0; i < MARBLES_PARAM_COUNT; ++i)
        w[i] = marbles_ui.value[i];
    w[MARBLES_PARAM_COUNT] = !!marbles_ui.enabled;
    w[MARBLES_PARAM_COUNT + 1u] = ric_routing_requested_get();
    ric_marbles_project_encode(dst, w);
}

static void ric_ui_marbles_restore(const uint8_t *src)
{
    uint16_t w[RIC_MARBLES_PROJECT_WORDS];
    marbles_control_t next;
    uint8_t routing = 0u;
    marbles_ui_init();
    marbles_control_init(&next);
    if (ric_marbles_project_decode(src, w) &&
        w[MARBLES_PARAM_COUNT] <= 1u && w[MARBLES_PARAM_COUNT + 1u] <= RIC_ROUTING_MASK) {
        for (unsigned i = 0; i < MARBLES_PARAM_COUNT; ++i)
            next.value[i] = w[i];
        next.enabled = (uint8_t)w[MARBLES_PARAM_COUNT];
        routing = (uint8_t)w[MARBLES_PARAM_COUNT + 1u];
    }
    uint32_t f = motion_guard();
    next.bank = marbles_ui.bank; /* navigation is not project state */
    marbles_ui = next;
    for (uint8_t dest = 1u; dest <= RIC_ROUTING_DRUMS; dest <<= 1)
        (void)ric_routing_requested_set_source(dest, ric_routing_source(routing, dest));
    motion_unguard(f);
}

static void ric_ui_init(void)
{
    ric_ui.page = RIC_UI_PERFORMANCE;
    ric_ui.draw_dirty = 1u;
    ric_ui.active_track = 0u;
    ric_ui.clouds_bank = 0u;
    ric_ui.drums_bank = 0u;
    ric_ui.effects_bank = 0u;
    ric_ui.project_pending = 0u;
    marbles_ui_init();
    ric_ui_rings_load_track();
#if FELUCCA_RIC_RINGS_ONLY
    {
#else
    if (ric_clouds_get_params(&ric_ui.clouds) != 0) {
#endif
        ric_ui.clouds.position = 0.5f;
        ric_ui.clouds.size = 0.5f;
        ric_ui.clouds.pitch = 0.0f;
        ric_ui.clouds.density = 0.5f;
        ric_ui.clouds.texture = 0.5f;
        ric_ui.clouds.dry_wet = 0.5f;
        ric_ui.clouds.stereo_spread = 0.5f;
        ric_ui.clouds.feedback = 0.0f;
        ric_ui.clouds.freeze = 0u;
        ric_ui.clouds.playback_mode = RIC_CLOUDS_MODE_GRANULAR;
        ric_ui.clouds.bypass = 1u;
    }
    /* The shared master reverb is the only exposed reverb. */
    ric_ui.clouds.reverb = 0.0f;
    /* Preserve the backend pitch on successful parameter read; fallback above is neutral. */
    ric_ui.clouds_dirty = 1u;
    ric_ui.reverb_feedback = 24576u;
    ric_ui.reverb_damping = 12000u;
    ric_ui.reverb_mix = 8192u;
    ric_ui.reverb_bypass = 0u;
    ric_ui_reverb_apply();
    ric_ui_publish();
}
#endif
