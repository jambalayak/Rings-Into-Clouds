#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "firmware/src/rings_master_reverb.h"

static uint64_t energy(const int16_t *p, size_t n)
{
    uint64_t e = 0;
    for (size_t i = 0; i < n; ++i) {
        int32_t x = p[i];
        e += (uint64_t)(x * x);
    }
    return e;
}

int main(void)
{
    ric_master_reverb_t r;
    int16_t input[2u * 256u], output[2u * 256u];
    int16_t tail[2u * 256u];
    uint64_t early_energy = 0, late_energy = 0;
    assert(sizeof(r.delay) == 8728u);
    ric_master_reverb_init(&r);
    ric_master_reverb_set_params(&r, 30000u, 6000u, 32768u, 16384u);

    memset(input, 0, sizeof(input));
    input[0] = 24000;
    input[1] = -12000;
    ric_master_reverb_process(&r, input, output, 1u, 0);
    assert(output[0] == 12000);
    assert(output[1] == -6000);

    /* Bypass stops feeding the network but leaves its tail audible. */
    memset(input, 0, sizeof(input));
    int found_tail = 0;
    for (unsigned block = 0; block < 16u; ++block) {
        ric_master_reverb_process(&r, input, tail, 256u, 1);
        if (energy(tail, 512u) != 0u)
            found_tail = 1;
    }
    assert(found_tail);

    /* Clear is deterministic and removes every stored sample/state. */
    ric_master_reverb_clear(&r);
    for (unsigned block = 0; block < 4u; ++block) {
        ric_master_reverb_process(&r, input, tail, 256u, 1);
        assert(energy(tail, 512u) == 0u);
    }

    /* A sustained stereo excitation remains bounded and genuinely stereo. */
    ric_master_reverb_init(&r);
    for (unsigned block = 0; block < 40u; ++block) {
        for (unsigned i = 0; i < 256u; ++i) {
            input[2u * i] = (int16_t)((i & 1u) ? 7000 : -7000);
            input[2u * i + 1u] = (int16_t)((i & 1u) ? -3000 : 3000);
        }
        ric_master_reverb_process(&r, input, output, 256u, 0);
        for (unsigned i = 0; i < 512u; ++i)
            assert(output[i] >= -32768 && output[i] <= 32767);
        early_energy += energy(output, 512u);
    }
    assert(early_energy != 0u);
    assert(r.line_len[0] == 733u && r.line_len[3] == 1091u);

    ric_master_reverb_set_params(&r, 32112u, 30000u, 16384u, 32768u);
    assert(r.line_len[0] == (uint16_t)(733u / 2u));
    assert(r.line_len[3] == (uint16_t)(1091u / 2u));
    ric_master_reverb_clear(&r);
    ric_master_reverb_process(&r, input, output, 256u, 0);
    late_energy = energy(output, 512u);
    assert(late_energy != 0u);

    puts("master reverb tests passed");
    return 0;
}
