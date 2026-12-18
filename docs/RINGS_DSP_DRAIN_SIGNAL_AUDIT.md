# Rings DSP-Owned Drain Signal Audit

Branch: `feature/rings-audio-consumer`
Pinned upstream: `pichenettes/eurorack` commit `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`
Scope: five shipped models only (Modal, Sympathetic String, Inharmonic String/Plucker, FM Voice, Quantized Sympathetic Strings).

## Finding

The pinned Rings Part has no public or internal whole-Part idle, tail-complete, or quiescence flag. Its public state exposes bypass, model, and polyphony; none reports whether persistent DSP state can still produce sound. The existing output buffers are not a reliable substitute for a state-complete drain proof.

The Part renders every configured voice on every Process call, including voices receiving zero excitation. This is useful for draining, but the firmware must keep calling Process after logical note/event release until a validated DSP-owned completion condition is available.

## Persistent state by model

### Modal

Each configured voice owns:
- a bank of up to 64 state-variable resonator filters (`Resonator::f_`);
- an excitation SVF (`Part::excitation_filter_`);
- resonator position interpolation state (`previous_position_`);
- frequency/structure/brightness/damping parameters.

The modal filter bank continues processing zero input and can ring after a strum. Summed OUT/AUX can understate remaining state because modes can cancel at the output. A single Part output peak or logical active-voice bit is therefore not a proof that every modal filter is quiet.

### Sympathetic String and Quantized Sympathetic Strings

Each configured voice routes through multiple String instances (up to eight total across the Part), with:
- a 2048-sample string delay line per String;
- a 1024-sample stiffness/allpass delay line;
- FIR damping history and IIR damping filter state;
- DC blocker state, dispersion noise, bridge curvature, interpolation samples and phase;
- per-string LFO phase/state;
- per-voice excitation filter and DC blocker;
- Plucker comb delay/filter state and a bounded remaining-noise counter.

These delay lines can contain energy that is not visible at the current output sample. A block output meter can read near zero while a delayed sample remains stored and can reappear later. The String damping parameter also approaches an infinite-decay regime as damping approaches its upper end, so a fixed timeout cannot be assumed safe for every valid patch.

### Inharmonic String / Plucker

This uses the same String network and additionally exercises dispersion-enabled String state and Plucker excitation state. It inherits the delay-line caveat above. The Plucker's `remaining_samples_` only describes the remaining noise-burst input; it is not the remaining resonator tail.

### FM Voice

Each configured voice owns:
- amplitude and brightness decay envelopes;
- carrier and modulator phases;
- previous sample feedback state;
- gain and FM amount smoothing state;
- previous interpolated frequency/brightness/feedback parameters;
- an input follower.

The internal envelope decays, but phase and feedback state remain. A reliable idle signal needs to account for envelope/follower/gain/feedback state, not simply whether a generic host note slot is active.

## Part-level state

The upstream Part also owns note filtering, active-voice allocation, excitation buffers, output scratch, and a limiter. The upstream source includes a reverb for the separate String-and-Reverb model, but that model is outside the five-model product scope; do not add its state or behavior back into this product's drain contract.

The product build's model-selection overlay must remain the authority for the five supported model IDs.

## Why existing candidates are insufficient

- `voice_t.active`: generic host voice state; not the DSP's delay/filter/envelope state.
- `track_t.tail`: generic DIST/INSERT tail counter; unrelated to Rings internal state.
- `Plucker::remaining_samples_`: excitation-noise duration only.
- Part OUT/AUX peak: useful diagnostic, not a state-complete proof, particularly with long delay lines and cancellation.
- A fixed number of silent blocks: unsafe across the full damping/frequency/model parameter range unless a documented worst-case bound is established.
- Reinitializing a model: a hard reset, not a natural drain; it discards state and must be an explicit transition policy.

## Recommended design direction

Do not expose a guessed `is_active` flag. Add a DSP-owned drain contract with two explicitly distinct operations:

1. **Natural drain:** stop accepting new strums/events but continue processing zero external excitation. Report quiescent only when all state capable of future output is below a validated bound. The bound must cover all active model instances and be tested at worst-case frequency, damping, structure, polyphony, and event timing.
2. **Hard reset/discard:** explicitly reinitialize the relevant model state and report completion only after the reset has run at a safe block boundary. This is allowed for project-load/reset policies only where an abrupt tail cut is intentional.

A promising implementation is per-subsystem state-energy telemetry added at the DSP state update sites, not inferred solely from final OUT/AUX. For delay networks, the telemetry must conservatively account for stored delay contents and feedback; sampling only the current read tap is insufficient. For modal resonators, account for each filter state/mode rather than only the summed output. For FM Voice, include its envelope, follower, gain and feedback state. Measure the telemetry CPU cost on target before enabling it in the audio path.

Until such a contract exists, keep the Rings Part continuously rendered while the Rings route is enabled. On route disable or engine replacement, either retain and process the old Part until DSP-owned drain is proven, or invoke an explicitly approved hard reset/discard. Do not allow generic `engine_block()` to treat empty `voice_t.active` slots as Rings retirement.

## Verification gates

- For each of the five models, trigger at the lowest supported pitch and highest supported damping; release events and continue zero-input processing.
- Include max polyphony and all model-specific state instances.
- Verify no future output above the chosen threshold after the drain API reports quiescent.
- Test near-zero output blocks followed by delayed re-emergence.
- Test rapid retrigger, route disable during tail, engine replacement during tail, disable/re-enable, project load, and explicit hard reset.
- Keep Rings CPU0-only and keep Drums eligible for CPU2.
- Target-measure telemetry overhead and CPU0 deadline margin; Harbour ticks are not hardware cycles.

## Scope

Documentation-only audit. No DSP or production audio code changed.
