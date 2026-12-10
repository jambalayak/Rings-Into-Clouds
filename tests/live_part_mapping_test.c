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

    puts("PASS: four-track project / two-live-part mapping contract");
    return 0;
}
