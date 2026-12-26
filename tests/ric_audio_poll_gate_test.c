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
    /* Initial and long-gap samples do not establish an epoch. */
    ric_audio_poll_clock_t clock = {0};
    ric_audio_poll_observe(&clock, 0u, 90u, 91u, 100u);
    assert(!ric_audio_poll_window(&clock, 0u, 90u, 91u, 100u, 10u));
    ric_audio_poll_observe(&clock, 1u, 101u, 102u, 100u);
    assert(clock.known && clock.epoch_start == 90u);
    assert(ric_audio_poll_window(&clock, 1u, 90u, 179u, 100u, 10u));
    assert(!ric_audio_poll_window(&clock, 1u, 90u, 180u, 100u, 10u));
    assert(!ric_audio_poll_window(&clock, 0u, 90u, 110u, 100u, 10u));
    assert(!ric_audio_poll_window(&clock, 1u, 91u, 110u, 100u, 10u));
    assert(!ric_audio_poll_window(&clock, 1u, 90u, 110u, 100u, 100u));
    ric_audio_poll_observe(&clock, 1u, 175u, 176u, 100u);
    assert(clock.epoch_start == 90u);
    ric_audio_poll_observe(&clock, 0u, 201u, 202u, 100u);
    assert(clock.known && clock.epoch_start == 175u);
    ric_audio_poll_observe(&clock, 0u, 401u, 402u, 100u);
    assert(!clock.known); // an even number of flips is ambiguous
    ric_audio_poll_observe(&clock, 1u, 501u, 502u, 100u);
    assert(!clock.known); // a gap of at least a half is ambiguous
    ric_audio_poll_observe(&clock, 0u, 590u, 591u, 100u);
    assert(clock.known);
    ric_audio_poll_observe(&clock, 0u, 591u, 691u, 100u);
    assert(!clock.known && !clock.seen); // MMIO read itself spanned a half
    ric_audio_poll_observe(&clock, 0u, UINT32_MAX - 10u, UINT32_MAX - 9u, 100u);
    ric_audio_poll_observe(&clock, 1u, 3u, 4u, 100u);
    assert(clock.known && clock.epoch_start == UINT32_MAX - 10u);
    assert(ric_audio_poll_window(&clock, 1u, clock.epoch_start, 5u, 100u, 10u));
    assert(!ric_audio_poll_window(&clock, 1u, clock.epoch_start, 79u, 100u, 10u));
    puts("Exclusive polled audio half gate and deadline window: PASS");
    return 0;
}
