#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "rings_note_group_source.h"

static void unchanged_on_failure(ric_rings_note_group_t *out,
                                 const ric_rings_note_group_t *before)
{
    assert(memcmp(out, before, sizeof(*out)) == 0);
}

int main(void)
{
    static const uint8_t chord[] = {60u, 64u, 67u, 71u};
    static const uint8_t same_pitch[] = {60u};
    ric_rings_note_group_t midi_on, midi_off, midi_other_channel;
    ric_rings_note_group_t key_a, key_b, before, bad;

    memset(&midi_on, 0xA5, sizeof(midi_on));
    assert(ric_rings_note_group_build_midi(&midi_on, 64u, 7u,
        RIC_RINGS_NOTE_ON, 0u, 60u, 100u, chord, 4u));
    assert(midi_on.source == RIC_RINGS_NOTE_SOURCE_MIDI);
    assert(midi_on.owner_id == 61u);
    assert(midi_on.sample_offset == 7u && midi_on.note_count == 4u);
    assert(midi_on.notes[0] == 60u && midi_on.notes[3] == 71u);

    assert(ric_rings_note_group_build_midi(&midi_off, 64u, 19u,
        RIC_RINGS_NOTE_OFF, 0u, 60u, 0u, chord, 4u));
    assert(midi_off.owner_id == midi_on.owner_id);
    assert(midi_off.source == midi_on.source);
    assert(midi_off.kind == RIC_RINGS_NOTE_OFF && midi_off.velocity == 0u);
    assert(midi_off.note_count == midi_on.note_count);
    assert(memcmp(midi_off.notes, midi_on.notes, sizeof(chord)) == 0);

    /* Same source note on another MIDI channel is a distinct owner. */
    assert(ric_rings_note_group_build_midi(&midi_other_channel, 64u, 2u,
        RIC_RINGS_NOTE_ON, 1u, 60u, 90u, same_pitch, 1u));
    assert(midi_other_channel.owner_id == 189u);
    assert(midi_other_channel.owner_id != midi_on.owner_id);

    /* Physical keys are independent even when they produce the same pitch. */
    assert(ric_rings_note_group_build_keyboard(&key_a, 64u, 0u,
        RIC_RINGS_NOTE_ON, 0u, 100u, same_pitch, 1u));
    assert(ric_rings_note_group_build_keyboard(&key_b, 64u, 0u,
        RIC_RINGS_NOTE_ON, 1u, 100u, same_pitch, 1u));
    assert(key_a.source == RIC_RINGS_NOTE_SOURCE_KEYBOARD);
    assert(key_a.owner_id == 1u && key_b.owner_id == 2u);
    assert(key_a.notes[0] == key_b.notes[0]);

    /* Explicit reattack keeps the same owner identity. */
    assert(ric_rings_note_group_build_keyboard(&key_a, 64u, 4u,
        RIC_RINGS_NOTE_RETRIGGER, 0u, 100u, same_pitch, 1u));
    assert(key_a.owner_id == 1u && key_a.kind == RIC_RINGS_NOTE_RETRIGGER);

    before = key_a;
    assert(!ric_rings_note_group_build_keyboard(&key_a, 64u, 0u,
        RIC_RINGS_NOTE_ON, 27u, 100u, same_pitch, 1u));
    unchanged_on_failure(&key_a, &before);

    assert(!ric_rings_note_group_build_midi(&key_a, 64u, 0u,
        RIC_RINGS_NOTE_ON, 16u, 60u, 100u, same_pitch, 1u));
    unchanged_on_failure(&key_a, &before);

    assert(!ric_rings_note_group_build_midi(&key_a, 64u, 64u,
        RIC_RINGS_NOTE_ON, 0u, 60u, 100u, same_pitch, 1u));
    unchanged_on_failure(&key_a, &before);

    assert(!ric_rings_note_group_build_midi(&key_a, 65536u, 0u,
        RIC_RINGS_NOTE_ON, 0u, 60u, 100u, same_pitch, 1u));
    unchanged_on_failure(&key_a, &before);

    bad = before;
    bad.notes[0] = 128u;
    assert(!ric_rings_note_group_build(&key_a, 64u, 0u,
        RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 1u, 100u,
        bad.notes, 1u));
    unchanged_on_failure(&key_a, &before);

    bad = before;
    bad.notes[1] = bad.notes[0];
    assert(!ric_rings_note_group_build(&key_a, 64u, 0u,
        RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 1u, 100u,
        bad.notes, 2u));
    unchanged_on_failure(&key_a, &before);

    assert(!ric_rings_note_group_build(&key_a, 64u, 0u,
        RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 1u, 100u,
        same_pitch, 0u));
    unchanged_on_failure(&key_a, &before);

    assert(!ric_rings_note_group_build(&key_a, 64u, 0u,
        RIC_RINGS_NOTE_OFF, RIC_RINGS_NOTE_SOURCE_KEYBOARD, 1u, 1u,
        same_pitch, 1u));
    unchanged_on_failure(&key_a, &before);

    /* Sequencer and ARP keep explicit owner identity across ON/OFF and
     * can independently use the same numeric ID in their own source lanes. */
    {
        ric_rings_note_group_t seq_on, seq_off, arp_on, arp_off;
        assert(ric_rings_note_group_build_sequencer(&seq_on, 64u, 3u,
            RIC_RINGS_NOTE_ON, 41u, 100u, chord, 3u));
        assert(ric_rings_note_group_build_sequencer(&seq_off, 64u, 29u,
            RIC_RINGS_NOTE_OFF, 41u, 0u, chord, 3u));
        assert(seq_on.source == RIC_RINGS_NOTE_SOURCE_SEQUENCER);
        assert(seq_off.source == seq_on.source);
        assert(seq_off.owner_id == seq_on.owner_id);
        assert(seq_off.note_count == seq_on.note_count);
        assert(memcmp(seq_off.notes, seq_on.notes, 3u) == 0);

        assert(ric_rings_note_group_build_arp(&arp_on, 64u, 5u,
            RIC_RINGS_NOTE_ON, 41u, 96u, chord, 2u));
        assert(ric_rings_note_group_build_arp(&arp_off, 64u, 23u,
            RIC_RINGS_NOTE_OFF, 41u, 0u, chord, 2u));
        assert(arp_on.source == RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR);
        assert(arp_off.source == arp_on.source);
        assert(arp_off.owner_id == arp_on.owner_id);
        assert(arp_off.note_count == arp_on.note_count);
        assert(memcmp(arp_off.notes, arp_on.notes, 2u) == 0);
        assert(arp_on.source != seq_on.source);

        before = arp_off;
        assert(!ric_rings_note_group_build_arp(&arp_off, 64u, 64u,
            RIC_RINGS_NOTE_ON, 41u, 96u, chord, 2u));
        unchanged_on_failure(&arp_off, &before);
        assert(!ric_rings_note_group_build_sequencer(&seq_off, 64u, 0u,
            RIC_RINGS_NOTE_OFF, 0u, 0u, chord, 2u));
    }


    /* Chord transitions preserve exact ownership across slide, release and
     * added notes. A non-slide emits OFF before ON; a slide splits common
     * pitches into RETRIGGER and keeps removed/added pitches separate. */
    {
        static const uint8_t old_chord[] = {60u, 64u, 67u};
        static const uint8_t new_chord[] = {64u, 67u, 71u};
        ric_rings_note_group_t groups[3], saved[3];
        uint8_t count = 0xA5u;
        assert(ric_rings_note_group_build_transition(groups, &count, 64u, 11u,
            RIC_RINGS_NOTE_SOURCE_SEQUENCER, 9u, 100u,
            old_chord, 3u, new_chord, 3u, 1u));
        assert(count == 3u);
        assert(groups[0].kind == RIC_RINGS_NOTE_OFF);
        assert(groups[0].note_count == 1u && groups[0].notes[0] == 60u);
        assert(groups[1].kind == RIC_RINGS_NOTE_RETRIGGER);
        assert(groups[1].note_count == 2u);
        assert(groups[1].notes[0] == 64u && groups[1].notes[1] == 67u);
        assert(groups[2].kind == RIC_RINGS_NOTE_ON);
        assert(groups[2].note_count == 1u && groups[2].notes[0] == 71u);
        assert(groups[0].owner_id == 9u && groups[2].owner_id == 9u);
        assert(groups[0].sample_offset == 11u && groups[2].sample_offset == 11u);

        assert(ric_rings_note_group_build_transition(groups, &count, 64u, 12u,
            RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, 12u, 96u,
            old_chord, 3u, new_chord, 3u, 0u));
        assert(count == 2u);
        assert(groups[0].kind == RIC_RINGS_NOTE_OFF && groups[0].note_count == 3u);
        assert(groups[1].kind == RIC_RINGS_NOTE_ON && groups[1].note_count == 3u);

        /* A slide to a fully shared chord is a single owner-preserving
         * retrigger; no empty OFF or ON groups are emitted. */
        assert(ric_rings_note_group_build_transition(groups, &count, 64u, 13u,
            RIC_RINGS_NOTE_SOURCE_SEQUENCER, 9u, 100u,
            old_chord, 3u, old_chord, 3u, 1u));
        assert(count == 1u && groups[0].kind == RIC_RINGS_NOTE_RETRIGGER);
        assert(groups[0].note_count == 3u && groups[0].owner_id == 9u);

        memcpy(saved, groups, sizeof(saved));
        count = 0xA5u;
        assert(!ric_rings_note_group_build_transition(groups, &count, 64u, 64u,
            RIC_RINGS_NOTE_SOURCE_SEQUENCER, 9u, 100u,
            old_chord, 3u, new_chord, 3u, 1u));
        assert(count == 0xA5u && memcmp(groups, saved, sizeof(saved)) == 0);

        assert(!ric_rings_note_group_build_transition(groups, &count, 64u, 1u,
            RIC_RINGS_NOTE_SOURCE_MIDI, 9u, 100u,
            old_chord, 3u, old_chord, 3u, 1u));
        assert(count == 0xA5u && memcmp(groups, saved, sizeof(saved)) == 0);
    }


    /* Sequencer adapter sees only pitched entries from the mixed step array.
     * Drum lane hits after pitched_count are deliberately outside its input. */
    {
        static const uint8_t old_rings[] = {60u, 64u};
        static const uint8_t mixed_step[] = {62u, 65u, 36u, 38u, 42u};
        ric_rings_note_group_t staged[3];
        uint8_t staged_count = 0u;
        assert(ric_rings_seq_build_step_transition(staged, &staged_count,
            64u, 17u, 77u, 100u, old_rings, 2u,
            mixed_step, 2u, 0u, 0u));
        assert(staged_count == 2u);
        assert(staged[0].kind == RIC_RINGS_NOTE_OFF);
        assert(staged[0].note_count == 2u);
        assert(staged[1].kind == RIC_RINGS_NOTE_ON);
        assert(staged[1].note_count == 2u);
        assert(staged[1].notes[0] == 62u && staged[1].notes[1] == 65u);
        assert(staged[0].owner_id == 77u && staged[1].owner_id == 77u);
        assert(staged[1].sample_offset == 17u);

        /* A skipped pitched entry is omitted; drum entries remain excluded. */
        assert(ric_rings_seq_build_step_transition(staged, &staged_count,
            64u, 18u, 77u, 100u, old_rings, 2u,
            mixed_step, 2u, 1u, 1u));
        assert(staged_count == 2u);
        assert(staged[0].kind == RIC_RINGS_NOTE_OFF);
        assert(staged[1].kind == RIC_RINGS_NOTE_ON);
        assert(staged[1].note_count == 1u && staged[1].notes[0] == 65u);
    }

    puts("Rings source-aware note-group construction: PASS");
    return 0;
}
