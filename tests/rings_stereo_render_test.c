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

    /* Typed Q15 staging: saturate the int32 mix into a separate int16 object,
     * preserve interleaved stereo order, then sign-extend on expansion. */
    {
        const int32_t source[8] = {
            INT32_MIN, -32769, -32768, -1, 0, 1, 32767, INT32_MAX
        };
        const int16_t expected[8] = {
            INT16_MIN, INT16_MIN, INT16_MIN, -1, 0, 1, INT16_MAX, INT16_MAX
        };
        int16_t packed[10] = {0,0,0,0,0,0,0,0,2345,6789};
        int32_t expanded[10] = {0};
        assert(ric_audio_pack_q15_stereo(source, packed, 4u));
        for (uint32_t i = 0; i < 8u; ++i) assert(packed[i] == expected[i]);
        assert(packed[8] == 2345 && packed[9] == 6789);
        assert(ric_audio_unpack_q15_stereo(packed, expanded, 4u));
        for (uint32_t i = 0; i < 8u; ++i)
            assert(expanded[i] == (int32_t)expected[i]);
        assert(expanded[8] == 0 && expanded[9] == 0);
    }

    /* Invalid/overlapping ranges fail closed; zero-frame blocks are valid
     * no-ops and never touch trailing storage. */
    {
        union {
            int32_t words[8];
            int16_t halves[16];
        } aliased = {{0}};
        int32_t source[2] = {123, -456};
        int16_t packed[6] = {11, 22, 33, 44, 55, 66};
        int32_t expanded[6] = {7, 8, 9, 10, 11, 12};
        assert(!ric_audio_pack_q15_stereo(NULL, packed, 1u));
        assert(!ric_audio_pack_q15_stereo(source, NULL, 1u));
        assert(!ric_audio_unpack_q15_stereo(NULL, expanded, 1u));
        assert(!ric_audio_unpack_q15_stereo(packed, NULL, 1u));
        assert(!ric_audio_pack_q15_stereo(aliased.words, aliased.halves, 4u));
        assert(!ric_audio_unpack_q15_stereo(aliased.halves, aliased.words, 4u));
        assert(ric_audio_pack_q15_stereo(source, packed, 0u));
        assert(ric_audio_unpack_q15_stereo(packed, expanded, 0u));
        assert(packed[0] == 11 && packed[5] == 66);
        assert(expanded[0] == 7 && expanded[5] == 12);
    }

    /* The current FM-1 audio boundary is 32 frames; larger blocks fail closed
     * without changing the caller's typed scratch. */
    {
        int32_t source[66] = {0};
        int16_t packed[66];
        for (uint32_t i = 0; i < 66u; ++i) packed[i] = 1234;
        assert(!ric_audio_pack_q15_stereo(source, packed, 33u));
        for (uint32_t i = 0; i < 66u; ++i) assert(packed[i] == 1234);
        assert(!ric_audio_unpack_q15_stereo(packed, source, 33u));
    }

    return 0;
}
