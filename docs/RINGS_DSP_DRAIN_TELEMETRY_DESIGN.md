# Rings DSP Drain Telemetry Design

Status: design proposal only; no production DSP or audio-path changes.

Reference upstream: `pichenettes/eurorack` commit
`08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.

## Decision

Do not infer whole-Part quiescence from generic host voices, a final output peak, Plucker's remaining-noise counter, or a fixed silent-block timeout.

The preferred direction is **DSP-owned conservative state telemetry**, accumulated where persistent state is updated. A future API should distinguish:

- `BeginDrain()`: reject/ignore new strums and external excitation while continuing to process the existing DSP state with zero excitation.
- `IsQuiescent(thresholds)`: true only after every state component capable of producing future output is below a validated bound for the required consecutive observation window.
- `ResetState()`: explicit hard discard/reset, separate from natural drain. It must preserve or deliberately reapply the selected model, polyphony, patch and performance configuration.

These are proposed semantics, not existing upstream APIs.

## What source inspection establishes

### String, Sympathetic String and Quantized Sympathetic Strings

Each active String contains a 2048-sample main delay line and a 1024-sample stiffness/allpass delay line, plus FIR damping history, IIR damping filter state, DC-blocker state, dispersion noise, bridge curvature, interpolation phase and previous OUT/AUX samples. Sympathetic models can render multiple String instances per Part voice; the maximum instance count is bounded by the Part's eight String slots.

The String processing loop writes one new sample per effective internal sample into the main delay line. A low current read tap or low output block peak does not establish that the rest of the circular delay storage is empty. Damping at and above 0.95 explicitly crossfades toward infinite decay, so a universal fixed timeout is not a proof.

The String class exposes a mutable pointer to its main delay line, but not a complete state-energy or quiescence query. The stiffness delay line and filter state are private.

### Inharmonic String / Plucker

The Plucker has a 256-sample comb delay line and SVF state in addition to the String network. `remaining_samples_` counts only the finite random-noise burst. Its comb feedback can continue after that counter reaches zero.

### Modal

Each Resonator owns up to 64 SVF mode filters. The number actually processed depends on frequency and resolution. The SVF states are private to the filter objects; a whole-voice or whole-Part decision must account for each active mode, not just the sum of OUT/AUX, where modes can cancel.

### FM Voice

FMVoice owns amplitude and brightness envelopes, carrier and modulator phases, feedback sample, gain/FM smoothing and previous parameter values. Follower owns two filter states, three detector envelopes and a centroid. The host's generic voice slots do not describe this state.

### Part-level state

Part additionally owns per-voice excitation filters and DC blockers, note-filter state, LFOs, scratch buffers and a limiter. The limiter's peak follower can affect future gain but is not itself a resonator-tail indicator. The String-and-Reverb model is outside this product's five-model scope and must not be reintroduced as part of this work.

## Telemetry implementation options

### 1. Output peak / RMS only — reject as proof

Cheap and useful for diagnostics, but not state-complete. Modal mode cancellation, delayed String energy and internal FM feedback can hide future output behind a quiet current block. Keep output meters as corroborating diagnostics only.

### 2. Full delay-line scan — reference oracle, not preferred real-time implementation

A complete scan of every active delay buffer can provide a useful host-side test oracle. It is likely too expensive to run every audio block on the target: the String networks alone can involve several 2048- and 1024-sample buffers, across multiple instances. A staggered scan reduces average work but complicates the proof because the state changes while the scan is in progress. It should not be the first production design.

### 3. Rolling delay-buffer energy — preferred experiment for delay networks

At each circular-buffer write, maintain a rolling sum of squared stored samples:
- read the value being overwritten;
- subtract its squared value;
- add the new sample's squared value;
- update the ring index and sum atomically with the existing write.

This gives a whole-buffer energy measure without rescanning the buffer. It requires a delay-line API that exposes the overwritten sample/index or owns the accumulator internally. Do not add this accounting indiscriminately to every generic stmlib delay line without measuring the cost and impact on unrelated engines. Prefer a Rings-specific instrumented delay-line implementation or a narrowly scoped opt-in template.

The energy accumulator needs numerical safeguards: finite-value handling, bounded rounding drift, non-negative clamping, and periodic test-time comparison against a full scan. A sum-of-squares threshold alone is not automatically a future-output bound; validate it against worst-case feedback, interpolation and filter gain.

### 4. Filter and scalar state telemetry — required alongside delay energy

Add small DSP-owned state queries/accumulators at the update sites:
- Modal: account for every active SVF mode's integrator state; unused modes must not create false activity.
- String: include both delay buffers, FIR history, IIR filter state, DC blocker, dispersion/bridge state and interpolation samples.
- Plucker: include comb buffer and SVF state, not only remaining noise samples.
- FM Voice: include envelope, gain, feedback and follower filter/detector state. Phase alone is not evidence of audible activity when amplitude is bounded at zero, but must be considered if it can modulate a nonzero feedback path.
- Part: include excitation/DC filters and any shared state that can emit or alter later output.

Prefer cheap state-local absolute/squared-energy updates over repeated public scans. If a state class cannot expose a mathematically defensible measure, it remains a blocker; do not silently omit it.

## Quiescence contract

A future quiescence result must be conservative:
1. No new excitation or strum is admitted after drain begins.
2. The Part continues its normal full-block DSP processing with zero external excitation.
3. All active model instances and their persistent state categories are included.
4. The state metric is compared against documented per-component thresholds, with conservative gain/feedback margins.
5. The result remains below threshold for a validated observation window.
6. Tests verify that no later output above the product threshold can re-emerge after the API reports quiescence, including deliberately low-output blocks followed by delayed energy.

If any component cannot yet provide a validated bound, the API must remain non-quiescent. False-positive retirement is worse than continuing to render a quiet Part.

## Hard reset findings

Upstream `Part::Init()` resets Part defaults, excitation filters, Pluckers, DC blockers, reverb and limiter, and reinitializes the note filter. It also sets the model back to Modal and polyphony to one. Model-specific state is initialized later by `ConfigureResonators()` when `dirty_` is set.

`ConfigureResonators()` reinitializes only the selected model's relevant arrays:
- Modal: active Resonator instances.
- String-family: all String and LFO slots plus active Pluckers.
- FM: active FMVoice instances.

It does not provide a public same-model, preserve-settings, whole-Part reset contract. In particular, common excitation/DC filter and note/limiter state are initialized in Part::Init rather than by every model reconfiguration. Setting the model to its existing value does not mark it dirty.

Therefore:
- Do not use a same-model setter or generic engine transition as a reset.
- Do not call Part::Init as an implicit tail policy: it changes model/polyphony defaults and requires the reverb buffer.
- If hard discard is required, add an explicit DSP-owned reset operation that initializes all relevant state while preserving/reapplying the chosen five-model configuration. Define whether note-filter and limiter state are included.
- Execute reset only at a safe block boundary and measure its worst-case cost. If the full reset cannot fit the audio deadline, prepare/reset outside the audio-critical section under a defined ownership/IRQ protocol.
- A hard reset is allowed only for a documented product action that explicitly accepts cutting the tail (for example, a deliberate project-load/reset policy). It is not a substitute for natural drain.

## Validation plan

### Host correctness oracle
- Add test-only full-buffer scans for every active String and Plucker delay line.
- Compare rolling energy against exact rescans after writes, wraparound, reset and long runs.
- Inject a low-output/high-internal-energy case and verify it is not declared quiescent.
- For Modal and FM, compare telemetry against test-only inspection/reference instrumentation at each state update.
- Exercise all five shipped models, polyphony 1/2/4, supported pitch extremes, damping extremes, rapid retrigger and zero-input drain.
- Include delayed re-emergence, near-zero output, mode cancellation, disable during tail, engine replacement, disable/re-enable, project load and explicit hard reset.

### Target cost and memory gates
- Measure added cycles on the actual FM-1 target, not Harbour emulator ticks.
- Measure worst-case block cost for all five models at polyphony 1/2/4, including maximum supported event count and drain telemetry active.
- Report CPU0 deadline margin and added persistent RAM per Part/voice/String.
- Keep Rings CPU0-only; Drums remain eligible for CPU2.
- Verify telemetry is included in the Rings CPU0 part-cost estimate every rendered block.
- No baseline edits, target-budget threshold changes, or performance claims based on emulator ticks.

## Integration policy until this work is proven

- Keep Rings continuously rendered while its route is enabled.
- On route disable or engine replacement, stop new events but keep processing the old Part until validated quiescence is available.
- If the caller explicitly requests a hard discard, use only the future explicit reset contract.
- Never let generic `engine_block()` infer Rings retirement from empty `voice_t.active` slots.
- Keep the Rings DSP owner responsible for drain state; the host audio layer may consume the result but must not invent it.

## Scope and non-goals

This is a design audit only. It does not add production telemetry, alter upstream DSP behavior, connect the Rings route, change MIDI/sequencer producer files, change track count, enable Rings on CPU2, add the retired String-and-Reverb engine, or authorize flashing/installing firmware.
