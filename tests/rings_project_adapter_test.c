/* SPDX-License-Identifier: GPL-3.0-only
 * Host contract tests for the Rings project/runtime adapter.
 */
#include <stdio.h>
#include <string.h>
#include "rings_project_adapter.h"

static ric_rings_project_state_t runtime_state = {
    0.1f, 0.2f, 0.3f, 0.4f, 0u, 4u, 0u
};
static int get_fails, set_calls;

int32_t ric_rings_get_project_state(ric_rings_project_state_t *state)
{
    if (!state || get_fails)
        return -1;
    *state = runtime_state;
    return 0;
}
int32_t ric_rings_set_project_state(const ric_rings_project_state_t *state)
{
    if (!ric_rings_project_valid(state))
        return -1;
    runtime_state = *state;
    ++set_calls;
    return 0;
}

static int same_state(const ric_rings_project_state_t *a, const ric_rings_project_state_t *b)
{
    return a->structure == b->structure && a->brightness == b->brightness &&
        a->damping == b->damping && a->position == b->position &&
        a->model == b->model && a->polyphony == b->polyphony &&
        a->bypass == b->bypass;
}

static int check(const char *name, int ok)
{
    printf("%-54s %s\n", name, ok ? "ok" : "FAIL");
    return !ok;
}

int main(void)
{
    ric_rings_project_state_t state, before;
    int bad = 0;
    memset(&state, 0, sizeof state);
    bad += check("capture copies a complete runtime snapshot",
        ric_rings_project_capture(&state) && state.structure == 0.1f &&
        state.brightness == 0.2f && state.damping == 0.3f &&
        state.position == 0.4f && state.model == 0u &&
        state.polyphony == 4u && state.bypass == 0u);
    state.structure = 0.9f;
    state.brightness = 0.8f;
    state.damping = 0.7f;
    state.position = 0.6f;
    state.model = 3u; /* Rings FM Voice resonator model */
    state.polyphony = 2u;
    state.bypass = 1u;
    bad += check("apply submits all five-model project fields",
        ric_rings_project_apply(&state) && set_calls == 1 &&
        runtime_state.structure == 0.9f && runtime_state.brightness == 0.8f &&
        runtime_state.damping == 0.7f && runtime_state.position == 0.6f &&
        runtime_state.model == 3u && runtime_state.polyphony == 2u &&
        runtime_state.bypass == 1u);
    before = runtime_state;
    state.model = 5u;
    bad += check("invalid model is rejected before runtime mutation",
        !ric_rings_project_apply(&state) && set_calls == 1 &&
        same_state(&runtime_state, &before));
    state = before;
    state.polyphony = 0u;
    bad += check("invalid polyphony is rejected before runtime mutation",
        !ric_rings_project_apply(&state) && set_calls == 1 &&
        memcmp(&runtime_state, &before, sizeof before) == 0);
    bad += check("null capture and apply are rejected",
        !ric_rings_project_capture(0) && !ric_rings_project_apply(0));
    get_fails = 1;
    memset(&state, 0xA5, sizeof state);
    before = state;
    bad += check("failed capture leaves caller output untouched",
        !ric_rings_project_capture(&state) &&
        memcmp(&state, &before, sizeof state) == 0);
    printf("Rings project adapter: %d failure(s)\n", bad);
    return bad ? 1 : 0;
}
