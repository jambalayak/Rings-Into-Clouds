// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdint.h>
#include <math.h>
#include "firmware/src/rings_stereo_render.h"

int main(void)
{
    int32_t l[4] = {0, 0, 0, 0}, r[4] = {0, 0, 0, 0};
    int32_t co[4], ca[4];
    const float out[4] = {0.5f, -0.25f, 0.0f, 0.848349512f};
    const float aux[4] = {0.0f, 0.25f, -0.5f, 0.75f};
    int32_t peak = ric_rings_render_mix_stereo(
        l, r, out, aux, co, ca, 4u, 4096, 0, 0u);
    assert(peak == 20360);
    assert(l[0] == 12000 && r[0] == 0);
    assert(l[1] == -6000 && r[1] == 6000);
    assert(l[2] == 0 && r[2] == -12000);
    assert(l[3] == 20360 && r[3] == 18000);

    /* A bad AUX sample must reject the whole block before the mix changes. */
    for (uint32_t i = 0; i < 4u; ++i) l[i] = r[i] = 123;
    {
        const float bad_aux[4] = {0.0f, 0.0f, NAN, 0.0f};
        assert(ric_rings_render_mix_stereo(
            l, r, out, bad_aux, co, ca, 4u, 4096, 0, 0u) == -1);
    }
    for (uint32_t i = 0; i < 4u; ++i) assert(l[i] == 123 && r[i] == 123);

    /* A late invalid OUT sample must likewise leave the accumulators untouched. */
    {
        const float bad_out[4] = {0.0f, 0.0f, 0.0f, INFINITY};
        assert(ric_rings_render_mix_stereo(
            l, r, bad_out, aux, co, ca, 4u, 4096, 0, 0u) == -1);
    }
    for (uint32_t i = 0; i < 4u; ++i) assert(l[i] == 123 && r[i] == 123);

    /* Partially overlapping ranges are rejected before touching the mix. */
    {
        int32_t scratch[8] = {};
        for (uint32_t i=0;i<4u;++i) l[i]=r[i]=321;
        assert(ric_rings_render_mix_stereo(l,r,out,aux,scratch,scratch+3,4u,4096,0,0u)==-1);
        assert(ric_rings_render_mix_stereo(l,r,out,out+1,co,ca,4u,4096,0,0u)==-1);
        for (uint32_t i=0;i<4u;++i) assert(l[i]==321 && r[i]==321);
    }
    assert(ric_rings_render_mix_stereo(
        l, r, out, aux, co, ca, 4u, 4096, 0, 1u) == 0);
    for (uint32_t i = 0; i < 4u; ++i) assert(l[i] == 321 && r[i] == 321);
    return 0;
}
