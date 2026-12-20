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
stereo mix -> master level / protection -> stereo master reverb -> output
```

The master reverb is now connected once after `master_out()` on both
normal and performance-effects master paths. Its state is initialised before
`audio_init()`; it is a final stereo output effect, not the removed Rings
String-and-Reverb model. Target diagnostic link passed for this routing change
(workflow 50696675865). This does not yet establish final image fit or audio
deadline compliance.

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

## Verified Clouds processor contract

The pinned Clouds submodule is commit `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`.
Its actual public DSP contract is now confirmed from that exact revision:

- `clouds::ShortFrame` is a two-channel interleaved frame with signed 16-bit
  left/right samples; `GranularProcessor::Process(ShortFrame*, ShortFrame*,
  size_t)` consumes and produces stereo frames. This is not a mono callback and
  does not accept Rings' float OUT/AUX arrays directly.
- `clouds::kMaxBlockSize` is exactly 32 frames. Every Clouds call must be
  bounded to 32 frames or fewer, independently of the Rings Part's 24-frame
  maximum.
- The normal processor rate is 32 kHz. Its optional low-fidelity quality mode
  internally downsamples its own processing by two; that does not change the
  external 32 kHz Process() interface.
- The processor owns two independent recording channels when configured for
  stereo. Its input is written to those channels (except Spectral mode), and
  stereo output is returned in the same interleaved frame format.
- `GranularProcessor::Prepare()` performs buffer/workspace allocation and
  mode setup. It must be called outside the audio interrupt after construction,
  initialisation, and relevant mode/quality changes. The existing C ABI exposes
  this as `ric_clouds_prepare()`; `ric_clouds_process()` only accepts up to
  32 frames and forwards interleaved stereo frames.
- Clouds itself contains a controllable reverb stage (`parameters_.reverb`),
  but this does not remove the product requirement to retain and verify the
  designated final stereo effects/master reverb.

The C ABI lifecycle has also been tightened: `ric_dsp_init()` now assigns
valid default parameters, explicitly selects Granular mode, clears silence/bypass,
and calls `Prepare()` before marking Clouds ready. The four playback modes are
selected through a checked mode setter; changing mode invalidates the prepared
state until `ric_clouds_prepare()` is called again outside the audio interrupt.
The process entry point is guarded until both DSP initialisation and
preparation have succeeded. A product-owned source overlay now gives the
contiguous 118,912-byte pool two mode-specific layouts: the existing
86,144 + 32,768-byte layout for Granular/Stretch/Looping Delay, and two
59,456-byte phase-vocoder channel regions for Spectral. In Spectral mode the
overlay skips the unused diffuser, internal reverb, WSOLA correlator and
pitch-shifter workspace allocations, and skips the internal reverb processing
call. The host C ABI test now prepares all four modes and executes a Spectral
processing block without the former crash. This is host evidence plus a successful full pi32v2 compile of the 16 Rings/Clouds DSP and C ABI objects (workflow run 50691657708). Target firmware linking and memory-map validation, broader mode-transition/audio regressions, and verification of the final product master reverb remain outstanding.

This resolves the Clouds buffer contract, but not the converter design. The
missing stage must convert Rings' two float output lanes into stereo 32 kHz
Clouds frames, with explicit float-to-int16 scaling/limiting, then convert
Clouds' stereo int16 output from 32 kHz to the exact FM-1 clock. The 48-to-32
and 32-to-FM-1 converter state, causal latency, and event/audio timeline must
remain continuous across arbitrary FM-1 blocks. Calls must be chunked to both
limits (Rings <=24, Clouds <=32); do not assume the same chunk boundaries suit
both processors. The current Rings bridge's OUT/AUX channels are separate float
lanes, while Clouds expects left/right stereo frames: the intended OUT/AUX-to-L/R
mapping and gain/headroom policy must be explicit and tested before connection.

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

## Spectral workspace design and remaining validation

The original failure was caused by the pinned 4096-point phase vocoder receiving
only 32,768 bytes per channel. Each channel requires at least a 16,384-byte FFT
buffer, a 12,288-byte analysis/synthesis buffer, and three 8,128-byte texture
slots: **53,056 bytes minimum**. The old layout left no texture slots, and
upstream indexed `textures_[-1]`.

The product fix keeps the total external pool unchanged at **118,912 bytes**,
but makes it contiguous and changes its partition by mode:

| Mode family | Channel buffers | Shared FX workspace | Total |
|---|---:|---:|---:|
| Granular / Stretch / Looping Delay | 32,768 B + 32,768 B | 53,376 B | 118,912 B |
| Spectral | 59,456 B + 59,456 B | 0 B | 118,912 B |

The product-owned overlay adds a pre-Prepare buffer-layout setter. In Spectral
mode, `Prepare()` omits diffuser, internal reverb, correlator and pitch-shifter
initialisation because the Spectral processing branch does not use those
objects. `Process()` also skips the uninitialised internal reverb. Each
phase-vocoder channel therefore receives 6,400 bytes above its 53,056-byte
minimum, with no increase in the reserved pool. Returning to one of the other
three modes restores the original recording/workspace partition before
preparation, where those effects are initialised normally.

The overlay is applied to generated source copies by
`tools/check_upstream_dsp_compile.py` and directly to the pinned source in the
host harness; the pinned upstream submodule revision itself is unchanged.
The host test now verifies all four mode preparations and calls the actual
Spectral processor. It passed in the pinned host harness.

This does **not** yet establish the final product audio chain. Spectral's
internal Clouds reverb is bypassed. A separate fixed-point stereo master reverb
is now connected after master protection in `fx.c`, with its 8,728-byte state
allocated in `.pool` and initialised before the audio ISR starts. Its isolated
DSP regression passed in host workflow run 50695496520. The FM-1 target link confirms the reverb occupies 8,768 B in `.pool`;
free POOL is 23,408 B and free RAM remains 14,260 B (workflow run
50695715692). The 614,016-byte diagnostic image exceeds the XIP/app slot by
32,452 B, expected for this additive memory audit. The report-only pi32v2 audit estimates `master_reverb_block` at 280
static loop-cost units (no baseline added or changed). It reports
`fm1_alnk0_irq` at 10,063 against its existing 4,196 budget (+140%). This
heuristic is not a CPU-cycle measurement and the diagnostic still contains
the broad legacy firmware; reverb's exact contribution to the total IRQ
budget remains unisolated. The pinned host harness also passed all 53 steps, including
the real Rings/Clouds C ABI, streaming bridge and Spectral-to-Granular
workspace restoration (workflow run 50692882227). The earlier pi32v2 target
diagnostic measured 14,260 B free RAM and 32,176 B free POOL before the reverb
was added; its 613,440-byte diagnostic image exceeded the XIP/app slot by
31,876 B. This additive memory audit is not a package or release. The
production Rings/Clouds audio route, reverb target-cost and mixer-tail
verification, full mode/freeze/stereo regressions, Harbour package validation
and hardware performance remain outstanding.
