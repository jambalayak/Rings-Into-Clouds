/* SPDX-License-Identifier: GPL-3.0-only
 * RIC runtime engine-table and project compatibility regression.
 * Uses the real firmware engine table and project migration code. */
#include <stdint.h>
static volatile uint32_t ric_midi_in_ticks[64];
static volatile uint32_t ric_audio_block_start_ticks;
static uint32_t fm1_ticks(void) { return 0u; }

#define main hostsim_main
#include "hostsim.c"
#undef main
#define PROJ_HOST 1
#include "../firmware/src/project.c"
#include <assert.h>

static int bytes_are(const void* data, size_t size, uint8_t value)
{
    const uint8_t* p = (const uint8_t*)data;
    for (size_t i = 0u; i < size; ++i)
        if (p[i] != value) return 0;
    return 1;
}

int main(void)
{
    project_t p;
    assert(FELUCCA_RIC_RUNTIME == 1);
    assert(NPART_LIVE == 2u && NTRK == 4u);
    assert(NENG_SHOWN == 1u && ENGINE_ORDER[0] == ENGI_RINGS);
    assert(ENGINES[1] == &ENG_RESERVED);
    assert(ENGINES[12] == &ENG_RESERVED);
    assert(ENGINES[10] == &ENG_DRUM);
    assert(ENGINES[15] == &ENG_RINGS);

    assert(TRK_DEF[0][0] == ENGI_RINGS);
    assert(TRK_DEF[1][0] == ENGI_RESERVED_12);
    assert(TRK_DEF[2][0] == ENGI_RESERVED_12);
    assert(TRK_DEF[3][0] == ENGI_DRUM);

    assert(project_engine_id_valid(ENGI_RESERVED_1));
    assert(project_engine_id_valid(ENGI_RESERVED_12));
    assert(project_engine_is_retired(ENGI_RESERVED_1));
    assert(project_engine_is_retired(ENGI_RESERVED_12));
    assert(project_track_engine_is_live(PROJ_TRACK_RINGS, ENGI_RINGS));
    assert(project_track_engine_is_live(PROJ_TRACK_DRUMS, ENGI_DRUM));
    assert(!project_track_engine_is_live(PROJ_TRACK_RINGS, ENGI_DRUM));
    assert(!project_track_engine_is_live(PROJ_TRACK_DRUMS, ENGI_RINGS));
    assert(!project_track_engine_is_live(1u, ENGI_RINGS));
    assert(!project_track_engine_is_live(2u, ENGI_DRUM));

    memset(&p, 0x5a, sizeof p);
    proj_fm6_init(&p);
    assert(bytes_are(p.fm6, sizeof p.fm6, 0u));

    memset(p.fm6, 0x5a, sizeof p.fm6);
    p.t[0].engine = ENGI_DIGITAL;
    p.t[1].engine = ENGI_FM6;
    proj_fm4(&p);
    assert(p.t[0].engine == ENGI_DIGITAL);
    assert(p.t[1].engine == ENGI_FM6);
    assert(bytes_are(p.fm6, sizeof p.fm6, 0x5au));
    return 0;
}
