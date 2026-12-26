#include "rings_pitch_history.h"
/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Keyboard, scale, arpeggiator, sequencer and transport.
 * Everything here runs in the audio ISR, once per CTL-sample block, and
 * ends in trk_note_on / trk_note_off: engines never see where a note came from.
 * Four legacy runtime tracks, one transport: every stored pattern retains its own LEN / DIV /
 * SWING / GATE (polymeter). The keys play the selected active part; MIDI IN by MENU > MIDI > MIDI IN (G_ROUTE):
 * CH1-4 (0) retains the legacy channel block, but only channel 1 (Rings / project Track 1) and channel 4
 * (Drums / project Track 4) are live destinations. Retired Tracks 2/3 and channels 5..16 are ignored.
 * SEL (1) routes every channel to the selected active part. Extended fixed-channel blocks retain these
 * legacy slot identities. CC1 (mod wheel), CC11 (expression) and channel aftertouch go to the destination
 * track's modulation matrix (mod.c).
 * A note into an armed track (song.rec) while
 * the transport runs is recorded into its pattern, quantised to its (swung) steps, with its
 * held length as TIE steps (rec_note, rec_hold, rec_release). With the ARP on, the notes the arp
 * plays are recorded, not the keys held (what plays back is what was heard). A key or MIDI note plays a
 * chord when the track's CHRD is on (chord.c): its notes go through the same input as so many keys. */

/* Marbles control-rate generator and shared transport adapters. */
#include "marbles_engine.h"
#include "marbles_transport.h"
#include "marbles_outputs.h"
#include "marbles_routing.h"
#include "marbles_runtime_outputs.h"
#include "marbles_rings_pitch_config.h"
#include "marbles_rings_runtime_bindings.h"
#include "rings_note_event_batch.h"
#include "rings_arp_timing.h"
#if FELUCCA_RIC_EVENT_STAGING
#include "rings_arp_event_producer.h"
#include "rings_arp_event_timeline.h"
#include "rings_seq_event_producer.h"
#endif
#include "rings_note_owner_ids.h"
#if FELUCCA_RIC_EVENT_STAGING
#include "rings_event_transaction_storage.h"
#include "marbles_rings_trigger_bridge.h"
#include "rings_note_group_source.h"
#if defined(UI_TEST_NO_MAIN)
ric_rings_event_storage_t ric_rings_event_storage;
#endif
static uint8_t ric_rings_keyboard_staged[27];
#endif
#include "rings_midi_clock_sample_phase.h"
#include "rings_midi_grid_timeline.h"
#include "rings_sequencer_source.h"

/* Shared CPU1 staging queue. Rings consumes this only after the source adapters
 * have populated and validated the complete block. */
ric_rings_note_event_batch_t ric_rings_note_events;
static const uint16_t SCALE_MASK[] = {
    0xFFF,                                   /* CHR */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 11),   /* MAJ */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 10),   /* MIN */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 10),   /* DOR */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 10),   /* MIX */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 7) | (1 << 9),                          /* PEN */
    (1 << 0) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 10),                         /* MPEN */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 11),   /* HARM */
    (1 << 0) | (1 << 1) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 10),   /* PHRY */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 6) | (1 << 7) | (1 << 9) | (1 << 11),   /* LYD */
    (1 << 0) | (1 << 1) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 8) | (1 << 10),   /* LOC */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 11),   /* MEL (ascending) */
    (1 << 0) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 7) | (1 << 10),              /* BLUES (minor) */
    (1 << 0) | (1 << 2) | (1 << 4) | (1 << 6) | (1 << 8) | (1 << 10),              /* WHOLE */
    (1 << 0) | (1 << 1) | (1 << 3) | (1 << 4) | (1 << 6) | (1 << 7) | (1 << 9) | (1 << 10), /* DIMHW */
    (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 8) | (1 << 9) | (1 << 11), /* DIMWH */
};

#define KB_SILENT 255u
static uint32_t kb_prev;
static volatile uint8_t kb_boot_hold;    /* #137: set from power-on to the end of the splash (main.c): the keys sound nothing,
                                          * and one held across its end stays silent until it is let go and pressed again */
static uint8_t kb_note[27], kb_trk[27];  /* per key: the note it started and on which track */
static uint8_t in_key;                   /* the key (+ 1) whose notes go into input_on now (key_on), 0: none (MIDI IN) */
static uint8_t kb_vel = 100;             /* 1.5.6 (#84): the keys' velocity (MENU > SELECT VEL, ui_input.c sel_play) */
/* #191: where each track's held[i] came from, so the arp maps it again as it plays (arp_list: TRN, ROOT, SCALE, QNT as
 * they are now). held_key: the key + 1 (bits 0..4) and the octave buttons then + 3 (bits 5..7); 0: not a key's own
 * mapping (MIDI IN, the DRUM grid, an engine's own key map), held[i] plays as it is. held_dt: held[i] above the key's
 * note (a CHRD chord's other notes). Out of track_t: its size stays as the audio ISR's trk[] indexing wants it */
static uint8_t held_key[NTRK][16];
static int8_t held_dt[NTRK][16];
static volatile uint8_t kb_asleep;       /* MENU > SCREEN OFF (ui.c): the screen dark or waking, a key pressed now only
                                          * wakes it (silent, no layer, its release nothing) */
static uint8_t last_note = 60;
/* Requested routing is published as one byte. Legacy callers currently
 * select both Rings destinations together; drums remain Standard until
 * independent dispatch is implemented. */
static volatile uint8_t ric_routing_requested = 0u;
static uint8_t ric_routing_block = 0u;
static uint8_t marbles_pitch_latched = 60u;
#if FELUCCA_RIC_EVENT_STAGING
static uint8_t ric_standard_pitch_latched = 60u;
static ric_pitch_history_t ric_marbles_pitch_history;
static ric_pitch_history_t ric_standard_pitch_history;
static uint16_t ric_mixed_strum_offsets[RIC_PITCH_HISTORY_CAPACITY];
static uint8_t ric_mixed_strum_masks[RIC_PITCH_HISTORY_CAPACITY];
static uint8_t ric_mixed_strum_count;
#endif
static uint8_t ric_rings_sequencer_source_applied = RIC_RINGS_SEQUENCER_STANDARD;
static volatile uint8_t transport_req;   /* 1 start, 2 stop, 3 restart (from the UI) */
static volatile uint8_t step_record_mask; /* transient per-track STEP REC; never live-write at the playhead */
static volatile uint8_t panic_req;       /* bit per track: release every sounding note (preset / engine change) */
static volatile uint8_t clock_lost;      /* 1.8: an external clock (G_CLOCK 1 USB, 2 TRS) stopped coming: the play
                                          * stopped (the UI says so) */
static volatile uint8_t midi_hint;       /* MIDI IN played track n - 1, which is not the selected one (the UI says so) */
static volatile uint8_t midi_seen;       /* 1.5.5 (#208): bit per track, a MIDI IN note-on played it since the UI last
                                          * looked (ui_input.c midi_follow: the track's light, AUTO SELECT;
                                          * ui.c scr_input: MENU > MIDI > SCREEN WAKE +MIDI) */

/* Read-only snapshot for UI/integration inspection. Independent writes are
 * deliberately deferred until all three dispatch paths are implemented. */
uint8_t ric_routing_requested_get(void)
{
    return __atomic_load_n(&ric_routing_requested, __ATOMIC_ACQUIRE);
}

/* Internal independent publication; UI exposure waits for sample-order validation. */
int ric_routing_requested_set_source(uint8_t destination, uint8_t source)
{
    uint8_t old, next;
    if ((destination != RIC_ROUTING_PITCH &&
         destination != RIC_ROUTING_STRUM &&
         destination != RIC_ROUTING_DRUMS) ||
        source > RIC_RINGS_SEQUENCER_MARBLES)
        return 0;
    old = ric_routing_requested_get();
    do {
        next = ric_routing_with_source(old, destination, source);
    } while (!__atomic_compare_exchange_n(&ric_routing_requested, &old, next,
        0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    return 1;
}

uint8_t ric_rings_sequencer_source_get(void)
{
    return ric_routing_source(ric_routing_requested_get(), RIC_ROUTING_STRUM);
}

int ric_rings_sequencer_source_set(uint8_t source)
{
    if (source != RIC_RINGS_SEQUENCER_STANDARD && source != RIC_RINGS_SEQUENCER_MARBLES)
        return 0;
    /* The legacy Rings selector must never change the independent drum source. */
    uint8_t old = ric_routing_requested_get();
    uint8_t next;
    do {
        next = (old & RIC_ROUTING_DRUMS) |
            (source == RIC_RINGS_SEQUENCER_MARBLES ? (RIC_ROUTING_PITCH | RIC_ROUTING_STRUM) : 0u);
    } while (!__atomic_compare_exchange_n(&ric_routing_requested, &old, next,
        0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    return 1;
}

static uint32_t trk_index(const track_t *t) { return (uint32_t)(t - trk); }
static int drum_track(const track_t *t);
#if FELUCCA_RIC_EVENT_STAGING
static ric_rings_owner_allocator_t rings_sequencer_owner_allocator;
static ric_rings_seq_event_producer_t ric_seq_owner[NPART];
static uint32_t ric_seq_event_offset[NPART];
static uint32_t ric_arp_event_offset[NPART];
static uint8_t ric_rings_staging_active, ric_seq_suppress_staging;
static uint8_t ric_midi_event_sample_active;
static uint32_t ric_midi_event_sample_offset;
#define RIC_SEQ_EVENT_DEFERRED UINT32_MAX
#define RIC_SEQ_PENDING_CAPACITY 8u
typedef struct {
    uint8_t transition, note_count, velocity, notes[RIC_RINGS_SEQ_OWNER_MAX_NOTES];
} ric_seq_pending_event_t;
static ric_seq_pending_event_t ric_seq_pending[NPART][RIC_SEQ_PENDING_CAPACITY] __attribute__((section(".pool"), aligned(16)));
static uint8_t ric_seq_pending_count[NPART];
/* Reverse mixed route: compact chronological Standard owner intents. */
typedef struct {
    uint16_t offset;
    uint8_t transition, velocity;
} ric_reverse_strum_t;
static ric_reverse_strum_t ric_reverse_strums[RIC_PITCH_HISTORY_CAPACITY];
static uint8_t ric_reverse_strum_count;

static int ric_rings_target_track(const track_t *t)
{
    return project_live_part(trk_index(t)) == LIVE_PART_RINGS && !drum_track(t);
}

static int ric_rings_standard_producer_enabled(const track_t *t)
{
    if (drum_track(t))
        return ric_routing_source(ric_routing_block, RIC_ROUTING_DRUMS) == RIC_RINGS_SEQUENCER_STANDARD;
    return !ric_rings_target_track(t) || ric_routing_source(ric_routing_block, RIC_ROUTING_STRUM) == RIC_RINGS_SEQUENCER_STANDARD;
}

static int ric_rings_standard_clock_enabled(const track_t *t)
{
    return ric_rings_standard_producer_enabled(t) ||
        (ric_rings_target_track(t) &&
        ric_routing_source(ric_routing_block, RIC_ROUTING_PITCH) == RIC_RINGS_SEQUENCER_STANDARD);
}

static void ric_rings_event_fail_closed(void)
{
    ric_rings_event_transaction_fail_closed(&ric_rings_event_transaction_storage);
}

static int ric_seq_stage_now(uint32_t p, uint8_t transition,
    const uint8_t *notes, uint32_t note_count, uint8_t velocity,
    uint32_t sample_offset)
{
    if (!ric_rings_seq_event_producer_stage_live(
            &ric_rings_event_transaction_storage, &ric_seq_owner[p],
            &rings_sequencer_owner_allocator, transition, notes, note_count,
            sample_offset, velocity)) {
        ric_rings_event_fail_closed();
        return 0;
    }
    return 1;
}

/* Resolve ratchet/slide intent against the owner state at dispatch time. */
static uint8_t ric_seq_resolve_transition(uint32_t p, uint8_t transition,
    const uint8_t *notes, uint32_t note_count)
{
    const ric_rings_seq_owner_state_t *owner = &ric_seq_owner[p].owner;
    if (transition == RIC_RINGS_SEQ_TRANSITION_SLIDE && !owner->count)
        return RIC_RINGS_SEQ_TRANSITION_NOTE;
    if (transition == RIC_RINGS_SEQ_TRANSITION_RATCHET) {
        uint32_t k;
        if (owner->count != note_count) return RIC_RINGS_SEQ_TRANSITION_NOTE;
        for (k = 0u; k < note_count; ++k)
            if (owner->notes[k] != notes[k]) return RIC_RINGS_SEQ_TRANSITION_NOTE;
    }
    return transition;
}

static int ric_seq_stage_or_defer(uint32_t p, uint8_t transition,
    const uint8_t *notes, uint32_t note_count, uint8_t velocity, uint32_t offset)
{
    if ((ric_routing_block & (RIC_ROUTING_PITCH | RIC_ROUTING_STRUM)) == RIC_ROUTING_PITCH &&
        p == live_project_track(0u)) {
        uint32_t i = ric_reverse_strum_count;
        if (transition == RIC_RINGS_SEQ_TRANSITION_TIE)
            return !notes && !note_count;
        if ((transition == RIC_RINGS_SEQ_TRANSITION_RELEASE ? (notes || note_count) :
            (!note_count || !ric_rings_seq_owner_notes_valid(notes, note_count) ||
             (transition != RIC_RINGS_SEQ_TRANSITION_NOTE &&
              transition != RIC_RINGS_SEQ_TRANSITION_SLIDE &&
              transition != RIC_RINGS_SEQ_TRANSITION_RATCHET))) ||
            i >= RIC_PITCH_HISTORY_CAPACITY || offset > UINT16_MAX ||
            offset >= ric_rings_event_transaction_storage.sequencer.block_samples) {
            ric_rings_event_fail_closed();
            return 0;
        }
        /* Stable insertion: preserve producer order at equal offsets. */
        while (i && ric_reverse_strums[i - 1u].offset > offset) {
            ric_reverse_strums[i] = ric_reverse_strums[i - 1u];
            --i;
        }
        ric_reverse_strums[i].offset = (uint16_t)offset;
        ric_reverse_strums[i].transition = transition;
        ric_reverse_strums[i].velocity = velocity;
        ++ric_reverse_strum_count;
        return 1;
    }
    transition = ric_seq_resolve_transition(p, transition, notes, note_count);
    return ric_seq_stage_now(p, transition, notes, note_count, velocity, offset);
}

/* A route switch may leave a Standard chord sounding. Pitch is then
 * latch-only until the next explicit strum selects a singleton owner. Never
 * broadcast a pitch change to a chord, MIDI/keyboard or a released tail. */
static int ric_reverse_stage_pitch(uint32_t p, uint8_t note, uint32_t offset)
{
    const ric_rings_seq_owner_state_t *owner = &ric_seq_owner[p].owner;
    if (owner->count > 1u && owner->count <= RIC_RINGS_SEQ_OWNER_MAX_NOTES &&
        owner->owner_id && ric_rings_seq_owner_notes_valid(owner->notes, owner->count))
        return 1;
    if (!ric_rings_seq_event_producer_stage_pitch(
            &ric_rings_event_transaction_storage, &ric_seq_owner[p], note, offset)) {
        ric_rings_event_fail_closed();
        return 0;
    }
    return 1;
}

static void ric_reverse_strum_flush(void)
{
    uint32_t i = 0u, h = 0u, p = live_project_track(0u);
    const ric_pitch_history_t *history = &ric_marbles_pitch_history;
    uint8_t note = history->initial;
    if ((ric_routing_block & (RIC_ROUTING_PITCH | RIC_ROUTING_STRUM)) != RIC_ROUTING_PITCH ||
        ric_rings_event_transaction_storage.failed_closed) {
        ric_reverse_strum_count = 0u;
        return;
    }
    /* The selected pitch at the block boundary is already latched; an
     * explicit offset-zero publication supersedes it, not a second retune. */
    if (history->count && history->offset[0] == 0u)
        note = history->note[h++];
    if (!ric_reverse_stage_pitch(p, note, 0u)) {
        ric_reverse_strum_count = 0u;
        return;
    }
    /* Both input lists are bounded and chronological. Pitch must precede all
     * equal-offset strum intents; pitch alone never allocates or excites.
     * Continue publishing pitch even when the strum queue is empty. */
    while ((i < ric_reverse_strum_count || h < history->count) &&
           !ric_rings_event_transaction_storage.failed_closed) {
        if (h < history->count &&
            (i >= ric_reverse_strum_count || history->offset[h] <= ric_reverse_strums[i].offset)) {
            note = history->note[h];
            if (!ric_reverse_stage_pitch(p, note, history->offset[h++])) break;
            continue;
        }
        const ric_reverse_strum_t *e = &ric_reverse_strums[i++];
        uint8_t release = e->transition == RIC_RINGS_SEQ_TRANSITION_RELEASE;
        uint8_t transition = ric_seq_resolve_transition(p, e->transition, &note, 1u);
        /* A held legato step must not emit duplicate NOTE_ON for an owner
         * that was just retuned. An ownerless slide is still a normal onset.
         * Existing multi-note owners are left alone until an explicit strum. */
        if (transition == RIC_RINGS_SEQ_TRANSITION_SLIDE) continue;
        if (!ric_seq_stage_now(p, transition, release ? 0 : &note,
                release ? 0u : 1u, e->velocity, e->offset))
            break;
    }
    ric_reverse_strum_count = 0u;
}

static void ric_forward_strum_flush(uint32_t n)
{
    uint32_t i;
    for (i = 0u; i < ric_mixed_strum_count && !ric_rings_event_transaction_storage.failed_closed; ++i) {
        marbles_rings_trigger_plan_t plan = {0};
        uint16_t offset = ric_mixed_strum_offsets[i];
        uint8_t mask = ric_mixed_strum_masks[i];
        plan.block_samples = n;
        if (mask & MARBLES_TRIGGER_MASK_T1) {
            plan.events[plan.event_count].sample_offset = offset;
            plan.events[plan.event_count++].source_mask = MARBLES_TRIGGER_MASK_T1;
        }
        if (mask & MARBLES_TRIGGER_MASK_T3) {
            plan.events[plan.event_count].sample_offset = offset;
            plan.events[plan.event_count++].source_mask = MARBLES_TRIGGER_MASK_T3;
        }
        if (!marbles_rings_trigger_plan_append_note(&plan, &rings_sequencer_owner_allocator,
                ric_pitch_history_at(&ric_standard_pitch_history, offset),
                100u, &ric_rings_event_transaction_storage))
            ric_rings_event_fail_closed();
    }
    ric_mixed_strum_count = 0u;
}

static void ric_seq_stage_transition(track_t *t, uint8_t transition,
    const uint8_t *notes, uint32_t note_count, uint8_t velocity)
{
    uint32_t p = trk_index(t), i;
    if (!ric_rings_staging_active || ric_seq_suppress_staging ||
        !ric_rings_target_track(t) ||
        (transition != RIC_RINGS_SEQ_TRANSITION_RELEASE && !ric_rings_standard_producer_enabled(t)))
        return;
    if (ric_seq_event_offset[p] != RIC_SEQ_EVENT_DEFERRED) {
        (void)ric_seq_stage_or_defer(p, transition, notes, note_count, velocity,
            ric_seq_event_offset[p]);
        return;
    }
    /* Validate the full deferred intent before copying into its bounded slot.
     * Resolve the owner only when this event is dispatched next block. */
    if ((transition == RIC_RINGS_SEQ_TRANSITION_RELEASE ||
         transition == RIC_RINGS_SEQ_TRANSITION_TIE)
            ? (notes || note_count)
            : (!note_count || !ric_rings_seq_owner_notes_valid(notes, note_count) ||
               (transition != RIC_RINGS_SEQ_TRANSITION_NOTE &&
                transition != RIC_RINGS_SEQ_TRANSITION_SLIDE &&
                transition != RIC_RINGS_SEQ_TRANSITION_RATCHET) ||
               !velocity || velocity > 127u)) {
        ric_rings_event_fail_closed();
        ric_seq_pending_count[p] = 0u;
        return;
    }
    if (ric_seq_pending_count[p] >= RIC_SEQ_PENDING_CAPACITY) {
        ric_rings_event_fail_closed();
        ric_seq_pending_count[p] = 0u;
        return;
    }
    i = ric_seq_pending_count[p]++;
    ric_seq_pending[p][i].transition = transition;
    ric_seq_pending[p][i].note_count = (uint8_t)note_count;
    ric_seq_pending[p][i].velocity = velocity;
    for (uint32_t k = 0u; k < note_count; ++k)
        ric_seq_pending[p][i].notes[k] = notes[k];
}

static void ric_seq_stage_release(track_t *t)
{
    ric_seq_stage_transition(t, RIC_RINGS_SEQ_TRANSITION_RELEASE, 0, 0u, 0u);
}

static void ric_seq_pending_flush(void)
{
    uint32_t p, i;
    for (p = 0u; p < NPART; ++p) {
        for (i = 0u; i < ric_seq_pending_count[p]; ++i) {
            ric_seq_pending_event_t *event = &ric_seq_pending[p][i];
            if (!ric_seq_stage_or_defer(p, event->transition,
                    event->note_count ? event->notes : 0,
                    event->note_count, event->velocity, 0u)) {
                ric_seq_pending_count[p] = 0u;
                return;
            }
        }
        ric_seq_pending_count[p] = 0u;
    }
}

/* Resolve a converted sequencer phase threshold to the real block sample.
 * A non-final external segment's exclusive end is the next segment's start;
 * the final block end is queued for offset zero of the following block. */
static int ric_seq_set_event_offset(track_t *t, uint32_t phase_threshold,
    const ric_midi_grid_segment_t *segment)
{
    uint32_t p = trk_index(t), block_samples =
        ric_rings_event_transaction_storage.midi.block_samples, at;
    if (segment) {
        if (ric_midi_grid_segment_threshold_offset(segment, phase_threshold, &at)) {
            ric_seq_event_offset[p] = at;
            return 1;
        }
        if (phase_threshold == segment->phase_advance &&
            !segment->include_segment_end) {
            if (segment->sample_after < block_samples)
                ric_seq_event_offset[p] = segment->sample_after;
            else
                ric_seq_event_offset[p] = RIC_SEQ_EVENT_DEFERRED;
            return 1;
        }
    } else if (!song.g[G_CLOCK]) {
        if (phase_threshold < block_samples) {
            ric_seq_event_offset[p] = phase_threshold;
            return 1;
        }
        if (phase_threshold == block_samples) {
            ric_seq_event_offset[p] = RIC_SEQ_EVENT_DEFERRED;
            return 1;
        }
    } else if (ric_midi_event_sample_active && !phase_threshold) {
        ric_seq_event_offset[p] = ric_midi_event_sample_offset;
        return 1;
    }
    ric_rings_event_fail_closed();
    ric_seq_event_offset[p] = 0u;
    return 0;
}
#else
#define ric_seq_stage_release(t) ((void)0)
#define ric_seq_stage_transition(t, tr, notes, count, velocity) ((void)0)
#define ric_seq_set_event_offset(t, phase, segment) ((void)(t), (void)(phase), (void)(segment), 0)
#endif

#if FELUCCA_RIC_EVENT_STAGING
/* Production ARP owner snapshots are persistent across input blocks. The
 * transaction itself is reinitialized once per block by events_block(). */
static ric_rings_arp_event_producer_t ric_arp_owner[NPART];

static void ric_arp_event_fail_closed(void)
{
    ric_rings_event_fail_closed();
}

static void ric_arp_stage_off(track_t *t)
{
    uint32_t p = trk_index(t);
    if (!ric_rings_staging_active || !ric_rings_target_track(t) ||
        !ric_arp_owner[p].owner_id) return;
    if (!ric_rings_arp_event_producer_off(&ric_rings_event_transaction_storage,
            &ric_arp_owner[p], ric_arp_event_offset[p]))
        ric_arp_event_fail_closed();
}

static void ric_arp_stage_on(track_t *t)
{
    uint32_t p = trk_index(t), i, count = 0u;
    uint8_t notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
    if (!ric_rings_staging_active || !ric_rings_target_track(t)) return;
    if (t->arp_note) notes[count++] = t->arp_note;
    for (i = 0u; i < 3u; ++i) {
        uint32_t j;
        uint8_t note = t->arp_ch[i];
        if (!note) continue;
        for (j = 0u; j < count && notes[j] != note; ++j) {}
        if (j == count && count < RIC_RINGS_NOTE_GROUP_MAX_NOTES)
            notes[count++] = note;
    }
    if (!count) return;
    if (!ric_rings_arp_event_producer_on(&ric_rings_event_transaction_storage,
            &ric_arp_owner[p], ric_arp_event_offset[p], notes, count, 100u))
        ric_arp_event_fail_closed();
}
#else
#define ric_arp_stage_off(t) ((void)0)
#define ric_arp_stage_on(t) ((void)0)
#endif

/* Legacy voices are keyed by pitch, not producer. Before ending a pitch, each
 * producer must leave it sounding while another producer still owns it. */
enum { NOTE_OWNER_INPUT, NOTE_OWNER_ARP, NOTE_OWNER_SEQ };
static void trk_note_off_owned(track_t *t, uint32_t note, uint32_t owner);

#if FELUCCA_RIC_EVENT_STAGING
/* Diagnostic-only producer handoff: keep the complete physical-key owner
 * transition even when legacy voice dispatch coalesces an overlapping pitch. */
static void ric_rings_stage_keyboard_at(uint32_t key, uint32_t block_samples, uint32_t offset,
                                     uint8_t kind, uint8_t velocity,
                                     const uint8_t *notes, uint32_t note_count)
{
    ric_rings_note_group_t group;
    if (!ric_rings_note_group_build_keyboard(&group, block_samples, offset, kind,
            (uint8_t)key, velocity, notes, note_count)) {
        ric_rings_event_transaction_storage.keyboard.count = 0u;
        ric_rings_event_transaction_storage.keyboard.overflow = 1u;
        ric_rings_event_transaction_storage.validated = 0u;
        return;
    }
    (void)ric_rings_event_push_keyboard(&ric_rings_event_transaction_storage, &group);
}
static void ric_rings_stage_keyboard(uint32_t key, uint32_t block_samples,
                                     uint8_t kind, uint8_t velocity,
                                     const uint8_t *notes, uint32_t note_count)
{
    ric_rings_stage_keyboard_at(key, block_samples, 0u, kind, velocity, notes, note_count);
}
#endif

/* MENU > MIDI > MIDI IN (G_ROUTE, up to 1.1.5 GLO > SYSTEM ROUT): the first channel (0..15) of the block of four that
 * plays tracks 1..4, -1 with SEL, -2 with TRACK (each track its own: song.mch). Stored
 * 0 CH1-4, 1 SEL, then (1.2, Discussion #143) 2 CH5-8, 3 CH9-12, 4 CH13-16, (1.5.5, #202) 5 TRACK */
static int32_t midi_base(void)
{
    uint32_t r = (uint32_t)song.g[G_ROUTE];
    return r == ROUTE_SEL ? -1 : r == ROUTE_TRACK ? -2 : r ? (int32_t)(r - 1u) * 4 : 0;
}
/* MIDI channel 0..15 of track i (keys -> MIDI out): its channel in ROUT's block (SEL, CH1-4: 1..4); TRACK its own (OMNI,
 * OFF: as CH1-4) */
static uint32_t trk_midi_ch(uint32_t i)
{
    int32_t b = midi_base();
    if (b == -2)
        return mch_get(i) < 16u ? mch_get(i) : i % NTRK;
    return (b > 0 ? (uint32_t)b : 0u) + i % NTRK;
}

static int drum_track(const track_t *t) { return ENGINES[eng_idx(t->eng_req)] == &ENG_DRUM; }

/* the 27 keys from F: black or white, and the key's place among the keys of its colour (white 0..15, black
 * 0..10). The DRUM grid: white keys are steps, black keys 1..8 lanes, 9 ACC, 10 / 11 the page */
static int key_black(uint32_t k) { return (int)((0x54Au >> ((k + 5u) % 12u)) & 1u); }
static uint32_t key_place(uint32_t k)
{
    uint32_t i, n = 0;
    for (i = 0; i < k; i++)
        n += (uint32_t)(key_black(i) == key_black(k));
    return n;
}
enum { GK_ACC = NLANE, GK_PGDN, GK_PGUP };       /* black keys 9..11 on the grid */
/* the DRUM grid: key k's lane note (black keys 1..8), KB_SILENT for the rest. Out of line (1.5): called from the audio
 * ISR's key loop only on a key change; inlined there, its % 12 and key_place's loop sat in the ISR's static cost
 * (tests/target_budget.py) for a path that runs once per key press */
static __attribute__((noinline)) uint8_t grid_key_note(uint32_t k)
{
    return key_black(k) && key_place(k) < NLANE ? DRUM_LANE_NOTE[key_place(k)] : KB_SILENT;
}
/* GLO > SONG (song.grid 3): key k's slot, the white keys A3 B3 C4 D4 (white places 2..5: keys 4 6 7 9 from F) A..D; -1 = a
 * key that plays. A table, not key_place (a loop); the audio ISR's key loop reads SONG_KEYS, the same keys */
#define SONG_KEYS (1u << 4 | 1u << 6 | 1u << 7 | 1u << 9)
static int32_t song_key(uint32_t k)
{
    static const int8_t S[10] = {-1, -1, -1, -1, 0, -1, 1, 2, -1, 3};
    return k < 10u ? S[k] : -1;
}

static uint32_t scale_mask(const track_t *t)
{
    return SCALE_MASK[clamp(t->p[P_SCALE], 0, sizeof SCALE_MASK / sizeof SCALE_MASK[0] - 1)];
}

/* note n moved down onto the track's scale (ROOT, SCALE): QNT SNAP's keys and QNT SEQ's sequenced notes */
static int32_t scale_snap(const track_t *t, int32_t n)
{
    uint32_t mask = scale_mask(t), guard = 12;
    while (guard-- && !((mask >> (uint32_t)((n - t->p[P_ROOT] + 120) % 12)) & 1u))
        n--;
    return n;
}

enum { QN_OFF, QN_SNAP, QN_WHITE, QN_SEQ, QN_SEQT };   /* P_QUANT (SEQ+T, 1.5.6 #218: appended; older firmware loads SEQ) */

/* the engine's own key map (DRUM's GM map, slices) for key k, -1 none */
static int32_t kb_engine(const track_t *t, uint32_t k)
{
    const engine_t *e = ENGINES[eng_idx(t->eng_req)];   /* (the engine it switches to) */
    return e->keys ? e->keys(t, k) : -1;
}

/* key k's note with the octave buttons at oct: QNT, ROOT, SCALE, TRN (KB_SILENT: a black key under WHITE). The keys
 * (kb_map) and the arp's latched keys (arp_list, #191: as the keys play now, the octave they were pressed in) */
static uint32_t kb_pitch(const track_t *t, uint32_t k, int32_t oct)
{
    static const int8_t DEGREE[12] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6};
    int32_t n = 53 + (int32_t)k;
    if (t->p[P_QUANT] == QN_SNAP || t->p[P_QUANT] >= QN_SEQ)   /* SNAP (and SEQ, SEQ+T): every key, rounded down */
        return (uint32_t)clamp(scale_snap(t, n + 12 * oct + t->p[P_TRANS]), 0, 127);
    if (t->p[P_QUANT] == QN_WHITE) {                    /* WHITE: white keys walk the scale, black keys are silent */
        uint32_t mask = scale_mask(t), i;
        int32_t count = 0, degree = DEGREE[n % 12], wo;
        if (degree < 0)
            return KB_SILENT;
        /* C4 is the root. Walk scale degrees on successive white keys, including
         * below C4; scales with 5, 6, 8 or 12 notes still have no duplicated degrees. */
        degree += (n / 12 - 5) * 7;
        for (i = 0; i < 12u; i++)
            count += (mask >> i) & 1u;
        wo = degree / count;
        degree %= count;
        if (degree < 0) {
            degree += count;
            wo--;
        }
        for (i = 0; i < 12u; i++)
            if ((mask >> i) & 1u) {
                if (!degree)
                    break;
                degree--;
            }
        n = 60 + t->p[P_ROOT] + 12 * wo + (int32_t)i;
    }
    return (uint32_t)clamp(n + 12 * oct + t->p[P_TRANS], 0, 127);
}

static uint32_t kb_map(const track_t *t, uint32_t k)
{
    int32_t n = kb_engine(t, k);
    return n >= 0 ? (uint32_t)n : kb_pitch(t, k, song.octave);
}

#include "chord.c"

/* ------------------------------------------------------------- arp --- */
static void arp_add(track_t *t, uint32_t note)
{
    uint32_t i, k = in_key - 1u;
    if (t->p[P_AHOLD] && t->arp_phys == 0u)
        t->nheld = 0;                               /* new chord replaces the latched one */
    t->arp_phys++;                                  /* every key-down: arp_remove counts every key-up */
    for (i = 0; i < t->nheld; i++)
        if (t->held[i] == note)
            return;                                 /* repeated note-on: not a new note */
    if (t->nheld < 16u) {
        /* #191: a key the track's scale keyboard maps (not the DRUM grid, not an engine's own map) is kept as that
         * key, so TRN, ROOT, SCALE and QNT reach the notes the arp holds (arp_list); the octave stays the one it was
         * pressed in. Anything else (MIDI IN) plays as it came, as before */
        uint8_t *hk = held_key[trk_index(t)];
        hk[t->nheld] = in_key && song.grid != 1u && kb_engine(t, k) < 0
                           ? (uint8_t)(in_key | (uint32_t)(song.octave + 3) << 5) : 0u;
        held_dt[trk_index(t)][t->nheld] = (int8_t)(hk[t->nheld] ? (int32_t)note - kb_note[k] : 0);
        t->held[t->nheld++] = (uint8_t)note;
    }
    if (t->nheld == 1u) {
        t->arp_pos = 0xFFFFFFF;                     /* fire on this block */
        t->arp_idx = 0xFFFFFFFFu;
    }
}

static void arp_remove(track_t *t, uint32_t note)
{
    uint32_t i, k = 0;
    uint8_t *hk = held_key[trk_index(t)];
    int8_t *dt = held_dt[trk_index(t)];
    if (t->arp_phys)
        t->arp_phys--;
    if (t->p[P_AHOLD])
        return;
    for (i = 0; i < t->nheld; i++)
        if (t->held[i] != note) {
            hk[k] = hk[i];
            dt[k] = dt[i];
            t->held[k++] = t->held[i];
        }
    t->nheld = (uint8_t)k;
}

static void rec_note(track_t *t, uint32_t note, uint32_t vel);
static void rec_release(track_t *t, uint32_t note);
static int rec_on(const track_t *t) { return (((song.rec & ~step_record_mask) >> trk_index(t)) & 1u) && song.playing && !chain.running; }

#include "motion.c"

/* the ARP's modes (P_AMODE). Append-only: a stored value keeps its meaning. ORD (1.2, it played as UP before) plays
 * the held notes in the order they were pressed, whatever ARP 2's ORD switch says (that switch orders the list of the
 * other modes). 1.2 (Discussion #95), over the note list (the held notes low to high, or as played,
 * across OCT octaves), C E G held: DNUP G E C E; UP+8 C E G C' (the first note again an octave above the top);
 * CONV C G E (outside in); DIVG E G C (inside out); PINKY C G E G (the top note between the others); THUMB
 * C E C G (the bottom one); WALK a random step up or down the list (bouncing off its ends); CHORD all the held
 * notes together (the first 4), an octave higher each step through OCT */
enum { AM_OFF, AM_UP, AM_DN, AM_UPDN, AM_RND, AM_ORD, AM_REPEAT, AM_DNUP, AM_UP8, AM_CONV, AM_DIVG, AM_PINKY,
       AM_THUMB, AM_WALK, AM_CHORD };

/* External clock advances exact quarter notes; sequencer/ARP periods are whole
 * samples. Carry the fractional difference instead of accumulating floor()
 * error each step. Separate carries retain polymeter and each ARP rate. */
#define MIDI_CLOCK_GRID 24000u                    /* fixed units per quarter, divisible by every DIV denominator */
typedef struct { uint32_t remainder; } midi_grid_t;
static midi_grid_t midi_seq_grid[NTRK], midi_arp_grid[NPART], midi_click_grid, midi_beat_grid;
static ric_midi_grid_segment_t midi_seq_segment[NTRK];
/* ARP phase is independent of sequencer phase/rate. Preserve its own external
 * clock segment so future owner-event dispatch can resolve ARP crossings to
 * physical block sample offsets without reconstructing a different carry. */
static ric_midi_grid_segment_t midi_arp_segment[NPART];
static ric_arp_timing_config_t ric_arp_timing[NPART];
static __attribute__((noinline)) void midi_grid_reset(void)
{
    memset(midi_seq_grid, 0, sizeof midi_seq_grid);
    memset(midi_seq_segment, 0, sizeof midi_seq_segment);
    memset(midi_arp_segment, 0, sizeof midi_arp_segment);
    memset(midi_arp_grid, 0, sizeof midi_arp_grid);
    memset(&midi_click_grid, 0, sizeof midi_click_grid);
    memset(&midi_beat_grid, 0, sizeof midi_beat_grid);
}
/* Project restore calls this with the audio IRQ masked, after seq_stop(). */
void seq_arp_timing_reset_all(void)
{
    uint32_t i;
    for (i = 0; i < NPART; i++)
        (void)ric_arp_timing_reset(&ric_arp_timing[i], &trk[i].arp_pos,
                                   &midi_arp_grid[i].remainder);
}

static __attribute__((noinline)) uint32_t midi_grid_advance(midi_grid_t *g, uint32_t n, uint32_t div)
{
    uint32_t quarter = beat_samples();
    uint32_t denominator = div < 6u ? DIV_DEN[div] : 0u;
    return ric_midi_grid_advance_segment(&g->remainder, n, quarter, denominator);
}
static __attribute__((noinline)) uint32_t midi_seq_preview(const track_t *t, uint32_t n)
{
    midi_grid_t copy = midi_seq_grid[trk_index(t)];
    return midi_grid_advance(&copy, n, (uint32_t)t->p[P_SDIV]);
}

static void arp_forget(track_t *t)               /* (its notes ended otherwise: trk_all_off) */
{
#if FELUCCA_RIC_EVENT_STAGING
    ric_rings_arp_event_producer_forget(&ric_arp_owner[trk_index(t)]);
#endif
    t->arp_note = t->arp_ch[0] = t->arp_ch[1] = t->arp_ch[2] = 0;
}

/* CHORD's notes. Not inlined: they run once an arp step, and kept out of the audio ISR's loop over the tracks
 * (tests/target_budget.py) */
static __attribute__((noinline)) void arp_chord_off(track_t *t, int rec)   /* the other notes end */
{
    uint32_t i;
    for (i = 0; i < 3u; i++)
        if (t->arp_ch[i]) {
            if (rec)
                rec_release(t, t->arp_ch[i]);
            trk_note_off_owned(t, t->arp_ch[i], NOTE_OWNER_ARP);
            t->arp_ch[i] = 0;
        }
}

static __attribute__((noinline)) void arp_chord(track_t *t, const uint32_t *list, uint32_t n)
{
    uint32_t i, nt, top = 0, o = t->arp_idx % (uint32_t)(t->p[P_AOCT] > 0 ? t->p[P_AOCT] : 1);
    if (n > 4u)
        n = 4u;
    for (i = 0; i < n; i++) {                       /* the held notes (sorted or as played), o octaves up */
        nt = (uint32_t)clamp((int32_t)list[i] + 12 * (int32_t)o, 0, 127);
        if (nt == 127u && top++)
            continue;                               /* (notes clamped onto the top one: once) */
        if (!t->arp_note)
            t->arp_note = (uint8_t)nt;
        else
            t->arp_ch[i - 1u] = (uint8_t)nt;
        if (rec_on(t))
            rec_note(t, nt, 100);
        trk_note_on(t, nt, 100);
    }
}

static void arp_silence(track_t *t)              /* the sounding arp note(s) end */
{
    ric_arp_stage_off(t);
    if (t->arp_ch[0] | t->arp_ch[1] | t->arp_ch[2])
        arp_chord_off(t, rec_on(t));
    trk_note_off_owned(t, t->arp_note, NOTE_OWNER_ARP);
    if (rec_on(t))
        rec_release(t, t->arp_note);
    t->arp_note = 0;
}

static void arp_off(track_t *t)                  /* the sounding arp note(s) end (a recorded one too) */
{
    ric_arp_stage_off(t);
    if (t->arp_ch[0] | t->arp_ch[1] | t->arp_ch[2])
        arp_chord_off(t, rec_on(t));
    trk_note_off_owned(t, t->arp_note, NOTE_OWNER_ARP);
    if (rec_on(t))
        rec_release(t, t->arp_note);
    t->arp_note = 0;
}

/* the place in the note list (len notes) the step arp_idx plays (not inlined, as arp_chord); UP+8 adds its note */
static __attribute__((noinline)) uint32_t arp_pick(track_t *t, uint32_t *list, uint32_t len)
{
    uint32_t i = t->arp_idx, m = (uint32_t)t->p[P_AMODE], cyc, k, w;
    if (m == AM_UP8 && len < 64u)                   /* UP+8: the first note again over the top */
        list[len++] = (uint32_t)clamp((int32_t)list[0] + 12 * t->p[P_AOCT], 0, 127);
    cyc = len > 1u ? 2u * len - 2u : 1u;
    k = i % cyc;
    switch (m) {
    case AM_DN:
        return len - 1u - i % len;
    case AM_UPDN:
        return k < len ? k : cyc - k;
    case AM_DNUP:
        return k < len ? len - 1u - k : k - (len - 1u);
    case AM_RND:
        return rng() % len;
    case AM_CONV:
    case AM_DIVG:
        k = i % len;
        if (m == AM_DIVG)
            k = len - 1u - k;
        return (k & 1u) ? len - 1u - k / 2u : k / 2u;
    case AM_PINKY:
        return len < 2u ? 0u : (k & 1u) ? len - 1u : k / 2u;
    case AM_THUMB:
        return len < 2u ? 0u : (k & 1u) ? 1u + k / 2u : 0u;
    case AM_WALK:
        w = t->arp_walk;
        if (!i)
            w = 0;                                  /* (from the bottom) */
        else if (w >= len)
            w = len - 1u;                           /* (notes let go) */
        else if (len > 1u)
            w = !w ? 1u : w == len - 1u ? w - 1u : (rng() >> 7) & 1u ? w + 1u : w - 1u;
        t->arp_walk = (uint8_t)w;
        return w;
    default:
        return i % len;
    }
}

/* n: samples the arp advances by (the external clock's while it runs, 0 stopped); gate_n: samples its
 * gate counts down by (real time when the external transport stops: a tapped or latched note still ends) */
static volatile uint32_t beat_pos, beat_n;      /* samples into the beat, the beat of the bar (0..3) */

/* the metronome (click.c) and the count-in (1.1, Discussion #131). The click follows the song tempo's quarter notes
 * (BPM, or the external clock's 24 pulses), 4 to the bar, the first accented, whatever a track's DIV or SWING: a beat is
 * four 1/16 steps as the sequencer counts them (click_beat_len: 4 x div_samples(1/16), which may be a few samples
 * shorter than beat_samples, so the click never drifts from the 1/16 tracks it is recorded against). clk_pos and
 * clk_step count the 1/16 steps as seq_tick counts a 1/16 track's (and midi_clock_pulse rescales clk_pos with them when
 * an external clock's tempo moves): CLK_START at seq_start clicks the first beat in the block step 0 starts in, and
 * beat k in the block a 1/16 track's step 4k starts in (every 4th step; step 0 of 16, the bar's first, accented).
 * The count-in: with MENU > COUNT-IN on, PLAY from stop with a track armed (REC while stopped starts PLAY too) on
 * the internal clock counts cin_total beats first (1 or 2 bars, clicked whatever CLICK is), then
 * starts the sequencer at step 1 exactly that many beats later (song.playing stays 0 until then: nothing plays or
 * records; the keys sound). A note into an armed track in the count-in's last eighth (the second half of its last
 * beat) is recorded onto step 1 when it starts (cin_keep, cin_flush), held on or let go as it was. An external clock
 * never counts in (its Start starts). STOP (seq_stop) cancels it. */
#define CLK_START 0xFFFFFFFFu
static uint32_t clk_pos = CLK_START, clk_step;  /* samples into the 1/16 step, the step of the bar (0..15) */
static volatile uint8_t cin_left, cin_total;    /* the count-in's beats still to come (0: none), of how many */
static volatile uint32_t cin_pos;               /* samples into its beat playing */
static uint8_t cin_flush;                       /* the count-in ended in this block: record what was kept */
static uint8_t cin_note[NTRK][4], cin_vel[NTRK][4], cin_n[NTRK], cin_up[NTRK];   /* kept notes; cin_up bit k: let go */
static int seq_counting(void) { return cin_left != 0u; }
static uint32_t click_beat_len(void) { return 4u * div_samples(2); }   /* DIV 2: 1/16 */
static int click_wanted(void)                  /* CLICK REC: while a track is armed (not in a song: no recording) */
{
    return click_mode == CLICK_ON || (click_mode == CLICK_REC && song.rec && !chain.running);
}
/* the arp's note list (list, its length returned; 0: nothing to play): the held notes (sorted or as played) over OCT
 * octaves, *cnt of them. #191: the notes as they play now, a key's mapped again through kb_pitch (TRN, ROOT, SCALE,
 * QNT now, the octave it was pressed in; a chord's note as far above it), the rest (MIDI IN) as they came; each once
 * (two keys may meet on one note now), a key silent now (a black key, QNT WHITE since) left out. With nothing changed
 * since the keys were pressed, exactly the list of held[] as before */
static uint32_t arp_list(const track_t *t, uint32_t *list, uint32_t *cnt)
{
    uint32_t i, j, n = 0, x, s, last = 0, len = 0, o;
    const uint8_t *hk = held_key[trk_index(t)];
    const int8_t *dt = held_dt[trk_index(t)];
    for (i = 0; i < t->nheld; i++) {
        x = t->held[i];
        if ((s = hk[i]) != 0u) {
            x = kb_pitch(t, (s & 31u) - 1u, (int32_t)(s >> 5) - 3);
            if (x == KB_SILENT)
                continue;
            x = (uint32_t)clamp((int32_t)x + dt[i], 0, 127);
        }
        last = x;
        for (j = 0; j < n && list[j] != x; j++)
            ;
        if (j == n)
            list[n++] = x;
    }
    *cnt = n;
    if (!t->p[P_AORDER] && t->p[P_AMODE] != AM_ORD)   /* (ORD: as pressed, held[] keeps that order) */
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && list[j - 1] > list[j]; j--) {
                x = list[j];
                list[j] = list[j - 1];
                list[j - 1] = x;
            }
    for (o = 0; o < (uint32_t)t->p[P_AOCT]; o++)
        for (i = 0; i < n && len < 64u; i++)
            list[len++] = clamp((int32_t)list[i] + 12 * (int32_t)o, 0, 127);
    if (n && t->p[P_AMODE] == AM_REPEAT) { list[0] = last; len = 1; } /* REPEAT: last played note, no octave traversal */
    return len;
}

/* an arp step starts (period: its length): the next note of the list. Not inlined: once a step, kept out of the audio
 * ISR's loop over the tracks (tests/target_budget.py) */
static __attribute__((noinline)) void arp_fire(track_t *t, uint32_t period)
{
    uint32_t cnt, list[64], len, j;
    if (!(len = arp_list(t, list, &cnt))) {        /* (every key silent now: QNT WHITE's black keys) */
        if (t->arp_note)
            arp_off(t);
        return;
    }
    t->arp_idx++;
    j = t->p[P_AMODE] == AM_CHORD ? 0u : arp_pick(t, list, len);
    if (t->arp_note)
        arp_off(t);
    if ((uint32_t)(rng() & 127u) <= (uint32_t)t->p[P_APROB]) {
        t->arp_off = period * (uint32_t)t->p[P_AGATE] / 128u;
        if (t->p[P_AMODE] == AM_CHORD) {            /* CHORD: the first 4 notes, an octave up each step */
            arp_chord(t, list, cnt);
            ric_arp_stage_on(t);
            return;
        }
        t->arp_note = (uint8_t)list[j];
        if (rec_on(t))
            rec_note(t, t->arp_note, 100);           /* recording: what the arp plays */
        trk_note_on(t, t->arp_note, 100);
        ric_arp_stage_on(t);
    }
}

static __attribute__((noinline)) void arp_external_due(track_t *t,
    uint32_t period, int32_t sw, uint32_t phase_before,
    const ric_midi_grid_segment_t *segment)
{
#if FELUCCA_RIC_EVENT_STAGING
    ric_arp_timeline_crossing_t crossings[RIC_ARP_TIMELINE_MAX_CROSSINGS];
    uint32_t list[64], count = 0u, phase_after = 0u, next_index = 0u;
    uint32_t p = trk_index(t), block_samples = segment
        ? segment->block_samples : ric_rings_event_transaction_storage.midi.block_samples;
    uint32_t held_count = 0u, i;
    uint8_t advances = (uint8_t)(arp_list(t, list, &held_count) != 0u);
    if (!segment || !ric_arp_timeline_collect_with_index_advance(phase_before,
            segment->phase_advance, period, (uint32_t)sw, t->arp_idx,
            advances, block_samples, segment, crossings,
            RIC_ARP_TIMELINE_MAX_CROSSINGS, &count, &phase_after,
            &next_index)) {
        ric_arp_event_fail_closed();
        /* Preserve legacy playback if staging metadata is invalid. */
        while (t->arp_pos >= period + (uint32_t)((t->arp_idx & 1u) ? sw : -sw)) {
            t->arp_pos -= period + (uint32_t)((t->arp_idx & 1u) ? sw : -sw);
            ric_arp_event_offset[p] = segment ? segment->sample_before : 0u;
            arp_fire(t, period);
        }
        return;
    }
    {
        uint32_t previous_threshold = 0u;
        for (i = 0u; i < count; ++i) {
            if (t->arp_note) {
                uint32_t elapsed = crossings[i].phase_threshold - previous_threshold;
                if (t->arp_off <= elapsed) {
                    uint32_t expiry = previous_threshold + t->arp_off, at;
                    if (ric_midi_grid_segment_threshold_offset(segment, expiry, &at)) {
                        ric_arp_event_offset[p] = at;
                        arp_off(t);
                    } else {
                        /* Exact segment-end expiry is deferred to offset zero next segment. */
                        t->arp_off = 0u;
                    }
                } else {
                    t->arp_off -= elapsed;
                }
            }
            ric_arp_event_offset[p] = crossings[i].sample_offset;
            arp_fire(t, period);
            previous_threshold = crossings[i].phase_threshold;
        }
        if (t->arp_note) {
            uint32_t remaining = segment->phase_advance - previous_threshold;
            if (t->arp_off <= remaining) {
                uint32_t expiry = previous_threshold + t->arp_off, at;
                if (ric_midi_grid_segment_threshold_offset(segment, expiry, &at)) {
                    ric_arp_event_offset[p] = at;
                    arp_off(t);
                } else {
                    t->arp_off = 0u;
                }
            } else {
                t->arp_off -= remaining;
            }
        }
    }
    t->arp_pos = phase_after;
    (void)next_index; /* arp_fire is authoritative for index advancement. */
#else
    uint32_t duration = period + (uint32_t)((t->arp_idx & 1u) ? sw : -sw);
    (void)phase_before; (void)segment;
    while (t->arp_pos >= duration) {
        t->arp_pos -= duration;
        arp_fire(t, period);
        duration = period + (uint32_t)((t->arp_idx & 1u) ? sw : -sw);
    }
    if (t->arp_note) {
        if (t->arp_off <= t->arp_pos) arp_off(t);
        else t->arp_off -= t->arp_pos;
    }
#endif
}

static void arp_step(track_t *t, uint32_t n, uint32_t gate_n,
    const ric_midi_grid_segment_t *external_segment)
{
    uint32_t period, phase_before = t->arp_pos;
    int32_t sw;
#if FELUCCA_RIC_EVENT_STAGING
    uint32_t p = trk_index(t), at;
    uint32_t block_samples = ric_rings_event_transaction_storage.midi.block_samples;
#endif
    if (t->arp_note) {
#if FELUCCA_RIC_EVENT_STAGING
        if (song.g[G_CLOCK] && song.playing && external_segment) {
            if (!t->arp_off) {
                ric_arp_event_offset[trk_index(t)] = external_segment->sample_before;
                arp_off(t);
            }
        } else
#endif
        if (t->arp_off <= gate_n) {
#if FELUCCA_RIC_EVENT_STAGING
            int due = 0;
            if (song.g[G_CLOCK] && song.playing && external_segment)
                due = ric_midi_grid_segment_threshold_offset(
                    external_segment, t->arp_off, &at);
            else if (!song.g[G_CLOCK] || !song.playing) {
                if (!t->arp_off) { at = 0u; due = 1; }
                else due = ric_arp_timeline_gate_expiry(0u, t->arp_off,
                    block_samples, &at);
            }
            if (due) {
                ric_arp_event_offset[p] = at;
                arp_off(t);
            } else {
                /* Exact block/segment-end expiry belongs to the next block. */
                t->arp_off = 0u;
            }
#else
            arp_off(t);
#endif
        } else {
            t->arp_off -= gate_n;
        }
    }
    if (!t->p[P_AMODE] || !t->nheld) {
        if (!t->nheld && t->arp_note) {
#if FELUCCA_RIC_EVENT_STAGING
            ric_arp_event_offset[p] = 0u;
#endif
            arp_off(t);
        }
        return;
    }
    period = div_samples((uint32_t)t->p[P_ARATE]);
    sw = t->p[P_ASWING] * (int32_t)period / 250;
    t->arp_pos += n;
    if (t->arp_pos < period + (uint32_t)((t->arp_idx & 1u) ? sw : -sw) &&
        t->arp_pos != 0xFFFFFFFu + n &&
        !(song.g[G_CLOCK] && song.playing && external_segment &&
          t->arp_note && t->arp_off <= n)) {
#if FELUCCA_RIC_EVENT_STAGING
        if (song.g[G_CLOCK] && song.playing && external_segment &&
            t->arp_note && t->arp_off > n)
            t->arp_off -= n;
#endif
        return;
    }
    if (song.g[G_CLOCK] && t->arp_pos != 0xFFFFFFFu + n) {
        arp_external_due(t, period, sw, phase_before, external_segment);
        return;
    }
    if (song.g[G_CLOCK]) midi_arp_grid[trk_index(t)].remainder = 0;
#if FELUCCA_RIC_EVENT_STAGING
    {
        ric_arp_timeline_crossing_t crossing[RIC_ARP_TIMELINE_MAX_CROSSINGS];
        uint32_t count = 0u, phase_after = 0u, next_index = 0u;
        uint32_t list[64], held_count = 0u;
        uint8_t advances = (uint8_t)(arp_list(t, list, &held_count) != 0u);
        if (!ric_arp_timeline_collect_with_index_advance(phase_before, n,
                period, (uint32_t)sw, t->arp_idx, advances, block_samples, 0,
                crossing, RIC_ARP_TIMELINE_MAX_CROSSINGS, &count,
                &phase_after, &next_index)) {
            ric_arp_event_fail_closed();
            ric_arp_event_offset[p] = 0u;
            t->arp_pos = 0u;
            arp_fire(t, period);
            return;
        }
        if (!count) {
            /* Exact block-end crossing is deferred to offset zero next block. */
            t->arp_pos = phase_after;
            return;
        }
        ric_arp_event_offset[p] = external_segment
            ? external_segment->sample_before
            : (ric_midi_event_sample_active ? ric_midi_event_sample_offset
                                             : crossing[0].sample_offset);
        t->arp_pos = 0u; /* preserve legacy internal-clock single-fire behaviour */
        arp_fire(t, period);
        (void)next_index;
    }
#else
    t->arp_pos = 0;
    arp_fire(t, period);
#endif
}

static void arp_tick(track_t *t, uint32_t n) { arp_step(t, n, n, 0); }

/* -------------------------------------------------------- note input --- */
/* the length of step idx in samples: SWING (the track's + the global, at most 100) makes the even steps longer
 * and the odd ones shorter, so every odd step starts late */
static uint32_t step_samples(const track_t *t, uint32_t period, uint32_t idx)
{
    return swing_step_len(t, period, idx);   /* core.h: own + global, at most 100 */
}

/* NUDGE (1.2, #162): a note `off` samples from the start of the step it goes into, in 1/NUDGE_DIV of the step (period),
 * rounded (step_set_nudge keeps -8..+7): the first note of a fresh step sets it; QUANTIZE (P_SQNT) decides whether it
 * plays (not inlined: its divide stays out of the audio ISR's loops) */
static __attribute__((noinline)) int32_t rec_nudge(int32_t off, uint32_t period)
{
    return (off * NUDGE_DIV + (off < 0 ? -(int32_t)period / 2 : (int32_t)period / 2)) / (int32_t)(period ? period : 1u);
}

/* live recording: the note goes into the nearest step, as swung (the one playing, or
 * the next one when it is past the middle of the playing one). Overdub: a step that
 * holds notes gets this one added (a chord of up to 4; when full, the last note is
 * replaced); MONO / LEGATO / UNISON parts keep one note per step, as step entry does.
 * Held on (synth parts): each further step the sequencer enters while the note is
 * held becomes a TIE (rec_hold), up to the pattern length; a release before the middle
 * of the last one puts that step back (rec_release), so a short note stays one step.
 * A note recorded into another step ends the hold before (the step model ties the
 * notes of one step only). */
static void rec_note(track_t *t, uint32_t note, uint32_t vel)
{
    uint32_t len = t->p[P_SLEN] > 0 ? (uint32_t)t->p[P_SLEN] : 1u, idx = t->seq_idx % len, k;
    uint32_t period = div_samples((uint32_t)t->p[P_SDIV]), cur = step_samples(t, period, t->seq_idx);
    uint32_t next = t->seq_pos > cur / 2u, sounds;
    int32_t off = rec_nudge(t->seq_pos >= cur ? 0 : next ? -(int32_t)(cur - t->seq_pos) : (int32_t)t->seq_pos, period);
    step_t *s;
    if (next)
        idx = (idx + 1u) % len;
    s = &t->step[idx];
    /* the step's notes play later in this pass (it is the next one, not played early yet, or the one playing whose
     * nudge has not come yet): what sounds now must not play again there (rskip) */
    sounds = next ? t->nd_fired != idx + 1u : t->nd_late != ND_NONE;
    if (drum_track(t)) {                            /* DRUM: into the grid, no holds (hits) */
        uint32_t l = drum_lane(note);
        if (s->time != ST_NOTE || (!s->n && !s->hit)) {
            s->n = s->hit = s->acc = 0;
            s->flags = 0;
            s->vel = 0;
            step_set_nudge(s, off);
        }
        s->time = ST_NOTE;
        if (note == DRUM_LANE_NOTE[l]) {            /* a lane's note: its hit */
            s->hit |= (uint8_t)(1u << l);
            if (vel > 110)
                s->acc |= (uint8_t)(1u << l);
        } else {                                    /* another GM drum (a low tom, a crash): a note */
            for (k = 0; k < s->n && s->note[k] != note; k++)
                ;
            if (k == s->n) {
                if (s->n < 4u)
                    s->n++;
                s->note[s->n - 1u] = (uint8_t)note;
            }
            if (vel > 110)
                s->flags |= SF_ACCENT;
        }
        if (vel > s->vel)
            s->vel = (uint8_t)vel;
        t->seq_active = 1;
        if (sounds) {
            if (t->rskip_idx != idx)
                t->rskip_n = 0;
            t->rskip_idx = (uint8_t)idx;
            if (t->rskip_n < NLANE)
                t->rskip[t->rskip_n++] = (uint8_t)note;
        }
        return;
    }
    if (s->time != ST_NOTE || !s->n || trk_vmode(t) != V_POLY) {
        s->n = 0;                                   /* a fresh step */
        s->flags = 0;
        s->vel = 0;
        step_set_nudge(s, off);
    }
    for (k = 0; k < s->n && s->note[k] != note; k++)
        ;
    if (k == s->n) {
        if (s->n < 4u)
            s->n++;
        s->note[s->n - 1u] = (uint8_t)note;
    }
    s->time = ST_NOTE;
    if (vel > 110)
        s->flags |= SF_ACCENT;
    if (vel > s->vel)
        s->vel = (uint8_t)vel;
    t->seq_active = 1;
    if (sounds) {                                   /* it sounds now: the step must not trigger it again */
        if (t->rskip_idx != idx)
            t->rskip_n = 0;
        t->rskip_idx = (uint8_t)idx;
        if (t->rskip_n < 4u)
            t->rskip[t->rskip_n++] = (uint8_t)note;
    }
    if (!t->rh_n || t->rh_start != idx) {           /* a new hold (one in another step ends) */
        t->rh_n = 0;
        t->rh_start = (uint8_t)idx;
        t->rh_ties = 0;
    }
    for (k = 0; k < t->rh_n && t->rh_note[k] != note; k++)
        ;
    if (k == t->rh_n && t->rh_n < 4u)
        t->rh_note[t->rh_n++] = (uint8_t)note;      /* a chord: held until its last key is up */
}

/* the sequencer enters step idx (before playing it): a recorded note still held ties into it */
static void rec_hold(track_t *t, uint32_t idx, uint32_t len)
{
    step_t *s;
    uint32_t k;
    if (!t->rh_n)
        return;
    if (!(((song.rec & ~step_record_mask) >> trk_index(t)) & 1u) || t->rh_ties + 1u >= len) {
        t->rh_n = 0;                                /* disarmed, or the whole pattern is this note */
        return;
    }
    if (idx == t->rh_start)
        return;                                     /* (recorded ahead into the step now starting) */
    s = &t->step[idx];
    t->rh_bak = *s;
    t->rh_last = (uint8_t)idx;
    t->rh_ties++;
    for (k = 0; k < 4u; k++)
        s->note[k] = 0;
    s->n = 0;
    s->time = ST_TIE;
    s->flags = 0;
    s->vel = 0;
    s->hit = s->acc = 0;
}

/* a key of a recorded note is up: the hold ends with the last one */
static void rec_release(track_t *t, uint32_t note)
{
    uint32_t i, k = 0;
    for (i = 0; i < t->rh_n; i++)
        if (t->rh_note[i] != note)
            t->rh_note[k++] = t->rh_note[i];
    if (k == t->rh_n || (t->rh_n = (uint8_t)k))
        return;                                     /* not one of them, or others still held */
    if (t->rh_ties && t->seq_idx == t->rh_last &&
        t->seq_pos < step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), t->seq_idx) / 2u)
        t->step[t->rh_last] = t->rh_bak;            /* released early in it: not held into this step */
}

/* a note into armed track t in the count-in's last eighth: kept for step 1 (cin_flush); once each, 4 per track */
static __attribute__((noinline)) void cin_keep(track_t *t, uint32_t note, uint32_t vel)
{
    uint32_t i = trk_index(t), k;
    if (cin_left != 1u || cin_pos < click_beat_len() / 2u || !(((song.rec & ~step_record_mask) >> i) & 1u) || t->p[P_AMODE])
        return;
    for (k = 0; k < cin_n[i] && cin_note[i][k] != note; k++)
        ;
    if (k == cin_n[i]) {
        if (k == 4u)
            return;
        cin_n[i]++;
    }
    cin_note[i][k] = (uint8_t)note;
    cin_vel[i][k] = (uint8_t)vel;
    cin_up[i] &= (uint8_t)~(1u << k);
}

static void input_on_at(track_t *t, uint32_t note, uint32_t vel, uint32_t sample_offset, uint8_t source)
{
    if (project_live_part(trk_index(t)) == LIVE_PART_RINGS && !t->p[P_MUTE] && !t->p[P_AMODE] && sample_offset <= 65535u) {
        ric_rings_note_event_t event = {(uint16_t)sample_offset, RIC_RINGS_NOTE_ON, source, (uint8_t)note, (uint8_t)vel};
        (void)ric_rings_note_event_batch_push(&ric_rings_note_events, &event);
    }
    last_note = (uint8_t)note;
    if (cin_left)
        cin_keep(t, note, vel);
    if (rec_on(t) && !t->p[P_AMODE])               /* (ARP on: arp_tick records its notes) */
        rec_note(t, note, vel);
    if (t->p[P_AMODE])
        arp_add(t, note);
    else
        trk_note_on(t, note, vel);
}

static void input_on(track_t *t, uint32_t note, uint32_t vel)
{
    /* Keep the legacy host-simulator/API signature; keyboard timing is currently
     * represented at block offset zero until scan-to-DAC timing is measured. */
    input_on_at(t, note, vel, 0u, RIC_RINGS_NOTE_SOURCE_KEYBOARD);
}

static int midi_note_held(const track_t *t, uint32_t note);
static int midi_local_held(const track_t *t, uint32_t note);
static void input_off_at(track_t *t, uint32_t note, uint32_t sample_offset, uint8_t source)
{
    if (midi_note_held(t, note))
        return;
    if (project_live_part(trk_index(t)) == LIVE_PART_RINGS && !t->p[P_AMODE] && sample_offset <= 65535u) {
        ric_rings_note_event_t event = {(uint16_t)sample_offset, RIC_RINGS_NOTE_OFF, source, (uint8_t)note, 0u};
        (void)ric_rings_note_event_batch_push(&ric_rings_note_events, &event);
    }
    if (cin_left) {                                 /* a kept note let go before step 1: recorded, then let go */
        uint32_t i = trk_index(t), k;
        for (k = 0; k < cin_n[i]; k++)
            if (cin_note[i][k] == note)
                cin_up[i] |= (uint8_t)(1u << k);
    }
    rec_release(t, note);
    arp_remove(t, note);                            /* both: the note may have started in the */
    trk_note_off_owned(t, note, NOTE_OWNER_INPUT); /* other mode (ARP switched while held) */
}

static void input_off(track_t *t, uint32_t note)
{
    input_off_at(t, note, 0u, RIC_RINGS_NOTE_SOURCE_KEYBOARD);
}

/* the effect of key k in the FX layer (PF_N none): the white keys F3 .. G5 the map's (perf_map: the settings,
 * ui_layer.c; by default 1.1.5's ten, FLANGER, PHASER, REV / ECHO THROW), black keys 1..4 the track mutes */
static uint32_t perf_key(uint32_t k)
{
    uint32_t p = key_place(k);
    return !key_black(k) ? (p < PF_KEYS ? perf_map[p] : PF_N) : p < NTRK ? PF_M1 + p : PF_N;
}

/* a key of the FX layer down (FX held) / up: the effect it holds. kb_fx: the one it took (+ 1, 0 none), so a key
 * remapped while held lets go of what it holds; an effect two keys hold ends with the last of them. noinline: out
 * of keyboard_block's loop (the audio ISR) */
static uint8_t kb_fx[27];
static __attribute__((noinline)) void perf_key_press(uint32_t k, int down)
{
    uint32_t e, j;
    if (down) {
        e = perf_key(k);
        kb_fx[k] = (uint8_t)(e + 1u);
        perf_press(e, 1);
        return;
    }
    if (!kb_fx[k])
        return;
    e = kb_fx[k] - 1u;
    kb_fx[k] = 0;
    for (j = 0; j < 27u; j++)
        if (kb_fx[j] == e + 1u)
            return;
    perf_press(e, 0);
}

/* the map changed (ui_layer.c: PRESETS with a key held, EDIT, a settings load): a white key held takes its new
 * effect at once (the old one let go); FX LATCH: a latched effect of the key's becomes the new one */
static __attribute__((noinline)) void perf_key_remap(void)
{
    uint32_t k, e, o;
    perf_remap = 0;
    for (k = 0; k < 27u; k++) {
        if (!kb_fx[k] || key_black(k) || (o = kb_fx[k] - 1u) == (e = perf_key(k)))
            continue;
        if (!perf_latch_on) {
            perf_key_press(k, 0);
            perf_key_press(k, 1);
            continue;
        }
        if (o < PF_N && ((perf_held >> o) & 1u))      /* (a hold begun before FX LATCH went on: let go of it) */
            perf_key_press(k, 0);
        kb_fx[k] = (uint8_t)(e + 1u);
        if (o < PF_N && ((perf_latched >> o) & 1u)) {
            perf_latched &= ~PF_BIT(o);
            if (e < PF_N) {
                perf_latched |= PF_BIT(e);
            }
        }
    }
}

/* key k plays kb_note[k] on track t: its chord (chord.c; the note alone with CHRD OFF). A note another key
 * holds already sounds: it is not started again (nor sent to MIDI OUT); the key keeps its notes */
static void key_on(uint32_t k, track_t *t)
{
    uint32_t n = chord_build(t, kb_note[k], kb_chord[k]), i, mc = trk_midi_ch(trk_index(t)), vel = kb_vel;
    kb_chn[k] = 0;
#if FELUCCA_RIC_PANEL_DRY_DIAG
    if (ric_dry_panel_diag) {
        ric_rings_keyboard_staged[k] = 0u;
        if (t == &trk[PROJ_TRACK_RINGS] && n) {
            ric_rings_stage_keyboard(k, ric_rings_event_transaction_storage.keyboard.block_samples,
                                     RIC_RINGS_NOTE_ON, (uint8_t)vel, kb_chord[k], n);
            ric_rings_keyboard_staged[k] = 1u;
            kb_chn[k] = (uint8_t)n;
        }
        return; /* no legacy voices, ARP, recording or MIDI output */
    }
#endif
#if FELUCCA_RIC_EVENT_STAGING
    ric_rings_keyboard_staged[k] = 0u;
    if (project_live_part(trk_index(t)) == LIVE_PART_RINGS && !t->p[P_AMODE] && n) {
        ric_rings_stage_keyboard(k, ric_rings_event_transaction_storage.keyboard.block_samples,
                                 RIC_RINGS_NOTE_ON, (uint8_t)vel, kb_chord[k], n);
        ric_rings_keyboard_staged[k] = 1u;
    }
#endif
    in_key = (uint8_t)(k + 1u);                     /* (the arp keeps the key: arp_add) */
    for (i = 0; i < n; i++) {
        uint32_t x = kb_chord[k][i];
        if (midi_local_held(t, x))
            continue;
        /* A MIDI-held pitch already entered the ARP/input owner set. Do not
         * count the keyboard press a second time; still forward MIDI OUT. */
        if (!t->p[P_AMODE] || !midi_note_held(t, x))
            input_on(t, x, vel);
        midi_out_event(0x09u | (0x90u | mc) << 8 | x << 16 | vel << 24);
    }
    in_key = 0;
    kb_chn[k] = (uint8_t)n;
    last_note = kb_note[k];                         /* (step entry, the SAMPLE zone: the key's note) */
}

/* key k is up: the notes it started end, but those another key still holds */
static void key_off(uint32_t k, track_t *t)
{
    uint32_t n = kb_chn[k], i, mc = trk_midi_ch(trk_index(t));
#if FELUCCA_RIC_EVENT_STAGING
    if (ric_rings_keyboard_staged[k] && n) {
        ric_rings_stage_keyboard(k, ric_rings_event_transaction_storage.keyboard.block_samples,
                                 RIC_RINGS_NOTE_OFF, 0u, kb_chord[k], n);
        ric_rings_keyboard_staged[k] = 0u;
    }
#endif
    kb_chn[k] = 0;
#if FELUCCA_RIC_PANEL_DRY_DIAG
    if (ric_dry_panel_diag) return;
#endif
    for (i = 0; i < n; i++) {
        uint32_t x = kb_chord[k][i];
        if (midi_local_held(t, x))
            continue;
        input_off(t, x);
        midi_out_event(0x08u | (0x80u | mc) << 8 | x << 16);
    }
}

#ifdef FM1_INPUT_LAT
/* the press latency stats (bsp/boards/fm1/fm1_input.h fm1_in_stat, console `inp`): from the first scan that saw
 * key k closed to its note-on here, and to the note's first sample leaving the DMA (kb_out_tick:
 * audio.c, the TIMER4 tick at which the block being rendered starts to play) */
static uint32_t kb_out_tick;
static __attribute__((noinline)) void kb_lat(uint32_t k)
{
    uint32_t t0 = fm1_in.note_t0[k], d = fm1_ticks() - t0, o = kb_out_tick - t0;
    fm1_in_stat.kb_n++;
    fm1_in_stat.kb_sum += d;
    fm1_in_stat.dac_sum += o;
    if (d > fm1_in_stat.kb_max)
        fm1_in_stat.kb_max = d;
    if (o > fm1_in_stat.dac_max)
        fm1_in_stat.dac_max = o;
}
#endif

static void keyboard_block(void)
{
    uint32_t cur = fm1_in.notes, ch, k;
    uint32_t lay, fx, mute;
    ch = cur ^ kb_prev;                          /* keys also sound while entering steps */
    if (perf_remap)
        perf_key_remap();
    if (!ch)
        return;
    if (kb_boot_hold) {                           /* #137: under the splash; their release is silent too */
        uint32_t down = ch & cur;
        while (down) {
            k = (uint32_t)__builtin_ctz(down);
            down &= down - 1u;
            kb_note[k] = KB_SILENT;
        }
        kb_prev = cur;
        return;
    }
    lay = (fm1_in.buttons & kb_mask) || kb_lock;  /* (#83: kb_lock, a layer locked open with no button held) */
    fx = (fm1_in.buttons & perf_mask) || (kb_lock & 2u);
    mute = song.grid == 2u ? ~0u : song.grid == 3u ? SONG_KEYS : 0u;   /* the keys that never sound here */
    while (ch) {                                /* visit only keys whose state changed */
        k = (uint32_t)__builtin_ctz(ch);
        ch &= ch - 1u;
        if ((cur >> k) & 1u) {                    /* the selected track; the key-up goes to the same one */
            kb_trk[k] = song.sel;
            if (kb_asleep) {                      /* (SCREEN OFF: the wake press is swallowed) */
                kb_note[k] = KB_SILENT;
                continue;
            }
            if (lay) {                            /* a layer's button held (or locked): the key is the layer's */
                kb_note[k] = KB_SILENT;           /* (ui_layer.c), with FX an effect (perform.c) */
                kb_layer |= 1u << k;
                if (fx)
                    perf_key_press(k, 1);
                continue;
            }
            if ((mute >> k) & 1u)                 /* NAME (ui_name.c): every key types, none sounds; SONG: A..D */
                kb_note[k] = KB_SILENT;
            else if (song.grid == 1u)             /* the DRUM grid: a lane key plays its lane, the rest are the UI's */
                kb_note[k] = grid_key_note(k);
            else
                kb_note[k] = (uint8_t)kb_map(&trk[kb_trk[k]], k);
            if (kb_note[k] == KB_SILENT)
                continue;
            key_on(k, &trk[kb_trk[k]]);
#ifdef FM1_INPUT_LAT
            kb_lat(k);
#endif
        } else {
            if ((kb_layer >> k) & 1u) {
                kb_layer &= ~(1u << k);
                perf_key_press(k, 0);
                continue;
            }
            if (kb_note[k] == KB_SILENT)
                continue;
            key_off(k, &trk[kb_trk[k] % NTRK]);
        }
    }
    kb_prev = cur;
}

/* 1.8 AFTERTOUCH: each key's pressure (kt_p, 0..127 by its track's SENS; keytouch.c writes it from the main loop and
 * bumps kt_seq; the host builds: always 0) to its track's AT, the most of the keys playing it, and to MIDI OUT as
 * channel pressure, on a change. A track no key presses stays as MIDI IN left it. noinline: out of the audio ISR's
 * loop, and nothing to do until kt_seq moves */
#define KT_KEYS 20u              /* the keys on the analog rows, F3 .. C5 (the top seven: none) */
static volatile uint8_t kt_p[KT_KEYS], kt_seq;
static uint8_t kt_done, kt_at[NTRK];
static __attribute__((noinline)) void kt_block(void)
{
    uint8_t m[NTRK] = {0};
    uint32_t k, i;
    kt_done = kt_seq;
    for (k = 0; k < KT_KEYS; k++)
        if (kb_chn[k] && kb_trk[k] < NTRK && kt_p[k] > m[kb_trk[k]])
            m[kb_trk[k]] = kt_p[k];
    for (i = 0; i < NTRK; i++)
        if (project_track_is_live(i) && m[i] != kt_at[i]) {
            kt_at[i] = m[i];
            trk[i].at = m[i];
            midi_out_event(0x0Du | (0xD0u | trk_midi_ch(i)) << 8 | (uint32_t)m[i] << 16);
        }
}

/* -------------------------------------------------------- sequencer --- */
static void seq_start(void)
{
    uint32_t i;
#if FELUCCA_RIC_EVENT_STAGING
    ric_standard_pitch_latched = 60u;
    if (ric_rings_staging_active &&
        (ric_routing_block & (RIC_ROUTING_PITCH | RIC_ROUTING_STRUM)) == RIC_ROUTING_STRUM) {
        uint32_t offset = ric_midi_event_sample_active ? ric_midi_event_sample_offset : 0u;
        if (offset < ric_rings_event_transaction_storage.sequencer.block_samples &&
            !ric_pitch_history_add(&ric_standard_pitch_history, offset, ric_standard_pitch_latched))
            ric_rings_event_fail_closed();
    }
#endif
    midi_grid_reset();
    motion_begin();
    chain_start();
#if FELUCCA_RIC_RUNTIME
    for (i = 0; i < NPART_LIVE; i++) {             /* Rings and Drums only; legacy project slots stay serialized */
        track_t *t = &trk[live_project_track(i)];
#else
    for (i = 0; i < NTRK; i++) {                   /* every legacy track from its step 0, together */
        track_t *t = &trk[i];
#endif
        t->seq_idx = (uint16_t)(t->p[P_SLEN] - 1);
        t->seq_pos = 0x7FFFFFFF;                   /* step 0 fires on the first block */
        t->rskip_n = 0;
        t->rh_n = 0;
        t->rat_left = 0;
        t->nd_late = t->nd_early = ND_NONE;
        t->nd_fired = 0;
        if (t->p[P_LTRIG] && t->p[P_LSYNC])        /* LFO 2 FREE + SYNC: in time with the bars from PLAY */
            t->lfo_ph = (uint32_t)t->p[P_LPHASE] << 25;
    }
    song.tick = 0;
    beat_pos = 0; beat_n = 0;                      /* the ARP LED's beat from the top too */
    clk_pos = CLK_START;                           /* the metronome's first beat with step 0 */
    song.playing = 1;
    perf_start();                                  /* perform.c: its 1/16 grid too */
}

static void seq_release(track_t *t)
{
    uint32_t i;
    ric_seq_stage_release(t);
    for (i = 0; i < t->seq_n; i++)
        trk_note_off_owned(t, t->seq_notes[i], NOTE_OWNER_SEQ);
    t->seq_n = 0;
    t->seq_hold = 0;
    t->slide_glide = 0;                             /* live MONO / LEG keys must not glide after it */
}

static void seq_stop(void)
{
    uint32_t i;
    song.playing = 0;
    cin_left = 0;                                  /* (a count-in: cancelled, nothing recorded) */
    cin_flush = 0;
    memset(cin_n, 0, sizeof cin_n);
    if (song.g[G_CLOCK]) {                         /* external clock: stop only live arp voices; HOLD keeps latched notes */
#if FELUCCA_RIC_RUNTIME
        for (i = 0; i < NPART_LIVE; i++) {
            track_t *t = &trk[live_project_track(i)];
#else
        for (i = 0; i < NPART; i++) {
            track_t *t = &trk[i];
#endif
            if (t->arp_note)
                arp_off(t);
        }
    }
#if FELUCCA_RIC_RUNTIME
    for (i = 0; i < NPART_LIVE; i++) {
        track_t *t = &trk[live_project_track(i)];
#else
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
#endif
        seq_release(t);
        t->rh_n = 0;                               /* a recorded note held over the stop: as far as it got */
        t->rat_left = 0;
        t->nd_late = t->nd_early = ND_NONE;         /* (a nudged step not played yet: not after the stop) */
        t->nd_fired = 0;
    }
    chain_stop();
    motion_end();
}

/* play one step: TIE extends, REST releases, NOTE (re)triggers its notes, then its lane hits (their GM
 * notes, DRUM_LANE_NOTE; an accented hit at 127); a SLIDE on the previous step makes this one legato with a
 * glide (acid style). skip: bit k = note k, bit 8 + l = the hit of lane l already sounds from live
 * recording (not triggered, not released here); SEQ_REP: a RATCH repeat (seq_ratchet).
 * RATCH x2..x4 (core.h step_ratchet): a NOTE step plays all of it again in equal parts of its swung length, each
 * part retriggered with GATE of the part; the chance is rolled once for the whole step (a failed roll: no part),
 * a slide into it glides into the first part only, and it never slides or ties out (its last part ends at its
 * gate). x1, what every older pattern holds, is the step exactly as before. */
/* 1.5.5 (#209): a step's CONDITION (core.h step_cond). a:b plays on loop a of every b of its track: cond_loop counts the
 * passes through the track's LEN, 0 the first (seq_tick: each wrap to step 1 adds one, modulo COND_LOOPS, a multiple
 * of 2, 3 and 4). It starts at 0 on PLAY (and RESTART) and on every SONG section (each section's pattern from its
 * first loop: 4:4 plays on a section's 4th repeat); a pattern loaded or LEN changed while playing keeps counting. Each
 * track counts its own LEN. A step played early by its NUDGE (step 1 at the end of the loop before) is the next
 * loop's. FILL / !FILL: seq_fill, set by the UI while GLO + E4 is held (ui_layer.c). Read where the chance is rolled
 * (seq_play): a step whose condition fails plays as a failed roll (nothing, none of its locks). Every step with no
 * condition (every older pattern) plays as before, its roll untouched */
#define COND_LOOPS 12u
static volatile uint8_t seq_fill;
static const uint8_t COND_A[9] = {1, 2, 1, 2, 3, 1, 2, 3, 4}, COND_B[9] = {2, 2, 3, 3, 3, 4, 4, 4, 4};
static __attribute__((noinline)) int seq_cond_miss(const track_t *t, const step_t *s, uint32_t idx)
{
    uint32_t c = step_cond(s), loop;
    if (c >= COND_FILL)
        return (c == COND_FILL) != (seq_fill != 0u);
    if (!c)
        return 0;
    loop = t->cond_loop + (idx < t->seq_idx);       /* (an early play of step 1: the next loop's) */
    return loop % COND_B[c - 1u] != COND_A[c - 1u] - 1u;
}
/* the step does not play: its condition fails, or its chance's roll */
static int seq_miss(const track_t *t, const step_t *s, uint32_t idx)
{
    if (s->probability >= COND_FIRST)
        return seq_cond_miss(t, s, idx);
    return step_chance(s) < 100u && rng() % 100u >= step_chance(s);
}
#define SEQ_REP (1u << 16)
#define SEQ_ROLLED (1u << 17)   /* seq_tick rolled the chance already (before the step's parameter locks): it passed */
#define SEQ_MISS (1u << 18)     /* .. it failed: nothing plays */
static __attribute__((noinline)) void seq_step(track_t *t, const step_t *s, uint32_t idx, uint32_t period, uint32_t skip)
{
    uint32_t i, j, gate = period * (uint32_t)t->p[P_SGATE] / 128u;
    uint32_t vel = (s->flags & SF_ACCENT) ? 127u : (s->vel ? s->vel : 96u);
    uint32_t slide_in = t->seq_hold && t->seq_n && !(skip & SEQ_REP);
    uint32_t len = t->p[P_SLEN] ? (uint32_t)t->p[P_SLEN] : 1u;
    uint32_t next_tie = seq_steps(t)[(idx + 1u) % len].time == ST_TIE;
    uint32_t hits = step_ratchet(s);
    uint8_t nn[4 + NLANE], vv[4 + NLANE];           /* the notes it plays: its notes, then its hits */
    uint32_t m = 0, sk = 0;
#if FELUCCA_RIC_EVENT_STAGING
    uint8_t owner_notes[RIC_RINGS_SEQ_OWNER_MAX_NOTES];
    uint32_t note_m = 0u, owner_note_count = 0u;
#endif
    /* QNT SEQ: the step's notes (not the lane hits) snap to the scale as they play; never on a drum kit, the slices
     * or another engine that maps the keys itself. SEQ+T (#218): moved by TRN first, as the keys are. seq_notes keeps
     * the notes that sound: their note-offs match */
    const engine_t *e = ENGINES[eng_idx(t->eng_req)];
    uint32_t qseq = t->p[P_QUANT] >= QN_SEQ && !(e->keys && e->keys(t, 0) >= 0);
    int32_t qtrn = qseq && t->p[P_QUANT] == QN_SEQT ? t->p[P_TRANS] : 0;
    if (!(skip & SEQ_REP)) {
        t->rat_left = 0;
        if ((skip & SEQ_MISS) || (!(skip & SEQ_ROLLED) && seq_miss(t, s, idx))) {
            seq_release(t);
            return;
        }
    }
    if (s->time == ST_TIE) {
        if (t->seq_n) {
            t->seq_off = gate + period / 2u;
            t->seq_hold = (s->flags & SF_SLIDE) != 0 || next_tie;   /* chains hold at any GATE / swing */
        }
        return;
    }
    if (s->time == ST_REST || (!s->n && !s->hit)) {
        seq_release(t);
        return;
    }
    if (hits > 1u) {                                /* RATCH: the gate of a part, no slide or tie out */
        gate = step_samples(t, period, idx) / hits * (uint32_t)t->p[P_SGATE] / 128u;
        if (!(skip & SEQ_REP))
            t->rat_left = (uint8_t)(hits - 1u);
    }
    for (i = 0; i < s->n && i < 4u; i++) {
        uint32_t x = s->note[i];
        if (qseq) {                                 /* QNT SEQ: onto the scale now; two notes snapping */
            x = (uint32_t)clamp(scale_snap(t, (int32_t)x + qtrn), 0, 127);   /* together play once */
            for (j = 0; j < m && nn[j] != x; j++)
                ;
            if (j < m)
                continue;
        }
        nn[m] = (uint8_t)x;
        vv[m] = (uint8_t)vel;
        sk |= ((skip >> i) & 1u) << m;
        m++;
    }
#if FELUCCA_RIC_EVENT_STAGING
    note_m = m;
#endif
    for (i = 0; i < NLANE; i++)
        if ((s->hit >> i) & 1u) {
            nn[m] = DRUM_LANE_NOTE[i];
            vv[m] = (uint8_t)((s->acc >> i) & 1u ? 127u : vel);
            sk |= ((skip >> (8u + i)) & 1u) << m;
            m++;
        }
    t->slide_glide = (uint8_t)slide_in;
#if FELUCCA_RIC_EVENT_STAGING
    if (song.playing && ric_rings_target_track(t)) {
        for (i = 0u; i < note_m; ++i)
            if (!((sk >> i) & 1u))
                owner_notes[owner_note_count++] = nn[i];
        if (owner_note_count) {
            uint32_t offset = ric_seq_event_offset[trk_index(t)];
            ric_standard_pitch_latched = owner_notes[0];
            /* Deferred boundary pitch becomes the next block's initial pitch. */
            if ((ric_routing_block & (RIC_ROUTING_PITCH | RIC_ROUTING_STRUM)) == RIC_ROUTING_STRUM &&
                ric_rings_staging_active && !ric_seq_suppress_staging &&
                offset != RIC_SEQ_EVENT_DEFERRED &&
                !ric_pitch_history_add(&ric_standard_pitch_history, offset, owner_notes[0]))
                ric_rings_event_fail_closed();
        }
    }
#endif
#if FELUCCA_RIC_EVENT_STAGING
    if (song.playing && ric_rings_target_track(t) && !ric_rings_standard_producer_enabled(t))
        return; /* pitch-only step: no legacy note or owner excitation */
#endif
    if (!slide_in) {
#if FELUCCA_RIC_EVENT_STAGING
        if ((skip & SEQ_REP) && owner_note_count)
            ric_seq_suppress_staging = 1u;
#endif
        seq_release(t);
#if FELUCCA_RIC_EVENT_STAGING
        ric_seq_suppress_staging = 0u;
#endif
    }
#if FELUCCA_RIC_EVENT_STAGING
    if (song.playing && ric_rings_target_track(t)) {
        uint8_t transition = RIC_RINGS_SEQ_TRANSITION_NOTE;
        if (owner_note_count) {
            /* Keep the step's musical intent until dispatch. An earlier
             * deferred onset/release or pitch-source switch may change the
             * owner before this step actually reaches the renderer. */
            if (skip & SEQ_REP) transition = RIC_RINGS_SEQ_TRANSITION_RATCHET;
            else if (slide_in) transition = RIC_RINGS_SEQ_TRANSITION_SLIDE;
            ric_seq_stage_transition(t, transition, owner_notes,
                owner_note_count, (uint8_t)vel);
        } else if (slide_in) {
            ric_seq_stage_release(t);
        }
    }
#endif
    for (i = 0; i < m; i++)
        if (!((sk >> i) & 1u))
            trk_note_on(t, nn[i], vv[i]);
    if (slide_in)                                   /* release what is not held over */
        for (i = 0; i < t->seq_n; i++) {
            for (j = 0; j < m && nn[j] != t->seq_notes[i]; j++)
                ;
            if (j == m)
                trk_note_off_owned(t, t->seq_notes[i], NOTE_OWNER_SEQ);
        }
    t->seq_n = 0;
    for (i = 0; i < m; i++)
        if (!((sk >> i) & 1u))
            t->seq_notes[t->seq_n++] = nn[i];
    t->seq_off = gate;
    t->seq_hold = hits == 1u && ((s->flags & SF_SLIDE) != 0 || next_tie);   /* next step a TIE: keep the notes to it */
}

/* MENU > CONTROL > STEP PREVIEW (1.2, Discussion #169): the UI asks for a step of a track to sound once (aud_req: step
 * << 8 | track + 1; ui_input.c cursor_move); with the transport stopped it plays here as the sequencer would play it,
 * through the track's sound: its notes or hits, accent, QNT SEQ (not its chance, ratchet repeats or locks), for a 1/16
 * at the track's GATE (seq_tick lets it go, stopped too). A SLIDE or TIE after it does not hold it. Nothing is recorded:
 * the step is only read */
static volatile uint16_t aud_req;
static __attribute__((noinline)) void seq_audition(void)
{
    uint32_t r = aud_req, i = (r & 0xFFu) - 1u, idx = r >> 8;
    track_t *t;
    uint16_t at;
    aud_req = 0;
    if (song.playing || cin_left || i >= NTRK || idx >= NSTEP)
        return;
    t = &trk[i];
    at = t->seq_idx;
    t->seq_idx = (uint16_t)idx;
#if FELUCCA_RIC_EVENT_STAGING
    ric_seq_suppress_staging = 1u;
#endif
    seq_step(t, &t->step[idx], idx, div_samples(2), SEQ_ROLLED);
#if FELUCCA_RIC_EVENT_STAGING
    ric_seq_suppress_staging = 0u;
#endif
    t->seq_idx = at;
    t->seq_hold = 0;
    t->rat_left = 0;
}

/* RATCH: the next part of the playing step once the sequencer is that far into it (seq_step played the first).
 * The step is read again: an edit to fewer parts (or another source in a song) ends the repeats */
static __attribute__((noinline)) void seq_ratchet(track_t *t, uint32_t period)
{
    const step_t *s = &seq_steps(t)[t->seq_idx];
    uint32_t hits = step_ratchet(s);
    if (t->rat_left >= hits) {
        t->rat_left = 0;
        return;
    }
    if (t->seq_pos < (hits - t->rat_left) * (step_samples(t, period, t->seq_idx) / hits))
        return;
    t->rat_left--;
    seq_step(t, s, t->seq_idx, period, SEQ_REP);
}

/* the nudge of step s in 1/NUDGE_DIV of the step (NUDGE, core.h) when it plays off its start: the track's QUANTIZE OFF,
 * a NOTE step that plays something, x1 (a ratcheted step's parts divide the step: on its start); else 0 */
static int32_t seq_nudge(const track_t *t, const step_t *s)
{
    if (t->p[P_SQNT] || s->time != ST_NOTE || (!s->n && !s->hit) || step_ratchet(s) != 1u)
        return 0;
    return step_nudge(s);
}

/* 1.5.6 (#213): the matrix's TIME on step idx: how late it plays (samples, 0: on time). A NOTE step that plays
 * something, x1 (a ratcheted step's parts divide the step, as NUDGE); its VEL and first note are the sources' VEL
 * and KEY (mod.c mod_time). Not inlined: once a step, off the audio ISR's loop */
static __attribute__((noinline)) uint32_t seq_time(track_t *t, uint32_t idx, uint32_t period)
{
    const step_t *s = &seq_steps(t)[idx];
    uint32_t vel = (s->flags & SF_ACCENT) ? 127u : (s->vel ? s->vel : 96u);
    if (s->time != ST_NOTE || (!s->n && !s->hit) || step_ratchet(s) != 1u)
        return 0;
    return mod_time(t, s->n ? s->note[0] : DRUM_LANE_NOTE[__builtin_ctz(s->hit) & (NLANE - 1u)], vel, period);
}

/* the automation a track plays: its slot's while a song plays (song_chain.c lanes; 0: a silent lane, none) */
static const motion_store_t *chain_motion(const track_t *t)
{
    uint32_t live, s;
    if (!chain.running)
        return &motion;
    live = project_live_part(trk_index(t));
    if (live >= NPART_LIVE)
        return 0;
    s = chain.lane[live];
    return s < 4u ? &chain.source[s].motion : 0;
}

/* step idx plays: its chance (the one roll, as seq_step made it: a step that does not play applies no lock), the
 * automation and the locks before the notes (so a note-on reads them: eng_drum's KIT, ..), the notes live recording
 * already sounds left out (rskip), then its notes. On its start, or (NUDGE) at its start + its nudge */
static __attribute__((noinline)) void seq_play(track_t *t, uint32_t idx, uint32_t period)
{
    const step_t *s = &seq_steps(t)[idx];
    const motion_store_t *m = chain_motion(t);
    uint32_t skip = SEQ_ROLLED, i, k;
    if (seq_miss(t, s, idx))
        skip = SEQ_MISS;
    if (m)
        motion_step(t, idx, m, skip == SEQ_ROLLED);
    if (t->rskip_n && t->rskip_idx == idx) {
        for (k = 0; k < t->rskip_n; k++) {
            for (i = 0; i < s->n; i++)
                if (s->note[i] == t->rskip[k])
                    skip |= 1u << i;
            for (i = 0; i < NLANE; i++)
                if (((s->hit >> i) & 1u) && DRUM_LANE_NOTE[i] == t->rskip[k])
                    skip |= 1u << (8u + i);
        }
        t->rskip_n = 0;
    }
    seq_step(t, s, idx, period, skip);
}

/* QUANTIZE ON: step seq_idx plays on its start, or (1.5.6, #213) late by the matrix's TIME (not inlined, as seq_play) */
static __attribute__((noinline)) void seq_play_on(track_t *t, uint32_t period)
{
    uint32_t h = seq_time(t, t->seq_idx, period);
    if (h)
        t->nd_late = h + 1u;
    else
        seq_play(t, t->seq_idx, period);
}

/* NUDGE (1.2, #162; QUANTIZE OFF): a step plays at its start + nudge x DIV / 16. When a step starts its own late play
 * (nd_late) and the next step's early one (nd_early: that much before the end of this one) are latched; an early
 * play marks the step (nd_fired), whose start then plays nothing. A late play falls before the next start (at most
 * 7/16 of the step, the shortest swung step is 0.6 of it); an early one never before the late one of the step before.
 * Not across the end of a song row's pattern (the next row's pattern is not there yet): such a step plays on its
 * start. QUANTIZE ON (the default), or every nudge 0 (every older pattern): each step plays on its start, as before.
 * seq_nd_due: before step seq_idx's end is checked, the latched plays due by now (seq_pos): this step's late one, then
 * the next step's early one (not inlined: off the audio ISR's loop, and only called with one latched) */
static __attribute__((noinline)) void seq_nd_due(track_t *t,
    uint32_t period, uint32_t len, uint32_t cur_len, uint32_t n,
    uint32_t phase_elapsed, uint32_t phase_at_step_start,
    const ric_midi_grid_segment_t *external_segment)
{
    if (t->nd_late != ND_NONE && (t->seq_pos >= t->nd_late - 1u || t->seq_pos >= cur_len)) {
        uint32_t threshold = t->nd_late - 1u, relative;
        if (t->seq_pos >= cur_len && threshold > cur_len)
            threshold = cur_len;
        relative = threshold > phase_at_step_start
            ? threshold - phase_at_step_start : 0u;
        (void)ric_seq_set_event_offset(t, phase_elapsed + relative,
            external_segment);
        t->nd_late = ND_NONE;                       /* (also when a shorter DIV / LEN left it past the end) */
        seq_play(t, t->seq_idx, period);
    }
    if (t->nd_early != ND_NONE && t->seq_pos >= t->nd_early - 1u && t->seq_pos != 0x7FFFFFFFu + n) {
        uint32_t nx = (t->seq_idx + 1u) % len;
        uint32_t threshold = t->nd_early - 1u;
        uint32_t relative = threshold > phase_at_step_start
            ? threshold - phase_at_step_start : 0u;
        (void)ric_seq_set_event_offset(t, phase_elapsed + relative,
            external_segment);
        t->nd_early = ND_NONE;
        t->nd_fired = (uint8_t)(nx + 1u);
        seq_play(t, nx, period);
    }
}

/* NUDGE: step seq_idx has started: it plays now (or played early: nd_fired), or its late play is latched; and the
 * next step's early play (not inlined, as seq_nd_due) */
static __attribute__((noinline)) void seq_nd_start(track_t *t, uint32_t period, uint32_t len)
{
    uint32_t nx = (t->seq_idx + 1u) % len;
    int32_t d;
    t->nd_early = ND_NONE;
    if (t->nd_fired == t->seq_idx + 1u) {
        ;                                           /* (it played early) */
    } else {                                        /* late by its NUDGE and (1.5.6) the matrix's TIME */
        uint32_t h = seq_time(t, t->seq_idx, period);
        d = seq_nudge(t, &seq_steps(t)[t->seq_idx]);
        if (d > 0 || h)
            t->nd_late = (uint32_t)(d > 0 ? d : 0) * period / NUDGE_DIV + h + 1u;
        else
            seq_play(t, t->seq_idx, period);
    }
    t->nd_fired = 0;
    if ((!chain.running || nx) && (d = seq_nudge(t, &seq_steps(t)[nx])) < 0) {
        uint32_t at = step_samples(t, period, t->seq_idx), back = (uint32_t)-d * period / NUDGE_DIV;
        at = (at > back ? at - back : 0u) + 1u;
        t->nd_early = at < t->nd_late ? t->nd_late : at;   /* (never before this step's own late play) */
    }
}

/* step seq_idx starts (seq_tick; top: PLAY's or a SONG section's first): a loop's first counts it (seq_cond_miss), a
 * recorded note held ties into it (not inlined: once a step, off the audio ISR's loop) */
static __attribute__((noinline)) void seq_enter(track_t *t, uint32_t top, uint32_t len)
{
    if (!t->seq_idx)
        t->cond_loop = (uint8_t)(top || t->cond_loop + 1u >= COND_LOOPS ? 0u : t->cond_loop + 1u);
    rec_hold(t, t->seq_idx, len);
}

static void seq_tick_phase(track_t *t, uint32_t n,
    const ric_midi_grid_segment_t *external_segment)
{
    uint32_t period, len, top;
    uint32_t phase_at_step_start = t->seq_pos < 0x7FFFFFFFu ? t->seq_pos : 0u;
    uint32_t phase_elapsed = 0u;
    if (t->seq_n && !t->seq_hold) {
        if (t->seq_off <= n) {
            (void)ric_seq_set_event_offset(t, t->seq_off, external_segment);
            seq_release(t);
        } else {
            t->seq_off -= n;
        }
    }
    if (!song.playing)
        return;
    period = div_samples((uint32_t)t->p[P_SDIV]);
    len = (uint32_t)t->p[P_SLEN];
    len = len ? len : 1u;
    t->seq_pos += n;
    for (;;) {
        uint32_t cur_len = step_samples(t, period, t->seq_idx);
        if (t->nd_late | t->nd_early)
            seq_nd_due(t, period, len, cur_len, n, phase_elapsed,
                phase_at_step_start, external_segment);
        if (t->seq_pos < cur_len && t->seq_pos != 0x7FFFFFFFu + n)
            break;
        top = t->seq_pos >= 0x7FFFFFFFu;            /* (PLAY, a SONG section: its first step) */
        if (top) {
            phase_elapsed = 0u;
            phase_at_step_start = 0u;
        } else {
            uint32_t distance = cur_len > phase_at_step_start
                ? cur_len - phase_at_step_start : 0u;
            phase_elapsed += distance;
            phase_at_step_start = 0u;
        }
        (void)ric_seq_set_event_offset(t, phase_elapsed, external_segment);
        t->seq_pos = top ? (chain.running ? chain.carry : 0u) : t->seq_pos - cur_len;
        t->seq_idx = (uint16_t)((t->seq_idx + 1u) % len);
        seq_enter(t, top, len);
        if (t->p[P_SQNT] && !t->nd_fired)
            seq_play_on(t, period);                 /* QUANTIZE ON: every step on its start, as before 1.2 */
        else
            seq_nd_start(t, period, len);
    }
    if (t->rat_left) {
        const step_t *s = &seq_steps(t)[t->seq_idx];
        uint32_t hits = step_ratchet(s);
        if (hits > t->rat_left && hits > 1u) {
            uint32_t threshold = (hits - t->rat_left) *
                (step_samples(t, period, t->seq_idx) / hits);
            uint32_t relative = threshold > phase_at_step_start
                ? threshold - phase_at_step_start : 0u;
            (void)ric_seq_set_event_offset(t, phase_elapsed + relative,
                external_segment);
        }
        seq_ratchet(t, period);
    }
}

/* Internal-clock/legacy entry. External-clock segments supply the already
 * captured per-track phase so the fractional MIDI-grid carry is advanced
 * exactly once. */
static void seq_tick(track_t *t, uint32_t n)
{
    if (song.g[G_CLOCK])
        n = midi_grid_advance(&midi_seq_grid[trk_index(t)], n, (uint32_t)t->p[P_SDIV]);
    seq_tick_phase(t, n, 0);
}

/* MIDI in: the track a channel plays (0..15): G_ROUTE CH1-4 (0) channels 1..4 their parts (5..16 never get
 * here: midi_event drops them), SEL (1) every channel the selected track; CH5-8 .. CH13-16 (2..4) as CH1-4 on
 * their four channels (midi_base); TRACK (5, 1.5.5) the first track set to the channel, else the first set to OMNI, else
 * none (dropped as a channel outside a block) */
/* MIDI routing ownership snapshot. Reconcile per-channel destinations each control block so
 * changing ROUT, SEL selection, or a TRACK channel assignment releases notes/controllers
 * from the channel's previous live-part owner. */
static int32_t midi_slot(uint32_t ch)      /* the active live track channel ch plays; -1 none (and with SEL) */
{
    int32_t b = midi_base(), omni = -1, slot;
    uint32_t i;
    if (b == -1)                               /* ROUT SEL: every channel belongs to the selected live part */
        return (int32_t)project_selected_live_track(song.sel);
    if (b != -2) {
        slot = (int32_t)project_midi_block_track((uint32_t)b, ch);
        return slot < (int32_t)NTRK ? slot : -1;
    }
    for (i = 0; i < NPART; i++) {
        uint32_t channel;
        if (!project_track_is_live(i))
            continue;
        channel = mch_get(i);
        if (channel == ch)
            return (int32_t)i;
        if (channel == MCH_OMNI && omni < 0)
            omni = (int32_t)i;
    }
    return omni;
}
static int midi_in_block(uint32_t ch) { return midi_slot(ch) >= 0; }   /* ch is heard by a track (never with SEL) */
static track_t *midi_track(uint32_t ch)
{
    int32_t k = midi_slot(ch);
    return k >= 0 ? &trk[k] : TSEL;
}

#include "midi_control.c"

/* The voice allocator intentionally reuses a voice for an already-active
 * pitch. Its gate may therefore be ended only after every other producer has
 * relinquished that pitch. MIDI and keyboard keep their own held-owner maps;
 * ARP and sequencer expose their current generated-note snapshots here. */
static int note_held_by_other(track_t *t, uint32_t note, uint32_t owner)
{
    uint32_t i;
    if (owner != NOTE_OWNER_SEQ)
        for (i = 0; i < t->seq_n; i++)
            if (t->seq_notes[i] == note)
                return 1;
    if (owner != NOTE_OWNER_ARP) {
        if (t->arp_note && t->arp_note == note)
            return 1;
        for (i = 0; i < 3u; i++)
            if (t->arp_ch[i] == note && t->arp_ch[i])
                return 1;
    }
    return midi_note_held(t, note) || midi_local_held(t, note);
}

static void trk_note_off_owned(track_t *t, uint32_t note, uint32_t owner)
{
    if (!note_held_by_other(t, note, owner))
        trk_note_off(t, note);
}
#include "midi_clock.c"

/* the count-in: its first beat now (accented) */
static __attribute__((noinline)) void cin_begin(void)
{
    cin_total = cin_left = (uint8_t)(4u * cin_bars);
    cin_pos = 0;
    memset(cin_n, 0, sizeof cin_n);
    click_req = 2;
}
/* n samples on: a beat ends; the last one starts the sequencer (in this block, before seq_tick: step 0 with it) */
static __attribute__((noinline)) void cin_block(uint32_t n)
{
    uint32_t b = click_beat_len();
    cin_pos += n;
    if (cin_pos < b)
        return;
    cin_pos -= b;
    cin_pos = cin_pos < b ? cin_pos : 0u;
    if (--cin_left) {
        click_req = (uint8_t)((cin_total - cin_left) % 4u ? 1u : 2u);
        return;
    }
    seq_start();
    cin_flush = 1;
}
/* the count-in's kept notes onto step 1, which has just started (events_block, after seq_tick): as if played now */
static __attribute__((noinline)) void cin_record(void)
{
    uint32_t i, k;
    cin_flush = 0;
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        for (k = 0; k < cin_n[i]; k++)
            if (rec_on(t)) {
                rec_note(t, cin_note[i][k], cin_vel[i][k]);
                if ((cin_up[i] >> k) & 1u)
                    rec_release(t, cin_note[i][k]);
            }
        cin_n[i] = 0;
    }
}
/* the metronome's beat: adv samples on while the transport runs (click.c sounds it in this block) */
static void click_tick(uint32_t adv)
{
    if (song.g[G_CLOCK]) adv = midi_grid_advance(&midi_click_grid, adv, 2u);
    uint32_t p = div_samples(2), beat = 0;
    if (clk_pos == CLK_START) {
        clk_pos = 0;
        clk_step = 0;
        beat = 2;
    } else {
        clk_pos += adv;
        while (clk_pos >= p) {                      /* (as seq_tick: the remainder kept) */
            clk_pos -= p;
            clk_step = (clk_step + 1u) & 15u;
            if (!(clk_step & 3u))
                beat = clk_step ? 1u : 2u;
        }
    }
    if (beat && click_wanted())
        click_req = (uint8_t)beat;
}
/* the beat of the bar the click is on (0..3: 0 the accented first), -1 stopped: the count-in's, else the playing
 * transport's (clk_step, internal or external clock). It moves in the block a beat clicks in (the header's metronome,
 * ui_draw.c, swings on it; CLICK OFF it moves all the same) */
static int32_t click_beat_now(void)
{
    if (cin_left)
        return (int32_t)((uint32_t)(cin_total - cin_left) % 4u);
    if (!song.playing)
        return -1;
    return clk_pos == CLK_START ? 0 : (int32_t)(clk_step >> 2);
}

/* Marbles shares this transport but remains an independent event source. Its
 * generated events are staged here; Rings note routing is deliberately a
 * separate step so this clock integration cannot create surprise notes. */
static marbles_transport_t marbles_transport;
static marbles_engine_t marbles_engine;
static marbles_outputs_t marbles_outputs;
static marbles_routing_t marbles_rings_routing;
static marbles_event_t marbles_pending_event;
/* Shared sequencer-source owner identity allocator. Standard sequencer
 * NOTE/SLIDE/RETRIGGER staging must use this same persistent instance. */
volatile marbles_rings_pitch_config_t marbles_rings_pitch_config = { MARBLES_RINGS_PITCH_SPAN_DEFAULT };
static uint32_t marbles_interval_samples;
static marbles_timed_event_queue_t marbles_due_queue __attribute__((section(".pool"), aligned(16)));
static ric_midi_transport_timeline_t marbles_midi_timeline __attribute__((section(".pool"), aligned(16)));
static uint8_t marbles_runtime_ready, marbles_runtime_playing;
static volatile uint8_t marbles_event_note, marbles_event_gate, marbles_event_pulse, marbles_event_step;
volatile marbles_runtime_output_snapshot_t marbles_runtime_output_snapshot;
volatile marbles_runtime_event_queue_t marbles_runtime_event_queue __attribute__((section(".pool"), aligned(16)));
volatile uint32_t marbles_event_offset;

void marbles_rings_runtime_bindings_get(
    volatile marbles_runtime_event_queue_t **queue,
    const marbles_routing_t **routing,
    uint8_t *pitch_span)
{
    if (queue) *queue = &marbles_runtime_event_queue;
    if (routing) *routing = &marbles_rings_routing;
    if (pitch_span) *pitch_span = marbles_rings_pitch_span_get();
}

static void marbles_runtime_init(void)
{
    if (marbles_runtime_ready) return;
    marbles_ui_init();
    marbles_transport_init(&marbles_transport);
    marbles_timed_event_queue_init(&marbles_due_queue);
    marbles_engine_init(&marbles_engine, 0x52494331u);
    marbles_outputs_init(&marbles_outputs, 0x52494331u);
    marbles_routing_init(&marbles_rings_routing);
    marbles_runtime_event_queue_init(&marbles_runtime_event_queue);
    marbles_runtime_ready = 1u;
}

/* Publish one scheduled Marbles control event. T2 is exposed as the master
 * clock pulse; T1/T3 become sample-positioned Rings strum events. The CV
 * snapshot is exported with its sample offset for the downstream modulation
 * consumer, which owns applying it to the live Rings DSP parameters. */
static void marbles_stage_control_event(uint32_t sample_offset, uint32_t block_samples)
{
#if FELUCCA_RIC_EVENT_STAGING
    marbles_rings_trigger_plan_t plan;
#endif
    uint32_t publish_sequence;
    uint8_t event_queued;
    marbles_runtime_event_t event;
    marbles_outputs_tick(&marbles_outputs);
    event.sample_offset = sample_offset;
#if FELUCCA_RIC_RUNTIME
    event.sample_ticks = ric_audio_block_start_ticks + sample_offset * 544u;
#else
    event.sample_ticks = fm1_ms * 24000u + sample_offset * 544u;
#endif
    event.note = marbles_pending_event.note;
    event.x1 = marbles_outputs.x[0];
    event.x2 = marbles_outputs.x[1];
    event.x3 = marbles_outputs.x[2];
    event.y = marbles_outputs.y;
    event.t1 = marbles_outputs.t[0];
    event.t2 = marbles_outputs.t[1];
    event.t3 = marbles_outputs.t[2];
    event_queued = marbles_runtime_event_queue_push(&marbles_runtime_event_queue, &event);
    publish_sequence = marbles_runtime_output_write_begin(&marbles_runtime_output_snapshot);
    __atomic_store_n(&marbles_runtime_output_snapshot.sample_offset, sample_offset, __ATOMIC_RELAXED);
    __atomic_store_n(&marbles_runtime_output_snapshot.x1, marbles_outputs.x[0], __ATOMIC_RELAXED);
    __atomic_store_n(&marbles_runtime_output_snapshot.x2, marbles_outputs.x[1], __ATOMIC_RELAXED);
    __atomic_store_n(&marbles_runtime_output_snapshot.x3, marbles_outputs.x[2], __ATOMIC_RELAXED);
    __atomic_store_n(&marbles_runtime_output_snapshot.y, marbles_outputs.y, __ATOMIC_RELAXED);
    __atomic_store_n(&marbles_runtime_output_snapshot.t1, marbles_outputs.t[0], __ATOMIC_RELAXED);
    __atomic_store_n(&marbles_runtime_output_snapshot.t2, marbles_outputs.t[1], __ATOMIC_RELAXED);
    __atomic_store_n(&marbles_runtime_output_snapshot.t3, marbles_outputs.t[2], __ATOMIC_RELAXED);
    marbles_runtime_output_write_end(&marbles_runtime_output_snapshot, publish_sequence);
#if FELUCCA_RIC_EVENT_STAGING
    marbles_pitch_latched = marbles_rings_pitch_note(&marbles_rings_routing,
        marbles_pending_event.note, marbles_outputs.x[0], marbles_outputs.x[1],
        marbles_rings_pitch_span_get());
    if ((ric_routing_block & (RIC_ROUTING_PITCH | RIC_ROUTING_STRUM)) == RIC_ROUTING_PITCH &&
        !ric_pitch_history_add(&ric_marbles_pitch_history, sample_offset, marbles_pitch_latched))
        ric_rings_event_fail_closed();
    /* Drum triggers use the existing drum lane notes and audio dispatch. */
    if (song.playing && event_queued && (ric_routing_block & RIC_ROUTING_DRUMS)) {
        track_t *drums = &trk[live_project_track(1u)];
        uint32_t lane;
        for (lane = 0u; lane < 3u && lane < NLANE; ++lane) {
            if (marbles_outputs.t[lane] &&
                !note_held_by_other(drums, DRUM_LANE_NOTE[lane], NOTE_OWNER_SEQ)) {
                trk_note_on(drums, DRUM_LANE_NOTE[lane], 100u);
                trk_note_off_owned(drums, DRUM_LANE_NOTE[lane], NOTE_OWNER_SEQ);
            }
        }
    }
    /* Control publication is independent of Rings excitation. */
    if (ric_routing_source(ric_routing_block, RIC_ROUTING_STRUM) != RIC_RINGS_SEQUENCER_MARBLES)
        return;
    if (!event_queued || !marbles_rings_trigger_plan_build(
            &marbles_rings_routing,
            marbles_outputs.t[0], sample_offset,
            marbles_outputs.t[2], sample_offset,
            block_samples, &plan)) {
        ric_rings_event_fail_closed();
        return;
    }
    if (ric_routing_source(ric_routing_block, RIC_ROUTING_PITCH) == RIC_RINGS_SEQUENCER_STANDARD) {
        if (plan.event_count) {
            if (ric_mixed_strum_count >= RIC_PITCH_HISTORY_CAPACITY)
                ric_rings_event_fail_closed();
            else {
                uint8_t mask = 0u, j;
                for (j = 0u; j < plan.event_count; ++j)
                    mask |= plan.events[j].source_mask;
                ric_mixed_strum_offsets[ric_mixed_strum_count] = (uint16_t)sample_offset;
                ric_mixed_strum_masks[ric_mixed_strum_count++] = mask;
            }
        }
    } else if (!marbles_rings_trigger_plan_append_note(
            &plan, &rings_sequencer_owner_allocator, marbles_pitch_latched,
            100u, &ric_rings_event_transaction_storage)) {
        ric_rings_event_fail_closed();
    }
#else
    (void)event_queued;
    (void)block_samples;
#endif
}

static void marbles_generator_reset(void)
{
#if FELUCCA_RIC_EVENT_STAGING
    marbles_pitch_latched = 60u;
#endif
    marbles_engine_init(&marbles_engine, 0x52494331u);
    marbles_pending_event = marbles_engine_next(&marbles_engine, &marbles_ui, div_samples(2u));
    marbles_interval_samples = marbles_pending_event.interval_samples;
}

/* Reset at the actual point in the block, never retrospectively retune
 * a Standard strum from before the transport reset. */
static void marbles_generator_reset_at(uint32_t offset)
{
    marbles_generator_reset();
#if FELUCCA_RIC_EVENT_STAGING
    if (ric_rings_staging_active &&
        (ric_routing_block & (RIC_ROUTING_PITCH | RIC_ROUTING_STRUM)) == RIC_ROUTING_PITCH &&
        (offset >= ric_rings_event_transaction_storage.sequencer.block_samples ||
         !ric_pitch_history_add(&ric_marbles_pitch_history, offset, marbles_pitch_latched)))
        ric_rings_event_fail_closed();
#else
    (void)offset;
#endif
}

static void marbles_generator_reset_block_start(void)
{
    marbles_generator_reset_at(0u);
}

static void marbles_replay_external_timeline(uint32_t block_samples)
{
    uint32_t reset_offset;
    uint8_t flags = marbles_transport_replay_midi_timeline_at(
        &marbles_transport, &marbles_due_queue, &marbles_midi_timeline,
        block_samples, &reset_offset);
    if (flags & MARBLES_TIMELINE_RESET_GENERATOR) {
        marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
        /* An invalid replay has no trustworthy offset. UINT32_MAX causes
         * the reverse mixed transaction to fail closed. */
        marbles_generator_reset_at(reset_offset);
    }
}

/* Consume one generated event at its actual scheduled sample. Advancing the
 * generator here (rather than once per audio block) keeps random state,
 * jittered intervals, and X/Y/T outputs aligned with every timestamp. */
static void marbles_emit_pending_event(uint32_t sample_offset, uint32_t block_samples)
{
    marbles_event_offset = sample_offset;
    marbles_event_note = marbles_pending_event.note;
    marbles_event_gate = marbles_pending_event.gate;
    marbles_event_pulse = marbles_pending_event.pulse;
    marbles_event_step = marbles_pending_event.step;
    if (ric_routing_block & (RIC_ROUTING_PITCH | RIC_ROUTING_STRUM | RIC_ROUTING_DRUMS))
        marbles_stage_control_event(sample_offset, block_samples);
    marbles_pending_event = marbles_engine_next(
        &marbles_engine, &marbles_ui, div_samples(2u));
    marbles_interval_samples = marbles_pending_event.interval_samples;
}

/* Internal-clock events use the interval generated by the preceding event.
 * A block may contain several events; each one advances the generator before
 * its successor interval is scheduled. The loop is bounded for ISR safety. */
static void marbles_advance_internal_block(uint32_t block_samples)
{
    uint32_t left = block_samples, consumed = 0u, remaining, interval;
    uint32_t emitted = 0u;
    if (!marbles_transport.running || marbles_transport.external || !block_samples)
        return;
    interval = marbles_transport.interval_samples;
    remaining = marbles_transport.remaining_samples;
    if (!interval || !remaining) {
        interval = marbles_interval_samples;
        if (!interval) return;
        remaining = interval;
    }
    while (left >= remaining) {
        consumed += remaining;
        left -= remaining;
        marbles_emit_pending_event(consumed - 1u, block_samples);
        if (++emitted >= 64u && left >= marbles_interval_samples) {
            /* A corrupted/implausibly dense schedule must not spin in the ISR.
             * Discard this incomplete event epoch and all staged strums. */
            marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
#if FELUCCA_RIC_EVENT_STAGING
            ric_rings_event_transaction_fail_closed(&ric_rings_event_transaction_storage);
#endif
            marbles_transport_start(&marbles_transport);
            marbles_generator_reset();
            return;
        }
        interval = marbles_interval_samples;
        if (!interval) {
            marbles_transport_stop(&marbles_transport);
            marbles_runtime_playing = 0u;
            return;
        }
        remaining = interval;
    }
    marbles_transport.interval_samples = interval;
    marbles_transport.remaining_samples = remaining - left;
}

/* Advance one chronologically bounded external-clock segment. MIDI clock
 * interpolation is accumulated between tempo/transport boundaries, so the
 * sequencer, metronome and ARPs see the tempo that was active for that span. */
static void rings_external_clock_segment(uint32_t grid_n, uint32_t gate_samples,
    uint32_t sample_before, uint32_t sample_after, uint32_t block_samples,
    uint8_t include_segment_end)
{
    uint32_t i;
#if FELUCCA_RIC_RUNTIME
    uint32_t p;
#endif
    chain_tick(chain.running ? midi_seq_preview(&trk[chain.clk], grid_n) : grid_n);
#if FELUCCA_RIC_RUNTIME
    for (i = 0; i < NPART_LIVE; i++) {
        track_t *t = &trk[live_project_track(i)];
        uint32_t div = (uint32_t)t->p[P_SDIV];
        uint32_t denominator = div < 6u ? DIV_DEN[div] : 0u;
        if (ric_rings_standard_clock_enabled(t)) {
            if (ric_midi_grid_segment_capture(&midi_seq_segment[trk_index(t)],
                    &midi_seq_grid[trk_index(t)].remainder, grid_n,
                    beat_samples(), denominator, sample_before, sample_after,
                    block_samples, include_segment_end))
                seq_tick_phase(t, midi_seq_segment[trk_index(t)].phase_advance,
                    &midi_seq_segment[trk_index(t)]);
            else
                seq_tick_phase(t, midi_grid_advance(&midi_seq_grid[trk_index(t)], grid_n,
                    (uint32_t)t->p[P_SDIV]), 0);
        }
    }
#else
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        uint32_t div = (uint32_t)t->p[P_SDIV];
        uint32_t denominator = div < 6u ? DIV_DEN[div] : 0u;
        if (ric_midi_grid_segment_capture(&midi_seq_segment[trk_index(t)],
                &midi_seq_grid[trk_index(t)].remainder, grid_n,
                beat_samples(), denominator, sample_before, sample_after,
                block_samples, include_segment_end))
            seq_tick_phase(t, midi_seq_segment[trk_index(t)].phase_advance,
                &midi_seq_segment[trk_index(t)]);
        else
            seq_tick_phase(t, midi_grid_advance(&midi_seq_grid[trk_index(t)], grid_n,
                (uint32_t)t->p[P_SDIV]), 0);
    }
#endif
    if (song.playing)
        click_tick(grid_n);
#if FELUCCA_RIC_RUNTIME
    for (i = 0; i < NPART_LIVE; i++) {
        p = live_project_track(i);
        {
            track_t *t = &trk[p];
            uint32_t div = (uint32_t)t->p[P_ARATE];
            uint32_t denominator = div < 6u ? DIV_DEN[div] : 0u;
            uint32_t arp_n;
            uint8_t have_arp_segment = (uint8_t)ric_midi_grid_segment_capture(
                &midi_arp_segment[p], &midi_arp_grid[p].remainder, grid_n,
                beat_samples(), denominator, sample_before, sample_after,
                block_samples, include_segment_end);
            if (have_arp_segment)
                arp_n = midi_arp_segment[p].phase_advance;
            else
                arp_n = midi_grid_advance(&midi_arp_grid[p], grid_n, div);
            if (ric_rings_standard_producer_enabled(t))
                arp_step(t, arp_n, song.playing ? arp_n : gate_samples,
                    have_arp_segment ? &midi_arp_segment[p] : 0);
        }
    }
#else
    for (i = 0; i < NPART; i++) {
        track_t *t = &trk[i];
        uint32_t div = (uint32_t)t->p[P_ARATE];
        uint32_t denominator = div < 6u ? DIV_DEN[div] : 0u;
        uint32_t arp_n;
        uint8_t have_arp_segment = (uint8_t)ric_midi_grid_segment_capture(
            &midi_arp_segment[i], &midi_arp_grid[i].remainder, grid_n,
            beat_samples(), denominator, sample_before, sample_after,
            block_samples, include_segment_end);
        if (have_arp_segment)
            arp_n = midi_arp_segment[i].phase_advance;
        else
            arp_n = midi_grid_advance(&midi_arp_grid[i], grid_n, div);
        arp_step(t, arp_n, song.playing ? arp_n : gate_samples,
            have_arp_segment ? &midi_arp_segment[i] : 0);
    }
#endif
    beat_pos += midi_grid_advance(&midi_beat_grid, grid_n, 0u);
    if (beat_pos >= beat_samples()) {
        beat_pos -= beat_samples();
        beat_pos = beat_pos < beat_samples() ? beat_pos : 0u;
        beat_n = (beat_n + 1u) & 3u;
    }
}

/* everything that happens between two rendered blocks */
#if FELUCCA_RIC_PANEL_DRY_DIAG
static volatile uint32_t ric_dry_key_edges, ric_dry_events, ric_dry_invalid;
#endif
static void events_block(uint32_t n)
{
    uint32_t i, p, pr, seq_n = n, clock_pending_grid = 0u, clock_segment_offset = 0u;
    ric_rings_note_event_batch_init(&ric_rings_note_events, n);
#if FELUCCA_RIC_EVENT_STAGING
    ric_rings_event_transaction_init(&ric_rings_event_transaction_storage, n);
#if FELUCCA_RIC_PANEL_DRY_DIAG
    if (ric_dry_panel_diag) {
        /* This profile consumes panel keyboard edges only. Discard external
         * MIDI as the sole consumer; never start transport or audition. */
        transport_req = 0u;
        aud_req = 0u;
        song.playing = 0u;
        mi_r = mi_w;
        midi_in_overflow = 0u;
        if (panic_req) {
            ric_rings_event_request_release_all(&ric_rings_event_transaction_storage);
            panic_req = 0u;
            memset(ric_rings_keyboard_staged, 0, sizeof ric_rings_keyboard_staged);
        }
#if FELUCCA_RIC_PERF_EXCITE && FELUCCA_RIC_AUDIO_POLL_DIAG
        /* One-shot timeline in 44.1 kHz rendered samples, independent of panel. */
        static uint32_t cursor;
        static const uint8_t notes[4] = {48u, 55u, 60u, 67u};
        static const uint32_t on[4] = {220500u, 441000u, 661500u, 661500u};
        for (uint32_t k = 0; k < 4u; ++k) {
            if (on[k] >= cursor && on[k] - cursor < n)
                ric_rings_stage_keyboard_at(k, n, on[k] - cursor,
                    RIC_RINGS_NOTE_ON, 100u, &notes[k], 1u);
            if (882000u >= cursor && 882000u - cursor < n)
                ric_rings_stage_keyboard_at(k, n, 882000u - cursor,
                    RIC_RINGS_NOTE_OFF, 0u, &notes[k], 1u);
        }
        if (cursor < 1102500u) cursor += n;
#else
        ric_dry_key_edges += (uint32_t)__builtin_popcount(fm1_in.notes ^ kb_prev);
        keyboard_block();
#endif
        if (!ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage)) {
            ++ric_dry_invalid;
            ric_rings_event_transaction_fail_closed(&ric_rings_event_transaction_storage);
            (void)ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage);
            memset(ric_rings_keyboard_staged, 0, sizeof ric_rings_keyboard_staged);
        } else {
            ric_dry_events += ric_rings_event_transaction_storage.keyboard.count;
        }
        return;
    }
#endif
    ric_pitch_history_begin(&ric_marbles_pitch_history, marbles_pitch_latched);
    ric_pitch_history_begin(&ric_standard_pitch_history, ric_standard_pitch_latched);
    ric_mixed_strum_count = 0u;
    ric_reverse_strum_count = 0u;
    ric_rings_staging_active = 1u;
    uint8_t previous_routing = ric_routing_block;
    ric_routing_block = ric_routing_requested_get();
    if (!(previous_routing & RIC_ROUTING_DRUMS) && (ric_routing_block & RIC_ROUTING_DRUMS)) {
        track_t *drums = &trk[live_project_track(1u)];
        seq_release(drums);
        if (drums->arp_note)
            arp_silence(drums);
        drums->rat_left = 0u;
        drums->nd_late = drums->nd_early = ND_NONE;
        drums->nd_fired = 0u;
    }
    if (ric_routing_source(ric_routing_block, RIC_ROUTING_STRUM) != ric_rings_sequencer_source_applied &&
        ric_routing_source(ric_routing_block, RIC_ROUTING_STRUM) == RIC_RINGS_SEQUENCER_MARBLES) {
        uint32_t rings_track = live_project_track(0u);
        ric_seq_pending_count[rings_track] = 0u;
        ric_seq_event_offset[rings_track] = 0u;
    }
    ric_seq_pending_flush();
    if (ric_routing_source(ric_routing_block, RIC_ROUTING_STRUM) != ric_rings_sequencer_source_applied) {
        if (ric_routing_source(ric_routing_block, RIC_ROUTING_STRUM) == RIC_RINGS_SEQUENCER_MARBLES) {
            uint32_t rings_track = live_project_track(0u);
            track_t *rings = &trk[rings_track];
            ric_seq_event_offset[rings_track] = 0u;
            ric_arp_event_offset[rings_track] = 0u;
            if (rings->seq_n || ric_seq_owner[rings_track].owner.owner_id)
                seq_release(rings);
            if (rings->arp_note || ric_arp_owner[rings_track].owner_id)
                arp_silence(rings);
        }
        marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
        ric_rings_sequencer_source_applied = ric_routing_source(ric_routing_block, RIC_ROUTING_STRUM);
    }
    for (i = 0u; i < NPART; ++i) {
        ric_seq_event_offset[i] = 0u;
        ric_arp_event_offset[i] = 0u;
    }
#endif
    uint8_t marbles_restart = (uint8_t)((transport_req == 3u && !song.g[G_CLOCK]) || (transport_req == 1u && song.g[G_CLOCK]));
    uint32_t clock_mode = (uint32_t)song.g[G_CLOCK];
    ric_midi_transport_timeline_init(&marbles_midi_timeline);
    if (midi_clock.mode != clock_mode) {
        seq_stop();
        memset(&midi_clock, 0, sizeof midi_clock);
        midi_clock.mode = (uint8_t)clock_mode;
        midi_beat_samples = 0;
    }
    if (cin_left && !clock_mode)
        cin_block(n);
    if (transport_req == 1u) {
        if (clock_mode)
            midi_clock_transport(0xFAu, fm1_ms);
        else if (cin_left)
            ;                                       /* counting in already (the UI's PLAY stops it: seq_counting) */
        else if (cin_bars && (song.rec & ~step_record_mask) && !song.playing && !chain.armed)
            cin_begin();                            /* recording from stop: the count-in first */
        else
            seq_start();
        transport_req = 0;
    } else if (transport_req == 2u) {
        seq_stop();
        transport_req = 0;
    } else if (transport_req == 3u) {                 /* GLO + PLAY: from the top without stopping (INT clock) */
        if (!clock_mode) {
            seq_stop();
            seq_start();
        }
        transport_req = 0;
    }
    midi_route_block();                              /* reconcile ROUT / selected part / TRACK channel ownership */
    pr = panic_req;
    panic_req = 0;
    if (midi_in_overflow) {                            /* a lost note-off must never leave a held note */
        mi_r = mi_w;
        memset(midi_sel_on, 0, sizeof midi_sel_on);
        memset(midi_ch, 0, sizeof midi_ch);
        memset(midi_owners, 0, sizeof midi_owners);
        memset(mchord, 0, sizeof mchord);
        midi_hint = 0;
        for (i = 0; i < NTRK; i++) {
            trk[i].rh_n = trk[i].rskip_n = 0;
            trk[i].seq_n = trk[i].seq_hold = trk[i].slide_glide = trk[i].rat_left = 0;
        }
        pr |= (1u << NTRK) - 1u;
        RING_PUBLISH();
        midi_in_overflow = 0;
        /* Lost MIDI clock pulses invalidate the partial six-pulse Marbles
         * subdivision and queued events derived from the lost stream. */
        marbles_transport_reset_external_phase(&marbles_transport);
        marbles_timed_event_queue_init(&marbles_due_queue);
    }
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        if ((pr >> i) & 1u) {
#if FELUCCA_RIC_EVENT_STAGING
            if (project_live_part(i) == LIVE_PART_RINGS)
                ric_rings_event_request_release_all(&ric_rings_event_transaction_storage);
#endif
            midi_forget_track(i);
            trk_all_off(t);
            t->nheld = 0;
            t->arp_phys = 0;
            arp_forget(t);
        }
        engine_block(t);                              /* engine switch: fade, then switch (voice.c) */
        /* ARP turned off, or HOLD released with no key down: drop the latched chord */
        if ((t->armp && !t->p[P_AMODE]) || (t->aholdp && !t->p[P_AHOLD] && !t->arp_phys)) {
            t->nheld = 0;
            if (!t->p[P_AMODE])
                t->arp_phys = 0;
            if (t->arp_note)
                arp_silence(t);
        }
        t->armp = t->p[P_AMODE];
        t->aholdp = t->p[P_AHOLD];
    }
    keyboard_block();
    if (kt_seq != kt_done)
        kt_block();
    if (clock_mode) {
#if FELUCCA_RIC_RUNTIME
        for (i = 0; i < NPART_LIVE; i++) {
            p = live_project_track(i);
            (void)ric_arp_timing_observe(&ric_arp_timing[p],
                (uint32_t)trk[p].p[P_ARATE], (uint32_t)trk[p].p[P_ASWING],
                &trk[p].arp_pos, &midi_arp_grid[p].remainder);
        }
#else
        for (i = 0; i < NPART; i++)
            (void)ric_arp_timing_observe(&ric_arp_timing[i],
                (uint32_t)trk[i].p[P_ARATE], (uint32_t)trk[i].p[P_ASWING],
                &trk[i].arp_pos, &midi_arp_grid[i].remainder);
#endif
    }
    while (mi_r != mi_w) {                            /* USB-MIDI (and TRS) in */
        uint32_t at = mi_r % MQ, pkt = midi_in_q[at], status = (pkt >> 8) & 0xFFu;
        uint32_t st = status & 0xF0u, ch = status & 0x0Fu;
        uint32_t d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        uint32_t source = midi_in_source[at] ? midi_in_source[at] : 1u, ms = midi_in_ms[at];
#if FELUCCA_RIC_RUNTIME
        uint32_t event_ticks = ric_midi_in_ticks[at];
#else
        /* Legacy/host builds have only the queue's millisecond timestamp.
         * Preserve their timing source while the RIC runtime uses TIMER4. */
        uint32_t event_ticks = ms * 24000u;
#endif
#if FELUCCA_RIC_RUNTIME
        uint32_t event_offset = marbles_transport_ticks_to_block_offset(
            ric_audio_block_start_ticks, ric_midi_in_ticks[at], 544u, n);
#else
        uint32_t event_offset = 0u;               /* host/legacy builds have no FM-1 tick capture */
#endif
        mi_r++;
#if FELUCCA_RIC_EVENT_STAGING
        ric_midi_event_sample_offset = event_offset;
        ric_midi_event_sample_active = 1u;
        for (p = 0u; p < NPART; ++p) {
            ric_seq_event_offset[p] = event_offset;
            ric_arp_event_offset[p] = event_offset;
        }
#endif
        if (status >= 0xF8u) {
            if (clock_mode == source) {
                if (status == 0xF8u) {
                    (void)ric_midi_transport_timeline_push(
                        &marbles_midi_timeline, event_offset, n, RIC_MIDI_TRANSPORT_CLOCK);
                    if (song.playing)
                        clock_pending_grid += midi_clock_advance(event_ticks);
                    /* midi_clock_pulse rescales every live phase on its sixth
                     * valid pulse. Flush the old-tempo span before that edit. */
                    if (midi_clock.tempo_valid && midi_clock.tempo_n == 5u) {
                        uint32_t elapsed = event_offset >= clock_segment_offset
                            ? event_offset - clock_segment_offset : 0u;
                        if (clock_pending_grid || elapsed)
                            rings_external_clock_segment(clock_pending_grid, elapsed, clock_segment_offset, event_offset, n, (uint8_t)(event_offset < n));
                        clock_pending_grid = 0u;
                        if (event_offset > clock_segment_offset)
                            clock_segment_offset = event_offset;
                    }
                    midi_clock_pulse(ms, event_ticks);
                } else {
                    if (status == 0xFAu)
                        (void)ric_midi_transport_timeline_push(
                            &marbles_midi_timeline, event_offset, n, RIC_MIDI_TRANSPORT_START);
                    else if (status == 0xFBu)
                        (void)ric_midi_transport_timeline_push(
                            &marbles_midi_timeline, event_offset, n, RIC_MIDI_TRANSPORT_CONTINUE);
                    else if (status == 0xFCu)
                        (void)ric_midi_transport_timeline_push(
                            &marbles_midi_timeline, event_offset, n, RIC_MIDI_TRANSPORT_STOP);
                    if (status == 0xFAu || status == 0xFBu || status == 0xFCu) {
                        if (song.playing)
                            clock_pending_grid += midi_clock_advance(event_ticks);
                        {
                            uint32_t elapsed = event_offset >= clock_segment_offset
                                ? event_offset - clock_segment_offset : 0u;
                            if (clock_pending_grid || elapsed)
                                rings_external_clock_segment(clock_pending_grid, elapsed, clock_segment_offset, event_offset, n, (uint8_t)(event_offset < n));
                        }
                        clock_pending_grid = 0u;
                        if (event_offset > clock_segment_offset)
                            clock_segment_offset = event_offset;
                    }
                    midi_clock_transport(status, ms);
                }
            }
        } else
            midi_event(st, ch, d1, d2, event_offset);
#if FELUCCA_RIC_EVENT_STAGING
        ric_midi_event_sample_active = 0u;
#endif
    }
    if (clock_mode) {
        seq_n = 0;
        if (song.playing) {
            uint32_t last = midi_clock.phase.have_pulse ? midi_clock.last_ms : midi_clock.start_ms;
            if (fm1_ms - last > 500u) {
                seq_stop();                         /* cable loss must not leave a running held note */
                midi_clock.tempo_valid = 0;
                clock_lost = (uint8_t)clock_mode;
                clock_pending_grid = 0u;
            } else {
#if FELUCCA_RIC_RUNTIME
                clock_pending_grid += midi_clock_advance(ric_audio_block_start_ticks + n * 544u);
#else
                clock_pending_grid += midi_clock_advance(fm1_ms * 24000u);
#endif
                {
                    uint32_t elapsed = n >= clock_segment_offset
                        ? n - clock_segment_offset : 0u;
                    if (clock_pending_grid || elapsed)
                        rings_external_clock_segment(clock_pending_grid, elapsed, clock_segment_offset, n, n, 0u);
                }
                clock_pending_grid = 0u;
                clock_segment_offset = n;
            }
        } else {
            uint32_t elapsed = n >= clock_segment_offset
                ? n - clock_segment_offset : 0u;
            if (elapsed)
                rings_external_clock_segment(0u, elapsed, clock_segment_offset, n, n, 0u);
            clock_segment_offset = n;
        }
    }
    /* Follow the sequencer's actual RUN/STOP and selected clock source.
     * External MIDI is replayed in FIFO order so transport commands delimit
     * the pulses that advance Marbles, even when several share one block. */
    marbles_runtime_init();
    /* Clock-source changes flush stale queued events and reset transport
     * phase; keep the pending random event so the sequence itself continues. */
    if (marbles_transport_select_clock(&marbles_transport, &marbles_due_queue,
                                       (uint8_t)(clock_mode != 0u)))
        marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
    marbles_timed_event_queue_advance(&marbles_due_queue, n);
    if (!marbles_ui.enabled) {
        if (marbles_runtime_playing || marbles_transport.running) {
            marbles_transport_stop(&marbles_transport);
            marbles_timed_event_queue_init(&marbles_due_queue);
            marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
            marbles_runtime_playing = 0u;
        }
    } else if (clock_mode) {
        uint8_t timeline_starts = 0u;
        for (i = 0u; i < marbles_midi_timeline.count; ++i) {
            uint8_t kind = marbles_midi_timeline.events[i].kind;
            if (kind == RIC_MIDI_TRANSPORT_START || kind == RIC_MIDI_TRANSPORT_CONTINUE)
                timeline_starts = 1u;
        }
        /* UI start/restart is a block-start action. A MIDI Start/Continue
         * must instead take effect at its captured position in the timeline. */
        if (marbles_restart) {
            marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
            marbles_transport_start(&marbles_transport);
            marbles_timed_event_queue_init(&marbles_due_queue);
            marbles_generator_reset_block_start();
            marbles_runtime_playing = 1u;
        } else if (!marbles_runtime_playing && song.playing && !timeline_starts &&
                   !marbles_midi_timeline.overflow) {
            /* Marbles may be enabled while the song is already running. */
            marbles_transport_start(&marbles_transport);
            marbles_timed_event_queue_init(&marbles_due_queue);
            marbles_generator_reset_block_start();
            marbles_runtime_playing = 1u;
        }
        marbles_replay_external_timeline(n);
        if (!song.playing) {
            /* Includes a Stop at the end of this block and external-clock loss. */
            marbles_transport_stop(&marbles_transport);
            marbles_timed_event_queue_init(&marbles_due_queue);
            marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
            marbles_runtime_playing = 0u;
        } else if (!marbles_transport.running) {
            /* Overflow fails closed: resume cleanly on the next block rather
             * than applying a partial MIDI timeline. */
            marbles_transport_start(&marbles_transport);
            marbles_timed_event_queue_init(&marbles_due_queue);
            marbles_generator_reset();
            marbles_runtime_playing = 1u;
        } else {
            marbles_runtime_playing = 1u;
        }
        if (song.playing && marbles_runtime_playing) {
            uint32_t event_offset;
            uint32_t emitted = 0u;
            while (marbles_timed_event_queue_take(&marbles_due_queue, n, &event_offset)) {
                marbles_emit_pending_event(event_offset, n);
                if (++emitted >= MARBLES_TIMED_QUEUE_CAPACITY)
                    break;
            }
        }
    } else if (!song.playing) {
        if (marbles_runtime_playing || marbles_transport.running) {
            marbles_transport_stop(&marbles_transport);
            marbles_timed_event_queue_init(&marbles_due_queue);
            marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
            marbles_runtime_playing = 0u;
        }
    } else {
        if (!marbles_runtime_playing || marbles_restart) {
            if (marbles_restart)
                marbles_runtime_event_queue_invalidate(&marbles_runtime_event_queue);
            marbles_transport_start(&marbles_transport);
            marbles_timed_event_queue_init(&marbles_due_queue);
            marbles_generator_reset_block_start();
            marbles_runtime_playing = 1u;
        }
        marbles_advance_internal_block(n);
    }
    if (aud_req)
        seq_audition();                               /* (STEP PREVIEW: a step sounds, stopped) */
    if (!clock_mode) {
        chain_tick(seq_n);
#if FELUCCA_RIC_RUNTIME
        for (i = 0; i < NPART_LIVE; i++) {
            track_t *t = &trk[live_project_track(i)];
            if (ric_rings_standard_clock_enabled(t))
                seq_tick(t, seq_n);
        }
#else
        for (i = 0; i < NTRK; i++)
            seq_tick(&trk[i], seq_n);
#endif
        if (cin_flush)
            cin_record();
        if (song.playing)
            click_tick(seq_n);
#if FELUCCA_RIC_RUNTIME
        for (i = 0; i < NPART_LIVE; i++) {
            p = live_project_track(i);
            {
                (void)ric_arp_timing_observe(&ric_arp_timing[p],
                    (uint32_t)trk[p].p[P_ARATE], (uint32_t)trk[p].p[P_ASWING],
                    &trk[p].arp_pos, &midi_arp_grid[p].remainder);
                if (ric_rings_standard_producer_enabled(&trk[p]))
                    arp_step(&trk[p], n, n, 0);
            }
        }
#else
        for (i = 0; i < NPART; i++) {
            (void)ric_arp_timing_observe(&ric_arp_timing[i],
                (uint32_t)trk[i].p[P_ARATE], (uint32_t)trk[i].p[P_ASWING],
                &trk[i].arp_pos, &midi_arp_grid[i].remainder);
            arp_step(&trk[i], n, n, 0);
        }
#endif
        beat_pos += n; /* ARP LED beat */
        if (beat_pos >= beat_samples()) {
            beat_pos -= beat_samples();
            beat_pos = beat_pos < beat_samples() ? beat_pos : 0u;
            beat_n = (beat_n + 1u) & 3u;
        }
    }
#if FELUCCA_RIC_EVENT_STAGING
    ric_reverse_strum_flush();
    ric_forward_strum_flush(n);
    /* Never expose a partial producer block: overflow/malformed staging becomes
     * one release-only transaction for the downstream audio consumer. */
    if (!ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage)) {
        ric_rings_event_transaction_fail_closed(&ric_rings_event_transaction_storage);
        (void)ric_rings_event_transaction_validate(&ric_rings_event_transaction_storage);
    }
    if (ric_rings_event_transaction_storage.failed_closed) {
        for (i = 0u; i < NPART; ++i) {
            ric_rings_seq_owner_state_init(&ric_seq_owner[i].owner);
            ric_rings_arp_event_producer_forget(&ric_arp_owner[i]);
            ric_seq_pending_count[i] = 0u;
        }
    }
    ric_rings_staging_active = 0u;
#endif
    if (song.playing)
        song.tick++;
}
