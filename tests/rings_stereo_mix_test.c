// SPDX-License-Identifier: GPL-3.0-only
#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <float.h>
#include "firmware/src/rings_stereo_mix.h"
#include "firmware/src/rings_float_to_fm1.h"

static void clear(int32_t *l, int32_t *r)
{
    for (uint32_t i = 0; i < 4u; ++i) l[i] = r[i] = 0;
}

static void test_float_conversion(void)
{
    int32_t value = 0;
    assert(ric_rings_float_to_fm1(1.0f, &value) && value == 24000);
    assert(ric_rings_float_to_fm1(-1.0f, &value) && value == -24000);
    assert(ric_rings_float_to_fm1(0.5f, &value) && value == 12000);
    assert(ric_rings_float_to_fm1(-0.25f, &value) && value == -6000);
    /* Largest measured individual output channel: STRING AUX at 2 voices. */
    assert(ric_rings_float_to_fm1(0.848349512f, &value) && value == 20360);
    /* Largest measured OUT+AUX sum is not a channel value: do not sum before conversion. */
    assert(ric_rings_float_to_fm1(1.1912269f, &value) && value == 28589);
    assert(!ric_rings_float_to_fm1(NAN, &value));
    assert(!ric_rings_float_to_fm1(INFINITY, &value));
    assert(!ric_rings_float_to_fm1(-INFINITY, &value));
    assert(!ric_rings_float_to_fm1(FLT_MAX, &value));
    assert(!ric_rings_float_to_fm1(1.0f, 0));
}

int main(void)
{
    int32_t l[4], r[4];
    const int32_t out[4] = { 40000, -80000, 0, 120000 };
    const int32_t aux[4] = { 0, 20000, -60000, 40000 };
    int32_t peak;

    test_float_conversion();
    clear(l, r);
    peak = ric_rings_mix_stereo(l, r, out, aux, 4u, 4096, 0, 0u);
    assert(peak == 120000);
    assert(l[0] == 40000 && r[0] == 0);
    assert(l[1] == -80000 && r[1] == 20000);
    assert(l[2] == 0 && r[2] == -60000);
    assert(l[3] == 120000 && r[3] == 40000);

    clear(l, r);
    (void)ric_rings_mix_stereo(l, r, out, aux, 4u, 4096, 63, 0u);
    assert(l[0] == (40000 * 64) / 4096);
    assert(r[0] == 0);
    assert(r[1] == 20000);

    clear(l, r);
    (void)ric_rings_mix_stereo(l, r, out, aux, 4u, 2048, -64, 0u);
    assert(l[0] == 20000);
    assert(r[1] == 0);
    assert(r[2] == 0);

    clear(l, r);
    peak = ric_rings_mix_stereo(l, r, out, aux, 4u, 4096, 0, 1u);
    assert(peak == 0);
    for (uint32_t i = 0; i < 4u; ++i) assert(l[i] == 0 && r[i] == 0);

    assert(ric_rings_mix_stereo(0, r, out, aux, 4u, 4096, 0, 0u) == -1);
    {
        int32_t overlap[9] = {};
        assert(ric_rings_mix_stereo(overlap, overlap+1, out, aux, 4u, 4096, 0, 0u) == -1);
        assert(ric_rings_mix_stereo(l, r, overlap, overlap+1, 4u, 4096, 0, 0u) == -1);
    }
    { int32_t xo[1]={INT32_MAX}, xa[1]={INT32_MIN}; int32_t ml[1]={INT32_MAX-2}, mr[1]={INT32_MIN+2};
      peak=ric_rings_mix_stereo(ml,mr,xo,xa,1u,4096,0,0u);
      assert(peak==INT32_MAX && ml[0]==INT32_MAX && mr[0]==INT32_MIN); }
    return 0;
}
