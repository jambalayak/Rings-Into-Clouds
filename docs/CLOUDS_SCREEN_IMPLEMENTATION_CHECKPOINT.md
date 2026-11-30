# Clouds screen implementation checkpoint

This checkpoint follows `CLOUDS_FM1_SCREEN_AND_CONTROLS.md`.

## What the repository currently proves

- The UI is a four-column FM-1 interface: the four hardware encoders edit the four parameter slots on the active page.
- The Rings/Clouds C ABI currently reserves and links the processor and buffers, but the ABI comments explicitly state that it is not attached to the audio route.
- `ric_clouds_process()` currently accepts interleaved 16-bit stereo frames, but there is no control setter/getter API in the C ABI.
- The current screen renderer uses the existing Felucca UI drawing system; a new Clouds page must be integrated into its page model and input handling, not drawn as an unrelated overlay.
- The memory audit identifies unresolved ordinary-RAM and image-size constraints. A screen change must not allocate DSP buffers or silently alter the audio quality profile.

## Implementation order

1. **DSP parameter contract:** inspect the exact pinned Clouds `GranularProcessor` and settings definitions. Record the actual upstream field names, ranges, defaults, and freeze/mix semantics. Do not invent a C ABI based on assumed parameter names.
2. **C ABI control boundary:** add a compact parameter struct and bounded setter/getter only after step 1. The UI owns normalized/display values; the audio side receives a coherent snapshot. No UI pointer or drawing state crosses the boundary.
3. **UI page registration:** add a dedicated CLOUDS page to the existing page/family system. Keep four visible encoder slots. Use page/bank navigation for the remaining controls. FREEZE gets an explicit button/toggle gesture and a state indicator.
4. **Visual renderer:** draw the supplied reference's hierarchy in the native screen bounds: title/status strip, three primary controls, four secondary controls, and restrained ornamental rings. Use the existing drawing primitives and palette; no new full-screen bitmap or large framebuffer.
5. **Input and persistence:** route encoder turns through the existing acceleration/clamp path; save patch values with the instrument state. Page navigation must not change the meaning of the physical encoders.
6. **Audio connection:** only report a knob as working after the corresponding setter is consumed by the real Clouds processor in the audio schedule.
7. **Tests:** add parameter-range, freeze-state, dry/wet, page navigation, encoder mapping, save/load, and audio-thread handoff tests.

## Control-bank proposal

The first bank should show the seven continuous controls in the reference order, with four encoders editing the currently focused four slots. The remaining three controls are reached by a second bank. FREEZE remains a dedicated toggle and is not hidden in a bank.

| Control | Required DSP behaviour |
|---|---|
| POSITION | Selects the grain read position |
| SIZE | Controls grain duration/size |
| PITCH | Controls grain playback pitch |
| IN GAIN | Sets input gain before granular capture |
| DENSITY | Controls grain generation density |
| TEXTURE | Controls the processor's texture parameter |
| BLEND | Controls dry/wet balance |
| FREEZE | Toggles the processor's actual capture/freeze state |

The exact numeric ranges, units, and defaults must come from the pinned upstream source and be displayed in the UI accordingly.

## Current blocker

The pinned upstream source is not yet available as normal source files in this repository tree, and the current C ABI has no Clouds control API. Therefore this checkpoint deliberately does not add decorative knobs that only alter display values. The next code change should establish the exact upstream parameter contract and the narrow C ABI before the page is presented as functional.


## Product scope correction (2026-11-30)

Clouds is an internal stereo Rings processor. Its input buffer is the Rings signal supplied by the audio graph; it is not an external-input feature. Do not add an external source selector, external monitor, or mono-input UI. Keep the recording buffers because all Clouds modes capture and process the incoming Rings audio.

Retain Granular, Stretch, Looping Delay and Spectral modes. Keep stock full-quality 32 kHz / 16-bit stereo fixed and omit a user-facing quality selector. IN GAIN, if implemented, is a pre-gain stage on the internal Rings-to-Clouds feed, not an external-input control. This section supersedes earlier granular-only screen notes.
