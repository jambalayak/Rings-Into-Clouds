# Follow-up: Engine Transition Call-Site Trace

Branch: `feature/rings-audio-consumer`
Inspected revision: `c0fbde17a7605a094562bb02ac5e0ee0732e6b3f`

## Result

The earlier warning about `engine_block()` is confirmed and sharpened: in the current source tree, `firmware/src/voice.c` contains the static definition of `engine_block()` but no invocation. The complete `voice.c` text has exactly one occurrence of the identifier, its definition. It is therefore not part of the currently reachable generic audio block lifecycle.

The live audio mixer in `firmware/src/fx.c` calls `events_block(n)`, then dispatches live parts through `mix_part()`; `mix_part()` calls `track_render()`. Neither this mixer path nor the inspected `audio.c` contains an `engine_block()` call.

## What currently changes engine selection

- Power-on initialization in `firmware/src/main.c` calls `set_engine_of()`, applies the preset, then explicitly sets `t->engine = t->eng_req` before audio starts.
- Project load in `firmware/src/project.c` sets `t->eng_req` from the loaded project while the audio IRQ is disabled. This excerpt does not itself show an audio-side engine transition completing afterward.
- The mixer renders according to `t->engine`; `eng_req` alone does not switch the renderer in `mix_part()`.

This leaves a material integration gap: the documented four-block generic fade/queued-note transition in `engine_block()` cannot be relied upon for project load or runtime selection until a real caller is established or the lifecycle is deliberately reimplemented at the actual audio block boundary.

## Consequences for Rings

Do not connect Rings route activation/deactivation to `eng_req != engine` and assume the old generic fade will run. Before production integration, establish and test one authoritative block-boundary transition owner that:

1. observes the requested engine and route state;
2. stops accepting new events for the old route at a defined boundary;
3. drains or explicitly resets the old Rings Part according to policy;
4. changes active engine/state ownership exactly once;
5. starts the new route and handles events queued during the transition;
6. leaves project load, panic, and ordinary engine changes consistent.

This is a source trace, not proof that no external/generated call path exists outside the inspected firmware source; however, no invocation exists in the checked repository C/C++ source.

## Scope

Documentation only. No production audio code changed.


## Correction from cross-file call-site search

A subsequent repository-wide trace found the missing invocation in `firmware/src/seq.c`, inside `events_block()`. The call is in the per-track block loop, after panic processing:

1. Read and clear `panic_req`.
2. For each requested track, when RIC event staging is enabled and the project track maps to `LIVE_PART_RINGS`, call `ric_rings_event_request_release_all()`.
3. Forget MIDI ownership and call generic `trk_all_off()`.
4. Call `engine_block(t)` for every track.
5. Continue ARP/HOLD reconciliation.

Therefore, the previous statement that there was no invocation in the firmware C/C++ source was incorrect. The call-site is real and is at the intended audio block boundary.

## Refined Rings-specific lifecycle gap

The call-site does not, by itself, solve persistent Rings state retirement. The generic `engine_block()` fade decision scans `t->v[i].active`. Rings is a persistent Part renderer and its resonator state is not represented by those generic voice slots. Consequently, after the Rings event release request, the generic transition may see no active generic voices and switch `t->engine` immediately. The Rings release request is not evidence that the DSP resonators have drained, nor does this code show a wait for DSP-owned quiescence before the old Part storage can be reused.

Project restore sets `panic_req` for all tracks before disabling the audio IRQ and rewriting project track requests. On the next `events_block()`, the panic/release sequence above runs before `engine_block()`. This ordering gives a reliable event-boundary hook, but still needs an explicit Rings drain/retire handshake before engine ownership changes.

**Revised conclusion:** retain `events_block()` as the authoritative block-boundary transition point. Do not duplicate or replace the generic transition mechanism. Extend its Rings-specific transition contract so a Rings route cannot be considered retired merely because generic `voice_t.active` slots are empty. Require DSP-owned drain/quiescence or an explicit hard-reset/discard policy before switching away and reusing persistent state.
