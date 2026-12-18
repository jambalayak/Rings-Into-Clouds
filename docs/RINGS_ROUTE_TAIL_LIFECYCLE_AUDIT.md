# Rings Route Change, Engine Switch, and Tail Lifecycle Audit

Branch: `feature/rings-audio-consumer`
Source revision inspected: `702652e97263dea03ebc3e6676fa70c9bbde3bd9`

## Existing host track lifecycle

The generic host voice path has a defined engine-change policy in `firmware/src/voice.c`:

- `trk_note_on()` queues up to four note-ons while `xf_on` is set or `eng_req != engine`.
- `engine_block()` is documented to run at a block boundary. If voices are active, it starts a four-block fade; after the fade it clears generic voice activity/envelopes, changes `t->engine`, claims engine memory, and replays queued notes.
- `trk_all_off()` and `trk_note_off()` release generic host voices; they do not define the lifetime of an external persistent resonator.
- `track_t.tail` in `core.h` and `fx.c` is specifically the DIST/INSERT tail countdown after generic voice rendering. It is not a Rings DSP tail tracker.

Important source caveat: in the inspected `voice.c`, `engine_block()` has a definition but no call site. The comment describes intended ordering, but this audit does not establish that this transition currently executes in the production path. Do not attach Rings lifecycle behavior by assuming it is called.

## Engine-memory behavior

`eng_mem_claim()` in `firmware/src/engines.c` manages the shared legacy engine-memory region:

- It is called after the generic engine switch and before queued notes are replayed.
- When a different memory-owning engine claims a slot, its declared `engine_t.mem` bytes are zeroed.
- Engines with no declared memory leave the region untouched.
- This mechanism does not manage Rings' persistent DSP state unless the Rings adapter explicitly integrates it. A Rings state object must not be silently treated as generic `engine_t.mem`.

## Rings-specific tail tracker status

`firmware/src/rings_tail_tracker.h` is a standalone, currently unwired helper. It retains a logical voice slot after note release until its per-voice peak remains below a caller-selected threshold for a caller-selected number of complete blocks.

It does not:
- measure DSP output itself;
- prove that a threshold is inaudible for all models and pitches;
- determine whether a resonator may produce later energy;
- drain, preserve, or reset the whole Part;
- track processor-wide delay/filter state outside its logical voice slots.

It must not be used as evidence that the whole Rings Part is quiescent without DSP-specific peak measurement and a validated threshold/duration policy. A simple instantaneous amplitude test is insufficient.

## Required route transition contract

The production Rings adapter needs explicit states and transitions, independent of generic host voice release:

1. **Enabled / active:** process the Rings Part every audio block, including blocks without new events, so resonator and filter state continue to evolve.
2. **Note released:** release logical ownership, but keep processing the DSP tail. Do not clear a resonator because its MIDI/key owner ended.
3. **Route disabled but state retained:** stop accepting new events but continue processing until the DSP-owned tail/quiescence contract says state is drained; only then may processing stop.
4. **Engine replaced:** stop accepting Rings events, apply the chosen drain policy, and do not hand the persistent state storage to another engine until the old state is safely drained or explicitly discarded under a documented hard-reset policy.
5. **Re-enabled:** resume the same retained state if preservation was selected; otherwise initialize a fresh Part only after the old route has been conclusively retired.
6. **Track/project reset or load:** define whether it is a musical hard reset (clear state) or a seamless transition (drain/preserve). Do not inherit generic `voice_t.active`, `track_t.tail`, or engine-memory semantics as a substitute.

The safe initial integration policy remains: render the Rings Part continuously while Track 1 is configured for Rings and the route is enabled. On route disable or engine replacement, retain processing while draining if a reliable DSP-owned quiescence signal exists. Until such a signal is implemented and validated, do not claim a tail is complete from a fixed generic timeout or a single block peak. If a user-requested hard reset is required, make the abrupt state discard explicit and test it separately.

## Integration gates

Before connecting engine selection to the Rings route:

- Establish the actual production block-boundary call site for engine transitions; the current `engine_block()` definition alone is not proof.
- Define the Rings state owner and lifetime, including the stream/Part allocation and its reset API.
- Add a DSP-owned drain/quiescence contract covering every model's persistent state, not only note-slot peaks.
- Test note-off with long resonator tails; route disable during a tail; engine replacement during a tail; rapid disable/re-enable; project load/reset; and hard reset.
- Verify no queued note/event can enter the retired route after the transition boundary.
- Preserve CPU0-only Rings rendering and update its CPU2 split cost to zero only when no Rings processing is actually performed.

## Scope

Source audit and documentation only. No production route, engine-switch, or DSP reset code was changed. No baseline, merge, release, installation, or flash action was taken.
