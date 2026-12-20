# FM-1 product scope gate

## Definitive product

The finished FM-1 build is a dedicated **Rings → Clouds instrument** with one drum track and reverb. It is not a reduced general-purpose Felucca instrument.

The only live sound sources and processing are:

1. **Track 1 — Rings.** One Rings part, with the five retained models: Modal, Sympathetic String, Inharmonic String, FM Voice and Quantized Sympathetic Strings.
2. **Sequencing for Rings.** Either the Marbles sequencer/modulation source or the standard built-in sequencer. Marbles is a control/sequencing source, never a synth or a third track.
3. **Track 2 — Drums.** One dedicated drum track, independent of Rings. Drum lane events must never be delivered to Rings.
4. **Clouds after Rings.** User-bypassable, retaining Granular, Stretch, Looping Delay and Spectral modes.
5. **Reverb.** Retain the reverb effect in the final effects path.

There are exactly two live tracks. Legacy serialized project slots may remain only where required for safe compatibility; they must not become extra live tracks or selectable sound sources.

## Explicit exclusions

Remove from the final product, rather than merely hiding them in the UI:

- All legacy pitched synth engines, including FM6 (which is not the Rings FM Voice model).
- Sample, slice, grain, noise, analog, digital, phase, lofi, formant, trio, wheel, physical-model and other unrelated sound engines.
- Extra live tracks, alternate instruments, obsolete effects and unrelated performance modes.
- UI pages, editor controls, preset browsers, factory content and runtime code that exist only to support excluded features.

Keep only the standard sequencer functionality needed to sequence Rings and the drum track, Marbles sequencing/modulation, the two-track mixer/routing, Rings, Clouds, drums, reverb, and essential system/project support. Storage compatibility code is not a product feature and may remain only when necessary to read old data safely.

## Required signal and control flow

- Marbles or the standard sequencer controls Rings on Track 1.
- Marbles X1/X2 map to Rings pitch; T1/T2 map to Rings strum; X3 maps to a Rings parameter; T3 supplies master clock; Y supplies continuous modulation.
- Track 2 carries drum notes and lane events only.
- Track 1 audio feeds Clouds, with a true bypass path.
- Reverb remains available in the final effects chain.
- No excluded legacy engine may be selected, instantiated as a live instrument, or receive audio/MIDI events.

## Current implementation status (2026-12-21)

This branch is **not yet the finished product**:

- `FELUCCA_RIC_RUNTIME` defaults to 0.
- The engine table still maps `ENGI_RINGS` to a reserved silent descriptor; Rings is not yet a live engine.
- The Rings C ABI exposes processing entry points, but the firmware audio path does not call them.
- The Rings-to-Clouds path is not connected to the track mixer.
- Legacy engine implementations and much of the general-purpose Felucca UI/build surface remain in the source tree and default build configuration.
- The sequencer's Rings event staging and external-clock timing helpers are groundwork, not proof of a functioning Rings renderer. The external event planner is not yet the production event dispatcher.
- Reverb must be verified as part of the final Rings → Clouds/effects signal path; retaining the legacy reverb control alone is not sufficient.

## Completion gates

Do not describe the product as complete until all of the following are demonstrated:

- [ ] A reproducible product build has exactly two live tracks: Rings and drums.
- [ ] Rings is the only pitched instrument and all five supported models render through the actual FM-1 audio path.
- [ ] Marbles and the standard sequencer both sequence Rings correctly; Marbles modulation/strum mappings work.
- [ ] Drum sequencing works independently and never triggers Rings.
- [ ] Rings audio really feeds all four Clouds modes, with working bypass.
- [ ] Reverb is present and audible in the final effects path.
- [ ] Excluded legacy engines, sounds, tracks, UI, factory content and unrelated features are absent from the product build, not merely unreachable by convention.
- [ ] Old project data cannot reactivate excluded instruments or create extra live tracks; required compatibility cases are tested.
- [ ] Runtime-enabled target build, host regressions, memory headroom and audio deadlines pass.
- [ ] Harbour/emulator checks are labelled as emulator tests; hardware performance and audio claims require separate FM-1 hardware validation.

This gate defines the product boundary for subsequent implementation and review. Any change that adds a third sound source, another live track, or unrelated legacy functionality is out of scope.
