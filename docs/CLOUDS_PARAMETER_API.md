# Clouds parameter API contract — pinned upstream revision

Source inspected: `pichenettes/eurorack` commit `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4`, files `clouds/dsp/granular_processor.h` and `clouds/dsp/parameters.h`. This document records the exact upstream API contract for the FM-1 wrapper. It does not claim that these sources are currently vendored or linked into the production image.

## Confirmed upstream accessors

`clouds::GranularProcessor` exposes:
- `mutable_parameters()` returning `Parameters*`
- `parameters()` returning a const reference
- `ToggleFreeze()`, `set_freeze(bool)`, and `frozen()`
- `set_bypass(bool)` and `bypass()`
- `set_playback_mode(PlaybackMode)` and `playback_mode()`
- `set_quality(int32_t)` and `quality()`

The `Parameters` structure has continuous fields `position`, `size`, `pitch`, `density`, `texture`, `dry_wet`, `stereo_spread`, `feedback`, and `reverb`; boolean fields `freeze`, `trigger`, and `gate`; and nested granular/spectral settings.

## UI-to-DSP mapping

| FM-1 screen control | Upstream destination | Notes |
|---|---|---|
| POSITION | `Parameters::position` | Grain source position |
| SIZE | `Parameters::size` | Grain size |
| PITCH | `Parameters::pitch` | Grain transposition |
| DENSITY | `Parameters::density` | Granular density meta-parameter |
| TEXTURE | `Parameters::texture` | Grain envelope and diffusion meta-parameter |
| BLEND | `Parameters::dry_wet` | Dry/wet blend in the main granular output |
| FREEZE | `GranularProcessor::set_freeze(bool)` | Must reflect `frozen()` readback |
| IN GAIN | Internal pre-gain stage before Clouds capture | Controls the level of Rings sent into Clouds; it is not an external-input gain or source selector. Implement as an explicit wrapper stage with defined range and clipping behaviour |

The original Clouds BLEND control is a multi-function control: dry/wet, stereo spread, feedback, and reverb are separate fields selected by the original blend-function state. The FM-1's dedicated BLEND knob should initially control `dry_wet`; expose stereo spread, feedback and reverb as additional named controls/bank entries only if the screen design has room and their UI state is explicit. Do not make one knob silently change among them.

## Important granular-mode semantics from the pinned processor

- `density` is translated into granular overlap and deterministic/random grain seeding inside `ProcessGranular`.
- `texture` is translated into grain window shape and, above the granular threshold, diffuser amount.
- `freeze` prevents new input from being written into the recording buffers. It is not a UI-only latch.
- `dry_wet` is interpolated sample-by-sample for the output crossfade.
- The stock processor supports granular, stretch, looping-delay and spectral playback modes. The product decision for RINGS INTO CLOUDS is to retain all four modes: granular, stretch, looping delay and spectral. These modes process the internal Rings stereo signal; they do not require an external input.

## Input gain decision required

The supplied reference includes IN GAIN, but the pinned `Parameters` structure has no input-gain field. Implementing it requires an explicit gain stage in the FM-1 wrapper/audio path, with defined gain units/range and clipping behaviour. It controls the internal Rings feed before capture; it does not imply an external audio input. Until that internal Rings-feed stage is implemented and tested, render IN GAIN as unavailable/disabled rather than a fake parameter. No external audio input, source selector, or input-monitor path is part of the product.

## Threading and lifecycle gate

The upstream accessor returns a mutable pointer to internal processor state. Do not let the UI write through this pointer concurrently with `Process()` without a verified synchronization strategy. The production wrapper must stage UI values outside the audio callback and transfer a bounded, coherent parameter snapshot at the audio-block boundary (or use an existing project-safe synchronization primitive). `Prepare()` remains outside the audio interrupt. No allocation or drawing is permitted in the audio callback.

## Project persistence snapshot boundary

The C ABI now exposes `ric_clouds_state_t` and paired `ric_clouds_set_state()` / `ric_clouds_get_state()` calls. They transfer all nine continuous parameters, FREEZE, playback mode and bypass under one sequence counter, so a project snapshot cannot combine parameters from one UI update with mode/bypass from another. `firmware/src/clouds_project_adapter.h` maps that coherent state to the 40-byte Clouds project codec and fixes the quality marker at zero (stock stereo, normal 16-bit recording). Capture stages into a temporary object and leaves the caller's output untouched on failure; apply validates the complete project state before submitting it.

## Required follow-up

1. Vendor the pinned source and license manifest into the project (or verify the existing build's generated source checkout and make the dependency reproducible).
2. **Complete:** add a C ABI parameter/state snapshot setter/getter. The project-facing calls now include params, mode and bypass in one coherent snapshot; UI range conversion and actual screen wiring remain separate tasks.
3. Add a dedicated pre-gain stage for IN GAIN, or mark it unavailable until that stage exists.
4. Connect the actual FM-1 Clouds screen and four-encoder bank to that API.
5. Test all controls against the processor's parameter readback and rendered audio; test FREEZE against `frozen()`.
6. Preserve all four playback modes and the fixed stock stereo/16-bit quality policy. Clouds' recording buffers remain necessary because they capture the internal Rings signal. Do not change buffer lengths as part of this UI task.
