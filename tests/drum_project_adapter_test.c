#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "drum_project_adapter.h"

static void defaults(int16_t p[P_COUNT], step_t s[NSTEP])
{
    unsigned i;
    memset(p, 0, P_COUNT * sizeof *p);
    p[P_E0] = 0; p[P_E1] = 64; p[P_E2] = 64; p[P_E3] = 64;
    p[P_E4] = 64; p[P_E5] = 100; p[P_E6] = 0; p[P_E7] = 0;
    for (i = 0; i < RIC_DRUM_LANE_COUNT; ++i) p[P_LN0 + i] = 127;
    memset(s, 0, NSTEP * sizeof *s);
    for (i = 0; i < NSTEP; ++i) s[i].time = ST_REST;
}

int main(void)
{
    (void)trk; /* core.h exposes this static runtime table in host tests. */
    int16_t source_p[P_COUNT], target_p[P_COUNT];
    step_t source_s[NSTEP], target_s[NSTEP];
    ric_drum_project_state_t state, before;
    unsigned i;

    defaults(source_p, source_s);
    for (i = 0; i < RIC_DRUM_LANE_COUNT; ++i)
        source_p[P_LN0 + i] = (int16_t)(20u + i * 13u);
    source_p[P_E0] = 9;
    source_p[P_E1] = 91;
    source_p[P_E2] = 42;
    source_p[P_E3] = 73;
    source_p[P_E4] = 12;
    source_p[P_E5] = 100;
    source_p[P_E6] = 1;
    source_p[P_E7] = 127;
    source_s[0].time = ST_NOTE;
    source_s[0].n = 2;
    source_s[0].note[0] = 36;
    source_s[0].note[1] = 42;
    source_s[0].vel = 111;
    source_s[0].hit = 0x09u;
    source_s[0].acc = 0x01u;
    source_s[0].probability = 107u;
    source_s[0].flags = (uint8_t)(SF_ACCENT | SF_RATCH | SF_NUDGE);
    source_s[63].time = ST_TIE;
    source_s[63].flags = SF_SLIDE;

    assert(ric_drum_project_capture_track(source_p, source_s, &state));
    defaults(target_p, target_s);
    assert(ric_drum_project_apply_track(&state, target_p, target_s));
    for (i = 0; i < 8u; ++i) {
        assert(target_p[P_E0 + i] == source_p[P_E0 + i]);
        assert(target_p[P_LN0 + i] == source_p[P_LN0 + i]);
    }
    assert(memcmp(target_s, source_s, sizeof source_s) == 0);

    before = state;
    source_p[P_E0] = -1;
    assert(!ric_drum_project_capture_track(source_p, source_s, &state));
    assert(memcmp(&state, &before, sizeof state) == 0);
    source_p[P_E0] = 9;

    state.step[0].accent = 0x80u; /* accent without a corresponding hit */
    memcpy(target_p, source_p, sizeof target_p);
    memcpy(target_s, source_s, sizeof target_s);
    assert(!ric_drum_project_apply_track(&state, target_p, target_s));
    assert(memcmp(target_p, source_p, sizeof target_p) == 0);
    assert(memcmp(target_s, source_s, sizeof target_s) == 0);
    return 0;
}
