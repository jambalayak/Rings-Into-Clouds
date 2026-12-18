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
