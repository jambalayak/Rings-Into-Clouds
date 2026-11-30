/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include "rings_project_adapter.h"

static int same(const ric_rings_project_state_t *a, const ric_rings_project_state_t *b)
{
    return a->structure == b->structure && a->brightness == b->brightness &&
           a->damping == b->damping && a->position == b->position &&
           a->model == b->model && a->polyphony == b->polyphony &&
           a->bypass == b->bypass;
}

int main(void)
{
    ric_rings_project_state_t before, next, got, invalid;
    if (ric_rings_get_project_state(&before) != 0 ||
        before.structure != 0.5f || before.brightness != 0.5f ||
        before.damping != 0.5f || before.position != 0.5f ||
        before.model != 0u || before.polyphony != 4u || before.bypass != 0u) return 1;
    next.structure=0.125f; next.brightness=0.375f; next.damping=0.625f; next.position=0.875f;
    next.model=3u; next.polyphony=2u; next.bypass=1u;
    if (ric_rings_set_project_state(&next)!=0 || ric_rings_get_project_state(&got)!=0 || !same(&next,&got)) return 2;
    if (!ric_rings_project_capture(&got) || !same(&next,&got)) return 8;
    before = next; before.structure=0.25f; before.model=4u; before.polyphony=3u; before.bypass=0u;
    if (!ric_rings_project_apply(&before) || !ric_rings_project_capture(&got) || !same(&before,&got)) return 9;
    next = before;
    invalid=next; invalid.model=5u;
    if (ric_rings_set_project_state(&invalid)==0 || ric_rings_get_project_state(&got)!=0 || !same(&next,&got)) return 3;
    invalid=next; invalid.polyphony=0u; if (ric_rings_set_project_state(&invalid)==0) return 4;
    invalid=next; invalid.structure=NAN; if (ric_rings_set_project_state(&invalid)==0) return 5;
    invalid=next; invalid.bypass=2u; if (ric_rings_set_project_state(&invalid)==0) return 6;
    if (ric_rings_set_project_state(NULL)==0 || ric_rings_get_project_state(NULL)==0) return 7;

    ric_clouds_params_t cp = {0.1f, 0.2f, -12.0f, 0.4f, 0.5f, 0.6f, 0.7f, 0.2f, 0.3f, 1u};
    ric_clouds_params_t cg = {};
    if (ric_clouds_set_params(&cp) != 0 || ric_clouds_get_params(&cg) != 0) return 10;
    if (cg.position != cp.position || cg.size != cp.size || cg.pitch != cp.pitch ||
        cg.density != cp.density || cg.texture != cp.texture || cg.dry_wet != cp.dry_wet ||
        cg.stereo_spread != cp.stereo_spread || cg.feedback != cp.feedback ||
        cg.reverb != cp.reverb || cg.freeze != cp.freeze) return 11;
    cp.freeze = 2u;
    if (ric_clouds_set_params(&cp) == 0 || ric_clouds_get_params(&cg) != 0 || cg.freeze != 1u) return 12;
    cp.freeze = 0u; cp.position = NAN;
    if (ric_clouds_set_params(&cp) == 0 || ric_clouds_get_params(NULL) == 0) return 13;
    ric_clouds_options_t co = {RIC_CLOUDS_MODE_SPECTRAL, 1u, 0u}, co_get = {};
    if (ric_clouds_set_options(&co) != 0 || ric_clouds_get_options(&co_get) != 0 ||
        co_get.mode != co.mode || co_get.bypass != co.bypass || co_get.quality != co.quality) return 14;
    co.mode = RIC_CLOUDS_MODE_COUNT;
    if (ric_clouds_set_options(&co) == 0) return 15;
    puts("PASS: linked Rings and Clouds C ABI mailboxes, validation, and failure atomicity");
    return 0;
}
