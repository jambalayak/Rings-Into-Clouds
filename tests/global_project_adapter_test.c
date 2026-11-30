/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <string.h>
#include "global_project_adapter.h"

static int check(const char *name, int ok)
{
    if (!ok) fprintf(stderr, "FAIL: %s\n", name);
    else printf("PASS: %s\n", name);
    return !ok;
}

int main(void)
{
    ric_global_project_state_t state, before, decoded;
    uint8_t wire[RIC_GLOBAL_PROJECT_CODEC_SIZE];
    char name[RIC_GLOBAL_PROJECT_NAME_SIZE + 1u] = "RINGS CLOUD";
    int16_t bpm = 120, swing = 0, clock = 0, tune = 0, route = 0, rings_ch = 0, drums_ch = 0;
    int bad = 0;
    memset(&state, 0xA5, sizeof state);
    bad += check("capture live globals and name", ric_global_project_capture(
        &state, name, 137, 23, 2, -12, 5, 4, 17));
    bad += check("captured name is fixed-width and zero-padded",
        memcmp(state.name, "RINGS CLOUD", 11u) == 0 && state.name[11] == 0);
    bad += check("captured active globals match runtime values",
        state.bpm == 137u && state.swing == 23u && state.clock == 2u &&
        state.tune == -12 && state.midi_route == 5u && state.track_channel[0] == 4u && state.track_channel[1] == 17u);
    bad += check("global runtime adapter codec round-trip",
        ric_global_project_encode(wire, sizeof wire, &state) &&
        ric_global_project_decode(wire, sizeof wire, &decoded) &&
        memcmp(&state, &decoded, sizeof state) == 0);
    bad += check("apply complete global state",
        ric_global_project_apply(&decoded, name, &bpm, &swing, &clock, &tune, &route, &rings_ch, &drums_ch) &&
        strcmp(name, "RINGS CLOUD") == 0 && bpm == 137 && swing == 23 &&
        clock == 2 && tune == -12 && route == 5 && rings_ch == 4 && drums_ch == 17);
    before = state;
    bad += check("invalid live routing rejected without changing capture output",
        !ric_global_project_capture(&state, "BAD", 120, 0, 0, 0, 6, 0, 0) &&
        memcmp(&state, &before, sizeof state) == 0);
    decoded.midi_route = 6u;
    bpm = 91; swing = 7; clock = 1; tune = 4; route = 2;
    strcpy(name, "UNCHANGED");
    bad += check("invalid section rejected without partial runtime mutation",
        !ric_global_project_apply(&decoded, name, &bpm, &swing, &clock, &tune, &route, &rings_ch, &drums_ch) &&
        strcmp(name, "UNCHANGED") == 0 && bpm == 91 && swing == 7 &&
        clock == 1 && tune == 4 && route == 2);
    bad += check("null destinations rejected",
        !ric_global_project_capture(NULL, name, 120, 0, 0, 0, 0, 0, 0) &&
        !ric_global_project_apply(&before, NULL, &bpm, &swing, &clock, &tune, &route, &rings_ch, &drums_ch));
    return bad ? 1 : 0;
}
