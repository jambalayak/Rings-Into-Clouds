# Clouds FM-1 screen and hardware control specification

Status: implementation target; this document does not claim the screen or DSP routing is already implemented.

## Visual direction

Use the supplied Mutable Instruments Clouds panel reference as the visual target, reinterpreted for the FM-1 display and its existing UI system rather than copying artwork verbatim.

- Light warm-grey panel background with subtle ornamental circular/mandala linework behind the main controls.
- Strong, readable title: CLOUDS.
- A prominent FREEZE control/status at upper left.
- Three large central controls, visually colour-coded: POSITION (magenta), SIZE (teal), PITCH (white/neutral).
- Four smaller controls along the lower row: IN GAIN (magenta), DENSITY (magenta), TEXTURE (teal), BLEND (white/neutral).
- Small mode/status indicators above the main controls, including freeze and processor state.
- Preserve clear value feedback, focus indication, and legibility at the FM-1's native screen resolution. Scale/reflow the reference layout rather than shrinking it literally.

## FM-1 physical control mapping

The Clouds page must be genuinely interactive. The four hardware encoders map to the four on-screen controls currently assigned to the visible parameter bank. Turning an encoder changes the selected parameter immediately; the display updates its value/indicator and the same value is sent to the Clouds processor.

- Encoder 1: focused parameter in slot 1.
- Encoder 2: focused parameter in slot 2.
- Encoder 3: focused parameter in slot 3.
- Encoder 4: focused parameter in slot 4.
- Page/bank navigation selects additional Clouds parameters and mode controls without changing the meaning of the four physical encoders.
- Pressing an encoder may select/toggle its associated control where appropriate; FREEZE must have a dedicated, unambiguous toggle action.
- Values must have bounded ranges, sensible increments/acceleration, and stable persisted patch state.
- Screen focus/selection must be visible and must never imply a control changed when the DSP value did not.

## Parameter intent

Expose the Clouds controls needed for the instrument: POSITION, SIZE, PITCH, IN GAIN, DENSITY, TEXTURE, BLEND, FREEZE, and the four playback modes (Granular, Stretch, Looping Delay, Spectral). Keep the stock full-quality stereo profile fixed; do not expose a quality selector or external-input controls.

Map each UI control to a named DSP parameter through one authoritative parameter table. Do not implement decorative knobs disconnected from DSP state. All four stock playback modes remain in scope; none is removed because the external input is unused.

## Audio and safety requirements

- Keep the full-quality stereo, 16-bit path and required recording-buffer allocation unchanged while implementing the UI. Rings is the fixed internal source.
- Do not call allocation, constructors, blocking operations, or expensive drawing from the audio interrupt.
- Parameter updates must be transferred safely to the audio thread (bounded lock-free/atomic or existing project parameter handoff).
- FREEZE must reach the real Clouds processor freeze state, not just change a UI icon.
- BLEND must control the wet/dry mix at the intended Clouds stage and preserve bypass behaviour.
- POSITION, SIZE, PITCH, IN GAIN, DENSITY and TEXTURE must affect the processor's actual granular parameters.
- If a parameter is not yet wired to the audio processor, mark it unavailable rather than presenting a functioning-looking control.

## Acceptance tests

1. Each of the seven continuous controls changes its DSP parameter using its FM-1 hardware encoder.
2. FREEZE toggles real granular capture/freeze and its visual state matches the processor.
3. BLEND sweeps from dry to wet and bypass returns the dry signal cleanly.
4. UI values survive page changes and patch save/load.
5. Encoder acceleration, min/max clamping, and parameter readback are tested.
6. Audio-thread safety is verified; no UI drawing or blocking work occurs in the audio callback.
7. Existing Rings, Marbles, Drums, sequencing, and full-quality stereo Clouds regression tests remain passing.
