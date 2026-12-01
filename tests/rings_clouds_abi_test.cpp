/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include "rings_project_adapter.h"
#include "clouds_project_adapter.h"
#include "rings_clouds_control_state.h"
extern "C" int ric_project_runtime_adapter_test(void);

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
    if (!ric_rings_control_state_set(&next)) { puts("FAIL: Rings state set"); return 81; }
    if (!ric_rings_project_capture(&got)) { puts("FAIL: Rings project capture"); return 82; }
    if (!same(&next,&got)) { printf("FAIL: Rings mismatch got %.8f %.8f %.8f %.8f model %u poly %u bypass %u\\n", got.structure, got.brightness, got.damping, got.position, got.model, got.polyphony, got.bypass); return 83; }
    invalid=next; invalid.model=5u;
    if (ric_rings_set_project_state(&invalid)==0 || ric_rings_get_project_state(&got)!=0 || !same(&next,&got)) return 3;
    invalid=next; invalid.polyphony=0u; if (ric_rings_set_project_state(&invalid)==0) return 4;
    invalid=next; invalid.structure=NAN; if (ric_rings_set_project_state(&invalid)==0) return 5;
    invalid=next; invalid.bypass=2u; if (ric_rings_set_project_state(&invalid)==0) return 6;
    if (ric_rings_set_project_state(NULL)==0 || ric_rings_get_project_state(NULL)==0) return 7;

    before = next; before.structure=0.25f; before.model=4u; before.polyphony=3u; before.bypass=0u;
    if (!ric_rings_project_apply(&before) || !ric_rings_project_capture(&got) || !same(&before,&got)) return 9;
    next = before;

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
    ric_clouds_options_t co = {RIC_CLOUDS_MODE_SPECTRAL, 1u}, co_get = {};
    if (ric_clouds_set_options(&co) != 0 || ric_clouds_get_options(&co_get) != 0 ||
        co_get.mode != co.mode || co_get.bypass != co.bypass) return 14;
    co.mode = RIC_CLOUDS_MODE_COUNT;
    if (ric_clouds_set_options(&co) == 0) return 15;
    ric_clouds_project_state_t cps = {};
    ric_clouds_project_state_t cgot = {};
    cps.params = cp;
    cps.params.position = 0.31f; cps.params.size = 0.42f; cps.params.pitch = -7.0f;
    cps.params.density = 0.53f; cps.params.texture = 0.64f; cps.params.dry_wet = 0.75f;
    cps.params.stereo_spread = 0.86f; cps.params.feedback = 0.27f; cps.params.reverb = 0.38f;
    cps.params.freeze = 1u; cps.mode = RIC_CLOUDS_MODE_LOOPING_DELAY; cps.bypass = 1u; cps.quality = 0u;
    if (!ric_clouds_project_apply(&cps) || !ric_clouds_project_capture(&cgot)) return 16;
    if (cgot.params.position != cps.params.position || cgot.params.size != cps.params.size ||
        cgot.params.pitch != cps.params.pitch || cgot.params.density != cps.params.density ||
        cgot.params.texture != cps.params.texture || cgot.params.dry_wet != cps.params.dry_wet ||
        cgot.params.stereo_spread != cps.params.stereo_spread || cgot.params.feedback != cps.params.feedback ||
        cgot.params.reverb != cps.params.reverb || cgot.params.freeze != cps.params.freeze ||
        cgot.mode != cps.mode || cgot.bypass != cps.bypass || cgot.quality != 0u) return 17;
    ric_clouds_project_state_t invalid_clouds = cps;
    invalid_clouds.quality = 1u;
    if (ric_clouds_project_apply(&invalid_clouds) || !ric_clouds_project_capture(&cgot) ||
        cgot.mode != cps.mode || cgot.bypass != cps.bypass || cgot.params.position != cps.params.position) return 18;
    if (ric_clouds_project_capture(NULL) || ric_clouds_project_apply(NULL) ||
        ric_clouds_get_state(NULL) == 0 || ric_clouds_set_state(NULL) == 0) return 19;

    { int adapter_result = ric_project_runtime_adapter_test();
      if (adapter_result != 0) { printf("FAIL: project runtime adapter test returned %d\\n", adapter_result); return 20; }
    }
    puts("PASS: complete native project runtime adapter capture/apply and failure atomicity");
    puts("PASS: linked Rings and Clouds C ABI mailboxes, validation, and failure atomicity");
    return 0;
}
