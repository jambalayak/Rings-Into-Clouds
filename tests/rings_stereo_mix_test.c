// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdint.h>
#include "firmware/src/rings_stereo_mix.h"

static void clear(int32_t *l, int32_t *r)
{
    for (uint32_t i = 0; i < 4u; ++i) l[i] = r[i] = 0;
}

int main(void)
{
    int32_t l[4], r[4];
    const int32_t out[4] = { 40000, -80000, 0, 120000 };
    const int32_t aux[4] = { 0, 20000, -60000, 40000 };
    int32_t peak;

    clear(l, r);
    peak = ric_rings_mix_stereo(l, r, out, aux, 4u, 4096, 0, 0u);
    assert(peak == 30000);
    assert(l[0] == 10000 && r[0] == 0);
    assert(l[1] == -20000 && r[1] == 5000);
    assert(l[2] == 0 && r[2] == -15000);
    assert(l[3] == 30000 && r[3] == 10000);

    clear(l, r);
    (void)ric_rings_mix_stereo(l, r, out, aux, 4u, 4096, 63, 0u);
    assert(l[0] == (10000 * 1024) / 4096);
    assert(r[0] == 0);
    assert(r[1] == 5000);

    clear(l, r);
    (void)ric_rings_mix_stereo(l, r, out, aux, 4u, 2048, -64, 0u);
    assert(l[0] == 5000);
    assert(r[1] == 0);
    assert(r[2] == -7500);

    clear(l, r);
    peak = ric_rings_mix_stereo(l, r, out, aux, 4u, 4096, 0, 1u);
    assert(peak == 0);
    for (uint32_t i = 0; i < 4u; ++i) assert(l[i] == 0 && r[i] == 0);

    assert(ric_rings_mix_stereo(0, r, out, aux, 4u, 4096, 0, 0u) == -1);
    return 0;
}
