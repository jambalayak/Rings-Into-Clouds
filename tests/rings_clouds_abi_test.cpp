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
    /* Exercise the real, explicitly gated lifecycle without processing audio or
     * attaching the processors to the firmware audio graph. */
    if (ric_dsp_construct()!=0 || ric_dsp_construct()!=0) return 10;
    if (ric_dsp_init(0u, 1000u)==0) return 11;
    if (ric_dsp_init(48000u, 1000u)!=0 || ric_dsp_init(48000u, 1000u)!=0) return 12;
    puts("PASS: linked Rings C ABI capture/apply, validation, failure atomicity, and DSP lifecycle init");
    return 0;
}
