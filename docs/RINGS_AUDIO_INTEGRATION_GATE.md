# Rings Audio Integration Gate

Status: design and verification gate; no production audio route is attached yet.

## Verified current boundary

- The firmware mixer calls the existing per-track renderer, which produces a mono
  integer buffer. It then applies the legacy per-track distortion/insert path,
  spread/mute handling, level and pan before adding the result to the stereo mix.
- The Rings C ABI exposes a part-level renderer with separate `out` and `aux`
  float buffers, plus a stereo Clouds processor using interleaved 16-bit frames.
- The C ABI is currently rooted for linking only. The boot path does not construct,
  initialise, prepare or process Rings or Clouds.
- The production engine table still reserves the Rings engine ID. This must remain
  so until the live audio path and all lifecycle gates are proven.

## Required product signal path

```text
Track 1 sequencer / keyboard / MIDI
        -> Rings event transaction
        -> Rings part renderer (stereo)
        -> optional Clouds (stereo, bypassable)
        -> stereo mix
Track 2 drum sequencer / drum renderer (independent)
        -> stereo mix
stereo mix -> master reverb -> master protection / output
```

The exact reverb insertion point must be selected from the existing master-effects
architecture and verified; the removed Rings String-and-Reverb model is not a
substitute for the product's retained master reverb.

## Verified sample-rate domains

- FM-1 DAC clock: 24 MHz / 544 ticks per frame = approximately 44,117.647 Hz.
- Pinned Rings DSP: fixed `rings::kSampleRate = 48,000 Hz`; its native part
  block limit is 24 frames.
- Pinned Clouds DSP: fixed at 32,000 Hz; its public processor block limit is
  defined independently by `clouds::kMaxBlockSize`.

The exact rational frame-rate ratios follow from the hardware clock:

- FM-1 -> Rings: 136 / 125 output frames per input frame.
- Rings -> Clouds: 2 / 3 output frames per input frame.
- Clouds -> FM-1: 375 / 272 output frames per input frame.

These ratios are exact for the stated clocks; avoid rounding the FM-1 rate to
44.1 kHz in the production timing model. A unified graph may combine stages, but
must preserve the same clock relationships and bounded block scheduling.

The repository already contains `firmware/src/uac_fir.h`, a 24-tap, 160/147
polyphase FIR for USB audio's nominal 44.1 -> 48 kHz conversion. That converter
is not a drop-in solution for the FM-1 path: its input clock and rational ratio
differ, and its current USB call site does not establish a reusable stereo
streaming API for the Rings/Clouds graph. Reuse of its coefficient-generation
approach is possible, but the production converter needs its own verified rate
and state contract.

The production graph therefore needs stateful FM-1-to-Rings conversion,
Rings-to-Clouds conversion, and Clouds-to-FM-1 output conversion (or an
equivalent unified multirate graph). Converter phase/history must persist across
FM-1 blocks; events must be mapped through the same rational timeline so
note/strum positions remain sample-accurate. A stateless per-block frame-count
conversion is not sufficient.

The C ABI now rejects `ric_dsp_init()` rates other than 48 kHz before constructing
the DSP. This prevents a caller from accidentally initialising the Rings strummer
with the FM-1 hardware rate. It does not implement the required converters or
attach an audio route.

## Existing isolated rate and stream components

The branch already contains a host-testable Rings-only streaming path:

- `rings_rate_fir.h` provides generated Q30 polyphase FIR tables for the
  136:125 FM-1/Rings conversion (24 taps on interpolation and 96 taps on
  decimation).
- `rings_rate_adapter.h` keeps stereo FIR history and rational phase across
  input blocks. Its block API bounds input/output sizes and its event mapper
  accounts for the causal FIR delay.
- `rings_stream_bridge.h` joins FM-1 mono excitation conversion, the
  sample-positioned event/block schedulers, the Rings Strummer and Part ABI,
  and separate OUT/AUX return conversion. It splits Part calls at no more
  than 24 Rings frames and latches faults after a stateful DSP failure.
- `rings_rate_adapter_test.cc` checks exact 136:125 frame counts, DC gain,
  passband/stopband response, block-partition equivalence, event mapping and
  24-frame chunk bounds. `rings_stream_bridge_test.cc` checks event ordering,
  validation/fault behaviour and long-run frame accounting;
  `rings_stream_bridge_abi_test.cc` exercises all five models against the
  real pinned Rings ABI.

These are isolated components and host tests, not a production audio route.
The current stream bridge converts Rings OUT/AUX directly back to the FM-1
clock; it does not insert or resample through Clouds. There is no corresponding
32 kHz Clouds streaming bridge in this path. The existing USB FIR is also a
separate 44.1-to-48 kHz implementation and is not reused by the Rings adapter.

Before production routing, the isolated bridge still needs a measured target
resource audit and a review of its timing/latency contract against the complete
audio ISR block schedule. The Clouds stage needs its own stateful 48-to-32 kHz
input and 32 kHz-to-FM-1 output handling (or a unified multirate graph), with
persistent phase/history, bounded block sizes, stereo preservation, and event
timeline alignment. Do not mistake the Rings-only bridge tests for proof of
the complete Rings -> Clouds -> master path.

## Integration requirements

1. **Dedicated ownership:** Rings state, buffers and event consumption belong to
   CPU1. Rings must never be handed to CPU2 by the part scheduler.
2. **Stereo preservation:** Rings left/right output must remain stereo through
   Clouds and the mix. Do not fold it into the existing mono track buffer or apply
   mono-only track distortion/insert processing to it.
3. **Track isolation:** only live Track 1 may feed Rings. Track 2 drum events must
   remain in the drum renderer and must never enter the Rings event transaction.
4. **Event timing:** consume staged events in sample order, including coincident
   gate release and strum boundaries. Reject malformed/out-of-range events before
   mutating DSP state or output buffers.
5. **Rate and block conversion:** explicitly define FM-1 audio rate, Rings DSP rate,
   Clouds rate, frame counts, converter latency, and block-boundary carry. Do not
   assume the C ABI's maximum Rings chunk is the FM-1 audio block size.
6. **Lifecycle:** construct and initialise once before audio starts; perform
   allocation and Clouds preparation outside the audio interrupt; define reset,
   project-load and model-change behaviour; never lazily construct in the ISR.
7. **Clouds bypass:** bypass must be click-safe and preserve a direct Rings stereo
   route. Clouds processing and its buffers must not be required for Rings-only use.
8. **Reverb:** retain one product reverb in the final stereo effects path, with
   bounded CPU and memory use. Do not restore the retired sixth Rings model.
9. **Failure behaviour:** an unavailable or invalid Rings adapter must not make the
   engine selectable or silently fall back to an unrelated legacy synth.
10. **Build proof:** link the actual adapter into a target firmware image, inspect
    RAM/POOL/XIP margins, run host regressions for event and stereo routing, then
    validate the packaged image in Harbour. Harbour ticks are not hardware CPU
    cycles; hardware performance remains unproven until measured on device.

## Exit criteria

- A real Track 1 Rings renderer is called from the production audio path.
- Track 1's five supported models render; unsupported model IDs are rejected.
- Track 1 stereo output reaches optional Clouds and then the master stereo path.
- Track 2 drums remain independent and cannot trigger Rings.
- The retained master reverb is present and tested.
- Runtime selection is enabled only after the above are true and all legacy engines
  are excluded from the product-facing engine list and build.
- Target build, memory report, regression results and Harbour package are recorded.

## Current blocker

The present C ABI is a useful DSP boundary but not an audio integration. The next
implementation must add a dedicated stereo part path and explicit rate/block
bridging; routing Rings through the existing mono `track_render()` path would
discard the stereo contract and mix it with legacy per-track effects.
