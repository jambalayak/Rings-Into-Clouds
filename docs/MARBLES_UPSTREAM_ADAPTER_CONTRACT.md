# Marbles upstream adapter contract

## Status

This documents the first implemented wrapper milestone. The wrapper instantiates the pinned upstream T and XY generator classes and is compile-checked against their real headers, but it is not linked into or connected to the firmware audio path. The pinned upstream compile-only gate remains the only target-side verification of the upstream Marbles translation units.

Pinned upstream revision: `pichenettes/eurorack@08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.

## Upstream interfaces verified at the pinned revision

### T generator

`marbles::TGenerator::Process` accepts:

- external-clock selection and a reset flag;
- external clock gate flags;
- `marbles::Ramps`, whose pointers are external, master, and two slave ramp buffers;
- a two-channel gate output buffer and a sample count.

The two gate channels are T1 and T2. There is no third T output. T3 therefore remains an FM-1 transport/master-clock concept and must not be fabricated as an upstream T channel.

The adapter must call `Init(RandomStream*, sample_rate)` once after construction, then set the selected model, range, rate, bias, jitter, Deja Vu, sequence length and pulse-width controls before processing each block. All four ramp pointers and the gate output must be valid for the complete sample span.

### XY generator

`marbles::XYGenerator::Process` accepts a clock source, independent X/Y group settings, reset, external clock flags, the same four-ramp structure, a four-channel float output buffer and a sample count.

The four outputs are X1, X2, X3 and Y. The clock-source enum distinguishes the combined internal T1/T2/T3 clocks, each individual internal source, and external clock. The adapter must preserve those distinctions rather than aliasing all four modes to a single FM-1 tick. T's external-clock boolean is separate and must not be inferred from the XY clock-source selection.

## FM-1-owned block contract

The first wrapper implementation is `firmware/cxx/marbles_upstream_adapter.h`. It wraps the actual upstream `TGenerator` and `XYGenerator` classes, accepts caller-owned ramps and clock flags, and rejects blocks above 256 samples before processing. It is not called by the firmware audio path. Its compile-only API check is `tools/cpp_smoke/marbles_upstream_adapter_smoke.cc`.

The adapter boundary must be independent of the firmware audio ISR and use caller-owned, fixed-capacity buffers:

- one block descriptor: sample count, sample rate, running state, reset edge, independent T external-clock selection and XY clock source;
- one external gate-flag buffer, with the upstream `stmlib::GateFlags` representation;
- four float ramp buffers: external, master, slave 1 and slave 2;
- two interleaved T gate channels and four interleaved XY float output channels;
- explicit valid sample count; no generator may read beyond it.

The first implementation should use a compile-time maximum block size and reject a larger block before touching generator state. It must not allocate, resize, lock, perform I/O or call Rings from the block-processing method.

## Timing and reset rules

1. Ramp values are phase values, not event counts. For an internal clock with period P samples, the master ramp advances by 1/P per sample and wraps at the clock boundary. The phase at each sample must be deterministic across arbitrary block splits.
2. A transport Start/restart or clock-source transition raises one reset edge at the next block boundary. A repeated unchanged source selection is not a reset.
3. Stop freezes generator processing at the adapter boundary; it must not continue feeding synthetic clock edges.
4. External clock gate flags retain their actual sample positions. Do not reconstruct them from a pulse count or millisecond timestamp when sample offsets are available.
5. External clock loss clears partial pulse subdivision and requests a reset before resuming. It must not emit a burst to catch up.
6. Ramp buffers must be fully initialized for every processed sample, including blocks with no clock edge and the external-clock stabilization interval expected by upstream XY processing.

The exact phase convention (whether a wrap is represented at sample 0 or at the final sample before the next block) must be locked by tests before connecting the upstream generators. Tests must cover a wrap at every possible block boundary split. Upstream output buffers are sample-major: T gates are `[T1, T2]` per sample and XY values are `[X1, X2, X3, Y]` per sample. The wrapper snapshots the reset edge independently for T and XY because T's external ramp extractor may consume its reset pointer. T external-clock selection is an independent control from the XY clock-source enum; external gate flags are required if either generator selects external clock.

## Control and output mapping

- T generator channel 0 -> T1 gate; channel 1 -> T2 gate.
- FM-1 master transport -> T3 semantics; T3 is not copied from either T gate.
- XY channel 0 -> X1; channel 1 -> X2; channel 2 -> X3; channel 3 -> Y.
- X1/X2 are the Rings pitch modulation inputs; T1/T2 are Rings strum triggers; X3 is the selected Rings parameter modulation lane; Y is the continuous modulation lane.
- Conversion from upstream float output to the existing fixed-point routing model must define clamp, neutral point, polarity and rounding explicitly. No implicit float-to-integer cast is acceptable.

## Host-test acceptance gates

Before any firmware call site is added, a host test must instantiate the actual pinned upstream T and XY classes and verify:

- deterministic output for identical seed, controls, clock flags and ramp inputs;
- equivalent output when the same sample stream is split into different block sizes;
- internal ramp monotonicity and exact wrap positions;
- external gate sample offsets and reset behaviour;
- T1/T2 pulse bounds and no third T output;
- XY X1/X2/X3/Y output bounds, channel order and reset behaviour;
- clock-source changes and external-clock loss without stale pulses;
- rejection of oversized blocks without mutating generator state.

The test must link the actual pinned upstream objects, not a hand-written substitute. `tests/marbles_upstream_adapter_host_test.cc` now provides an initial runtime gate: it exercises both real generators through the wrapper, checks finite normalized XY output over multiple blocks, and verifies that an oversized rejected block does not advance either generator. `.github/workflows/marbles-upstream-runtime-host.yml` builds the pinned Marbles and stmlib sources on the host and runs this test. The current host gate is deliberately an initial subset; block-split equivalence, external-clock sample-offset/reset cases and channel-specific T assertions remain outstanding. The existing pi32v2 compile gate remains separate and must continue to pass.

## Integration boundary

Passing these host tests does not authorize connecting the adapter to Rings. The next separate step is to pass bounded sample-offset T1/T2 events to the Rings Strummer interface and feed X1/X2/X3/Y through the existing routing model. Per-project persistence, target RAM/POOL accounting and worst-case target CPU measurements follow only after those functional boundaries are tested.

No firmware audio path, protected branch, diagnostic baseline, release or flash operation is changed by this contract.
