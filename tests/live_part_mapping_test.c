/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: frozen project-track / live-part mapping contract.
 */
#include <assert.h>
#include <stdio.h>
#include "../firmware/src/core.h"

int main(void)
{
    /* The project and protocol stay four tracks wide. */
    assert(NTRK == 4u);
    assert(NPART == 4u);
    assert(NPART_LIVE == 2u);

    /* Live slots map to the historical project lanes, not contiguous indices. */
    assert(live_project_track(LIVE_PART_RINGS) == PROJ_TRACK_RINGS);
    assert(live_project_track(LIVE_PART_DRUMS) == PROJ_TRACK_DRUMS);
    assert(live_project_track(NPART_LIVE) == NTRK);
    assert(live_project_track(NPART_LIVE + 1u) == NTRK);

    /* Engine-memory ownership follows live slots without shrinking the four allocations. */
#if FELUCCA_RIC_RUNTIME
    assert(project_engine_mem_slot(PROJ_TRACK_RINGS) == LIVE_PART_RINGS);
    assert(project_engine_mem_slot(PROJ_TRACK_DRUMS) == LIVE_PART_DRUMS);
    assert(project_engine_mem_slot(1u) == NPART);
    assert(project_engine_mem_slot(2u) == NPART);
#else
    assert(project_engine_mem_slot(0u) == 0u);
    assert(project_engine_mem_slot(1u) == 1u);
    assert(project_engine_mem_slot(2u) == 2u);
    assert(project_engine_mem_slot(3u) == 3u);
#endif

    /* Reserved historical sound IDs 1 (DIGITAL) and 12 (FM6) are silent only in RIC runtime. */
#if FELUCCA_RIC_RUNTIME
    assert(project_engine_is_retired(ENGI_DIGITAL));
    assert(project_engine_is_retired(ENGI_FM6));
    assert(!project_engine_is_retired(0u));
    assert(!project_engine_is_retired(ENGI_DRUM));
    assert(!project_engine_is_retired(2u));
#else
    assert(!project_engine_is_retired(ENGI_DIGITAL));
    assert(!project_engine_is_retired(ENGI_FM6));
#endif

    /* The opt-in runtime state index follows the non-contiguous project mapping. */
#if FELUCCA_RIC_RUNTIME
    assert(C1_NP == (FELUCCA_CPU2 ? NPART_LIVE : 1u));
    assert(ric_state_index(PROJ_TRACK_RINGS) == (FELUCCA_CPU2 ? LIVE_PART_RINGS : 0u));
    assert(ric_state_index(PROJ_TRACK_DRUMS) == (FELUCCA_CPU2 ? LIVE_PART_DRUMS : 0u));
    assert(ric_state_index(1u) == NPART_LIVE);
    assert(ric_state_index(2u) == NPART_LIVE);
#else
    assert(C1_NP == (FELUCCA_CPU2 ? NPART : 1u));
#endif

    /* Only project Track 1 and Track 4 have live runtime slots. */
    assert(project_live_part(PROJ_TRACK_RINGS) == LIVE_PART_RINGS);
    assert(project_live_part(PROJ_TRACK_DRUMS) == LIVE_PART_DRUMS);
    assert(project_live_part(1u) == NPART_LIVE);
    assert(project_live_part(2u) == NPART_LIVE);
    assert(!project_track_is_live(1u));
    assert(!project_track_is_live(2u));
    assert(project_track_is_live(PROJ_TRACK_RINGS));
    assert(project_track_is_live(PROJ_TRACK_DRUMS));

    /* Navigation must cycle only between Rings and Drums. */
    assert(project_track_next_live(PROJ_TRACK_RINGS, 1) == PROJ_TRACK_DRUMS);
    assert(project_track_next_live(PROJ_TRACK_DRUMS, 1) == PROJ_TRACK_RINGS);
    assert(project_track_next_live(PROJ_TRACK_DRUMS, -1) == PROJ_TRACK_RINGS);
    assert(project_track_next_live(PROJ_TRACK_RINGS, -1) == PROJ_TRACK_DRUMS);
    assert(project_selected_live_track(1u) == PROJ_TRACK_RINGS);
    assert(project_selected_live_track(2u) == PROJ_TRACK_RINGS);
    assert(project_selected_live_track(PROJ_TRACK_DRUMS) == PROJ_TRACK_DRUMS);

    /* Fixed four-channel MIDI blocks retain their positions; retired channels reject. */
    assert(project_midi_block_track(0u, 0u) == PROJ_TRACK_RINGS);
    assert(project_midi_block_track(0u, 1u) == NTRK);
    assert(project_midi_block_track(0u, 2u) == NTRK);
    assert(project_midi_block_track(0u, 3u) == PROJ_TRACK_DRUMS);
    assert(project_midi_block_track(0u, 4u) == NTRK);
    assert(project_midi_block_track(4u, 4u) == PROJ_TRACK_RINGS);
    assert(project_midi_block_track(4u, 7u) == PROJ_TRACK_DRUMS);
    assert(project_midi_block_track(4u, 8u) == NTRK);
    assert(project_midi_block_track(4u, 3u) == NTRK);

    /* CPU2 dispatch is independently gated: Rings always stays on CPU0, Drums may move. */
    /* The mask is tested for both valid slots, their union, and out-of-range request bits. */
#if FELUCCA_RIC_RUNTIME && FELUCCA_CPU2
    assert(live_cpu2_part_mask(1u << LIVE_PART_RINGS) == 0u);
    assert(live_cpu2_part_mask(1u << LIVE_PART_DRUMS) == (1u << LIVE_PART_DRUMS));
    assert(live_cpu2_part_mask((1u << LIVE_PART_RINGS) | (1u << LIVE_PART_DRUMS)) ==
           (1u << LIVE_PART_DRUMS));
    assert(live_cpu2_part_mask(0xFFFFFFFFu) == (1u << LIVE_PART_DRUMS));
#elif FELUCCA_RIC_RUNTIME
    assert(live_cpu2_part_mask(0xFFFFFFFFu) == 0u); /* no CPU2 dispatch exists in this build */
#else
    assert(live_cpu2_part_mask(0xFFFFFFFFu) == ((1u << NPART) - 1u));
#endif

    puts("PASS: four-track project / two-live-part mapping contract");
    return 0;
}
