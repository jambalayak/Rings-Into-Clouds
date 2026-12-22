# Rings DSP Tail-State Measurement Audit

Branch: `feature/rings-dsp-polyphony`
Pinned upstream: Eurorack `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d`
Pinned nested stmlib: `e3bd7c9cc00e4364166f9905c0509b6ffd0535ec`

## Current status

The host-only generated source tree now exposes a per-voice dynamic-state measurement for all five retained product models. The host test covers four lanes at polyphony four and verifies:

- each triggered lane acquires finite, non-zero model state;
- bypass does not advance that state;
- full-block zero-input rendering advances it;
- String-family lanes separately report pending Plucker burst samples, and those counters expire.

The full pinned Rings host workflow passed on commit `94456ea0297ca1b3254617d3d8f7bb6ab508db2d` (run [#841](https://github.com/jambalayak/Rings-Into-Clouds/actions/runs/51037466905)). This is host-test evidence only. No production drain API, threshold, allocator connection, or firmware behavior has been changed.

## State that must be considered

### Modal

- Each lane owns a `Resonator` with up to 64 state-variable-filter modes.
- The lane's excitation-filter SVF state is also persistent.
- Only modes processed for the current resonator frequency contribute to current output. The host probe tracks the last computed active-mode count; summing all 64 filters would include inactive, unprocessed state and could prevent a lane from ever appearing drained.
- The active-mode count is currently TEST-only. A production query needs a deliberate and tested policy for frequency changes while a released lane is still ringing.

### FM Voice

The host probe includes the amplitude and brightness envelopes, gain, FM amount, previous feedback sample, and the follower's filter/detector state. Carrier and modulator phase accumulators are intentionally excluded: phase continues to advance independently and is not residual acoustic energy.

### Inharmonic String, Sympathetic String, and Quantized Sympathetic Strings

For each lane, the state measurement includes:

- each String delay line and stiffness/allpass delay line assigned to that lane;
- FIR damping history and IIR damping-filter SVF state;
- the String's own DC-blocker state;
- interpolation output samples and curved-bridge feedback state;
- the Part lane's excitation-filter and DC-blocker state;
- the lane's Plucker comb-delay and SVF state.

The number and mapping of String objects are model/polyphony dependent:

- Inharmonic String uses one String per lane.
- Sympathetic and Quantized Sympathetic Strings use `2 * kMaxPolyphony / polyphony` Strings per lane, indexed as `voice + string * polyphony`.

LFO phase, source interpolation phase, static control values, and dispersion-noise state are excluded. They can remain non-zero or continue changing without representing a ringing tail. Pending Plucker burst samples are a separate condition from stored tail energy; a lane is not drained while that counter is non-zero.

## Important natural-decay limitation

The pinned String DSP deliberately crossfades toward infinite decay when `damping_ >= 0.95f`. At and above that setting, a String-family tail is not guaranteed to decay to a reusable state on its own.

Therefore a correct allocator cannot promise eventual slot reuse for every supported damping setting using only a passive natural-tail detector. The product needs an explicit policy for released owners at high damping (for example, a model-aware release that increases damping after NOTE_OFF), or it must accept that such a lane can remain occupied indefinitely. Do not silently clamp the user's damping control or clear a ringing lane to work around this.

## Production requirements before allocator integration

1. Add production read-only per-lane state queries to the generated target DSP source, keeping pinned upstream submodules unchanged.
2. Make String delay-line energy queries efficient. A full scan of several 2048-sample delay lines on every audio block is not an acceptable default; evaluate incremental rolling energy or a measured lower-rate scan.
3. Calibrate model-specific thresholds against output level over pitch, polyphony, structure, brightness, damping, and excitation position. Include high-damping cases and establish how the explicit release policy behaves.
4. Require consecutive below-threshold observations only on blocks where the DSP actually advanced. Bypass blocks must not count as quiet/drained.
5. Keep Plucker pending-burst state separate from residual delay/filter energy.
6. Connect `GroupAllocatorMarkTailDrained()` only after the DSP-side result is validated. The current peak-only `rings_tail_tracker.h` is not a substitute for the model-specific state query.
7. Preserve atomic command preflight and full-block String processing; do not segment String rendering to implement release or measurement.

Until those gates pass, the allocator remains a tested host model and is not connected to the live Rings DSP renderer.
