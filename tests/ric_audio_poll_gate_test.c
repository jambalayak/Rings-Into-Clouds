/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdio.h>
#include "ric_audio_poll_gate.h"
int main(void)
{
    uint8_t last = RIC_AUDIO_POLL_NO_HALF;
    assert(!ric_audio_poll_accept(&last, 2u));
    assert(last == RIC_AUDIO_POLL_NO_HALF);
    assert(ric_audio_poll_accept(&last, 1u));
    for (unsigned i = 0; i < 1000u; ++i) assert(!ric_audio_poll_accept(&last, 1u));
    assert(ric_audio_poll_accept(&last, 0u));
    assert(!ric_audio_poll_accept(&last, 0u));
    assert(ric_audio_poll_accept(&last, 1u));
    assert(!ric_audio_poll_accept(0, 0u));
    last = 255u;
    assert(!ric_audio_poll_accept(&last, 0u) && last == 255u);
    puts("Exclusive polled audio half gate: PASS");
    return 0;
}
