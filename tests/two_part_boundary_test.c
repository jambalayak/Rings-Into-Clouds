/* SPDX-License-Identifier: GPL-3.0-only
 * Two-part live/project boundary regression tests.
 */
#include <stdint.h>
#include <stdio.h>
#include "../firmware/src/core.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL:%d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
    uint32_t i;
    uint8_t place, back;
    chain_row_t stored;
    chain_live_row_t live;
    CHECK(NPART_LIVE == 2u && NPART == 4u && NTRK == 4u);
    CHECK(live_project_track(0u) == 0u && live_project_track(1u) == 3u);
    CHECK(live_project_track(2u) == NTRK);
    CHECK(project_live_part(0u) == 0u && project_live_part(3u) == 1u);
    CHECK(project_live_part(1u) == NPART_LIVE && project_live_part(2u) == NPART_LIVE);
    CHECK(project_track_is_live(0u) && !project_track_is_live(1u));
    CHECK(!project_track_is_live(2u) && project_track_is_live(3u));
    CHECK(project_track_next_live(0u, 1) == 3u);
    CHECK(project_track_next_live(3u, 1) == 0u);
    CHECK(project_track_next_live(0u, -1) == 0u);
    CHECK(project_track_next_live(3u, -1) == 0u);
    CHECK(project_selected_live_track(0u) == 0u && project_selected_live_track(3u) == 3u);
    CHECK(project_selected_live_track(1u) == 0u && project_selected_live_track(2u) == 0u);
    CHECK(project_midi_block_track(0u, 0u) == 0u);
    CHECK(project_midi_block_track(0u, 1u) == NTRK);
    CHECK(project_midi_block_track(0u, 2u) == NTRK);
    CHECK(project_midi_block_track(0u, 3u) == 3u);
    CHECK(project_midi_block_track(4u, 4u) == 0u);
    CHECK(project_midi_block_track(4u, 7u) == 3u);
    CHECK(project_midi_block_track(4u, 8u) == NTRK);
    for (i = 0; i < 64u; ++i) {
        CHECK(project_motion_place_to_live((uint8_t)i, &place) == 1);
        CHECK(place == (uint8_t)i);
        CHECK(live_motion_place_to_project(place, &back) == 1 && back == (uint8_t)i);
        CHECK(project_motion_place_to_live((uint8_t)(192u + i), &place) == 1);
        CHECK(place == (uint8_t)(64u + i));
        CHECK(live_motion_place_to_project(place, &back) == 1 && back == (uint8_t)(192u + i));
    }
    CHECK(project_motion_place_to_live(64u, &place) == 0);
    CHECK(project_motion_place_to_live(128u, &place) == 0);
    CHECK(project_motion_place_to_live(192u, NULL) == 0);
    CHECK(live_motion_place_to_project(128u, &back) == 0);
    CHECK(project_motion_mask_to_live(0x0fu) == 0x03u);
    CHECK(project_motion_mask_to_live(0x05u) == 0x01u);
    CHECK(live_motion_mask_to_project(0x03u) == 0x09u);
    CHECK(live_motion_mask_to_project(0x02u) == 0x08u);
    stored.slot[0] = 2u; stored.slot[1] = 1u;
    stored.slot[2] = CHAIN_SILENT; stored.slot[3] = 3u; stored.repeat = 7u;
    project_chain_row_to_live(&stored, &live);
    CHECK(live.slot[0] == 2u && live.slot[1] == 3u && live.repeat == 7u);
    CHECK(project_chain_clock(&stored) == PROJ_TRACK_RINGS);
    stored.slot[0] = CHAIN_SILENT;
    CHECK(project_chain_clock(&stored) == PROJ_TRACK_DRUMS);
    stored.slot[3] = CHAIN_SILENT;
    CHECK(project_chain_clock(&stored) == PROJ_TRACK_RINGS);
    live.slot[0] = 1u; live.slot[1] = CHAIN_SILENT; live.repeat = 12u;
    live_chain_row_to_project(&live, &stored);
    CHECK(stored.slot[0] == 1u && stored.slot[1] == CHAIN_SILENT);
    CHECK(stored.slot[2] == CHAIN_SILENT && stored.slot[3] == CHAIN_SILENT);
    CHECK(stored.repeat == 12u);
    puts("PASS: two-part live/project mapping, MIDI, motion and song-chain boundaries");
    return 0;
}
