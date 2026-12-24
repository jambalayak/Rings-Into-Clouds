/* SPDX-License-Identifier: GPL-3.0-only
 * Focused host test for the RIC track/engine ownership gate. */
#define FELUCCA_RIC_RUNTIME 1
#define FELUCCA_CPU2 1
#include "../firmware/src/core.h"
#include <assert.h>

int main(void)
{
    assert(ENGI_RESERVED_1 == 1u);
    assert(ENGI_RESERVED_12 == 12u);
    assert(ENGI_FM6 == ENGI_RESERVED_12);
    assert(project_engine_id_valid(ENGI_RESERVED_1));
    assert(project_engine_id_valid(ENGI_RESERVED_12));
    assert(project_engine_is_retired(ENGI_RESERVED_1));
    assert(project_engine_is_retired(ENGI_RESERVED_12));

    assert(project_track_engine_is_live(PROJ_TRACK_RINGS, ENGI_RINGS));
    assert(project_track_engine_is_live(PROJ_TRACK_DRUMS, ENGI_DRUM));
    assert(!project_track_engine_is_live(PROJ_TRACK_RINGS, ENGI_DRUM));
    assert(!project_track_engine_is_live(PROJ_TRACK_DRUMS, ENGI_RINGS));
    assert(!project_track_engine_is_live(PROJ_TRACK_RINGS, ENGI_RESERVED_1));
    assert(!project_track_engine_is_live(PROJ_TRACK_RINGS, ENGI_RESERVED_12));
    assert(!project_track_engine_is_live(PROJ_TRACK_DRUMS, ENGI_RESERVED_1));
    assert(!project_track_engine_is_live(PROJ_TRACK_DRUMS, ENGI_RESERVED_12));
    assert(!project_track_engine_is_live(1u, ENGI_RINGS));
    assert(!project_track_engine_is_live(2u, ENGI_DRUM));

    assert(project_track_is_live(PROJ_TRACK_RINGS));
    assert(project_track_is_live(PROJ_TRACK_DRUMS));
    assert(!project_track_is_live(1u));
    assert(!project_track_is_live(2u));
    return 0;
}
