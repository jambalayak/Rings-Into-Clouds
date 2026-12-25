#include "../firmware/src/rings_pitch_history.h"
/* SPDX-License-Identifier: GPL-3.0-only
 * End-to-end channel input and external-clock tests using the real queues,
 * UART parser, ownership model, sequencer, voice renderer and UI source. */
#define UI_TEST_NO_MAIN 1
#include "ui_test.c"
#include "rings_sequencer_source.h"

static void midi_test_reset(void)
{
    ui_power_on();
    memset(midi_ch, 0, sizeof midi_ch); memset(midi_notes, 0, sizeof midi_notes);
    memset(midi_owners, 0, sizeof midi_owners); memset(midi_bend_q8, 0, sizeof midi_bend_q8);
    memset(midi_bend_target, 0, sizeof midi_bend_target); memset(&midi_clock, 0, sizeof midi_clock);
    memset(midi_route_owner, 0xFF, sizeof midi_route_owner); midi_route_valid = 0;
    memset(&um, 0, sizeof um); memset(midi_in_source, 0, sizeof midi_in_source);
    mi_r = mi_w = 0; midi_in_overflow = 0; midi_beat_samples = 0;
    fm1_in.notes = kb_prev = 0; fm1_ms = 0; song.sel = 0;
    memset(song.mch, 0, sizeof song.mch); song.g[G_ROUTE] = 0; midi_seen = 0; memset(midi_lit_ms, 0, sizeof midi_lit_ms);
    (void)ric_rings_sequencer_source_set(RIC_RINGS_SEQUENCER_STANDARD);
    ric_routing_block = 0u;
    events_block(CTL);
}
static void queued(uint32_t st, uint32_t d1, uint32_t d2, uint32_t source)
{
    midi_enqueue((st >= 0xF8u ? 0xFu : st >> 4) | st << 8 | d1 << 16 | d2 << 24, source);
    events_block(CTL);
}
static uint32_t gate_count(const track_t *t, uint32_t note)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < NVOICE; i++)
        if (t->v[i].active && t->v[i].gate && t->v[i].note == note)
            ++count;
    return count;
}
static uint32_t note_age(const track_t *t, uint32_t note)
{
    for (uint32_t i = 0; i < NVOICE; i++)
        if (t->v[i].active && t->v[i].gate && t->v[i].note == note)
            return t->v[i].age;
    return 0u;
}
static int gate_note(const track_t *t, uint32_t note)
{
    return gate_count(t, note) != 0u;
}
static int controls_test(void)
{
    int bad = 0; midi_test_reset(); track_t *t = &trk[0];
    queued(0xE0, 127, 127, 1);
    bad += check("USB maximum bend is exactly the default +2 semitones", midi_bend_target[0] == 512);
    queued(0xE0, 0, 0, 1);
    bad += check("USB minimum bend is exactly the default -2 semitones", midi_bend_target[0] == -512);
    queued(0xE0, 0, 64, 1);
    bad += check("bend centre is zero", midi_bend_target[0] == 0);
    queued(0xB0, 101, 0, 1); queued(0xB0, 100, 0, 1); queued(0xB0, 6, 12, 1); queued(0xB0, 38, 50, 1);
    queued(0xE0, 127, 127, 1);
    bad += check("RPN0 supports semitone and cent bend sensitivity", midi_ch[0].semis == 12 && midi_ch[0].cents == 50 && midi_bend_target[0] == 3200);
    queued(0xB0, 99, 0, 1); queued(0xB0, 6, 24, 1);
    bad += check("selecting NRPN cancels RPN data entry", midi_ch[0].semis == 12);
    queued(0x90, 60, 100, 1); int32_t out[CTL]; int32_t before = midi_bend_q8[0];
    track_render(t, out, CTL);
    bad += check("bend is smoothed toward the target in the real voice renderer", midi_bend_q8[0] > before && midi_bend_q8[0] < midi_bend_target[0]);
    for (uint32_t i = 0; i < 64; i++) track_render(t, out, CTL);
    bad += check("bend smoothing reaches the exact target without changing saved pitch", midi_bend_q8[0] == 3200 && t->p[P_TRANS] == 0 && t->v[0].note == 60);
    queued(0xB0, 121, 0, 1);
    bad += check("Reset Controllers centres bend and preserves RPN sensitivity", !midi_bend_target[0] && midi_ch[0].semis == 12 && gate_note(t, 60));
    queued(0xB0, 1, 87, 1); queued(0xB0, 11, 23, 1); queued(0xD0, 90, 0, 1);
    bad += check("existing modwheel/expression/aftertouch stay routed to the track", t->mw == 87 && t->ex_off == 104 && t->at == 90);
    queued(0xE3, 127, 127, 1);
    bad += check("drum track ignores pitch bend", !midi_bend_target[3]);
    return bad;
}
static int sustain_test(void)
{
    int bad = 0; midi_test_reset(); track_t *t = &trk[0];
    queued(0x90, 60, 100, 1);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("typed transaction accessor aliases producer storage view",
                 ric_rings_event_transaction_get() == &ric_rings_event_transaction_storage);
    bad += check("MIDI note-on stages one channel/note-owned group",
                 ric_rings_event_transaction_storage.midi.count == 1u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_ON &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(0u, 60u) &&
                 ric_rings_event_transaction_storage.midi.groups[0].notes[0] == 60u);
#endif
    queued(0xB0, 64, 127, 1); queued(0x80, 60, 0, 1);
    bad += check("pedal holds a released synth note and its owner", gate_note(t, 60) && midi_notes[0][60] == (1u | MIDI_PEDAL_NOTE));
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("sustain note-off defers diagnostic release until pedal-up",
                 ric_rings_event_transaction_storage.midi.count == 0u);
#endif
    queued(0xB0, 64, 0, 1);
    bad += check("pedal release releases its held note", !gate_note(t, 60) && !midi_notes[0][60] && !midi_owners[0]);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("pedal-up stages the original MIDI owner release",
                 ric_rings_event_transaction_storage.midi.count == 1u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(0u, 60u));
#endif
    queued(0x90, 62, 100, 1); queued(0xB0, 64, 127, 1); queued(0xB0, 123, 0, 1);
    bad += check("All Notes Off honours sustain rather than hard-killing", gate_note(t, 62) && (midi_notes[0][62] & MIDI_PEDAL_NOTE));
    queued(0xB0, 121, 0, 1);
    bad += check("Reset Controllers releases pedal-held notes", !gate_note(t, 62) && !midi_notes[0][62]);

    /* A pedal-held chord must retain its original expansion until pedal-up,
     * even if the chord parameter changes after note-off. */
    t->p[P_CHRD] = CH_MAJ; t->p[P_VOIC] = VC_CLOSE; t->p[P_VOICE] = V_POLY;
    queued(0x90, 60, 100, 1); queued(0xB0, 64, 127, 1); queued(0x80, 60, 0, 1);
    mchord_t *held_chord = mchord_of(0u, 60u, 1u);
    bad += check("sustain retains the MIDI chord owner and saved pitch expansion",
                 held_chord && held_chord->n >= 2u && gate_note(t, held_chord->note[0]) &&
                 gate_note(t, held_chord->note[1]));
    uint8_t saved_chord[CHORD_MAX] = {0};
    uint32_t saved_n = held_chord ? held_chord->n : 0u;
    if (held_chord) memcpy(saved_chord, held_chord->note, saved_n);
    t->p[P_CHRD] = CH_OFF;
    queued(0xB0, 64, 0, 1);
    int chord_released = !midi_notes[0][60] && !mchord_of(0u, 60u, 1u);
    for (uint32_t i = 0; i < saved_n; ++i) chord_released &= !gate_note(t, saved_chord[i]);
    bad += check("pedal-up releases the saved chord, not the current CHRD setting", chord_released);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("diagnostic MIDI OFF preserves the saved chord after CHRD changes",
                 ric_rings_event_transaction_storage.midi.count == 1u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(0u, 60u) &&
                 ric_rings_event_transaction_storage.midi.groups[0].note_count == saved_n &&
                 !memcmp(ric_rings_event_transaction_storage.midi.groups[0].notes, saved_chord, saved_n) &&
                 ric_rings_event_transaction_storage.validated);
#endif

    /* A repeated note-on is an ordered release/re-on for the same physical
     * MIDI owner, not a second owner and not a new chord snapshot identity. */
    midi_test_reset();
    queued(0x90, 60, 100, 1);
    queued(0x90, 60, 110, 1);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("repeated MIDI note-on stages OFF then ON under the same owner",
                 ric_rings_event_transaction_storage.midi.count == 2u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_storage.midi.groups[1].kind == RIC_RINGS_NOTE_ON &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(0u, 60u) &&
                 ric_rings_event_transaction_storage.midi.groups[1].owner_id == ric_rings_midi_owner_id(0u, 60u) &&
                 ric_rings_event_transaction_storage.midi_order_next == 2u &&
                 ric_rings_event_transaction_storage.validated);
#endif

    queued(0x93, 36, 100, 1); queued(0xB3, 64, 127, 1); queued(0x83, 36, 0, 1);
    bad += check("drum note-offs do not accumulate pedal-held owners", !midi_notes[3][36] && !midi_owners[3]);
    queued(0x90, 67, 100, 1); queued(0xB0, 64, 127, 1); queued(0x80, 67, 0, 1); queued(0xB0, 120, 0, 1);
    bad += check("All Sound Off ignores pedal and discards all track ownership", !midi_notes[0][67] && !midi_owners[0] && !t->nheld && !gate_note(t, 67));
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("All Sound Off stages a sample-positioned whole-Rings release",
                 ric_rings_event_transaction_storage.release_all_count == 1u &&
                 ric_rings_event_transaction_storage.release_all_events[0].sample_offset == 0u &&
                 ric_rings_event_transaction_storage.midi.count == 0u &&
                 ric_rings_event_transaction_storage.midi_bulk_count == 0u &&
                 ric_rings_event_transaction_storage.validated);
#endif
    return bad;
}
static int ownership_test(void)
{
    int bad = 0; midi_test_reset(); song.g[G_ROUTE] = 1; track_t *t = &trk[0];
    queued(0x94, 60, 100, 1); queued(0x95, 60, 100, 2);
    bad += check("USB/TRS channels can share one sounding note with independent owners", midi_owners[0] == 2u && gate_note(t, 60));
    queued(0x84, 60, 0, 1);
    bad += check("one channel's note-off preserves another channel's hold", midi_owners[0] == 1u && gate_note(t, 60));
    queued(0x85, 60, 0, 2);
    bad += check("last channel owner releases the shared note", !midi_owners[0] && !gate_note(t, 60));
    fm1_in.notes = 1u; events_block(CTL); uint32_t local = kb_note[0];
    queued(0x94, local, 100, 1); queued(0x84, local, 0, 1);
    bad += check("MIDI release cannot cut a still-held local keyboard note", gate_note(t, local));
    fm1_in.notes = 0; events_block(CTL);
    bad += check("local release after MIDI release ends the shared note", !gate_note(t, local));

    /* Preserve the current asymmetric note-on policy during migration:
     * MIDI-over-keyboard is coalesced; keyboard-over-MIDI rearticulates POLY. */
    midi_test_reset(); song.g[G_ROUTE] = 1; t = &trk[0]; t->p[P_VOICE] = V_POLY;
    local = kb_note[0];
    queued(0x94, local, 100, 1);
    uint32_t age = note_age(t, local);
    fm1_in.notes = 1u; events_block(CTL);
    bad += check("keyboard press over a MIDI-held POLY pitch preserves its legacy rearticulation",
                 gate_count(t, local) == 1u && note_age(t, local) > age);
    age = note_age(t, local);
    fm1_in.notes = 0; events_block(CTL);
    bad += check("keyboard release defers while the MIDI owner remains active",
                 gate_count(t, local) == 1u && note_age(t, local) == age);
    queued(0x84, local, 0, 1);
    bad += check("final MIDI release ends both overlapping POLY voices",
                 gate_count(t, local) == 0u);

    midi_test_reset(); song.g[G_ROUTE] = 1; t = &trk[0]; t->p[P_VOICE] = V_POLY;
    local = kb_note[0];
    fm1_in.notes = 1u; events_block(CTL);
    age = note_age(t, local);
    queued(0x94, local, 100, 1);
    bad += check("MIDI press over a keyboard-held POLY pitch is coalesced",
                 gate_count(t, local) == 1u && note_age(t, local) == age);
    queued(0x84, local, 0, 1);
    bad += check("MIDI release leaves the keyboard-owned POLY voice sounding",
                 gate_count(t, local) == 1u && note_age(t, local) == age);
    fm1_in.notes = 0; events_block(CTL);
    bad += check("final keyboard release ends the coalesced POLY voice",
                 gate_count(t, local) == 0u);

    /* Keyboard key-up must release the key-down chord snapshot, even if
     * CHRD is changed while the physical key remains down. */
    midi_test_reset(); t = &trk[0]; t->p[P_VOICE] = V_POLY;
    t->p[P_CHRD] = CH_MAJ; t->p[P_VOIC] = VC_CLOSE;
    fm1_in.notes = 1u; events_block(CTL);
    uint32_t key_chord_n = kb_chn[0];
    uint8_t key_chord[CHORD_MAX] = {0};
    memcpy(key_chord, kb_chord[0], key_chord_n);
    int key_chord_started = key_chord_n >= 2u;
    for (uint32_t i = 0; i < key_chord_n; ++i) key_chord_started &= gate_note(t, key_chord[i]);
    bad += check("keyboard press retains its exact key-down chord expansion", key_chord_started);
#if FELUCCA_RIC_RINGS_ONLY
    int staged_key_chord_on = ric_rings_event_transaction_storage.keyboard.count == 1u &&
        ric_rings_event_transaction_storage.keyboard.groups[0].kind == RIC_RINGS_NOTE_ON &&
        ric_rings_event_transaction_storage.keyboard.groups[0].owner_id == ric_rings_keyboard_owner_id(0u) &&
        ric_rings_event_transaction_storage.keyboard.groups[0].note_count == key_chord_n &&
        !memcmp(ric_rings_event_transaction_storage.keyboard.groups[0].notes, key_chord, key_chord_n);
    bad += check("diagnostic keyboard ON contains the complete saved chord under one physical-key owner",
                 staged_key_chord_on);
#endif
    t->p[P_CHRD] = CH_OFF;
    fm1_in.notes = 0u; events_block(CTL);
    int key_chord_released = kb_chn[0] == 0u;
    for (uint32_t i = 0; i < key_chord_n; ++i) key_chord_released &= !gate_note(t, key_chord[i]);
    bad += check("keyboard release uses its saved chord after CHRD changes", key_chord_released);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("diagnostic keyboard OFF retains the original chord after CHRD changes",
                 ric_rings_event_transaction_storage.keyboard.count == 1u &&
                 ric_rings_event_transaction_storage.keyboard.groups[0].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_storage.keyboard.groups[0].owner_id == ric_rings_keyboard_owner_id(0u) &&
                 ric_rings_event_transaction_storage.keyboard.groups[0].note_count == key_chord_n &&
                 !memcmp(ric_rings_event_transaction_storage.keyboard.groups[0].notes, key_chord, key_chord_n) &&
                 ric_rings_event_transaction_storage.validated);
#endif

#if FELUCCA_RIC_RINGS_ONLY
    /* A held Rings key must release its original owner even after the UI
     * selects the drum instrument and changes the keyboard grid. */
    midi_test_reset();
    song.sel = PROJ_TRACK_RINGS;
    song.grid = 0u;
    fm1_in.notes = 1u; events_block(CTL);
    bad += check("RIC pitched keybed stages one Rings onset",
        ric_rings_event_transaction_storage.validated &&
        ric_rings_event_transaction_storage.keyboard.count == 1u &&
        ric_rings_event_transaction_storage.keyboard.groups[0].kind == RIC_RINGS_NOTE_ON);
    song.sel = PROJ_TRACK_DRUMS;
    song.grid = 1u;
    events_block(CTL);
    bad += check("RIC held key does not retrigger after instrument selection",
        ric_rings_event_transaction_storage.keyboard.count == 0u);
    fm1_in.notes = 0u; events_block(CTL);
    bad += check("RIC key release after instrument selection retains original owner",
        ric_rings_event_transaction_storage.validated &&
        ric_rings_event_transaction_storage.keyboard.count == 1u &&
        ric_rings_event_transaction_storage.keyboard.groups[0].kind == RIC_RINGS_NOTE_OFF &&
        ric_rings_event_transaction_storage.keyboard.groups[0].owner_id == ric_rings_keyboard_owner_id(0u));
    midi_test_reset();
#endif

    /* Two physical keys can map to one pitch. The second key records its own
     * hold but must not retrigger or release the first key's audible note. */
    midi_test_reset(); t = &trk[0]; t->p[P_VOICE] = V_POLY; t->p[P_CHRD] = CH_OFF;
    uint8_t key0_note = kb_note[0], key1_note = kb_note[1];
    kb_note[0] = kb_note[1] = 60u;
    kb_trk[0] = kb_trk[1] = 0u;
#if FELUCCA_RIC_RINGS_ONLY
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, CTL);
#endif
    key_on(0u, t);
    key_on(1u, t);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("diagnostic transaction stages both overlapping physical-key owners",
                 ric_rings_event_transaction_storage.keyboard.count == 2u &&
                 ric_rings_event_transaction_storage.keyboard.groups[0].owner_id !=
                 ric_rings_event_transaction_storage.keyboard.groups[1].owner_id &&
                 ric_rings_event_transaction_storage.keyboard.groups[0].notes[0] == 60u &&
                 ric_rings_event_transaction_storage.keyboard.groups[1].notes[0] == 60u);
#endif
    bad += check("second physical key sharing a pitch is tracked without retrigger",
                 kb_chn[0] == 1u && kb_chn[1] == 1u && gate_count(t, 60u) == 1u);
    key_off(0u, t);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("diagnostic transaction retains the first key's independent release",
                 ric_rings_event_transaction_storage.keyboard.count == 3u &&
                 ric_rings_event_transaction_storage.keyboard.groups[2].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_storage.keyboard.groups[2].owner_id ==
                 ric_rings_keyboard_owner_id(0u));
#endif
    bad += check("first key release preserves the pitch held by the second key",
                 kb_chn[0] == 0u && kb_chn[1] == 1u && gate_note(t, 60u));
    key_off(1u, t);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("diagnostic transaction validates complete two-key ON/OFF lifecycle",
                 ric_rings_event_transaction_storage.keyboard.count == 4u &&
                 ric_rings_event_transaction_storage.keyboard.groups[3].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage));
#endif
    bad += check("last physical key release ends the shared pitch",
                 kb_chn[1] == 0u && !gate_note(t, 60u));
    kb_note[0] = key0_note; kb_note[1] = key1_note;

    /* The second chord owns pitch 51 as its root and the first chord owns it
     * as its third. Releasing either source must preserve the shared pitch. */
    midi_test_reset(); song.g[G_ROUTE] = 1; t = &trk[0];
    t->p[P_VOICE] = V_POLY; t->p[P_CHRD] = CH_MAJ; t->p[P_VOIC] = VC_CLOSE;
    queued(0x94, 47, 100, 1);
#if FELUCCA_RIC_RINGS_ONLY
    uint8_t first_saved_chord[CHORD_MAX] = {0};
    uint32_t first_saved_count = 0u;
    mchord_t *first_saved = mchord_of(4u, 47u, 1u);
    if (first_saved) {
        first_saved_count = first_saved->n;
        memcpy(first_saved_chord, first_saved->note, first_saved_count);
    }
    bad += check("diagnostic first chord ON has its own MIDI source owner and full expansion",
                 first_saved_count >= 2u &&
                 ric_rings_event_transaction_storage.midi.count == 1u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_ON &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(4u, 47u) &&
                 ric_rings_event_transaction_storage.midi.groups[0].note_count == first_saved_count &&
                 !memcmp(ric_rings_event_transaction_storage.midi.groups[0].notes, first_saved_chord, first_saved_count) &&
                 ric_rings_event_transaction_storage.validated);
#endif
    queued(0x94, 51, 100, 1);
#if FELUCCA_RIC_RINGS_ONLY
    uint8_t second_saved_chord[CHORD_MAX] = {0};
    uint32_t second_saved_count = 0u;
    mchord_t *second_saved = mchord_of(4u, 51u, 1u);
    if (second_saved) {
        second_saved_count = second_saved->n;
        memcpy(second_saved_chord, second_saved->note, second_saved_count);
    }
    bad += check("diagnostic overlapping chord ON uses a distinct owner for its shared pitch",
                 second_saved_count >= 2u &&
                 ric_rings_event_transaction_storage.midi.count == 1u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_ON &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(4u, 51u) &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id != ric_rings_midi_owner_id(4u, 47u) &&
                 ric_rings_event_transaction_storage.midi.groups[0].note_count == second_saved_count &&
                 !memcmp(ric_rings_event_transaction_storage.midi.groups[0].notes, second_saved_chord, second_saved_count) &&
                 ric_rings_event_transaction_storage.validated);
#endif
    bad += check("overlapping MIDI chord owners sound each shared pitch once",
                 gate_count(t, 51u) == 1u && gate_note(t, 47u) &&
                 gate_note(t, 54u) && gate_note(t, 55u) && gate_note(t, 58u));
    t->p[P_CHRD] = CH_OFF;                    /* releases must use saved expansions */
    queued(0x84, 47, 0, 1);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("diagnostic first chord OFF releases only its original owner and saved expansion",
                 ric_rings_event_transaction_storage.midi.count == 1u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(4u, 47u) &&
                 ric_rings_event_transaction_storage.midi.groups[0].note_count == first_saved_count &&
                 !memcmp(ric_rings_event_transaction_storage.midi.groups[0].notes, first_saved_chord, first_saved_count) &&
                 ric_rings_event_transaction_storage.validated);
#endif
    bad += check("first MIDI chord release preserves the shared pitch and second chord",
                 !gate_note(t, 47u) && gate_note(t, 51u) && !gate_note(t, 54u) &&
                 gate_note(t, 55u) && gate_note(t, 58u));
    queued(0x84, 51, 0, 1);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("diagnostic second chord OFF retains its independent saved expansion",
                 ric_rings_event_transaction_storage.midi.count == 1u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(4u, 51u) &&
                 ric_rings_event_transaction_storage.midi.groups[0].note_count == second_saved_count &&
                 !memcmp(ric_rings_event_transaction_storage.midi.groups[0].notes, second_saved_chord, second_saved_count) &&
                 ric_rings_event_transaction_storage.validated);
#endif
    bad += check("final MIDI chord release ends its saved pitches after CHRD changes",
                 !gate_note(t, 51u) && !gate_note(t, 55u) && !gate_note(t, 58u));

    /* The producer has 24 saved chord records. The 25th simultaneous
     * transformed owner must fall back to its source note, not go unsaved. */
    midi_test_reset(); song.g[G_ROUTE] = 1; t = &trk[0];
    t->p[P_VOICE] = V_POLY; t->p[P_CHRD] = CH_MAJ; t->p[P_VOIC] = VC_CLOSE;
    for (uint32_t i = 0; i < MCHORD_N; ++i)
        queued(0x94, 40u + i, 100, 1);
    uint32_t chord_records = 0;
    for (uint32_t i = 0; i < MCHORD_N; ++i)
        chord_records += mchord[i].id != 0u;
    bad += check("24 simultaneous MIDI chord owners occupy all saved producer records",
                 chord_records == MCHORD_N);
    queued(0x94, 80u, 100, 1);
    bad += check("25th MIDI chord owner falls back to source pitch without an unsaved chord",
                 midi_notes[4][80] == 1u && !mchord_of(4u, 80u, 1u) &&
                 gate_note(t, 80u) && !gate_note(t, 84u) && !gate_note(t, 87u));
    queued(0x84, 80u, 0, 1);

    queued(0x94, 65, 100, 1); song.sel = PROJ_TRACK_DRUMS; queued(0x84, 65, 0, 1);
    bad += check("note-off follows its note-on across selected live-part changes", !gate_note(&trk[0], 65) && !midi_notes[4][65]);
    song.sel = 0; queued(0x94, 67, 100, 1); queued(0xB4, 64, 127, 1); queued(0x84, 67, 0, 1);
    panic_req |= 1u; events_block(CTL);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("Rings preset panic stages RELEASE_ALL",
                 ric_rings_event_transaction_storage.release_all &&
                 ric_rings_event_transaction_storage.release_all_count == 0u &&
                 ric_rings_event_transaction_storage.validated);
#endif
    queued(0x90, 67, 100, 1); queued(0xB4, 64, 0, 1);
    bad += check("preset panic forgets old pedal owners so later pedal-up preserves new notes", !midi_notes[4][67] && gate_note(&trk[0], 67));
    for (uint32_t i = 0; i <= MQ; i++) midi_enqueue(0x09u | 0x90u << 8 | 70u << 16 | 100u << 24, 1);
    events_block(CTL);
    bad += check("queue overflow recovers ownership and releases stuck notes", !midi_in_overflow && mi_r == mi_w && !midi_owners[0] && !gate_note(&trk[0], 67));
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("MIDI queue overflow stages a whole-Rings release",
                 ric_rings_event_transaction_storage.release_all &&
                 ric_rings_event_transaction_storage.validated);
#endif
    return bad;
}
static void clock_setup(uint32_t mode)
{
    midi_test_reset(); song.g[G_CLOCK] = (int16_t)mode;
    trk[0].p[P_SLEN] = 16; trk[0].p[P_SDIV] = 2;
    for (uint32_t i = 0; i < 16; i++) trk[0].step[i] = (step_t){{(uint8_t)(60 + i)}, 1, ST_NOTE, 0, 100};
    events_block(CTL);
}
static void clock_packet(uint32_t source, uint32_t status, uint32_t ms)
{
    fm1_ms = ms;
    if (source == 2u) { um_byte(status); events_block(CTL); }
    else queued(status, 0, 0, source);
}
static void clock_to(uint32_t source, uint32_t start, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) clock_packet(source, 0xF8, start + (i * 125u) / 6u);
}
static int clock_test(uint32_t source)
{
    int bad = 0; clock_setup(source);
    clock_packet(source == 1u ? 2u : 1u, 0xFA, 1);
    bad += check(source == 1 ? "USB mode ignores TRS Start" : "TRS mode ignores USB Start", !song.playing);
    clock_packet(source, 0xFA, 2);
    bad += check(source == 1 ? "USB Start begins at step zero" : "TRS Start begins at step zero", song.playing && trk[0].seq_idx == 0u);
    clock_to(source, 2, 7);
    bad += check(source == 1 ? "USB six pulses advance exactly one 16th step" : "TRS six pulses advance exactly one 16th step", trk[0].seq_idx == 1u && song.g[G_BPM] == 120);
    fm1_ms = 132; events_block(CTL); uint16_t idx = trk[0].seq_idx; uint32_t pos = trk[0].seq_pos;
    clock_packet(source, 0xFC, 132);
    bad += check("external Stop preserves the phase at its event time and releases sequence notes", !song.playing && trk[0].seq_idx == idx && trk[0].seq_pos == pos && !trk[0].seq_n);
    clock_packet(source, 0xFB, 150);
    bad += check("external Continue resumes the existing step position", song.playing && trk[0].seq_idx == idx && trk[0].seq_pos == pos);
    clock_packet(source, 0xF8, 151); fm1_ms = 672; events_block(CTL);
    bad += check("lost clock times out and releases transport notes", !song.playing && !trk[0].seq_n);
    clock_packet(source, 0xFA, 700); clock_to(source, 700, 7);
    bad += check("Start after timeout restarts cleanly at the master's phase", song.playing && trk[0].seq_idx == 1u);
    /* Original base values remain after MIDI Stop even while motion sounds. */
    trk[0].p[P_PAN] = 23; motion_clear(&trk[0]); motion_set_event(&trk[0], 0, P_PAN, 50);
    clock_packet(source, 0xFA, 1000); clock_packet(source, 0xF8, 1000);
    bad += check("external-clock playback applies recorded motion", trk[0].p[P_PAN] == 50);
    clock_packet(source, 0xFC, 1010);
    bad += check("external Stop restores the musical parameter base", trk[0].p[P_PAN] == 23);
    return bad;
}
static int clock_arp_and_boundaries(void)
{
    int bad = 0; clock_setup(1); trk[0].p[P_AMODE] = 1; trk[0].p[P_ARATE] = 2;
    queued(0x90, 60, 100, 1); queued(0x90, 64, 100, 1);
    clock_packet(1, 0xFA, 10); clock_to(1, 10, 1); uint32_t before = trk[0].arp_idx;
    clock_to(2, 20, 7);
    bad += check("wrong-source clocks cannot advance the ARP", trk[0].arp_idx == before);
    clock_to(1, 10, 7);
    bad += check("selected-source MIDI clock advances the ARP", trk[0].arp_idx > before);
    clock_setup(2); fm1_ms = 100; um_byte(0x90); um_byte(60); um_byte(0xFA); um_byte(100); events_block(CTL);
    bad += check("TRS realtime interleaving preserves the incomplete note message", gate_note(&trk[0], 60) && song.playing);
    /* Millisecond counter wraps naturally during external-clock operation. */
    clock_setup(1); clock_packet(1, 0xFA, 0xFFFFFFF0u); clock_packet(1, 0xF8, 0xFFFFFFF0u);
    clock_packet(1, 0xF8, 5u); fm1_ms = 10; events_block(CTL);
    bad += check("external clock timestamps survive uint32 millisecond wrap", song.playing && midi_clock.last_ms == 5u);
    clock_setup(1); transport_req = 1; events_block(CTL); fm1_ms = 501; events_block(CTL);
    bad += check("local PLAY waiting for missing external clock also times out", !song.playing);
    return bad;
}
/* ARP HOLD latched on an external clock: a Stop, a lost clock or a tap while stopped must not leave the arp note
 * sounding; Continue plays the latched chord again; the internal clock's free-running arp is unchanged by STOP */
static void arp_latch(uint32_t mode)
{
    midi_test_reset(); song.g[G_CLOCK] = (int16_t)mode; events_block(CTL);
    trk[0].p[P_AMODE] = 1; trk[0].p[P_AHOLD] = 1; trk[0].p[P_ARATE] = 2; trk[0].p[P_AGATE] = 120; trk[0].p[P_AOCT] = 2;
    events_block(CTL);
}
static uint32_t arp_ext_run(uint32_t ms)       /* Start, tap 60 (latched), clocks until the arp plays 72 */
{
    uint32_t i;
    clock_packet(1, 0xFA, ms); queued(0x90, 60, 100, 1); queued(0x80, 60, 0, 1);
    for (i = 0; i < 400 && trk[0].arp_note != 72; i++) clock_packet(1, 0xF8, ms + i * 21u);
    return ms + i * 21u;
}
static void idle_ms(uint32_t ms)               /* about ms of audio blocks, no MIDI */
{
    uint32_t i, ms0 = fm1_ms;
    for (i = 0; i < ms * 23u / 16u; i++) { fm1_ms = ms0 + i * 16u / 23u; events_block(CTL); }
}
static int seq_production_ratchet_sample_offset_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    track_t *t;
    const step_t *s;
    ric_rings_note_group_t *first, *repeat;
    uint32_t period, threshold;
    midi_test_reset();
    t = &trk[0];
    ric_rings_seq_owner_state_init(&ric_seq_owner[0].owner);
    ric_seq_pending_count[0] = 0u;
    t->p[P_AMODE] = AM_OFF;
    t->p[P_SDIV] = 5;
    t->p[P_SLEN] = 16;
    t->p[P_SGATE] = 128;
    t->step[0].time = ST_NOTE;
    t->step[0].n = 1u;
    t->step[0].note[0] = 60u;
    t->step[0].hit = 0u;
    t->step[0].vel = 96u;
    step_set_ratchet(&t->step[0], 2u);
    t->seq_idx = 0u;
    t->seq_pos = 0u;
    t->seq_n = 0u;
    t->seq_hold = 0u;
    t->rat_left = 0u;
    song.playing = 1;
    period = div_samples((uint32_t)t->p[P_SDIV]);
    threshold = step_samples(t, period, 0u) / 2u;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 8u);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[0] = 0u;
    seq_step(t, &t->step[0], 0u, period, SEQ_ROLLED);
    t->seq_pos = threshold - 1u;
    seq_tick_phase(t, 1u, 0);
    ric_rings_staging_active = 0u;
    bad += check("production ratchet stages NOTE_ON and same-owner RETRIGGER",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 2u);
    first = &ric_rings_event_transaction_storage.sequencer.groups[0];
    repeat = &ric_rings_event_transaction_storage.sequencer.groups[1];
    bad += check("ratchet retrigger maps its threshold to the exact sample",
        first->kind == RIC_RINGS_NOTE_ON && repeat->kind == RIC_RINGS_NOTE_RETRIGGER &&
        first->owner_id == repeat->owner_id && first->sample_offset == 0u &&
        repeat->sample_offset == 1u && repeat->note_count == 1u &&
        repeat->notes[0] == 60u);
    s = &t->step[0];
    step_set_ratchet((step_t *)s, 1u);
    ric_rings_seq_owner_state_init(&ric_seq_owner[0].owner);
    return bad;
#else
    return 0;
#endif
}

static int seq_production_nudge_sample_offset_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    track_t *t;
    ric_midi_grid_segment_t segment;
    ric_rings_note_group_t *group;
    uint32_t remainder = 0u;
    midi_test_reset();
    t = &trk[0];
    ric_rings_seq_owner_state_init(&ric_seq_owner[0].owner);
    ric_seq_pending_count[0] = 0u;
    t->p[P_AMODE] = AM_OFF;
    t->p[P_SQNT] = 0;
    t->p[P_SDIV] = 5;
    t->p[P_SLEN] = 16;
    t->p[P_SGATE] = 128;
    t->step[0].time = ST_NOTE;
    t->step[0].n = 1u;
    t->step[0].note[0] = 69u;
    t->step[0].hit = 0u;
    t->step[0].vel = 96u;
    t->seq_idx = 0u;
    t->seq_pos = 0u;
    t->seq_n = 0u;
    t->seq_hold = 0u;
    t->nd_late = 121u; /* phase threshold 120 inside the captured segment */
    t->nd_early = ND_NONE;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 300u);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[0] = 0u;
    bad += check("external sequencer segment captures its fractional phase",
        ric_midi_grid_segment_capture(&segment, &remainder, 240u, 24000u,
            0u, 10u, 250u, 300u, 1u) && segment.phase_advance == 240u);
    song.g[G_CLOCK] = 1;
    song.playing = 1;
    seq_tick_phase(t, segment.phase_advance, &segment);
    ric_rings_staging_active = 0u;
    song.g[G_CLOCK] = 0;
    bad += check("external production sequencer transaction validates",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 1u);
    group = &ric_rings_event_transaction_storage.sequencer.groups[0];
    bad += check("external NUDGE owner event maps phase 120 to physical sample 130",
        group->kind == RIC_RINGS_NOTE_ON && group->sample_offset == 130u &&
        group->note_count == 1u && group->notes[0] == 69u);
    ric_rings_seq_owner_state_init(&ric_seq_owner[0].owner);
    return bad;
#else
    return 0;
#endif
}

static int seq_production_owner_transaction_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    track_t *t;
    ric_rings_note_group_t *group;
    uint16_t owner;
    midi_test_reset();
    t = &trk[0];
    ric_rings_seq_owner_state_init(&ric_seq_owner[0].owner);
    ric_seq_pending_count[0] = 0u;
    t->p[P_AMODE] = AM_OFF;
    t->p[P_SQNT] = 1;
    t->p[P_SDIV] = 2;
    t->p[P_SLEN] = 16;
    t->p[P_SGATE] = 128;
    t->step[0].time = ST_NOTE;
    t->step[0].n = 2u;
    t->step[0].note[0] = 60u;
    t->step[0].note[1] = 64u;
    t->step[0].hit = 0u;
    t->step[0].vel = 96u;
    transport_req = 1u;
    events_block(CTL);
    bad += check("production standard sequencer stages owner NOTE_ON",
        ric_rings_event_transaction_storage.validated &&
        ric_rings_event_transaction_storage.sequencer.count == 1u);
    group = &ric_rings_event_transaction_storage.sequencer.groups[0];
    owner = group->owner_id;
    bad += check("standard sequencer NOTE_ON preserves its quantized chord",
        group->kind == RIC_RINGS_NOTE_ON &&
        group->source == RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
        group->sample_offset == 0u && group->note_count == 2u &&
        group->notes[0] == 60u && group->notes[1] == 64u);
    t->seq_off = 1u;
    events_block(CTL);
    bad += check("production standard sequencer gate expiry stages owner NOTE_OFF",
        ric_rings_event_transaction_storage.validated &&
        ric_rings_event_transaction_storage.sequencer.count == 1u);
    group = &ric_rings_event_transaction_storage.sequencer.groups[0];
    bad += check("standard sequencer NOTE_OFF retains owner and exact chord",
        group->kind == RIC_RINGS_NOTE_OFF && group->owner_id == owner &&
        group->sample_offset == 1u && group->note_count == 2u &&
        group->notes[0] == 60u && group->notes[1] == 64u);
    return bad;
#else
    return 0;
#endif
}

static int seq_production_tie_slide_transaction_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    track_t *t;
    ric_rings_note_group_t *group;
    uint16_t owner;
    uint32_t period;
    midi_test_reset();
    t = &trk[0];
    ric_rings_seq_event_producer_init(&ric_seq_owner[0]);
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    ric_seq_pending_count[0] = 0u;
    t->p[P_AMODE] = AM_OFF;
    t->p[P_SDIV] = 2;
    t->p[P_SLEN] = 16;
    t->p[P_SGATE] = 128;
    t->seq_idx = 0u;
    t->seq_pos = 0u;
    t->seq_n = 0u;
    t->seq_hold = 0u;
    t->rat_left = 0u;
    t->step[0].time = ST_NOTE;
    t->step[0].n = 2u;
    t->step[0].note[0] = 60u;
    t->step[0].note[1] = 64u;
    t->step[0].hit = 0u;
    t->step[0].vel = 96u;
    t->step[0].flags = 0u;
    t->step[1].time = ST_TIE;
    t->step[1].n = 0u;
    t->step[1].hit = 0u;
    t->step[1].flags = 0u;
    t->step[2].time = ST_NOTE;
    t->step[2].n = 1u;
    t->step[2].note[0] = 67u;
    t->step[2].hit = 0u;
    t->step[2].flags = 0u;
    period = div_samples((uint32_t)t->p[P_SDIV]);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 128u);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[0] = 0u;
    song.playing = 1;
    seq_step(t, &t->step[0], 0u, period, SEQ_ROLLED);
    ric_rings_staging_active = 0u;
    bad += check("production sequencer NOTE establishes owner before tie",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 1u);
    group = &ric_rings_event_transaction_storage.sequencer.groups[0];
    owner = group->owner_id;
    bad += check("production sequencer note chains into following TIE",
        owner != 0u && group->kind == RIC_RINGS_NOTE_ON &&
        group->note_count == 2u && group->notes[0] == 60u &&
        group->notes[1] == 64u && t->seq_hold && t->seq_n == 2u);

    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 128u);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[0] = 0u;
    seq_step(t, &t->step[1], 1u, period, SEQ_ROLLED);
    ric_rings_staging_active = 0u;
    bad += check("production sequencer TIE validates without emitting a new owner event",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 0u);
    bad += check("production sequencer TIE retains the same owner and chord",
        ric_seq_owner[0].owner.owner_id == owner &&
        ric_seq_owner[0].owner.count == 2u &&
        ric_seq_owner[0].owner.notes[0] == 60u &&
        ric_seq_owner[0].owner.notes[1] == 64u &&
        t->seq_n == 2u && t->seq_notes[0] == 60u &&
        t->seq_notes[1] == 64u && !t->seq_hold);
    ric_rings_staging_active = 0u;

    /* Start a fresh owner, then verify a slide changes the chord without
     * allocating a new identity and releases only pitches absent from it. */
    ric_rings_seq_event_producer_init(&ric_seq_owner[0]);
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    t->seq_n = 0u;
    t->seq_hold = 0u;
    t->step[0].flags = SF_SLIDE;
    t->step[1].time = ST_NOTE;
    t->step[1].n = 2u;
    t->step[1].note[0] = 64u;
    t->step[1].note[1] = 67u;
    t->step[1].hit = 0u;
    t->step[1].vel = 100u;
    t->step[1].flags = 0u;
    t->step[2].time = ST_REST;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 128u);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[0] = 0u;
    seq_step(t, &t->step[0], 0u, period, SEQ_ROLLED);
    ric_rings_staging_active = 0u;
    group = &ric_rings_event_transaction_storage.sequencer.groups[0];
    owner = group->owner_id;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 128u);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[0] = 3u;
    seq_step(t, &t->step[1], 1u, period, SEQ_ROLLED);
    ric_rings_staging_active = 0u;
    bad += check("production sequencer SLIDE validates as same-owner chord transition",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 1u);
    if (ric_rings_event_transaction_storage.sequencer.count == 1u) {
        group = &ric_rings_event_transaction_storage.sequencer.groups[0];
        bad += check("sequencer SLIDE stages complete destination chord under existing owner",
            group->kind == RIC_RINGS_NOTE_CHORD_SLIDE && group->owner_id == owner &&
            group->sample_offset == 3u && group->note_count == 2u &&
            group->notes[0] == 64u && group->notes[1] == 67u);
    } else {
        bad += check("sequencer SLIDE emits exactly one group", 0);
    }
    bad += check("sequencer SLIDE retains owner identity and updates chord snapshot",
        ric_seq_owner[0].owner.owner_id == owner &&
        ric_seq_owner[0].owner.count == 2u &&
        ric_seq_owner[0].owner.notes[0] == 64u &&
        ric_seq_owner[0].owner.notes[1] == 67u &&
        t->seq_n == 2u && t->seq_notes[0] == 64u &&
        t->seq_notes[1] == 67u);
    song.playing = 0;
    ric_rings_staging_active = 0u;
    return bad;
#else
    return 0;
#endif
}

static int seq_production_deferred_block_end_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    track_t *t;
    const uint8_t note = 72u;
    ric_rings_note_group_t *group;
    midi_test_reset();
    t = &trk[0];
    ric_rings_seq_event_producer_init(&ric_seq_owner[0]);
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    ric_seq_pending_count[0] = 0u;
    song.g[G_CLOCK] = 0;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_rings_staging_active = 1u;
    bad += check("production sequencer accepts an event exactly at internal block end",
        ric_seq_set_event_offset(t, 64u, 0) &&
        ric_seq_event_offset[0] == RIC_SEQ_EVENT_DEFERRED);
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_NOTE,
        &note, 1u, 96u);
    bad += check("block-end sequencer event is deferred without entering prior transaction",
        ric_seq_pending_count[0] == 1u &&
        ric_rings_event_transaction_storage.sequencer.count == 0u &&
        !ric_rings_event_transaction_storage.failed_closed);

    /* The next input block flushes the deferred event at sample zero. */
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_seq_event_offset[0] = 0u;
    ric_seq_pending_flush();
    bad += check("deferred block-end sequencer event validates in following block",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 1u &&
        ric_seq_pending_count[0] == 0u);
    if (ric_rings_event_transaction_storage.sequencer.count == 1u) {
        group = &ric_rings_event_transaction_storage.sequencer.groups[0];
        bad += check("deferred block-end event is emitted at next-block offset zero",
            group->kind == RIC_RINGS_NOTE_ON &&
            group->source == RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
            group->owner_id != 0u && group->sample_offset == 0u &&
            group->note_count == 1u && group->notes[0] == note);
    } else {
        bad += check("deferred block-end event emits one owner NOTE_ON", 0);
    }
    ric_rings_staging_active = 0u;
    song.playing = 0;
    return bad;
#else
    return 0;
#endif
}

/* Exercise the real step dispatcher, not a manually preclassified plan. */
static int seq_deferred_intent_owner_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    midi_test_reset();
    track_t *t = &trk[live_project_track(0u)];
    uint32_t p = trk_index(t);
    ric_rings_seq_event_producer_init(&ric_seq_owner[p]);
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    ric_seq_pending_count[p] = 0u;
    t->p[P_AMODE] = AM_OFF;
    t->p[P_SDIV] = 2;
    t->p[P_SLEN] = 16;
    t->p[P_SGATE] = 128;
    t->seq_n = t->seq_hold = 0u;
    step_t *step = &t->step[0];
    memset(step, 0, sizeof *step);
    step->time = ST_NOTE;
    step->n = 2u;
    step->note[0] = 60u;
    step->note[1] = 64u;
    step->vel = 96u;
    uint32_t period = div_samples((uint32_t)t->p[P_SDIV]);
    song.playing = 1;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[p] = RIC_SEQ_EVENT_DEFERRED;
    seq_step(t, step, 0u, period, SEQ_ROLLED);
    seq_step(t, step, 0u, period, SEQ_ROLLED | SEQ_REP);
    bad += check("Deferred Standard ratchet records intent before any owner exists",
        ric_seq_pending_count[p] == 3u &&
        ric_seq_pending[p][2].transition == RIC_RINGS_SEQ_TRANSITION_RATCHET &&
        !ric_seq_owner[p].owner.owner_id);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_seq_pending_flush();
    const ric_rings_note_group_t *g = ric_rings_event_transaction_storage.sequencer.groups;
    bad += check("Deferred Standard ratchet keeps the just-created chord owner at offset zero",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 2u &&
        g[0].kind == RIC_RINGS_NOTE_ON && g[1].kind == RIC_RINGS_NOTE_RETRIGGER &&
        g[0].owner_id == g[1].owner_id && g[0].sample_offset == 0u &&
        g[1].sample_offset == 0u && rings_sequencer_owner_allocator.last == 1u &&
        !ric_seq_pending_count[p]);

    /* Reorder a held chord at the same deferred boundary. This must be a
     * silent slide, not a second onset allocated against a stale snapshot. */
    ric_rings_seq_event_producer_init(&ric_seq_owner[p]);
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    t->seq_n = t->seq_hold = 0u;
    step->flags = SF_SLIDE;
    step_t *next = &t->step[1];
    *next = *step;
    next->flags = 0u;
    next->note[0] = 64u;
    next->note[1] = 60u;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    seq_step(t, step, 0u, period, SEQ_ROLLED);
    seq_step(t, next, 1u, period, SEQ_ROLLED);
    bad += check("Deferred Standard slide preserves intent before owner dispatch",
        ric_seq_pending_count[p] == 3u &&
        ric_seq_pending[p][2].transition == RIC_RINGS_SEQ_TRANSITION_SLIDE);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_seq_pending_flush();
    bad += check("Deferred chord reorder is silent and preserves the original owner",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 1u &&
        g[0].kind == RIC_RINGS_NOTE_ON && g[0].owner_id == ric_seq_owner[p].owner.owner_id &&
        ric_seq_owner[p].owner.notes[0] == 64u && ric_seq_owner[p].owner.notes[1] == 60u &&
        rings_sequencer_owner_allocator.last == 1u);

    /* A stale/malformed pending intent must never write past its four-note slot. */
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    const uint8_t oversized[] = {60u, 62u, 64u, 65u, 67u};
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_NOTE, oversized, 5u, 96u);
    bad += check("Oversized deferred Standard chord fails closed before copying",
        ric_rings_event_transaction_storage.failed_closed && !ric_seq_pending_count[p] &&
        ric_rings_event_transaction_storage.sequencer.count == 0u);
    song.playing = 0u;
    ric_rings_staging_active = 0u;
    ric_seq_pending_count[p] = 0u;
    return bad;
#else
    return 0;
#endif
}

static int reverse_mixed_strum_transaction_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    const uint8_t step_note = 48u;
    track_t *t;
    ric_rings_note_group_t *g;
    midi_test_reset();
    t = &trk[live_project_track(0u)];
    uint32_t p = trk_index(t);
    ric_rings_seq_event_producer_init(&ric_seq_owner[p]);
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    ric_routing_block = RIC_ROUTING_PITCH;
    song.g[G_CLOCK] = 1u;
    ric_rings_staging_active = 1u;
    ric_reverse_strum_count = 0u;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_pitch_history_begin(&ric_marbles_pitch_history, 60u);

    /* External clock produces Standard intents before Marbles pitch history.
     * Intentionally enqueue out of order; an equal-offset pitch must win. */
    ric_seq_event_offset[p] = 17u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_RATCHET, &step_note, 1u, 96u);
    ric_seq_event_offset[p] = 8u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_NOTE, &step_note, 1u, 96u);
    ric_seq_event_offset[p] = 10u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_RATCHET, &step_note, 1u, 96u);
    ric_seq_event_offset[p] = 23u;
    ric_seq_stage_release(t);
    bad += check("Reverse mixed strums defer owner mutations until pitch capture",
        ric_reverse_strum_count == 4u &&
        ric_rings_event_transaction_storage.sequencer.count == 0u &&
        ric_seq_owner[p].owner.count == 0u);
    bad += check("Reverse mixed pitch history accepts later publication",
        ric_pitch_history_add(&ric_marbles_pitch_history, 17u, 70u) &&
        ric_pitch_history_add(&ric_marbles_pitch_history, 12u, 68u) &&
        ric_pitch_history_add(&ric_marbles_pitch_history, 8u, 65u) &&
        ric_pitch_history_add(&ric_marbles_pitch_history, 28u, 72u));
    ric_reverse_strum_flush();
    bad += check("Reverse mixed strum replay validates and releases owner",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 6u &&
        ric_seq_owner[p].owner.count == 0u);
    if (ric_rings_event_transaction_storage.sequencer.count == 6u) {
        g = ric_rings_event_transaction_storage.sequencer.groups;
        bad += check("Reverse mixed pitch precedes ratchet, keeps owner and updates release",
            g[0].kind == RIC_RINGS_NOTE_ON && g[0].notes[0] == 65u && g[0].sample_offset == 8u &&
            g[1].kind == RIC_RINGS_NOTE_RETRIGGER && g[1].notes[0] == 65u && g[1].sample_offset == 10u &&
            g[2].kind == RIC_RINGS_NOTE_PITCH && g[2].notes[0] == 68u && g[2].sample_offset == 12u &&
            g[2].velocity == 0u &&
            g[3].kind == RIC_RINGS_NOTE_PITCH && g[3].notes[0] == 70u && g[3].sample_offset == 17u &&
            g[3].velocity == 0u &&
            g[4].kind == RIC_RINGS_NOTE_RETRIGGER && g[4].notes[0] == 70u && g[4].sample_offset == 17u &&
            g[5].kind == RIC_RINGS_NOTE_OFF && g[5].notes[0] == 70u && g[5].sample_offset == 23u &&
            g[1].owner_id == g[0].owner_id && g[2].owner_id == g[0].owner_id &&
            g[3].owner_id == g[0].owner_id && g[4].owner_id == g[0].owner_id &&
            g[5].owner_id == g[0].owner_id);
    }
    ric_seq_event_offset[p] = RIC_SEQ_EVENT_DEFERRED;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_NOTE, &step_note, 1u, 96u);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_pitch_history_begin(&ric_marbles_pitch_history, 70u);
    ric_seq_pending_flush();
    bad += check("Reverse mixed boundary intent stays deferred until next block pitch",
        ric_reverse_strum_count == 1u &&
        ric_rings_event_transaction_storage.sequencer.count == 0u);
    bad += check("Reverse mixed boundary receives new offset-zero pitch",
        ric_pitch_history_add(&ric_marbles_pitch_history, 0u, 73u));
    ric_reverse_strum_flush();
    g = ric_rings_event_transaction_storage.sequencer.groups;
    bad += check("Reverse mixed boundary resolves at actual next-block sample",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 1u &&
        g[0].notes[0] == 73u && g[0].sample_offset == 0u);
    /* A block with no trigger still retunes a held singleton. Offset-zero
     * publication supersedes the initial latch; duplicate pitch is silent. */
    uint16_t owner = ric_seq_owner[p].owner.owner_id;
    uint16_t allocator_before = rings_sequencer_owner_allocator.last;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_pitch_history_begin(&ric_marbles_pitch_history, 60u);
    bad += check("Reverse mixed history folds duplicate offset and accepts out-of-order pitch",
        ric_pitch_history_add(&ric_marbles_pitch_history, 15u, 76u) &&
        ric_pitch_history_add(&ric_marbles_pitch_history, 0u, 74u) &&
        ric_pitch_history_add(&ric_marbles_pitch_history, 9u, 76u) &&
        ric_pitch_history_add(&ric_marbles_pitch_history, 0u, 75u));
    ric_reverse_strum_flush();
    g = ric_rings_event_transaction_storage.sequencer.groups;
    bad += check("Reverse mixed pitch-only block does not trigger or acquire owner",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 2u &&
        g[0].kind == RIC_RINGS_NOTE_PITCH && g[0].sample_offset == 0u &&
        g[0].notes[0] == 75u && g[0].owner_id == owner && !g[0].velocity &&
        g[1].kind == RIC_RINGS_NOTE_PITCH && g[1].sample_offset == 9u &&
        g[1].notes[0] == 76u && g[1].owner_id == owner && !g[1].velocity &&
        ric_seq_owner[p].owner.notes[0] == 76u &&
        rings_sequencer_owner_allocator.last == allocator_before);

    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_pitch_history_begin(&ric_marbles_pitch_history, 76u);
    ric_seq_event_offset[p] = 15u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_SLIDE, &step_note, 1u, 96u);
    bad += check("Reverse mixed legato update receives selected pitch",
        ric_pitch_history_add(&ric_marbles_pitch_history, 15u, 77u));
    ric_seq_event_offset[p] = 22u;
    ric_seq_stage_release(t);
    ric_reverse_strum_flush();
    g = ric_rings_event_transaction_storage.sequencer.groups;
    bad += check("Reverse mixed slide retains gate then releases new pitch",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 2u &&
        g[0].kind == RIC_RINGS_NOTE_PITCH && g[0].notes[0] == 77u &&
        g[0].sample_offset == 15u && g[0].owner_id == owner &&
        g[1].kind == RIC_RINGS_NOTE_OFF && g[1].notes[0] == 77u &&
        g[1].sample_offset == 22u && g[1].owner_id == owner &&
        !ric_seq_owner[p].owner.count);

    /* Preserve an existing Standard chord across pitch-source switching:
     * only a new explicit strum can replace it with a singleton. */
    ric_routing_block = 0u;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    const uint8_t chord[2] = {48u, 52u};
    ric_seq_event_offset[p] = 0u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_NOTE, chord, 2u, 96u);
    owner = ric_seq_owner[p].owner.owner_id;
    ric_routing_block = RIC_ROUTING_PITCH;
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_pitch_history_begin(&ric_marbles_pitch_history, 61u);
    bad += check("Reverse mixed chord route receives pitch",
        ric_pitch_history_add(&ric_marbles_pitch_history, 5u, 66u));
    ric_reverse_strum_flush();
    bad += check("Reverse mixed route switch does not retune or reset old chord",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 0u &&
        ric_seq_owner[p].owner.owner_id == owner && ric_seq_owner[p].owner.count == 2u &&
        ric_seq_owner[p].owner.notes[0] == 48u);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_pitch_history_begin(&ric_marbles_pitch_history, 66u);
    ric_seq_event_offset[p] = 20u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_NOTE, &step_note, 1u, 96u);
    ric_reverse_strum_flush();
    g = ric_rings_event_transaction_storage.sequencer.groups;
    bad += check("Reverse mixed explicit strum replaces old chord only at its sample",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 2u &&
        g[0].kind == RIC_RINGS_NOTE_OFF && g[0].owner_id == owner &&
        g[0].note_count == 2u && g[0].sample_offset == 20u &&
        g[1].kind == RIC_RINGS_NOTE_ON && g[1].notes[0] == 66u &&
        g[1].sample_offset == 20u && g[1].owner_id != owner);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    for (uint32_t i = 0; i <= RIC_PITCH_HISTORY_CAPACITY; ++i) {
        ric_seq_event_offset[p] = i;
        ric_seq_stage_release(t);
    }
    bad += check("Reverse mixed bounded queue fails closed on overflow",
        ric_rings_event_transaction_storage.failed_closed);
    ric_reverse_strum_flush();
    ric_rings_seq_owner_state_init(&ric_seq_owner[p].owner);
    ric_seq_pending_count[p] = 0u;
    ric_rings_staging_active = 0u;
    ric_routing_block = 0u;
    song.g[G_CLOCK] = 0u;
    song.playing = 0u;
    return bad;
#else
    return 0;
#endif
}

static int marbles_production_trigger_transaction_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    ric_rings_note_group_t *groups;
    uint16_t owner_t1, owner_t3;
    midi_test_reset();
    (void)ric_rings_sequencer_source_set(RIC_RINGS_SEQUENCER_MARBLES);
    ric_routing_block = RIC_ROUTING_PITCH | RIC_ROUTING_STRUM;
    marbles_runtime_event_queue_init(&marbles_runtime_event_queue);
    marbles_runtime_output_snapshot = (marbles_runtime_output_snapshot_t){0};
    marbles_outputs_init(&marbles_outputs, 0x4D415242u);
    marbles_outputs.t_probability[0] = 65535u;
    marbles_outputs.t_probability[1] = 65535u;
    marbles_routing_init(&marbles_rings_routing);
    marbles_pending_event.note = 60u;
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 8u);
    marbles_transport_init(&marbles_transport);
    marbles_transport.running = 1u;
    marbles_transport.interval_samples = 8u;
    marbles_transport.remaining_samples = 8u;
    marbles_interval_samples = 8u;
    /* Exercise the real internal-clock scheduler and emission wrapper: the
     * first due event is at the final sample of this eight-sample block. */
    marbles_advance_internal_block(8u);
    bad += check("scheduled Marbles internal-clock event stages both configured T1/T3 triggers",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 4u);
    groups = ric_rings_event_transaction_storage.sequencer.groups;
    if (ric_rings_event_transaction_storage.sequencer.count == 4u) {
        owner_t1 = groups[0].owner_id;
        owner_t3 = groups[2].owner_id;
        bad += check("production Marbles T1/T3 each stage same-sample ON/OFF at the scheduled offset",
            groups[0].kind == RIC_RINGS_NOTE_ON &&
            groups[1].kind == RIC_RINGS_NOTE_OFF &&
            groups[2].kind == RIC_RINGS_NOTE_ON &&
            groups[3].kind == RIC_RINGS_NOTE_OFF &&
            groups[0].sample_offset == 7u && groups[1].sample_offset == 7u &&
            groups[2].sample_offset == 7u && groups[3].sample_offset == 7u);
        bad += check("production Marbles triggers retain independent sequencer owner IDs",
            owner_t1 != 0u && owner_t3 != 0u && owner_t1 != owner_t3 &&
            groups[0].owner_id == groups[1].owner_id &&
            groups[2].owner_id == groups[3].owner_id &&
            groups[0].source == RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
            groups[2].source == RIC_RINGS_NOTE_SOURCE_SEQUENCER);
        bad += check("production Marbles trigger pitch is resolved from the generated base note and shared X lanes",
            groups[0].note_count == 1u && groups[1].note_count == 1u &&
            groups[2].note_count == 1u && groups[3].note_count == 1u &&
            groups[0].notes[0] == groups[1].notes[0] &&
            groups[2].notes[0] == groups[3].notes[0] &&
            groups[0].notes[0] == groups[2].notes[0] &&
            rings_sequencer_owner_allocator.last == 2u);
        {
            marbles_runtime_event_t scheduled;
            bad += check("scheduled Marbles control snapshot retains the same block sample",
                marbles_runtime_event_queue_pop(&marbles_runtime_event_queue, &scheduled) == 1u &&
                scheduled.sample_offset == 7u && scheduled.note == 60u);
        }
    } else {
        bad += check("production Marbles trigger owner pairs are complete", 0);
    }
    ric_rings_staging_active = 0u;
    return bad;
#else
    return 0;
#endif
}


static int marbles_production_external_clock_transaction_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    uint32_t event_offset = UINT32_MAX;
    uint8_t flags;
    ric_rings_note_group_t *groups;
    uint16_t owner_t1, owner_t3;
    midi_test_reset();
    (void)ric_rings_sequencer_source_set(RIC_RINGS_SEQUENCER_MARBLES);
    ric_routing_block = RIC_ROUTING_PITCH | RIC_ROUTING_STRUM;
    marbles_runtime_event_queue_init(&marbles_runtime_event_queue);
    marbles_runtime_output_snapshot = (marbles_runtime_output_snapshot_t){0};
    marbles_outputs_init(&marbles_outputs, 0x4D415242u);
    marbles_outputs.t_probability[0] = 65535u;
    marbles_outputs.t_probability[1] = 65535u;
    marbles_routing_init(&marbles_rings_routing);
    marbles_pending_event.note = 60u;
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 8u);
    marbles_transport_init(&marbles_transport);
    marbles_transport_set_external(&marbles_transport, 1u);
    marbles_transport_start(&marbles_transport);
    marbles_timed_event_queue_init(&marbles_due_queue);
    ric_midi_transport_timeline_init(&marbles_midi_timeline);

    /* Five clocks in block one leave a partial six-clock subdivision. */
    marbles_timed_event_queue_advance(&marbles_due_queue, 8u);
    for (uint32_t i = 0u; i < 5u; ++i)
        bad += check("external Marbles first five MIDI clocks enter the production timeline",
            ric_midi_transport_timeline_push(&marbles_midi_timeline, i, 8u,
                RIC_MIDI_TRANSPORT_CLOCK));
    flags = marbles_transport_replay_midi_timeline(
        &marbles_transport, &marbles_due_queue, &marbles_midi_timeline, 8u);
    bad += check("external Marbles waits for all six MIDI clocks",
        flags == 0u && marbles_transport.external_phase == 5u &&
        marbles_due_queue.count == 0u);

    /* The sixth clock is in the next block; its exact offset must survive
     * replay and reach the real production Marbles emission/staging wrapper. */
    ric_midi_transport_timeline_init(&marbles_midi_timeline);
    marbles_timed_event_queue_advance(&marbles_due_queue, 8u);
    bad += check("external Marbles sixth MIDI clock enters the next block timeline",
        ric_midi_transport_timeline_push(&marbles_midi_timeline, 5u, 8u,
            RIC_MIDI_TRANSPORT_CLOCK));
    flags = marbles_transport_replay_midi_timeline(
        &marbles_transport, &marbles_due_queue, &marbles_midi_timeline, 8u);
    bad += check("external Marbles schedules the event on the sixth clock at its exact sample",
        flags == 0u && marbles_transport.external_phase == 0u &&
        marbles_timed_event_queue_take(&marbles_due_queue, 8u, &event_offset) == 1u &&
        event_offset == 5u);
    if (event_offset != UINT32_MAX)
        marbles_emit_pending_event(event_offset, 8u);

    bad += check("external-clock Marbles event stages independent T1/T3 owner pairs",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 4u);
    groups = ric_rings_event_transaction_storage.sequencer.groups;
    if (ric_rings_event_transaction_storage.sequencer.count == 4u) {
        owner_t1 = groups[0].owner_id;
        owner_t3 = groups[2].owner_id;
        bad += check("external-clock T1/T3 pairs preserve the sixth-clock sample offset",
            groups[0].kind == RIC_RINGS_NOTE_ON &&
            groups[1].kind == RIC_RINGS_NOTE_OFF &&
            groups[2].kind == RIC_RINGS_NOTE_ON &&
            groups[3].kind == RIC_RINGS_NOTE_OFF &&
            groups[0].sample_offset == 5u && groups[1].sample_offset == 5u &&
            groups[2].sample_offset == 5u && groups[3].sample_offset == 5u);
        bad += check("external-clock T1/T3 retain distinct paired owner identities",
            owner_t1 != 0u && owner_t3 != 0u && owner_t1 != owner_t3 &&
            groups[0].owner_id == groups[1].owner_id &&
            groups[2].owner_id == groups[3].owner_id &&
            groups[0].source == RIC_RINGS_NOTE_SOURCE_SEQUENCER &&
            groups[2].source == RIC_RINGS_NOTE_SOURCE_SEQUENCER);
        {
            marbles_runtime_event_t scheduled;
            bad += check("external-clock runtime snapshot publishes the sixth-clock sample",
                marbles_runtime_event_queue_pop(&marbles_runtime_event_queue, &scheduled) == 1u &&
                scheduled.sample_offset == 5u && scheduled.note == 60u);
        }
    } else {
        bad += check("external-clock Marbles owner pairs are complete", 0);
    }
    ric_rings_staging_active = 0u;
    return bad;
#else
    return 0;
#endif
}

static int arp_production_external_crossing_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    track_t *t;
    ric_midi_grid_segment_t segment;
    ric_arp_timeline_crossing_t expected[RIC_ARP_TIMELINE_MAX_CROSSINGS];
    uint32_t remainder = 0u, period, phase_advance, block_samples;
    uint32_t expected_count = 0u, phase_after = 0u, next_index = 0u, i, group_index = 0u;
    midi_test_reset();
    t = &trk[0];
    ric_rings_arp_event_producer_forget(&ric_arp_owner[0]);
    t->p[P_AMODE] = AM_CHORD;
    t->p[P_ARATE] = 2;
    t->p[P_ASWING] = 0;
    t->p[P_AGATE] = 64;
    t->p[P_APROB] = 127;
    t->p[P_AOCT] = 1;
    t->nheld = 3u;
    t->held[0] = 60u; t->held[1] = 64u; t->held[2] = 67u;
    t->arp_pos = 0u;
    t->arp_idx = 0u;
    t->arp_note = 0u;
    t->arp_ch[0] = t->arp_ch[1] = t->arp_ch[2] = 0u;
    period = div_samples((uint32_t)t->p[P_ARATE]);
    phase_advance = period * 2u + (period * 3u) / 5u;
    if (phase_advance > 12000u)
        phase_advance = period + period / 2u;
    if (!period || !phase_advance || phase_advance > 12000u)
        return check("external production ARP test has a bounded clock period", 0);
    block_samples = phase_advance + 20u;
    bad += check("external ARP test segment captures a bounded multi-crossing phase",
        ric_midi_grid_segment_capture(&segment, &remainder, phase_advance,
            24000u, 0u, 10u, 10u + phase_advance, block_samples, 1u) &&
        segment.phase_advance == phase_advance);
    bad += check("external ARP crossing oracle produces at least one crossing",
        ric_arp_timeline_collect_with_index_advance(0u, phase_advance,
            period, 0u, 0u, 1u, block_samples, &segment, expected,
            RIC_ARP_TIMELINE_MAX_CROSSINGS, &expected_count, &phase_after,
            &next_index) && expected_count > 0u);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, block_samples);
    ric_rings_staging_active = 1u;
    ric_arp_event_offset[0] = 0u;
    song.g[G_CLOCK] = 1;
    song.playing = 1;
    arp_step(t, segment.phase_advance, segment.phase_advance, &segment);
    ric_rings_staging_active = 0u;
    song.g[G_CLOCK] = 0;
    bad += check("production external ARP stages each crossing and intervening owner release",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.arp.count == expected_count * 2u);
    if (expected_count && ric_rings_event_transaction_storage.arp.count == expected_count * 2u) {
        for (i = 0u; i < expected_count; ++i) {
            ric_rings_note_group_t *on =
                &ric_rings_event_transaction_storage.arp.groups[group_index++];
            ric_rings_note_group_t *off =
                &ric_rings_event_transaction_storage.arp.groups[group_index++];
            uint32_t expected_off_offset = 0u;
            uint32_t expiry = expected[i].phase_threshold + period / 2u;
            bad += check("external ARP gate expiry maps to an exact physical sample",
                ric_midi_grid_segment_threshold_offset(&segment, expiry,
                    &expected_off_offset));
            bad += check("external ARP NOTE_ON uses the exact crossing sample and saved chord",
                on->kind == RIC_RINGS_NOTE_ON &&
                on->sample_offset == expected[i].sample_offset &&
                on->note_count == 3u &&
                on->notes[0] == 60u && on->notes[1] == 64u &&
                on->notes[2] == 67u);
            bad += check("external ARP NOTE_OFF uses matching owner, saved chord and gate sample",
                off->kind == RIC_RINGS_NOTE_OFF && off->owner_id == on->owner_id &&
                off->sample_offset == expected_off_offset &&
                off->note_count == 3u && off->notes[0] == 60u &&
                off->notes[1] == 64u && off->notes[2] == 67u);
        }
    }
    ric_rings_arp_event_producer_forget(&ric_arp_owner[0]);
    return bad;
#else
    return 0;
#endif
}

static int arp_production_owner_transaction_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    track_t *t;
    ric_rings_note_group_t *group;
    uint16_t owner;
    midi_test_reset();
    t = &trk[0];
    arp_forget(t);
    t->p[P_AMODE] = AM_CHORD;
    t->p[P_ARATE] = 2;
    t->p[P_AOCT] = 1;
    t->p[P_APROB] = 127;
    t->p[P_AGATE] = 128;
    t->nheld = 3u;
    t->held[0] = 60u; t->held[1] = 64u; t->held[2] = 67u;
    t->arp_pos = 0x0FFFFFFFu;
    events_block(CTL);
    bad += check("production ARP chord stages one owner NOTE_ON",
        ric_rings_event_transaction_storage.validated &&
        ric_rings_event_transaction_storage.arp.count == 1u);
    group = &ric_rings_event_transaction_storage.arp.groups[0];
    owner = group->owner_id;
    bad += check("production ARP chord preserves post-chord pitch snapshot",
        group->kind == RIC_RINGS_NOTE_ON && group->source == RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR &&
        group->sample_offset == 0u && group->note_count == 3u &&
        group->notes[0] == 60u && group->notes[1] == 64u && group->notes[2] == 67u);
    t->arp_off = 1u;
    events_block(CTL);
    bad += check("production ARP gate expiry stages owner NOTE_OFF at its sample",
        ric_rings_event_transaction_storage.validated &&
        ric_rings_event_transaction_storage.arp.count == 1u);
    group = &ric_rings_event_transaction_storage.arp.groups[0];
    bad += check("production ARP NOTE_OFF uses saved owner and exact chord",
        group->kind == RIC_RINGS_NOTE_OFF && group->owner_id == owner &&
        group->sample_offset == 1u && group->note_count == 3u &&
        group->notes[0] == 60u && group->notes[1] == 64u && group->notes[2] == 67u);
    arp_forget(t);
    return bad;
#else
    return 0;
#endif
}

static int arp_ext_stop_test(void)
{
    int bad = 0; uint32_t ms, i, off;
    arp_latch(1); ms = arp_ext_run(10);
    bad += check("ARP HOLD on the external clock plays the upper octave", trk[0].arp_note == 72 && gate_note(&trk[0], 72));
    clock_packet(1, 0xFC, ms + 5); idle_ms(2000);
    bad += check("external Stop ends the sounding ARP note", !trk[0].arp_note && !gate_note(&trk[0], 72) && !gate_note(&trk[0], 60));
    bad += check("external Stop keeps the latched HOLD chord", trk[0].nheld == 1u && trk[0].held[0] == 60u);
    ms = fm1_ms; clock_packet(1, 0xFB, ms);
    for (i = 1; i < 40 && !trk[0].arp_note; i++) clock_packet(1, 0xF8, ms + i * 21u);
    bad += check("Continue plays the latched chord again", trk[0].arp_note != 0);
    arp_latch(1); arp_ext_run(10); idle_ms(2000);
    bad += check("a lost external clock stops the transport and ends the ARP note", !song.playing && !trk[0].arp_note && !gate_note(&trk[0], 72));
    arp_latch(1); queued(0x90, 64, 100, 1); queued(0x80, 64, 0, 1);
    bad += check("a tap while the external transport is stopped sounds", trk[0].arp_note == 64);
    idle_ms(2000);
    bad += check("its ARP gate still ends in real time", !trk[0].arp_note && !gate_note(&trk[0], 64));
    arp_latch(0); transport_req = 1; events_block(CTL); queued(0x90, 60, 100, 1); queued(0x80, 60, 0, 1);
    for (i = 0; i < 4000 && trk[0].arp_note != 72; i++) events_block(CTL);
    off = trk[0].arp_off;
    transport_req = 2; events_block(CTL);
    bad += check("internal clock: STOP leaves the free-running ARP note to its gate", trk[0].arp_note == 72 && gate_note(&trk[0], 72) && trk[0].arp_off == off - CTL);
    for (i = 0; i < 4000 && (!trk[0].arp_note || trk[0].arp_note == 72); i++) events_block(CTL);
    bad += check("internal clock: the ARP keeps stepping after STOP", trk[0].arp_note && trk[0].arp_note != 72 && trk[0].nheld == 1u);
    return bad;
}
/* CC123 releases only its MIDI channel's notes. It must not use the
 * absence of MIDI/keyboard holds as permission to clear other note producers. */
/* A shared pitch remains gated until its last independent producer releases it. */
static int cross_source_pitch_ownership_test(void)
{
    int bad = 0;
    track_t *p;
    step_t step = (step_t){{60}, 1, ST_NOTE, 0, 100};

    /* MIDI first, sequencer second: either release order must preserve the survivor. */
    midi_test_reset(); p = &trk[0]; p->p[P_VOICE] = V_POLY; p->p[P_CHRD] = CH_OFF;
    queued(0x90, 60, 100, 1);
    seq_step(p, &step, 0, div_samples((uint32_t)p->p[P_SDIV]), 0);
    queued(0x80, 60, 0, 1);
    bad += check("MIDI note-off preserves the same pitch still owned by the sequencer",
                 p->seq_n == 1u && gate_note(p, 60));
    seq_release(p);
    bad += check("sequencer release ends the pitch after MIDI has released it", !gate_note(p, 60));

    /* Sequencer first, MIDI second. */
    midi_test_reset(); p = &trk[0]; p->p[P_VOICE] = V_POLY; p->p[P_CHRD] = CH_OFF;
    seq_step(p, &step, 0, div_samples((uint32_t)p->p[P_SDIV]), 0);
    queued(0x90, 60, 100, 1);
    seq_release(p);
    bad += check("sequencer release preserves the same pitch still owned by MIDI",
                 !p->seq_n && gate_note(p, 60));
    queued(0x80, 60, 0, 1);
    bad += check("MIDI release ends the pitch after the sequencer has released it", !gate_note(p, 60));

    /* A physical keyboard key is an independent owner too. */
    midi_test_reset(); p = &trk[0]; p->p[P_VOICE] = V_POLY; p->p[P_CHRD] = CH_OFF;
    step.note[0] = kb_note[0];
    seq_step(p, &step, 0, div_samples((uint32_t)p->p[P_SDIV]), 0);
    fm1_in.notes = 1u; events_block(CTL);
    fm1_in.notes = 0u; events_block(CTL);
    bad += check("keyboard release preserves the same pitch still owned by the sequencer",
                 p->seq_n == 1u && gate_note(p, step.note[0]));
    seq_release(p);
    bad += check("sequencer release ends the pitch after keyboard has released it",
                 !gate_note(p, step.note[0]));

    /* An ARP note can share a pitch with a sequencer step. */
    arp_latch(1); (void)arp_ext_run(10);
    p = &trk[0]; step.note[0] = 72;
    seq_step(p, &step, 0, div_samples((uint32_t)p->p[P_SDIV]), 0);
    arp_off(p);
    bad += check("ARP release preserves the same pitch still owned by the sequencer",
                 p->seq_n == 1u && gate_note(p, 72));
    seq_release(p);
    bad += check("sequencer release ends the pitch after ARP has released it", !gate_note(p, 72));

    /* MIDI already owns the pitch: a later keyboard press must not add a
     * second ARP physical owner, or leave arp_phys stuck after release. */
    midi_test_reset(); p = &trk[0]; p->p[P_VOICE] = V_POLY; p->p[P_CHRD] = CH_OFF;
    p->p[P_AMODE] = 1;
    queued(0x90, kb_note[0], 100, 1);
    fm1_in.notes = 1u; events_block(CTL);
    bad += check("keyboard sharing a MIDI-held ARP pitch does not double-count its physical owner",
                 p->arp_phys == 1u && p->nheld == 1u);
    fm1_in.notes = 0u; events_block(CTL);
    bad += check("keyboard release leaves the MIDI-owned ARP pitch intact",
                 p->arp_phys == 1u && p->nheld == 1u);
    queued(0x80, kb_note[0], 0, 1);
    bad += check("last MIDI release clears the shared ARP physical owner",
                 p->arp_phys == 0u && p->nheld == 0u);

    return bad;
}
static int cc123_source_isolation_test(void)
{
    int bad = 0;
    track_t *t;
    midi_test_reset();
    t = &trk[0];
    t->p[P_VOICE] = V_POLY;
    {
        step_t seq = (step_t){{72}, 1, ST_NOTE, 0, 100};
        seq_step(t, &seq, 0, div_samples((uint32_t)t->p[P_SDIV]), 0);
    }
    bad += check("sequencer source is sounding before CC123", t->seq_n == 1u && gate_note(t, 72));
    queued(0x90, 50, 100, 1);
    queued(0xB0, 123, 0, 1);
    bad += check("CC123 releases its active MIDI note without clearing the sequencer voice",
                 !gate_note(t, 50) && t->seq_n == 1u && gate_note(t, 72));

    midi_test_reset();
    t = &trk[0];
    t->p[P_VOICE] = V_POLY; t->p[P_CHRD] = CH_OFF;
    queued(0x90, 50, 100, 1);              /* MIDI note begins before ARP is enabled */
    song.g[G_CLOCK] = 1;
    t->p[P_AMODE] = 1; t->p[P_AHOLD] = 1; t->p[P_ARATE] = 2;
    t->p[P_AGATE] = 120; t->p[P_AOCT] = 2;
    events_block(CTL);
    (void)arp_ext_run(10);
    bad += check("ARP HOLD and an independent MIDI note are sounding before CC123",
                 t->arp_note == 72 && gate_note(t, 72) && gate_note(t, 50) && midi_notes[0][50]);
    queued(0xB0, 123, 0, 1);
    bad += check("CC123 releases its active MIDI note without clearing the latched ARP voice",
                 !gate_note(t, 50) && !midi_notes[0][50] && t->arp_note == 72 &&
                 gate_note(t, 72) && t->nheld == 1u);

    /* Two MIDI channels may target the same Rings part and hold one pitch.
     * CC123 is channel-scoped: it must release only the issuing channel's
     * owner, leaving the other channel's hold and the shared voice intact. */
    midi_test_reset();
    song.g[G_ROUTE] = 1;
    t = &trk[0];
    queued(0x94, 60, 100, 1);
    queued(0x95, 60, 100, 2);
    bad += check("two MIDI channels independently own the same Rings pitch before CC123",
                 midi_owners[0] == 2u && midi_notes[4][60] == 1u &&
                 midi_notes[5][60] == 1u && gate_note(t, 60));
    queued(0xB4, 123, 0, 1);
    bad += check("CC123 releases only its channel and preserves the other channel's shared pitch",
                 midi_owners[0] == 1u && !midi_notes[4][60] &&
                 midi_notes[5][60] == 1u && gate_note(t, 60));
    queued(0x85, 60, 0, 2);
    bad += check("the remaining channel's note-off ends the shared pitch",
                 midi_owners[0] == 0u && !midi_notes[5][60] && !gate_note(t, 60));

    /* CC123 with sustain affects only that channel's owner. Pedal-up later
     * releases that saved owner without disturbing the other channel. */
    midi_test_reset();
    song.g[G_ROUTE] = 1;
    t = &trk[0];
    queued(0x94, 62, 100, 1);
    queued(0x95, 62, 100, 2);
    queued(0xB4, 64, 127, 1);
    queued(0xB4, 123, 0, 1);
    bad += check("CC123 honours channel-local sustain while retaining the other channel owner",
                 midi_owners[0] == 2u &&
                 midi_notes[4][62] == (1u | MIDI_PEDAL_NOTE) &&
                 midi_notes[5][62] == 1u && gate_note(t, 62));
    queued(0xB4, 64, 0, 1);
    bad += check("pedal-up releases only the CC123 channel's deferred owner",
                 midi_owners[0] == 1u && !midi_notes[4][62] &&
                 midi_notes[5][62] == 1u && gate_note(t, 62));
    queued(0x85, 62, 0, 2);
    bad += check("other channel remains independently releasable after pedal-up",
                 midi_owners[0] == 0u && !midi_notes[5][62] && !gate_note(t, 62));
    return bad;
}
/* USB-MIDI back-pressure: full 64-byte bulk packets (16 events) faster than the audio ISR drains the ring are
 * left in the endpoint (NAK) instead of overflowing it, which would panic every sounding note */
static int cc121_source_isolation_test(void)
{
    int bad = 0;
    midi_test_reset();
    song.g[G_ROUTE] = 1;
    track_t *t = &trk[0];

    /* Reset All Controllers must release only this channel's pedal-held owner. */
    queued(0x94, 64, 100, 1);
    queued(0x95, 64, 100, 2);
    queued(0xB4, 64, 127, 1);
    queued(0x84, 64, 0, 1);
    bad += check("CC121 setup: channel 4 is pedal-held while channel 5 independently holds the same pitch",
                 midi_owners[0] == 2u &&
                 midi_notes[4][64] == (1u | MIDI_PEDAL_NOTE) &&
                 midi_notes[5][64] == 1u && gate_note(t, 64));

    queued(0xB4, 121, 0, 1);
    bad += check("CC121 releases only the issuing channel's pedal-held owner",
                 midi_owners[0] == 1u && !midi_notes[4][64] &&
                 midi_notes[5][64] == 1u && gate_note(t, 64));

    queued(0x85, 64, 0, 2);
    bad += check("the other channel remains independently releasable after CC121",
                 midi_owners[0] == 0u && !midi_notes[5][64] && !gate_note(t, 64));
    return bad;
}
static int usb_burst_test(void)
{
    int bad = 0; uint8_t pkt[64]; uint32_t e, k, taken = 0;
    midi_test_reset();
    queued(0x90, 48, 100, 1);
    for (e = 0; e < 16; e++) {                       /* CC7 = 100 on 16 channels */
        pkt[4 * e] = 0x0B; pkt[4 * e + 1] = (uint8_t)(0xB0 | e); pkt[4 * e + 2] = 7; pkt[4 * e + 3] = 100;
    }
    for (k = 0; k < 5; k++)                          /* 5 polls at 2 kHz before the next half drains */
        taken += (uint32_t)ep1_take(pkt, sizeof pkt);
    bad += check("a USB burst fills the MIDI ring without overflowing it", taken == 3u && !midi_in_overflow && mi_w - mi_r == 48u);
    bad += check("the packet that does not fit is refused (left for the next poll)", !ep1_take(pkt, sizeof pkt) && mi_w - mi_r == 48u);
    for (e = 0; e < 8; e++)                          /* TRS MIDI meanwhile: its 8 slots are free */
        midi_in_event(0x0Bu | 0xB1u << 8 | 1u << 16 | e << 24);
    bad += check("TRS MIDI into a ring full of USB still fits (no overflow)", !midi_in_overflow && mi_w - mi_r == 56u);
    events_block(CTL);
    bad += check("the ring drains with no panic: the held note keeps sounding", gate_note(&trk[0], 48) && mi_r == mi_w);
    bad += check("the refused packet is taken once the ring has room", ep1_take(pkt, sizeof pkt) && mi_w - mi_r == 16u);
    events_block(CTL);
    bad += check("the held note survives all 88 events", gate_note(&trk[0], 48) && !midi_in_overflow);
    for (k = 0; k < 3; k++) ep1_take(pkt, sizeof pkt);
    midi_in_event(0x09u | 0x90u << 8 | 50u << 16 | 100u << 24);   /* one more event: 49 used, 15 free */
    bad += check("free space below one packet refuses a whole packet", !ep1_take(pkt, sizeof pkt) && !midi_in_overflow);
    events_block(CTL);
    return bad;
}
/* MENU > MIDI > MIDI IN (ROUT; up to 1.1.5 GLO > SYSTEM, #68): CH1-4 listens to channels 1..4 only, channels 5..16 are free for other instruments
 * (notes, bend, CCs, aftertouch, panic and reset all ignored, from USB and TRS); SEL plays the selected track
 * from every channel; a switch to CH1-4 lets go of what channels 5..16 held */
static int any_gate(void)
{
    for (uint32_t i = 0; i < NTRK * NVOICE; i++) if (trk[i / NVOICE].v[i % NVOICE].active && trk[i / NVOICE].v[i % NVOICE].gate) return 1;
    return 0;
}
static int route_test(void)
{
    int bad = 0;
    uint32_t ch, src, owned = 0;
    midi_test_reset();
    song.sel = PROJ_TRACK_RINGS;
    set_engine_of(&trk[3], 0u);                 /* exercise Drums as a pitched test voice */
    bad += check("ROUT defaults to CH1-4", song.g[G_ROUTE] == 0);
    for (src = 1; src <= 2u; src++)
        for (ch = 4; ch < 16u; ch++)
            queued(0x90u | ch, 60u + ch, 100, src);
    for (ch = 4; ch < 16u; ch++)
        owned |= midi_notes[ch][60u + ch];
    bad += check("CH1-4: channels 5..16 (USB and TRS) are ignored",
                 !any_gate() && !owned && !midi_owners[1] && !midi_owners[2]);
    queued(0x90, 60, 100, 1); queued(0x93, 63, 100, 2);
    queued(0x91, 61, 100, 1); queued(0x92, 62, 100, 2);
    bad += check("CH1-4: channel 1 plays Rings, channel 4 plays Drums, channels 2 and 3 are ignored",
                 gate_note(&trk[0], 60) && gate_note(&trk[3], 63) &&
                 !gate_note(&trk[1], 61) && !gate_note(&trk[2], 62) &&
                 midi_notes[0][60] == 1u && midi_notes[3][63] == 4u &&
                 !midi_notes[1][61] && !midi_notes[2][62]);
    queued(0xE0, 127, 127, 1); queued(0xE1, 0, 127, 2); queued(0xE2, 127, 127, 1);
    bad += check("CH1-4: bend reaches Rings only; retired channels do not bend a part",
                 midi_bend_target[0] == 512 && !midi_bend_target[1] && !midi_bend_target[2] &&
                 !midi_ch[1].bend && !midi_ch[2].bend);
    queued(0xB0, 1, 99, 1); queued(0xB1, 11, 10, 2); queued(0xD2, 77, 0, 1);
    bad += check("CH1-4: modulation and aftertouch on retired channels are ignored",
                 trk[0].mw == 99 && !trk[1].ex_off && !trk[2].at);
    queued(0xB1, 64, 127, 1); queued(0x81, 61, 0, 1);
    bad += check("CH1-4: a retired channel cannot sustain a note", !midi_notes[1][61]);
    queued(0xB0, 120, 0, 1); queued(0xB0, 123, 0, 1);
    bad += check("CH1-4: panic on Rings releases its note without affecting Drums",
                 !gate_note(&trk[0], 60) && gate_note(&trk[3], 63) &&
                 !midi_owners[0] && midi_owners[3] == 1u);
    queued(0xB3, 123, 0, 2);
    bad += check("CH1-4: Drums has independent note ownership and panic",
                 !gate_note(&trk[3], 63) && !midi_owners[3]);

    midi_test_reset();
    song.sel = PROJ_TRACK_DRUMS;
    song.g[G_ROUTE] = ROUTE_SEL;
    set_engine_of(&trk[3], 0u);
    trk[3].p[P_VOICE] = V_POLY;
    events_block(CTL);
    for (ch = 0; ch < 16u; ch += 4u)
        queued(0x90u | ch, 70u + ch, 100, 1);
    bad += check("SEL: every channel plays the selected live Drums part",
                 gate_note(&trk[3], 70) && gate_note(&trk[3], 74) &&
                 gate_note(&trk[3], 78) && gate_note(&trk[3], 82) &&
                 midi_owners[3] == 4u && !midi_owners[1] && !midi_owners[2]);
    queued(0xE9, 127, 127, 1); queued(0xB5, 1, 66, 2); queued(0xD4, 33, 0, 1);
    bad += check("SEL: bend, modulation and aftertouch follow the selected live part",
                 midi_bend_target[3] == 512 && trk[3].mw == 66 && trk[3].at == 33);
    queued(0xB4, 64, 127, 1); queued(0x84, 74, 0, 2);
    bad += check("SEL: sustain holds a note on the selected live part",
                 gate_note(&trk[3], 74) && (midi_notes[4][74] & MIDI_PEDAL_NOTE));
    song.g[G_ROUTE] = 0;
    events_block(CTL);
    bad += check("SEL -> CH1-4 releases non-routed notes and clears their pedal/bend state",
                 !midi_owners[3] && !gate_note(&trk[3], 74) &&
                 !midi_notes[4][74] && !midi_ch[4].pedal && !midi_bend_target[3]);

    /* A Rings-owned MIDI press must stage a normal owner release when SEL
     * changes destination, even though the legacy route transition happens
     * before the next MIDI message is drained. */
    midi_test_reset();
    song.sel = PROJ_TRACK_RINGS;
    song.g[G_ROUTE] = ROUTE_SEL;
    events_block(CTL);
    queued(0x94, 60, 100, 1);
    song.sel = PROJ_TRACK_DRUMS;
    events_block(CTL);
    bad += check("SEL destination change stages the Rings MIDI owner's saved release",
                 !midi_owners[0] && !gate_note(&trk[0], 60) &&
                 !midi_notes[4][60]);
#if FELUCCA_RIC_RINGS_ONLY
    bad += check("diagnostic route change stages the original channel/note MIDI owner OFF",
                 ric_rings_event_transaction_storage.midi.count == 1u &&
                 ric_rings_event_transaction_storage.midi.groups[0].kind == RIC_RINGS_NOTE_OFF &&
                 ric_rings_event_transaction_storage.midi.groups[0].owner_id == ric_rings_midi_owner_id(4u, 60u) &&
                 ric_rings_event_transaction_storage.validated);
#endif
    return bad;
}
static int clock_same_block_transport(void)
{
    int bad = 0;
    uint32_t i;
    clock_setup(1);
    /* Queue Start, seven clocks, Stop, Continue and seven more clocks before
     * one audio-block drain. Stop must commit the phase before it; Continue
     * must resume from that phase rather than discard it. */
    fm1_ms = 10u;
    midi_enqueue(0xFu | 0xFAu << 8, 1u);
    for (i = 0; i < 7u; i++) {
        fm1_ms = 10u + i * 21u;
        midi_enqueue(0xFu | 0xF8u << 8, 1u);
    }
    fm1_ms = 150u;
    midi_enqueue(0xFu | 0xFCu << 8, 1u);
    fm1_ms = 170u;
    midi_enqueue(0xFu | 0xFBu << 8, 1u);
    for (i = 0; i < 7u; i++) {
        fm1_ms = 170u + i * 21u;
        midi_enqueue(0xFu | 0xF8u << 8, 1u);
    }
    fm1_ms = 296u;
    events_block(CTL);
    bad += check("one-block Start/Stop/Continue retains both pre- and post-Stop clock progress",
                 song.playing && trk[0].seq_idx >= 2u);
    return bad;
}
static int clock_metronome_start_continue(void)
{
    int bad = 0;
    uint32_t phase, step;
    clock_setup(1);
    click_mode = CLICK_ON;

    clock_packet(1, 0xFA, 10u);
    bad += check("external MIDI Start consumes the metronome downbeat marker",
                 song.playing && clk_pos == 0u && clk_step == 0u && click_req == 2u);

    clock_to(1, 31u, 7u);
    bad += check("external MIDI clocks advance the metronome's fractional beat phase",
                 clk_pos != 0u || clk_step != 0u);

    /* Render the interpolated clock phase up to the Stop event timestamp. */
    fm1_ms = 180u;
    events_block(CTL);
    phase = clk_pos;
    step = clk_step;
    clock_packet(1, 0xFC, 180u);
    bad += check("external MIDI Stop freezes the metronome phase",
                 !song.playing && clk_pos == phase && clk_step == step);

    clock_packet(1, 0xFB, 200u);
    bad += check("external MIDI Continue resumes without resetting metronome phase",
                 song.playing && clk_pos == phase && clk_step == step);
    return bad;
}
/* Fixed four-channel blocks retain their legacy channel slots, but only Rings (slot 1)
 * and Drums (slot 4) are live destinations. Retired slots 2 and 3 must stay silent. */
static uint32_t out_last(void) { return mo_w != mo_r ? midi_out_q[(mo_w - 1u) % MQ] : 0u; }
static int route_block_test(void)
{
    static const char *const NAME[6] = {"CH1-4", "SEL", "CH5-8", "CH9-12", "CH13-16", "TRACK"};
    int bad = 0, ok = 1;
    uint32_t r, ch;
    ok = GP[G_ROUTE].max == 5 && GP[G_ROUTE].def == 0 && ROUTE_TRACK == 5;
    for (r = 0; r < 6u; r++) ok &= str_eq(GP[G_ROUTE].names[r], NAME[r]);
    bad += check("ROUT retains the legacy six routing choices", ok);
    for (r = 2; r <= 4u; r++) {
        uint32_t b = (r - 1u) * 4u;
        midi_test_reset();
        song.sel = PROJ_TRACK_RINGS;
        song.g[G_ROUTE] = (int16_t)r;
        set_engine_of(&trk[3], 0u);
        events_block(CTL);
        ok = midi_base() == (int32_t)b;
        for (ch = 0; ch < 16u; ch++) {
            uint32_t n = 40u + ch;
            queued(0x90u | ch, n, 100, 1);
            ok &= gate_note(&trk[0], n) == (ch == b);
            ok &= gate_note(&trk[3], n) == (ch == b + 3u);
            ok &= !gate_note(&trk[1], n) && !gate_note(&trk[2], n);
        }
        queued(0xE0u | b, 127, 127, 1);
        queued(0xB0u | b, 7, 5, 1);
        queued(0xB0u | b, 1, 44, 1);
        ok &= midi_bend_target[0] == 512 && trk[0].p[P_LEVEL] == 5 && trk[0].mw == 44;
        queued(0xB0u | ((b + 1u) & 15u), 7, 9, 1);
        ok &= trk[1].p[P_LEVEL] != 9 && trk[2].p[P_LEVEL] != 9;
        bad += check(r == 2u ? "ROUT CH5-8: only channel 5 -> Rings and channel 8 -> Drums" :
                     r == 3u ? "ROUT CH9-12: only channel 9 -> Rings and channel 12 -> Drums" :
                               "ROUT CH13-16: only channel 13 -> Rings and channel 16 -> Drums", ok);
    }
    /* Changing fixed blocks releases the old block's notes, including pedal-held notes. */
    midi_test_reset();
    song.g[G_ROUTE] = 2;
    song.sel = PROJ_TRACK_RINGS;
    set_engine_of(&trk[3], 0u);
    events_block(CTL);
    queued(0x94, 60, 100, 1);                  /* channel 5 -> Rings */
    queued(0xB7, 64, 127, 1);
    queued(0x97, 62, 100, 1); queued(0x87, 62, 0, 1); /* channel 8 -> Drums */
    ok = gate_note(&trk[0], 60) && gate_note(&trk[3], 62);
    song.g[G_ROUTE] = 3;
    events_block(CTL);
    ok &= !gate_note(&trk[0], 60) && !gate_note(&trk[3], 62) &&
          !midi_owners[0] && !midi_owners[3] && !midi_ch[4].bend && !midi_ch[7].pedal;
    bad += check("Switching MIDI blocks releases both live parts and their controller state", ok);
    /* External clock is global and remains independent of the selected MIDI note block. */
    clock_setup(1); song.g[G_ROUTE] = 4; events_block(CTL);
    clock_packet(1, 0xFA, 2); clock_to(1, 2, 7);
    ok = song.playing && trk[0].seq_idx == 1u;
    clock_packet(1, 0xFC, 133);
    ok &= !song.playing;
    song.g[G_CLOCK] = 0; events_block(CTL);
    bad += check("External clock still runs with ROUT CH13-16", ok);
    /* MIDI out uses the selected live part's legacy slot in each four-channel block. */
    usb.config = 1;
    ok = 1;
    for (r = 0; r <= 4u; r++) {
        uint32_t want = (r >= 2u ? (r - 1u) * 4u : 0u) + PROJ_TRACK_DRUMS;
        midi_test_reset();
        song.g[G_ROUTE] = (int16_t)r;
        song.sel = PROJ_TRACK_DRUMS;
        mo_r = mo_w;
        events_block(CTL);
        fm1_in.notes = 1u << 7; events_block(CTL);
        ok &= ((out_last() >> 8) & 0xFFu) == (0x90u | want);
        fm1_in.notes = 0; events_block(CTL);
        ok &= ((out_last() >> 8) & 0xFFu) == (0x80u | want);
    }
    usb.config = 0; mo_r = mo_w;
    song.g[G_ROUTE] = 0; song.sel = PROJ_TRACK_RINGS; events_block(CTL);
    bad += check("MIDI out follows the selected Drums slot in every routing block", ok);
    return bad;
}

/* MIDI IN TRACK retains four saved channel settings, but retired project tracks are not destinations. */
static void tch(uint32_t k, uint32_t ch) { menu_put(MI_TCH1 + k, ch); events_block(CTL); }
static void pc(uint32_t ch, uint32_t prog) { queued(0xC0u | ch, prog, 0, 1); }
static int route_track_test(void)
{
    int bad = 0, ok;
    uint32_t ch, i, r;
    midi_test_reset();
    ok = mch_get(0) == 0u && mch_get(1) == 1u && mch_get(2) == 2u && mch_get(3) == 3u &&
         !song.mch[0] && !song.mch[3];
    ok &= menu_n(MI_TCH1) == 18u && str_eq(menu_vname(MI_TCH1, 0), "1") &&
          str_eq(menu_vname(MI_TCH1, 15), "16") &&
          str_eq(menu_vname(MI_TCH1, MCH_OMNI), "OMNI") &&
          str_eq(menu_vname(MI_TCH1, MCH_OFF), "OFF") &&
          str_eq(MI_NAME[MI_TCH1], "T1 CHANNEL") && str_eq(MI_NAME[MI_TCH4], "T4 CHANNEL") &&
          MI_TAB[MI_TCH3] == MTAB_MIDI && menu_get(MI_TCH2) == 1u &&
          MI_PROJECT(MI_TCH1) && MI_PROJECT(MI_TCH4) && !MI_PROJECT(MI_LCLEAR);
    bad += check("TRACK keeps four legacy channel settings in the project menu", ok);

    /* Defaults preserve channel numbers, while only the Rings and Drums slots receive notes. */
    for (r = 0; r < 2u; r++) {
        midi_test_reset();
        song.sel = PROJ_TRACK_RINGS;
        song.g[G_ROUTE] = r ? ROUTE_TRACK : 0;
        set_engine_of(&trk[3], 0u);
        events_block(CTL);
        ok = 1;
        for (ch = 0; ch < 16u; ch++) {
            uint32_t n = 40u + ch;
            queued(0x90u | ch, n, 100, 1);
            ok &= gate_note(&trk[0], n) == (ch == 0u);
            ok &= gate_note(&trk[3], n) == (ch == 3u);
            ok &= !gate_note(&trk[1], n) && !gate_note(&trk[2], n);
            ok &= midi_slot(ch) == (ch == 0u ? 0 : ch == 3u ? 3 : -1);
        }
        bad += check(r ? "TRACK defaults: channel 1 -> Rings, channel 4 -> Drums; retired channels ignored" :
                         "CH1-4 matches TRACK defaults for the two live parts", ok);
    }

    /* Custom live channels: T1 on 10 and T4 on 2; retired T2/T3 OMNI settings are inert. */
    midi_test_reset();
    song.sel = PROJ_TRACK_DRUMS;
    song.g[G_ROUTE] = ROUTE_TRACK;
    set_engine_of(&trk[3], 0u);
    events_block(CTL);
    tch(0, 9); tch(1, MCH_OMNI); tch(2, MCH_OMNI); tch(3, 1);
    ok = mch_get(0) == 9u && mch_get(3) == 1u &&
         midi_slot(9) == 0 && midi_slot(1) == 3 &&
         midi_slot(0) == -1 && midi_slot(4) == -1 && midi_slot(15) == -1;
    queued(0x99, 50, 100, 1); queued(0x91, 51, 100, 2);
    queued(0x90, 52, 100, 1); queued(0x9F, 53, 100, 1);
    ok &= gate_note(&trk[0], 50) && gate_note(&trk[3], 51) &&
          !gate_note(&trk[1], 52) && !gate_note(&trk[2], 53);
    bad += check("TRACK routes custom T1/T4 channels and ignores retired T2/T3, including OMNI", ok);

    queued(0xE9, 127, 127, 1); queued(0xB9, 1, 77, 1); queued(0xD9, 66, 0, 1);
    queued(0xB9, 7, 0, 1);
    ok = midi_bend_target[0] == 512 && trk[0].mw == 77 && trk[0].at == 66 &&
         trk[0].p[P_LEVEL] == 0 && trk[3].p[P_LEVEL] != 0;
    queued(0xB1, 7, 127, 1);
    ok &= trk[3].p[P_LEVEL] == TP[P_LEVEL].max;
    queued(0xB9, 123, 0, 1);
    ok &= !gate_note(&trk[0], 50) && gate_note(&trk[3], 51);
    bad += check("TRACK bend, CC1, aftertouch, CC map and panic follow the live track's channel", ok);

    /* A learned CC can target Drums (legacy slot 4); a retired-track mapping is rejected. */
    {
        uint32_t e = 20u | PROJ_TRACK_DRUMS << 7 | (P_PAN + 1u) << 9;
        uint8_t keep[2] = {ml_tab[0], ml_tab[1]};
        ml_tab[0] = (uint8_t)e; ml_tab[1] = (uint8_t)(e >> 8);
        trk[3].p[P_PAN] = 0;
        queued(0xB1, 20, 127, 1);
        ok = trk[3].p[P_PAN] == TP[P_PAN].max && trk[0].p[P_PAN] == 0;
        queued(0xBF, 20, 0, 1);
        ok &= trk[3].p[P_PAN] == TP[P_PAN].max;
        ml_tab[0] = (uint8_t)(20u | 2u << 7 | (P_PAN + 1u) << 9);
        ml_tab[1] = (uint8_t)((20u | 2u << 7 | (P_PAN + 1u) << 9) >> 8);
        queued(0xB1, 20, 0, 1);
        ok &= trk[2].p[P_PAN] == 0;
        ml_tab[0] = keep[0]; ml_tab[1] = keep[1];
        bad += check("TRACK learned CC maps work on Drums and cannot target retired tracks", ok);
    }

    /* If both live parts claim one channel, the first live track wins. */
    tch(3, 9);
    queued(0x99, 55, 100, 1);
    ok = gate_note(&trk[0], 55) && !gate_note(&trk[3], 55) && midi_slot(9) == 0;
    bad += check("TRACK duplicate live channel resolves to the first live part", ok);

    /* A live channel change releases its old notes, sustain and bend. */
    midi_test_reset();
    song.g[G_ROUTE] = ROUTE_TRACK;
    events_block(CTL);
    tch(0, 9);
    trk[0].p[P_VOICE] = V_POLY;                       /* keep both held Rings notes sounding in this fixture */
    queued(0x99, 60, 100, 1); queued(0xB9, 64, 127, 1);
    queued(0x99, 62, 100, 1); queued(0x89, 62, 0, 1); queued(0xE9, 127, 127, 1);
    ok = gate_note(&trk[0], 60) && gate_note(&trk[0], 62) && midi_bend_target[0] == 512;
    tch(0, 10);
    events_block(CTL);                                    /* apply TRACK's new destination before checking note cleanup */
    ok &= !gate_note(&trk[0], 60) && !gate_note(&trk[0], 62) &&
          !midi_owners[0] && !midi_ch[9].pedal && !midi_ch[9].bend && !midi_bend_target[0] &&
          midi_slot(9) == -1 && midi_slot(10) == 0;
    queued(0x9A, 64, 100, 1); queued(0x99, 65, 100, 1);
    ok &= gate_note(&trk[0], 64) && !gate_note(&trk[0], 65);
    queued(0x8A, 64, 0, 1);
    ok &= !any_gate();
    bad += check("TRACK channel change releases held notes and resets old controller state", ok);

    /* TRACK <-> fixed block routing still addresses Rings and Drums by their legacy slots. */
    midi_test_reset();
    song.g[G_ROUTE] = ROUTE_TRACK;
    song.sel = PROJ_TRACK_RINGS;
    set_engine_of(&trk[3], 0u);
    events_block(CTL);
    tch(3, 9);
    queued(0x99, 60, 100, 1);
    song.g[G_ROUTE] = 2; events_block(CTL);
    ok = !gate_note(&trk[3], 60) && !midi_owners[3];
    queued(0x94, 62, 100, 1); queued(0x97, 63, 100, 1);
    ok &= gate_note(&trk[0], 62) && gate_note(&trk[3], 63);
    song.g[G_ROUTE] = ROUTE_TRACK; events_block(CTL);
    ok &= !gate_note(&trk[0], 62) && !gate_note(&trk[3], 63);
    bad += check("TRACK to CH5-8 and back releases stale notes while retaining two live destinations", ok);

    /* Program Change is accepted only on the assigned live channel. */
    midi_test_reset();
    song.g[G_ROUTE] = ROUTE_TRACK;
    events_block(CTL);
    set_engine_of(&trk[0], 0u); set_engine_of(&trk[3], 0u);
    tch(0, 9); tch(3, 1); tch(1, MCH_OFF); tch(2, MCH_OFF);
    pc(9, 3); pc(1, 4); pc(15, 5);
    ok = ui.mpc[0] == (0x80u | 3u) && ui.mpc[3] == (0x80u | 4u) &&
         !ui.mpc[1] && !ui.mpc[2];
    frame();
    ok &= trk[0].preset == 3 && trk[3].preset == 4;
    bad += check("TRACK Program Change loads Rings/Drums only on their assigned channels", ok);

    /* MIDI out follows the selected live part's slot in each four-channel block. */
    usb.config = 1;
    ok = 1;
    for (r = 0; r <= 4u; r++) {
        uint32_t want = (r >= 2u ? (r - 1u) * 4u : 0u) + PROJ_TRACK_DRUMS;
        midi_test_reset();
        song.g[G_ROUTE] = (int16_t)r;
        song.sel = PROJ_TRACK_DRUMS;
        mo_r = mo_w; events_block(CTL);
        fm1_in.notes = 1u << 7; events_block(CTL);
        ok &= ((out_last() >> 8) & 0xFFu) == (0x90u | want);
        fm1_in.notes = 0; events_block(CTL);
        ok &= ((out_last() >> 8) & 0xFFu) == (0x80u | want);
    }
    usb.config = 0; mo_r = mo_w;
    song.g[G_ROUTE] = 0; song.sel = PROJ_TRACK_RINGS; events_block(CTL);
    bad += check("MIDI out sends the selected Drums part on its legacy channel slot", ok);
    return bad;
}

static int follow_test(void)
{
    int bad = 0, ok;
    midi_test_reset(); fm1_ms = 1000; frame();
    ok = menu_get(MI_MFOLLOW) == 0u && !(ui_rec_prefs & 0x80u) && str_eq(MI_NAME[MI_MFOLLOW], "AUTO SELECT") &&
         MI_TAB[MI_MFOLLOW] == MTAB_MIDI && !MI_PROJECT(MI_MFOLLOW) && PREF_MIDI_FOLLOW == (0x80u << 8);
    queued(0x93, 60, 100, 1);
    ok &= midi_seen == (1u << PROJ_TRACK_DRUMS);
    frame();
    ok &= !midi_seen && song.sel == PROJ_TRACK_RINGS && midi_lit(3) && !midi_lit(0) && msg_is("MIDI IN -> T4");
    frames(160);
    ok &= !midi_lit(3);
    bad += check("AUTO SELECT OFF (the default): a note into Drums lights its cushion, says MIDI IN -> T4, Rings stays", ok);

    menu_put(MI_MFOLLOW, 1);
    ok = (ui_rec_prefs & 0x80u) && menu_get(MI_MFOLLOW) == 1u && click_mode == CLICK_OFF;   /* (its own bit) */
    queued(0x83, 60, 0, 1); queued(0x93, 61, 100, 1); frame();
    ok &= song.sel == PROJ_TRACK_DRUMS && midi_lit(3) && !msg_is("MIDI IN -> T1");
    queued(0x90, 62, 100, 1); frame();
    ok &= song.sel == PROJ_TRACK_DRUMS;                  /* (Rings just played: held off) */
    frames(300);
    queued(0x90, 63, 100, 1); frame();
    ok &= song.sel == PROJ_TRACK_RINGS;
    bad += check("AUTO SELECT ON: Rings/Drums select; the other live part respects hold-off", ok);

    frames(300);                                         /* a chord across T1 and T4, T2 selected and quiet */
    queued(0x93, 36, 100, 1); queued(0x90, 64, 100, 1); frame();
    ok = song.sel == 0u && midi_lit(0) && midi_lit(3);
    queued(0x93, 38, 100, 1); queued(0x90, 65, 100, 1); frame();
    frames(48);
    queued(0x93, 40, 100, 1); queued(0x90, 67, 100, 1); frame();
    ok &= song.sel == 0u;
    frames(300);                                         /* T1 (selected) and T3 in one frame: the selection stays */
    queued(0x90, 69, 100, 1); queued(0x93, 69, 100, 1); frame();
    ok &= song.sel == 0u;
    bad += check("  a chord across T1 and T4: the lower selected once, no flicker; the selected track with another: stays", ok);

    frames(300);
    song.g[G_ROUTE] = ROUTE_SEL; events_block(CTL);
    queued(0x93, 50, 100, 1); frame();
    ok = song.sel == 0u && midi_lit(0);
    song.g[G_ROUTE] = ROUTE_TRACK; events_block(CTL);
    tch(3, 9);
    frames(300);
    queued(0x99, 36, 100, 1); frame();
    ok &= song.sel == 3u;
    frames(300);
    hold(B_HOME);                                        /* (the menu up: no switch) */
    queued(0x93, 48, 100, 1); frame();
    ok &= ui.menu && song.sel == 3u;
    press(B_HOME);
    menu_put(MI_MFOLLOW, 0);
    bad += check("  SEL: every note is the selected track's (no switch); TRACK: T4 on 10 selected; not with the menu up", ok);

    menu_put(MI_MFOLLOW, 1);                             /* a note in the menu or NAME: lit there, then gone */
    frames(300);
    hold(B_HOME);
    queued(0x90, 50, 100, 1); frame();
    ok = ui.menu && !midi_seen && midi_lit(0) && song.sel == 3u;
    frames(300);
    press(B_HOME);
    frames(48);
    ok &= !ui.menu && song.sel == 3u;
    name_open(NK_USER_SAVE, 5);
    queued(0x99, 50, 100, 1); frame();              /* Drums is still assigned to MIDI channel 10 in TRACK mode */
    ok &= name_on() && !midi_seen && midi_lit(3) && song.sel == 3u;
    frames(300);
    name_close();
    frames(48);
    ok &= song.sel == 3u;
    menu_put(MI_MFOLLOW, 0);
    bad += check("  a note in the menu or NAME: its light there, the flag taken; no AUTO SELECT from it later", ok);

    {   /* a step held for a lock (the DRUM grid on SEQ > STEP): the selection stays until it is let go */
        track_t *t4 = &trk[3];
        uint32_t k4;
        menu_put(MI_MFOLLOW, 1);
        song.sel = 3;
        track_defaults_steps(t4);
        t4->p[P_SLEN] = 16;
        go_home();
        open_family(FAM_SEQ);                         /* Marbles is first; press again for STEP */
        open_family(FAM_SEQ);
        frames(300);
        k4 = key_at(0, 4);
        fm1_in.notes |= 1u << k4; host_notes |= 1u << k4; frame();
        ok = grid_on() && lock_held() == (1u << 4);
        queued(0x90, 60, 100, 1); frame();               /* Rings channel while Drums is selected */
        ok &= song.sel == 3u && lock_held() == (1u << 4) && midi_lit(0);
        turn(EN_K1, 3);
        ok &= motion_lock_count(t4) == 1u && !motion_lock_count(&trk[0]);
        fm1_in.notes &= ~(1u << k4); frame();
        frames(48);
        ok &= song.sel == 3u;                            /* (the note during the lock: gone) */
        frames(300);
        queued(0x90, 62, 100, 1); frame();
        ok &= song.sel == 0u;
        menu_put(MI_MFOLLOW, 0);
        bad += check("  a step held for a lock (DRUM grid): no switch while held (the lock on its own track), the next note after", ok);
    }
    midi_test_reset();
    return bad;
}

/* #103: the standard CC map, on the track the channel plays, as a knob turn (and as AUTOMATION records one) */
static int cc_map_test(void)
{
    static const struct { uint8_t cc; uint8_t id; } COMMON[] = {
        {5, P_GLIDE}, {7, P_LEVEL}, {72, P_REL}, {73, P_ATK}, {75, P_DEC},
    };
    int bad = 0, ok = 1; uint32_t i, e; int16_t before[P_COUNT];
    midi_test_reset();
    bad += check("power-on parts: ANALOG, FM6, LOFI, DRUM", trk[0].eng_req == 0u && trk[1].eng_req == ENGI_FM6 &&
                 trk[2].eng_req == 3u && trk[3].eng_req == ENGI_DRUM);
    for (i = 0; i < NELEM(COMMON); i++) {
        queued(0xB0, COMMON[i].cc, 127, 1);
        ok &= trk[0].p[COMMON[i].id] == TP[COMMON[i].id].max;
        queued(0xB0, COMMON[i].cc, 0, 1);
        ok &= trk[0].p[COMMON[i].id] == TP[COMMON[i].id].min;
        queued(0xB0, COMMON[i].cc, 37, 1);
        ok &= trk[0].p[COMMON[i].id] == 37;
    }
    bad += check("CC5 7 72 73 75: GLIDE LEVEL REL ATK DEC, 0..127 over their range", ok);
    memcpy(before, trk[0].p, sizeof before);
    queued(0xB0, 91, 127, 1); queued(0xB0, 93, 127, 1); queued(0xB0, 94, 127, 1);
    bad += check("retired FX CCs 91 / 93 / 94 are ignored", !memcmp(before, trk[0].p, sizeof before));
    queued(0xB0, 10, 0, 1); ok = trk[0].p[P_PAN] == -64;
    queued(0xB0, 10, 127, 1); ok &= trk[0].p[P_PAN] == 63;
    queued(0xB0, 10, 64, 1); ok &= trk[0].p[P_PAN] == 0;
    bad += check("CC10 PAN: 0 left, 64 centre, 127 right", ok);
    queued(0xB0, 74, 127, 1); queued(0xB0, 71, 0, 1);
    bad += check("CC74 / CC71 on ANALOG: CUT / RES", trk[0].p[P_E4] == 127 && trk[0].p[P_E5] == 0);
    set_engine_of(&trk[0], ENGI_FM6); trk[0].engine = trk[0].eng_req;
    queued(0xB0, 74, 64, 1); queued(0xB0, 74, 127, 1);
    bad += check("CC74 on FM6 (Rings lane): MLVL, bipolar (127: +63)", trk[0].p[P_E2] == 63);
    memcpy(before, trk[0].p, sizeof before); queued(0xB0, 71, 99, 1);
    bad += check("CC71 on FM6 (no resonance): ignored", !memcmp(before, trk[0].p, sizeof before));
    set_engine_of(&trk[0], 0u); trk[0].engine = trk[0].eng_req;
    queued(0xB3, 74, 10, 1);
    bad += check("CC74 on DRUM (channel 4): TONE", trk[3].p[P_E2] == 10);
    for (e = 0, ok = 1; e < NENGINES; e++) {   /* the table names a continuous EDIT value of every engine */
        uint32_t m = MIDI_CC_ENG[e], k;
        for (k = 0; k < 2u; k++) {
            uint32_t n = (m >> (k ? 0 : 4)) & 15u;
            const param_desc_t *d = n ? &ENGINES[e]->edit[n - 1u] : 0;
            ok &= n <= 8u && (!d || (d->fmt != F_ENUM && d->max - d->min >= 24));
        }
    }
    bad += check("every engine's CC74 / CC71 target is a continuous EDIT value (or none)", ok);
    set_engine_of(&trk[0], 7u); trk[0].engine = trk[0].eng_req; /* WHEEL on the live Rings lane */
    memcpy(before, trk[0].p, sizeof before); queued(0xB0, 74, 3, 1); queued(0xB0, 71, 3, 1);
    bad += check("CC74 / CC71 on WHEEL: ignored", !memcmp(before, trk[0].p, sizeof before));
    set_engine_of(&trk[0], 0u); trk[0].engine = trk[0].eng_req;
    memcpy(before, trk[0].p, sizeof before);
    queued(0xB0, 121, 0, 1);
    bad += check("CC121 resets no mapped parameter (RP-015)", !memcmp(before, trk[0].p, sizeof before));
    queued(0xB0, 20, 99, 1); queued(0xB0, 76, 99, 1); queued(0xB0, 95, 99, 1);
    bad += check("CCs outside the map change nothing", !memcmp(before, trk[0].p, sizeof before));
    memcpy(before, trk[2].p, sizeof before);
    queued(0xB4, 7, 5, 1); queued(0xB9, 74, 5, 2); queued(0xBF, 91, 5, 1);
    ok = !memcmp(before, trk[2].p, sizeof before) && trk[0].p[P_LEVEL] != 5 && trk[3].p[P_LEVEL] != 5;
    bad += check("ROUT CH1-4: mapped CCs on channels 5..16 reach no part", ok);
    song.g[G_ROUTE] = 1; song.sel = PROJ_TRACK_DRUMS; events_block(CTL);
    queued(0xB9, 7, 5, 2);
    bad += check("ROUT SEL: channel 10's CC7 sets the selected live part's LEVEL", trk[3].p[P_LEVEL] == 5 && trk[0].p[P_LEVEL] != 5);
    song.g[G_ROUTE] = 0; song.sel = 0; events_block(CTL);

    /* AUTOMATION: the selected track armed and playing records the CC as a knob move; else it is the new base */
    midi_test_reset();
    int16_t retired_e2;
    song.rec = 1; seq_start(); events_block(CTL);
    queued(0xB0, 74, 20, 1);
    bad += check("armed and playing: CC74 records a motion event of CUT on the selected track", motion.count == 1u &&
                 motion.event[0].param == P_E4 && motion.event[0].value == 20 && (motion.event[0].place >> 6) == 0u);
    retired_e2 = trk[1].p[P_E2];
    queued(0xB1, 74, 20, 1);
    bad += check("  retired channel 2 is ignored and not recorded", motion.count == 1u && trk[1].p[P_E2] == retired_e2);
    seq_stop(); events_block(CTL);
    bad += check("  stopped: the patch's own CUT comes back", trk[0].p[P_E4] == ANALOG_PRESETS[trk[0].preset].e[4]);
    song.rec = 0;
    queued(0xB0, 74, 77, 1);
    bad += check("not armed: the CC is the new value, no event", trk[0].p[P_E4] == 77 && motion.count == 1u);
    return bad;
}
/* 1.5 (Discussion #170): MIDI LEARN. GLO + D4 on, a knob picks, a CC is learned; the map in favorites.factory[14] */
static int ml_entry(uint32_t cc, uint32_t k, uint32_t id) { return ml_cc_of(k, id) == cc + 1u; }
static int learn_test(void)
{
    int bad = 0, ok;
    uint32_t i;
    int16_t before[P_COUNT], cut, lvl;
    midi_test_reset();
    bad += check("MIDI LEARN: nothing learned at power-on (every older setting: all 0)", !ui.ml.on && !ml_count() &&
                 !ml_tab[0] && !memcmp(ml_tab, ml_tab + 1, 31));
    memcpy(before, trk[0].p, sizeof before);
    queued(0xB0, 20, 99, 1);
    bad += check("  an unlearned CC changes nothing (as before)", !memcmp(before, trk[0].p, sizeof before));

    /* on: GLO + D4 */
    lay_combo(B_GLO, white(5)); key_up(white(5)); frame();
    ok = ui.ml.on && msg_is("MIDI LEARN ON") && ui.layer == LAYER_GLO;
    ok &= ((leds_at(0) | leds_at(250)) >> white(5)) & 1u;          /* (lit: on) */
    btn_up(B_GLO); frame();
    bad += check("GLO + D4: MIDI LEARN on (the D4 cell / LED lit), the map closes with GLO", ok && ui.ml.on && !ui.layer);
    queued(0xB0, 20, 99, 1); frame();
    bad += check("  no parameter picked yet: a CC learns nothing, sets nothing", !ml_count() &&
                 !memcmp(before, trk[0].p, sizeof before));

    /* a knob picks (as it edits), a CC is learned */
    frames(300);                                                     /* (#39: the knobs quiet after a layer) */
    go_title("EDIT 2");
    cut = trk[0].p[P_E4];
    turn(EN_K1, -3);
    ok = ui.ml.pick && ui.ml.trk == 0u && ui.ml.id == P_E4 && trk[0].p[P_E4] == cut - 3 && ml_arm;
    { char b[24]; ml_line(b); ok &= str_eq(b, "T1 CUT: SEND A CC"); }
    queued(0xB0, 1, 99, 1); queued(0xB0, 64, 127, 1); queued(0xB0, 64, 0, 1); queued(0xB0, 0, 5, 1);
    frame();
    ok &= !ml_count() && ui.ml.pick;                                   /* (CC1, CC64, CC0: never learned) */
    queued(0xB0, 20, 100, 1); frame();
    ok &= ml_count() == 1u && ml_entry(20, 0, P_E4) && msg_is("CC20 -> T1 CUT") && !ui.ml.pick && !ml_arm;
    ok &= trk[0].p[P_E4] == cut - 3;                                /* (the learning CC sets nothing itself) */
    { char b[24]; ml_line(b); ok &= str_eq(b, "LEARN: TURN A KNOB"); }
    bad += check("  EDIT 2 KNOB 1 picks T1 CUT; CC1 / CC64 / CC0 are passed over; CC20 is learned", ok);
    queued(0xB0, 20, 127, 1);
    ok = trk[0].p[P_E4] == 127;
    song.g[G_ROUTE] = ROUTE_SEL; events_block(CTL);                   /* SEL keeps all channels on the selected Rings lane */
    queued(0xB2, 20, 0, 1);
    ok &= trk[0].p[P_E4] == 0;
    song.g[G_ROUTE] = 0; events_block(CTL);
    turn(EN_K1, 1);
    { char b[24]; ml_line(b); ok &= str_eq(b, "T1 CUT = CC20"); }
    bad += check("  CC20 sets T1 CUT on any channel ROUT hears; the knob again shows its CC", ok);
    song.g[G_ROUTE] = 0; queued(0xB9, 20, 64, 1);
    bad += check("  ROUT CH1-4: CC20 on channel 10 is ignored as before", trk[0].p[P_E4] == 1);

    /* the standard map: a learned CC no longer reaches it; GLO's knobs pick a track's LEVEL */
    btn_down(B_GLO); frame();
    turn(EN_K2, 2);                                   /* GLO KNOB 2 picks Drums LEVEL (live part 2) */
    ok = ui.ml.pick && ui.ml.trk == PROJ_TRACK_DRUMS && ui.ml.id == P_LEVEL;
    btn_up(B_GLO); frames(300);
    queued(0xB3, 74, 10, 1); frame();
    ok &= ml_entry(74, PROJ_TRACK_DRUMS, P_LEVEL) && msg_is("CC74 -> T4 LVL");
    cut = trk[0].p[P_E4];
    queued(0xB3, 74, 127, 1);
    ok &= trk[3].p[P_LEVEL] == TP[P_LEVEL].max && trk[0].p[P_E4] == cut;
    bad += check("  GLO + KNOB 2 picks Drums LEVEL; CC74 learned: T4 LEVEL, no more Rings CUT (the standard map)", ok);

    /* one CC one parameter, a parameter one CC */
    go_title("EDIT 2");
    turn(EN_K1, 1);
    queued(0xB0, 21, 0, 1); frame();
    ok = ml_count() == 2u && ml_entry(21, 0, P_E4) && !ml_entry(20, 0, P_E4);
    queued(0xB0, 20, 99, 1);
    ok &= trk[0].p[P_E4] != 99;
    turn(EN_K2, 1);                                                  /* T1 RES */
    queued(0xB0, 21, 0, 1); frame();
    ok &= ml_count() == 2u && ml_entry(21, 0, P_E5) && !ml_cc_of(0, P_E4);
    bad += check("  learning again replaces: CUT on CC21 drops CC20; CC21 on RES drops CUT's", ok);

    /* OCT- clears the picked parameter's CC; no octave */
    turn(EN_K2, -1);
    press(B_OCTDN);
    ok = !ml_cc_of(0, P_E5) && msg_is("T1 RES CC CLEARED") && song.octave == 0 && ui.ml.on;
    press(B_OCTDN);
    ok &= msg_is("NO CC TO CLEAR") && song.octave == 0;
    memcpy(before, trk[0].p, sizeof before);
    queued(0xB0, 21, 50, 1);
    ok &= !memcmp(before, trk[0].p, sizeof before) && ml_count() == 1u;
    bad += check("  OCT- clears the picked parameter's CC (OCT- again: none), no octave", ok);

    /* review 1.5: OCT- on one parameter keeps CC16 learned elsewhere (16 = ML_N was the "no CC" mark) */
    ml_learn(16, PROJ_TRACK_DRUMS, P_LEVEL);
    ml_learn(30, 0, P_E5);
    turn(EN_K2, -1);                                                   /* T1 RES picked again */
    press(B_OCTDN);                                                    /* T1 RES picked: drops CC30 only */
    ok = ml_entry(16, PROJ_TRACK_DRUMS, P_LEVEL) && !ml_cc_of(0, P_E5) && msg_is("T1 RES CC CLEARED");
    press(B_OCTDN);
    ok &= ml_entry(16, PROJ_TRACK_DRUMS, P_LEVEL) && msg_is("NO CC TO CLEAR");
    ml_drop(16, PROJ_TRACK_DRUMS, P_COUNT);
    bad += check("  OCT- keeps CC16 learned on another parameter", ok);

    /* full: ML_N; a CC never learned */
    for (i = 0; i < ML_N; i++)
        ml_learn(40u + i, PROJ_TRACK_DRUMS, P_ATK + i);
    turn(EN_K1, 1);
    queued(0xB0, 90, 5, 1); frame();
    ok = msg_is("LEARN FULL") && ml_count() == ML_N && !ml_cc_of(0, P_E4);
    ok &= ml_learn(64, 0, P_E4) == 2u && ml_learn(1, 0, P_E4) == 2u && ml_learn(123, 0, P_E4) == 2u;
    bad += check("  16 learned: the 17th says LEARN FULL, nothing replaced; CC1 / 64 / 123 are never learned", ok);

    /* OCT+: done; a CC is no longer taken */
    press(B_OCTUP);
    ok = !ui.ml.on && msg_is("LEARN DONE") && song.octave == 0 && !ml_arm && ml_count() == ML_N;
    lvl = trk[3].p[P_LEVEL];
    queued(0xB3, 74, 0, 1);
    ok &= trk[3].p[P_LEVEL] == lvl && ml_count() == ML_N;
    press(B_OCTUP);
    ok &= song.octave == 1;
    song.octave = 0;
    bad += check("OCT+: LEARN DONE (the map stays, OCT± shift the octave again)", ok);
    lay_combo(B_GLO, white(5)); key_up(white(5)); btn_up(B_GLO); frame();
    lay_combo(B_GLO, white(5)); key_up(white(5)); btn_up(B_GLO); frame();
    bad += check("GLO + D4 twice: on, then LEARN DONE", !ui.ml.on && msg_is("LEARN DONE"));

    /* MENU > MIDI > LEARN CLEAR (1.5): OCT+ clears every learned CC */
    hold(B_HOME);
    turn(EN_ALGO, 1); turn(EN_ALGO, 1); turn(EN_ALGO, 1); for (i = MI_MIDIIN; i < MI_LCLEAR; i++) turn(EN_PRESET, 1);   /* (1.5.5: past T1..T4 CHANNEL) */
    ok = ui.menu == 1 && ui.menu_sel == MI_LCLEAR && menu_tab() == MTAB_MIDI && str_eq(MI_NAME[MI_LCLEAR], "LEARN CLEAR") &&
         ml_count() == ML_N && oct_leds() == OCT_BREATH && !menu_valued(MI_LCLEAR) && menu_valued(MI_MIDIIN);
    turn(EN_K1, 3); press(B_OCTDN);
    ok &= ml_count() == ML_N && ui.menu == 1;                           /* (knobs, OCT-: nothing) */
    press(B_OCTUP);                                                     /* (1.8: the dialog first) */
    ok &= ml_count() == ML_N && ui.confirm == CF_LEARN_CLEAR && !ui.menu;
    press(B_OCTDN);
    ok &= ml_count() == ML_N && !ui.confirm;
    hold(B_HOME);
    ok &= ui.menu == 1 && ui.menu_sel == MI_LCLEAR;
    press(B_OCTUP); press(B_OCTUP);
    ok &= !ml_count() && msg_is("LEARN CLEARED") && !ui.menu && !ui.confirm && song.octave == 0;
    memcpy(before, trk[3].p, sizeof before);
    queued(0xB0, 74, 3, 1);
    ok &= !memcmp(before, trk[3].p, sizeof before) && trk[0].p[P_E4] == 3;   /* (CC74: the standard map again) */
    hold(B_HOME); press(B_OCTUP);
    ok &= msg_is("NOTHING LEARNED") && ui.menu_sel == MI_LCLEAR;
    press(B_HOME);
    bad += check("MENU > MIDI > LEARN CLEAR: OCT+ asks (1.8), OCT- keeps, OCT+ again clears every CC (LEARN CLEARED; none: NOTHING LEARNED)", ok);

    /* the stored codes with 1.5's parameters (the INSERT 96..100, TYPE 101, ESYNC 102, P_E0 103): a common parameter
     * id + 1, below ML_E0; an engine one ML_E0 + k whatever P_E0 is; every id back as it went in */
    ok = P_E0 == 106u && P_COUNT == 114u && P_E0 < ML_E0;   /* (1.8: AFTERTOUCH's three before P_E0) */
    for (i = 0; i < P_COUNT; i++)
        ok &= ml_id(ml_code(i)) == i && (i < P_E0 ? ml_code(i) == i + 1u && ml_code(i) < ML_E0 : ml_code(i) == ML_E0 + i - P_E0);
    ok &= ml_id(0) == P_COUNT && ml_id(P_E0 + 1u) == P_COUNT && ml_id(ML_E0 - 1u) == P_COUNT;   /* (no such parameter) */
    memset(favorites.factory[14], 0, 32);
    ok &= ml_learn(30, PROJ_TRACK_RINGS, P_IMIX) == 1u &&
          ml_learn(31, PROJ_TRACK_DRUMS, P_ESYNC) == 1u &&
          ml_learn(33, PROJ_TRACK_DRUMS, P_E0 + 3u) == 1u;
    ok &= ml_get(0) == (30u | PROJ_TRACK_RINGS << 7 | (P_IMIX + 1u) << 9) &&
          ml_get(1) == (31u | PROJ_TRACK_DRUMS << 7 | (P_ESYNC + 1u) << 9) &&
          ml_get(2) == (33u | PROJ_TRACK_DRUMS << 7 | (ML_E0 + 3u) << 9);
    queued(0xB0, 30, 0, 1);
    queued(0xB3, 31, 127, 1);
    queued(0xB3, 33, 127, 1);
    ok &= trk[0].p[P_IMIX] == 0 && trk[3].p[P_ESYNC] == 1 &&
          trk[3].p[P_E0 + 3u] == param_desc_of(eng_idx(trk[3].eng_req), P_E0 + 3u)->max;
    bad += check("MIDI LEARN codes with 1.5's P_E0 103: common ids + 1 (INSERT MIX, ESYNC), engine ML_E0 + k; all ids round trip", ok);
    memset(favorites.factory[14], 0, 32);
    return bad;
}
/* 1.5.1 (#179): MIDI Program Change. The audio side only notes it (ui.mpc); the main loop loads it, as PRESETS
 * numbers the engine's sounds (aliases skipped), DRUM's kits (retired variants skipped), FM6's presets then its
 * voice bank; past the last: ignored */
static uint32_t pc_bank_k;                               /* the bank voice pc_bank_read was last asked for */
static int pc_bank_read(uint32_t k, uint8_t *pk)
{
    pc_bank_k = k;
    memcpy(pk, FM6_FACTORY[(k + 2u) % FM6_NFACTORY], FM6_PACKED);
    return 0;
}
static int pc_test(void)
{
    int bad = 0, ok;
    uint32_t e, n, k;
    int32_t last;
    track_t *t = &trk[0], was, got;
    midi_test_reset();
    set_engine_of(t, 0);                                 /* ANALOG */
    t->p[P_LEVEL] = 90; t->p[P_AMODE] = 2; t->p[P_DIST] = 55;
    t->p[P_ITYPE] = 1; t->p[P_FTYPE] = 1; t->p[P_ESYNC] = 1; t->p[P_E4] = 11;
    my_steps(t);
    was = *t;
    pc(0, 3);
    ok = !memcmp(was.p, t->p, sizeof was.p) && t->preset == was.preset && ui.mpc[0] == (0x80u | 3u) && !ui.mpc[1];
    bad += check("PC on ch 1: the audio side only notes it (track 1, program 3), nothing loaded there", ok);
    frame();
    got = *t;
    bad += check("  the main loop loads track 1's preset 3", t->preset == 3 && t->eng_req == 0 && !ui.mpc[0]);
    *t = was;
    apply_preset_to(t, 3);
    ok = !memcmp(got.p, t->p, sizeof got.p) && !memcmp(got.step, was.step, sizeof got.step);
    ok &= got.p[P_LEVEL] == 90 && got.p[P_AMODE] == 2;
    ok &= got.p[P_DIST] == (ENGINES[0]->presets[3].fx[0] ? ENGINES[0]->presets[3].fx[0] - 1 : 0);
    ok &= got.p[P_ITYPE] == TP[P_ITYPE].def && got.p[P_FTYPE] == TP[P_FTYPE].def && got.p[P_ESYNC] == TP[P_ESYNC].def;
    printf("MIDI PC PRESET DETAIL got/current preset=%u/%u kept=%d level=%d/90 amode=%d/2 dist=%d/55 itype=%d/%d ftype=%d/%d esync=%d/%d steps=%d\\n", got.preset, t->preset, memcmp(got.p,t->p,sizeof got.p)==0, got.p[P_LEVEL], got.p[P_AMODE], got.p[P_DIST], got.p[P_ITYPE], TP[P_ITYPE].def, got.p[P_FTYPE], TP[P_FTYPE].def, got.p[P_ESYNC], TP[P_ESYNC].def, memcmp(got.step,was.step,sizeof got.step)==0);
    for (uint32_t z=0; z<P_COUNT; z++) if (got.p[z]!=t->p[z]) printf("  p[%u] got=%d direct=%d\\n", z, got.p[z], t->p[z]);
    bad += check("  as PRESETS loads it: steps, LEVEL, ARP kept; DIST, INSERT, TYPE, ESYNC the preset's", ok);

    /* a run of them: the last wins, one undo */
    midi_test_reset();
    set_engine_of(t, 0);
    undo.keep = 0;                                       /* (the PCs' own undo copy) */
    was = *t;
    pc(0, 2); pc(0, 5);
    frame();
    ok = t->preset == 5;
    pc(0, 1); frame();
    ok &= t->preset == 1;
    hold(B_SAVE);
    ok &= same_sound(t, &was) && msg_is("UNDO/REDO T1 SOUND");
    bad += check("  two before a frame: the last loads; a run of PCs is one undo (SAVE held: the sound before)", ok);

    /* the editor: a RELOAD for the selected Rings part only */
    set_engine_of(&trk[3], 0);
    sync_reload = 0;
    pc(3, 2); frame();
    ok = trk[3].preset == 2 && !sync_reload;
    pc(0, 2); frame();
    ok &= sync_reload;
    bad += check("  a RELOAD to the editor for the selected track's load, none for another's", ok);

    /* every engine: program n = the n-th sound PRESETS shows, then nothing */
    ok = 1;
    for (e = 0; e < NENGINES; e++) {
        if (!eng_ok(e) || e == ENGI_DRUM || !preset_shown(e))
            continue;
        set_engine_of(t, e);
        for (n = 0, last = -1; n < preset_shown(e); n++) {
            pc(0, n); frame();
            ok &= t->eng_req == e && (int32_t)t->preset > last && preset_orig(ENGINES[e], t->preset) == t->preset;
            last = t->preset;
        }
        was = *t;
        pc(0, n); frame(); pc(0, 127); frame();
        ok &= !memcmp(was.p, t->p, sizeof was.p) && t->preset == was.preset && t->eng_req == e;
    }
    bad += check("  every engine: 0.. its presets in PRESETS' order (no alias twice); past the last ignored", ok);
    set_engine_of(t, ENGI_SAMPLE);
    pc(0, 1); frame();
    ok = str_eq(ENGINES[ENGI_SAMPLE]->presets[t->preset].name, "FLUTE");
    pc(0, 4); frame();
    ok &= t->eng_req == ENGI_SAMPLE && str_eq(ENGINES[ENGI_SAMPLE]->presets[t->preset].name, "FLUTE");
    bad += check("  SAMPLE: PC 1 is FLUTE (not PIANO's alias); PC 4 (once PERC) does not turn the track into DRUM", ok);

    /* DRUM: the kits as KIT steps through them */
    {
        const param_desc_t *d = param_desc_of(ENGI_DRUM, P_E0);
        track_t *dr = &trk[3];
        set_engine_of(dr, ENGI_DRUM);
        dr->p[P_E0] = 1;                                 /* (HAND, retired: plays 66) */
        ok = 1;
        for (n = 0, last = -1;; n++) {
            was = *dr;
            pc(3, n); frame();
            if (!memcmp(was.p, dr->p, sizeof was.p))
                break;
            ok &= dr->p[P_E0] > last && enum_orig(d, dr->p[P_E0]) == dr->p[P_E0] && dr->preset == was.preset;
            for (k = 0; k < P_COUNT; k++)
                ok &= k == P_E0 || dr->p[k] == was.p[k];
            last = dr->p[P_E0];
        }
        ok &= n == 9u && last == d->max;                 /* (1.5.6, #216: DEEP TIGHT PERC 6..8) */
        pc(3, DK_COUNT + 2u); frame();
        ok &= dr->p[P_E0] == last;
        bad += check("  DRUM: 0..8 the nine kits (STD 80 10 66 55 77 DEEP TIGHT PERC; HAND CYM H+CYM skipped), only KIT; 9.. ignored", ok);
    }

    /* FM6: its presets, then the bank's voices */
    {
        track_t *f = &trk[0];
        uint8_t v[FP_SIZE + 1u];
        set_engine_of(f, ENGI_FM6);
        pc(0, 4); frame();
        ok = f->preset == 4 && f->p[P_E7] == 4 && fm6_slot[0] == 4u && f->p[P_E6] == 30;   /* PAD: F5, DTUN 30 */
        bad += check("  FM6: 0..7 its presets (PC 4: PAD, SLOT F5, its DTUN)", ok);
        pc(0, 8); frame();
        ok = f->p[P_E7] == 4 && fm6_slot[0] == 4u;
        fm6_bank_used = 1u | 1u << 5;
        fm6_bank_read = pc_bank_read;
        pc(0, 8); frame();
        fm6_unpack(FM6_FACTORY[2], v);
        ok &= f->p[P_E7] == (int16_t)(FM6_OWN + 1u) && fm6_slot[0] == FM6_OWN + 1u && pc_bank_k == 0u &&
              !memcmp(v, fm6_patch[0], FP_SIZE) && f->p[P_E6] == 30 && f->preset == 4;
        pc(0, 9); frame();
        ok &= f->p[P_E7] == (int16_t)(FM6_OWN + 1u);
        pc(0, 13); frame();
        ok &= f->p[P_E7] == (int16_t)(FM6_OWN + 6u) && pc_bank_k == 5u;
        pc(0, 8u + FM6_NBANK); frame();
        ok &= f->p[P_E7] == (int16_t)(FM6_OWN + 6u);
        pc(0, 0); frame();
        ok &= f->p[P_E7] == 0 && fm6_slot[0] == 0u && f->p[P_E6] == 0;
        fm6_bank_used = 0;
        fm6_bank_read = 0;
        bad += check("  FM6: 8.. the voice bank B1..B32 through SLOT (the rest stays), an empty or no bank ignored", ok);
    }

    /* ROUT */
    midi_test_reset();
    set_engine_of(&trk[0], 0); set_engine_of(&trk[1], 0); set_engine_of(&trk[2], 0);
    set_engine_of(&trk[3], 0);
    pc(4, 3); pc(9, 3);
    ok = !ui.mpc[0] && !ui.mpc[1] && !ui.mpc[2] && !ui.mpc[3];
    frame();
    ok &= trk[0].preset == 0;
    bad += check("  ROUT CH1-4: a PC on channels 5..16 is ignored", ok);
    song.g[G_ROUTE] = ROUTE_SEL;
    song.sel = PROJ_TRACK_DRUMS;
    pc(9, 3); frame();
    ok = trk[3].preset == 3 && trk[0].preset == 0;
    song.g[G_ROUTE] = 2;
    song.sel = PROJ_TRACK_RINGS;
    events_block(CTL);
    pc(7, 1); pc(5, 2); pc(0, 2); frame();
    ok &= trk[3].preset == 1 && trk[0].preset == 0 && !ui.mpc[1] && !ui.mpc[2];
    song.g[G_ROUTE] = 0;
    events_block(CTL);
    bad += check("  ROUT SEL: any channel selects Drums; CH5-8: channel 8 -> Drums, retired channels ignored", ok);

    /* TRS: one data byte, running status on Rings' default channel */
    um_byte(0xC0); um_byte(2); events_block(CTL);
    ok = ui.mpc[0] == (0x80u | 2u);
    frame();
    ok &= trk[0].preset == 2;
    um_byte(3); events_block(CTL); frame();
    ok &= trk[0].preset == 3;
    bad += check("  TRS MIDI IN: a PC (one data byte) and the next under running status", ok);

    /* MIDI LEARN waiting for a CC: a PC is no CC */
    ml_arm = 1;
    pc(0, 2);
    ok = !ml_heard && ui.mpc[0] == (0x80u | 2u);
    ml_arm = 0;
    frame();
    ok &= trk[0].preset == 2;
    bad += check("  MIDI LEARN waiting: a PC is not taken for a CC, it loads", ok);
    return bad;
}

static int rings_sequencer_source_selector_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    track_t *rings, *drums;
    const uint8_t note = 64u;
    midi_test_reset();
    rings = &trk[live_project_track(0u)];
    drums = &trk[live_project_track(1u)];
    ric_standard_pitch_latched = 72u;
    marbles_pitch_latched = 48u;
    seq_start();
    bad += check("Standard restart resets only its own pitch latch",
        ric_standard_pitch_latched == 60u && marbles_pitch_latched == 48u);
    ric_standard_pitch_latched = 67u;
    marbles_generator_reset();
    bad += check("Marbles restart resets only its own pitch latch",
        marbles_pitch_latched == 60u && ric_standard_pitch_latched == 67u);
    /* An offset-zero restart must not expose the previous run's pitch.
     * Standard MIDI Start must retain the old pitch before its offset. */
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_rings_staging_active = 1u;
    ric_routing_block = RIC_ROUTING_PITCH;
    ric_pitch_history_begin(&ric_marbles_pitch_history, 48u);
    marbles_generator_reset_block_start();
    bad += check("Marbles block-start restart publishes reset pitch at zero",
        ric_pitch_history_at(&ric_marbles_pitch_history, 0u) == 60u &&
        ric_pitch_history_at(&ric_marbles_pitch_history, 63u) == 60u);
    /* External replay and strum stages must agree on the reset offset:
     * earlier strums retain old pitch, equal-offset strums use neutral. */
    ric_pitch_history_begin(&ric_marbles_pitch_history, 48u);
    marbles_transport_init(&marbles_transport);
    marbles_transport_set_external(&marbles_transport, 1u);
    marbles_transport_start(&marbles_transport);
    marbles_timed_event_queue_init(&marbles_due_queue);
    ric_midi_transport_timeline_init(&marbles_midi_timeline);
    bad += check("Marbles external Start enters timeline at sample eleven",
        ric_midi_transport_timeline_push(&marbles_midi_timeline, 11u, 64u,
            RIC_MIDI_TRANSPORT_START));
    marbles_replay_external_timeline(64u);
    bad += check("Marbles external reset preserves pre-reset pitch",
        ric_pitch_history_at(&ric_marbles_pitch_history, 10u) == 48u &&
        ric_pitch_history_at(&ric_marbles_pitch_history, 11u) == 60u &&
        !ric_rings_event_transaction_storage.failed_closed);
    marbles_midi_timeline.overflow = 1u;
    marbles_replay_external_timeline(64u);
    bad += check("Unpositioned external reset fails closed in mixed route",
        ric_rings_event_transaction_storage.failed_closed);
    ric_midi_transport_timeline_init(&marbles_midi_timeline);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_routing_block = RIC_ROUTING_STRUM;
    ric_pitch_history_begin(&ric_standard_pitch_history, 72u);
    ric_midi_event_sample_active = 1u;
    ric_midi_event_sample_offset = 11u;
    seq_start();
    bad += check("Standard MIDI Start publishes reset pitch at exact sample",
        ric_pitch_history_at(&ric_standard_pitch_history, 10u) == 72u &&
        ric_pitch_history_at(&ric_standard_pitch_history, 11u) == 60u);
    ric_midi_event_sample_active = 0u;
    ric_rings_staging_active = 0u;
    ric_routing_block = 0u;
    midi_test_reset();
    __atomic_store_n(&ric_routing_requested, RIC_ROUTING_DRUMS, __ATOMIC_RELEASE);
    bad += check("Legacy Rings selector preserves Marbles drums in both directions",
        ric_rings_sequencer_source_set(RIC_RINGS_SEQUENCER_MARBLES) &&
        ric_routing_requested_get() == (RIC_ROUTING_DRUMS | RIC_ROUTING_PITCH | RIC_ROUTING_STRUM) &&
        ric_rings_sequencer_source_set(RIC_RINGS_SEQUENCER_STANDARD) &&
        ric_routing_requested_get() == RIC_ROUTING_DRUMS);
    __atomic_store_n(&ric_routing_requested, 0u, __ATOMIC_RELEASE);
    for (uint8_t routing = 0u; routing <= RIC_ROUTING_MASK; ++routing) {
        for (uint8_t dest = 1u; dest <= RIC_ROUTING_DRUMS; dest <<= 1u) {
            for (uint8_t source = 0u; source <= 1u; ++source) {
                __atomic_store_n(&ric_routing_requested, routing, __ATOMIC_RELEASE);
                bad += check("Independent setter preserves other destinations",
                    ric_routing_requested_set_source(dest, source) &&
                    ric_routing_requested_get() == (source ? (routing | dest) : (routing & ~dest)));
            }
        }
    }
    bad += check("Independent setter rejects invalid destination and source",
        !ric_routing_requested_set_source(3u, 0u) &&
        !ric_routing_requested_set_source(RIC_ROUTING_PITCH, 2u));
    __atomic_store_n(&ric_routing_requested, 0u, __ATOMIC_RELEASE);
    {
        ric_pitch_history_t h;
        ric_pitch_history_begin(&h, 60u);
        bad += check("Pitch history accepts out-of-order events",
            ric_pitch_history_add(&h, 20u, 67u) &&
            ric_pitch_history_add(&h, 10u, 64u));
        bad += check("Pitch history never reads a future pitch",
            ric_pitch_history_at(&h, 9u) == 60u &&
            ric_pitch_history_at(&h, 10u) == 64u &&
            ric_pitch_history_at(&h, 19u) == 64u &&
            ric_pitch_history_at(&h, 20u) == 67u);
        bad += check("Equal-offset pitch publication replaces prior value",
            ric_pitch_history_add(&h, 10u, 65u) &&
            ric_pitch_history_at(&h, 10u) == 65u && h.count == 2u);
        ric_pitch_history_begin(&h, 48u);
        for (uint32_t j = 0u; j < RIC_PITCH_HISTORY_CAPACITY; ++j)
            bad += check("Pitch history accepts bounded events",
                ric_pitch_history_add(&h, j, 60u));
        bad += check("Pitch history rejects overflow and invalid values",
            !ric_pitch_history_add(&h, RIC_PITCH_HISTORY_CAPACITY, 61u) &&
            !ric_pitch_history_add(&h, 0u, 128u) &&
            !ric_pitch_history_add(&h, 65536u, 60u) &&
            ric_pitch_history_at(&h, 0u) == 60u);
    }
    bad += check("Rings sequencer source defaults to Standard",
        ric_rings_sequencer_source_get() == RIC_RINGS_SEQUENCER_STANDARD);
    bad += check("Rings sequencer source rejects invalid selector values",
        !ric_rings_sequencer_source_set(2u) &&
        ric_rings_sequencer_source_get() == RIC_RINGS_SEQUENCER_STANDARD);
    ric_rings_seq_event_producer_init(&ric_seq_owner[trk_index(rings)]);
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, CTL);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[trk_index(rings)] = 0u;
    bad += check("Standard Rings owner fixture stages a held owner",
        ric_seq_stage_now(trk_index(rings), RIC_RINGS_SEQ_TRANSITION_NOTE,
            &note, 1u, 96u, 0u));
    ric_rings_staging_active = 0u;
    rings->seq_n = 1u;
    rings->seq_notes[0] = note;
    bad += check("Marbles selection is accepted from the UI/main context",
        ric_rings_sequencer_source_set(RIC_RINGS_SEQUENCER_MARBLES) &&
        ric_rings_sequencer_source_get() == RIC_RINGS_SEQUENCER_MARBLES);
    song.playing = 1u;
    events_block(CTL);
    bad += check("source transition releases the outgoing Standard Rings owner",
        ric_rings_event_transaction_storage.validated &&
        ric_rings_event_transaction_storage.sequencer.count == 1u &&
        ric_rings_event_transaction_storage.sequencer.groups[0].kind == RIC_RINGS_NOTE_OFF &&
        ric_rings_event_transaction_storage.sequencer.groups[0].owner_id != 0u &&
        !rings->seq_n);
    bad += check("Marbles mode suppresses standard Rings producers but leaves Drums standard",
        !ric_rings_standard_producer_enabled(rings) &&
        ric_rings_standard_producer_enabled(drums));
    (void)ric_rings_sequencer_source_set(RIC_RINGS_SEQUENCER_STANDARD);
    events_block(CTL);
    bad += check("switching back restores Standard Rings without resetting transport",
        ric_rings_standard_producer_enabled(rings) && song.playing);
    ric_routing_block = RIC_ROUTING_DRUMS;
    bad += check("Marbles drums exclude Standard drum clock and arp but preserve Rings",
        !ric_rings_standard_producer_enabled(drums) &&
        !ric_rings_standard_clock_enabled(drums) &&
        ric_rings_standard_clock_enabled(rings));
    drums->arp_note = DRUM_LANE_NOTE[0];
    bad += check("Marbles sequencer release respects an overlapping drum arp owner",
        note_held_by_other(drums, DRUM_LANE_NOTE[0], NOTE_OWNER_SEQ));
    drums->arp_note = 0u;
    ric_routing_block = RIC_ROUTING_STRUM;
    bad += check("Standard pitch clock continues with Marbles strum",
        ric_rings_standard_clock_enabled(rings) &&
        !ric_rings_standard_producer_enabled(rings));
    ric_routing_block = 0u;
    song.playing = 0u;
    ric_rings_staging_active = 0u;
    return bad;
#else
    return 0;
#endif
}

static int independent_routing_dispatch_matrix_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    for (uint8_t routing = 0u; routing <= RIC_ROUTING_MASK; ++routing) {
        __atomic_store_n(&ric_routing_requested, 0u, __ATOMIC_RELEASE);
        midi_test_reset();
        track_t *rings = &trk[live_project_track(0u)];
        track_t *drums = &trk[live_project_track(1u)];
        uint32_t p = trk_index(rings);
        const uint8_t pitch_m = !!(routing & RIC_ROUTING_PITCH);
        const uint8_t strum_m = !!(routing & RIC_ROUTING_STRUM);
        const uint8_t drums_m = !!(routing & RIC_ROUTING_DRUMS);
        ric_routing_block = routing;
        ric_rings_seq_event_producer_init(&ric_seq_owner[p]);
        ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
        ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
        ric_pitch_history_begin(&ric_standard_pitch_history, 48u);
        ric_pitch_history_begin(&ric_marbles_pitch_history, 48u);
        ric_mixed_strum_count = ric_reverse_strum_count = 0u;
        ric_seq_pending_count[p] = 0u;
        ric_rings_staging_active = 1u;
        song.playing = 1u;
        rings->p[P_AMODE] = AM_OFF;
        rings->p[P_QUANT] = 0;
        rings->p[P_SLEN] = 16;
        rings->p[P_SGATE] = 128;
        rings->seq_n = rings->seq_hold = 0u;
        rings->step[0].time = ST_NOTE;
        rings->step[0].n = 1u;
        rings->step[0].note[0] = 72u;
        rings->step[0].hit = rings->step[0].flags = 0u;
        rings->step[0].vel = 96u;
        rings->step[1].time = ST_REST;
        ric_seq_event_offset[p] = 10u;
        bad += check("Routing matrix: independent Standard clock and producer gates",
            !!ric_rings_standard_clock_enabled(rings) == !(pitch_m && strum_m) &&
            !!ric_rings_standard_producer_enabled(rings) == !strum_m &&
            !!ric_rings_standard_clock_enabled(drums) == !drums_m &&
            !!ric_rings_standard_producer_enabled(drums) == !drums_m);
        /* The target scheduler invokes these same dispatchers. Standard
         * pitch/strum first, then Marbles at the identical sample. */
        if (ric_rings_standard_clock_enabled(rings))
            seq_step(rings, &rings->step[0], 0u,
                div_samples((uint32_t)rings->p[P_SDIV]), SEQ_ROLLED);
        marbles_runtime_event_queue_init(&marbles_runtime_event_queue);
        marbles_outputs_init(&marbles_outputs, 0x4D415242u);
        marbles_outputs.t_probability[0] = 65535u;
        marbles_outputs.t_probability[1] = 65535u;
        marbles_routing_init(&marbles_rings_routing);
        marbles_pending_event.note = 60u;
        marbles_emit_pending_event(10u, 64u);
        ric_reverse_strum_flush();
        ric_forward_strum_flush(64u);
        uint8_t expected_pitch = pitch_m ? marbles_pitch_latched : 72u;
        uint32_t expected_count = strum_m ? 4u : 1u;
        ric_rings_note_group_t *g = ric_rings_event_transaction_storage.sequencer.groups;
        bad += check("Routing matrix: selected strum source emits only its expected groups",
            ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
            ric_rings_event_transaction_storage.sequencer.count == expected_count);
        if (ric_rings_event_transaction_storage.sequencer.count == expected_count) {
            for (uint32_t j = 0u; j < expected_count; ++j)
                bad += check("Routing matrix: equal-offset strum uses selected pitch",
                    g[j].note_count == 1u && g[j].notes[0] == expected_pitch &&
                    g[j].sample_offset == 10u &&
                    g[j].kind == ((j & 1u) ? RIC_RINGS_NOTE_OFF : RIC_RINGS_NOTE_ON));
            if (strum_m)
                bad += check("Routing matrix: T1/T3 use independent owners; T2 stays out of Rings",
                    g[0].owner_id != g[2].owner_id &&
                    g[0].owner_id == g[1].owner_id && g[2].owner_id == g[3].owner_id);
        }
        ric_rings_staging_active = 0u;
        song.playing = 0u;
        ric_routing_block = 0u;
    }
    return bad;
#else
    return 0;
#endif
}

static int standard_singleton_legato_pitch_test(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    int bad = 0;
    midi_test_reset();
    track_t *t = &trk[live_project_track(0u)];
    uint32_t p = trk_index(t);
    const uint8_t first = 60u, second = 67u;
    ric_routing_block = 0u;
    ric_rings_seq_event_producer_init(&ric_seq_owner[p]);
    ric_rings_owner_allocator_init(&rings_sequencer_owner_allocator);
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, 64u);
    ric_rings_staging_active = 1u;
    ric_seq_event_offset[p] = 2u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_NOTE, &first, 1u, 96u);
    uint16_t owner = ric_seq_owner[p].owner.owner_id;
    ric_seq_event_offset[p] = 11u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_SLIDE, &second, 1u, 96u);
    ric_seq_event_offset[p] = 12u;
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_SLIDE, &second, 1u, 96u);
    ric_seq_event_offset[p] = 23u;
    ric_seq_stage_release(t);
    ric_rings_note_group_t *g = ric_rings_event_transaction_storage.sequencer.groups;
    bad += check("Standard singleton legato emits one onset, one PITCH and one release",
        ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage) &&
        ric_rings_event_transaction_storage.sequencer.count == 3u &&
        g[0].kind == RIC_RINGS_NOTE_ON && g[0].notes[0] == first && g[0].sample_offset == 2u &&
        g[1].kind == RIC_RINGS_NOTE_PITCH && g[1].notes[0] == second && g[1].sample_offset == 11u &&
        g[2].kind == RIC_RINGS_NOTE_OFF && g[2].notes[0] == second && g[2].sample_offset == 23u &&
        owner && g[0].owner_id == owner && g[1].owner_id == owner && g[2].owner_id == owner &&
        rings_sequencer_owner_allocator.last == owner && !ric_seq_owner[p].owner.count);
    ric_rings_staging_active = 0u;
    return bad;
#else
    return 0;
#endif
}

static int ric_standard_recording_test(void)
{
#if FELUCCA_RIC_RINGS_ONLY
    int bad = 0;
    midi_test_reset();
    song.sel = PROJ_TRACK_RINGS;
    song.grid = 0u;
    track_t *t = &trk[song.sel];
    uint8_t bit = (uint8_t)(1u << song.sel);
    t->p[P_SLEN] = 16;
    t->p[P_AMODE] = 0;
    t->p[P_CHRD] = CH_OFF;
    for (unsigned i = 0; i < 16; ++i) step_clear(&t->step[i]);
    song.rec = bit;
    step_record_mask = bit;
    song.playing = 1;
    t->seq_idx = 0;
    t->seq_pos = 0;
    cursor_set(5);
    bad += check("STEP REC excludes live recording while playing", !rec_on(t));
    fm1_in.notes = 1u;
    seq_entry(1u);
    bad += check("STEP REC writes cursor without writing playhead",
        t->step[5].time == ST_NOTE && t->step[5].n != 0 &&
        t->step[0].time == ST_REST && t->seq_idx == 0);
    fm1_in.notes = 0;
    seq_entry(0);
    step_record_mask = 0;
    bad += check("LIVE REC arms selected track during playback", rec_on(t));
    /* Exercise the production recorder with controlled sequencer phase. */
    t->seq_idx = 2;
    t->seq_pos = 0;
    rec_note(t, 60u, 96u);
    bad += check("LIVE REC captures pitch and velocity at current step",
        t->step[2].time == ST_NOTE && t->step[2].n == 1u &&
        t->step[2].note[0] == 60u && t->step[2].vel == 96u);
    t->seq_idx = 3;
    rec_hold(t, 3u, 16u);
    bad += check("LIVE REC held note extends into tie", t->step[3].time == ST_TIE);
    t->seq_pos = step_samples(t, div_samples(t->p[P_SDIV]), 3u) / 2u;
    rec_release(t, 60u);
    bad += check("LIVE REC late release preserves tie and ends hold",
        t->step[3].time == ST_TIE && !t->rh_n);
    t->seq_idx = 15;
    t->seq_pos = step_samples(t, div_samples(t->p[P_SDIV]), 15u) * 3u / 4u;
    rec_note(t, 67u, 100u);
    bad += check("LIVE REC late onset quantises across pattern wrap",
        t->step[0].time == ST_NOTE && t->step[0].note[0] == 67u);
    rec_release(t, 67u);
    /* Physical key scan -> keyboard_block -> key_on -> live recorder. */
    midi_test_reset();
    song.sel = PROJ_TRACK_RINGS;
    song.grid = 0u;
    t = &trk[song.sel];
    t->p[P_SLEN] = 16;
    t->p[P_AMODE] = 0;
    t->p[P_CHRD] = CH_OFF;
    for (unsigned i = 0; i < 16; ++i) step_clear(&t->step[i]);
    step_record_mask = 0;
    song.rec = (uint8_t)(1u << song.sel);
    seq_start();
    events_block(CTL);
    uint32_t expected = kb_map(t, 0u);
    fm1_in.notes = 1u;
    events_block(CTL);
    unsigned captured = 0;
    for (unsigned i = 0; i < 16; ++i)
        for (unsigned j = 0; j < t->step[i].n; ++j)
            captured += t->step[i].time == ST_NOTE && t->step[i].note[j] == expected;
    bad += check("LIVE REC physical keyboard captures one mapped note", captured == 1u);
    fm1_in.notes = 0u;
    events_block(CTL);
    bad += check("LIVE REC physical key release ends recorded hold", !t->rh_n);
    seq_stop();
    events_block(CTL);

    song.rec = 0;
    bad += check("Disarming prevents live recording", !rec_on(t));
    midi_test_reset();
    return bad;
#else
    return 0;
#endif
}

static int ric_drum_grid_test(void)
{
    int bad = 0;
    midi_test_reset();
    track_t *t = &trk[PROJ_TRACK_DRUMS];
    step_clear(&t->step[0]);
    step_clear(&t->step[1]);
    for (unsigned lane = 0; lane < NLANE; ++lane) {
        grid_hit(t, 0, lane, 1);
        bad += check("Drum grid adds only selected lane",
            step_lanes(&t->step[0]) == ((1u << (lane + 1u)) - 1u));
        bad += check("Drum grid leaves adjacent step unchanged",
            !step_lanes(&t->step[1]));
    }
    for (unsigned lane = 0; lane < NLANE; ++lane) {
        grid_acc(t, 0, lane, 1);
        grid_hit(t, 0, lane, 0);
        bad += check("Drum grid removes only selected hit and its accent",
            step_lanes(&t->step[0]) == (255u & ~((1u << (lane + 1u)) - 1u)) &&
            !(step_accents(&t->step[0]) & (1u << lane)));
    }
    bad += check("Drum grid last removed hit restores rest", t->step[0].time == ST_REST);
    for (unsigned lane = 0; lane < NLANE; ++lane) grid_hit(t, 0, lane, 1);
    t->step[0].vel = 83u;
    for (unsigned lane = 0; lane < NLANE; ++lane) {
        grid_acc(t, 0, lane, 2u);
        bad += check("Drum accent toggle affects only selected lane",
            step_accents(&t->step[0]) == (1u << lane) &&
            step_lanes(&t->step[0]) == 255u);
        bad += check("Drum accent preserves shared step velocity",
            t->step[0].vel == 83u);
        grid_acc(t, 0, lane, 2u);
        bad += check("Drum accent second toggle clears accent only",
            !step_accents(&t->step[0]) && step_lanes(&t->step[0]) == 255u);
    }
    grid_acc(t, 1, 7, 1u);
    bad += check("Drum accent on empty step creates only selected hit",
        step_lanes(&t->step[1]) == 128u && step_accents(&t->step[1]) == 128u &&
        t->step[0].vel == 83u && !step_accents(&t->step[0]));

    midi_test_reset();
    return bad;
}

int main(void)
{
    int bad = ric_drum_grid_test() + ric_standard_recording_test() + rings_sequencer_source_selector_test() + independent_routing_dispatch_matrix_test() + standard_singleton_legato_pitch_test() + controls_test() + sustain_test() + ownership_test() + clock_test(1) + clock_test(2) +
              clock_same_block_transport() + clock_metronome_start_continue() + clock_arp_and_boundaries() +
              arp_ext_stop_test() + marbles_production_trigger_transaction_test() + marbles_production_external_clock_transaction_test() + arp_production_external_crossing_test() + seq_production_ratchet_sample_offset_test() + seq_production_nudge_sample_offset_test() + seq_production_owner_transaction_test() + seq_production_tie_slide_transaction_test() + seq_production_deferred_block_end_test() + seq_deferred_intent_owner_test() + reverse_mixed_strum_transaction_test() + arp_production_owner_transaction_test() + cc123_source_isolation_test() + cc121_source_isolation_test() + cross_source_pitch_ownership_test() + usb_burst_test() + route_test() + route_block_test() + route_track_test() + follow_test() + cc_map_test() + learn_test() + pc_test();
    printf("%s\n", bad ? "MIDI CONTROL/CLOCK TEST FAILED" : "MIDI control/clock integration tests passed"); return bad != 0;
}
