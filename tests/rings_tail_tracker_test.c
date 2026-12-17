/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdlib.h>
#include "firmware/src/rings_tail_tracker.h"

static void require(int ok, const char *why) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", why); exit(1); }
}

int main(void) {
    ric_rings_tail_voice_t voice;
    ric_rings_tail_voice_init(&voice);
    require(!voice.occupied && !voice.held, "init must be free");
    require(ric_rings_tail_voice_claim(&voice), "free slot claim");
    require(!ric_rings_tail_voice_claim(&voice), "occupied slot cannot be stolen");

    /* Quiet meter readings do not release a key that is still held. */
    require(!ric_rings_tail_voice_observe(&voice, 0u, 4u, 3u),
            "held voice incorrectly freed by quiet meter");
    require(voice.held && voice.quiet_blocks == 0u,
            "held voice quiet counter changed");
    require(ric_rings_tail_voice_release(&voice), "logical release");
    require(!ric_rings_tail_voice_release(&voice), "duplicate release rejected");

    /* A loud block resets the consecutive-quiet window. */
    require(!ric_rings_tail_voice_observe(&voice, 5u, 4u, 3u),
            "loud tail block freed slot");
    require(voice.quiet_blocks == 0u, "loud block did not reset quiet count");
    require(!ric_rings_tail_voice_observe(&voice, 4u, 4u, 3u),
            "first quiet block freed slot");
    require(voice.quiet_blocks == 1u, "first quiet block not counted");
    require(!ric_rings_tail_voice_observe(&voice, 0u, 4u, 3u),
            "second quiet block freed slot");
    require(!ric_rings_tail_voice_claim(&voice),
            "tail slot was reusable before required quiet window");
    require(ric_rings_tail_voice_observe(&voice, 3u, 4u, 3u),
            "third consecutive quiet block did not free slot");
    require(!voice.occupied && !voice.held && voice.quiet_blocks == 0u,
            "free transition did not reset state");
    require(ric_rings_tail_voice_claim(&voice), "freed slot could not be reused");

    /* Release-all changes ownership but does not bypass tail observation. */
    ric_rings_tail_voice_t voices[2];
    ric_rings_tail_voice_init(&voices[0]);
    ric_rings_tail_voice_init(&voices[1]);
    require(ric_rings_tail_voice_claim(&voices[0]), "claim voice 0");
    require(ric_rings_tail_voice_claim(&voices[1]), "claim voice 1");
    ric_rings_tail_voice_release_all(voices, 2u);
    require(!voices[0].held && !voices[1].held &&
            voices[0].occupied && voices[1].occupied,
            "release-all cut tails instead of releasing logical holds");
    require(!ric_rings_tail_voice_observe(&voices[0], 9u, 4u, 2u),
            "release-all tail ignored loud output");
    require(!ric_rings_tail_voice_observe(&voices[1], 0u, 4u, 2u),
            "release-all freed voice before quiet window");
    require(ric_rings_tail_voice_observe(&voices[1], 0u, 4u, 2u),
            "second quiet block did not free released voice");

    require(!ric_rings_tail_voice_observe(&voice, 0u, 4u, 0u),
            "zero quiet-window configuration accepted");
    puts("Rings tail tracker tests: PASS");
    return 0;
}
