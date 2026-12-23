# Proposed FM-1 Rings parameter schema (review required)

Status: proposal only; not wired to the UI, preset loader, engine table or audio path.

## Constraints established from the current source

- FM-1 stores eight engine-specific values in `P_E0..P_E7`. Their descriptors come from the selected `engine_t`; the Rings slot (ID 15) currently points to `ENG_RESERVED` and is not in `ENGINE_ORDER`.
- The Rings C ABI exposes five product models (the pinned C++ translation unit asserts that the last supported model enum plus one equals `RIC_RINGS_PRODUCT_MODEL_COUNT`), polyphony values 1, 2 or 4, a four-float patch (`structure`, `brightness`, `damping`, `position`), and performance values (`tonic`, `note`, `fm`, `chord`, plus four event/exciter flags).
- Patch floats are validated in [0, 1]. Performance floats are checked for finite-like bounded values, not clamped to a musical range by the ABI.
- Owner-addressed event commands already carry note, velocity, owner and sample timing. The adapter must not duplicate those event fields as static track parameters.
- This proposal does not change the existing project parameter count or move any stored parameter IDs. It assigns meanings only to the eight existing engine slots, subject to explicit compatibility review.

## Proposed eight-slot layout

| Slot | Proposed control | Stored representation | Adapter conversion / rule |
|---|---|---|---|
| `P_E0` | MODEL | enum 0..4 | Exact pinned Rings model enum order: Modal, Sympathetic String, Inharmonic String, FM Voice, Quantized Sympathetic Strings. Confirm against the upstream enum at build time; never map to legacy FM6. |
| `P_E1` | POLY | enum 0..2 | 0 → 1 voice, 1 → 2 voices, 2 → 4 voices. Call `ric_rings_set_polyphony()` only at a safe block boundary and only on change. |
| `P_E2` | STRUCT | 0..127 | Linear normalisation to `patch.structure` in [0, 1]. |
| `P_E3` | BRITE | 0..127 | Linear normalisation to `patch.brightness` in [0, 1]. |
| `P_E4` | DAMP | 0..127 | Linear normalisation to `patch.damping` in [0, 1]. |
| `P_E5` | POS | 0..127 | Linear normalisation to `patch.position` in [0, 1]. |
| `P_E6` | TONIC | signed control | Supplies `performance.tonic` in Rings semitone units. Exact storage range, default and scale require upstream/UI confirmation before implementation. |
| `P_E7` | FM | signed control | Supplies `performance.fm` in Rings semitone units. Exact storage range, default and scale require upstream/UI confirmation before implementation. |

The four patch controls use the same 0..127-to-0..1 conversion. No clamping should be needed after descriptor validation; the adapter must still reject out-of-range raw values rather than silently wrap them.

## Performance fields not stored in the eight slots

- `performance.note`: derived from each owner-addressed NOTE_ON / RETRIGGER command, preserving its note and event sample offset. It is not a track-wide knob.
- `performance.strum`: zero in the block-level base snapshot; owner event commands carry the note/strum transitions. Do not synthesize a global STRUM.
- `performance.internal_exciter`, `internal_strum`, `internal_note`: fixed adapter policy pending a DSP-owner review; do not expose controls without a defined musical requirement.
- `performance.chord`: default chord mode must be explicitly confirmed. Do not reuse FM-1 `P_CHRD` by assumption: its current semantics are the legacy FM-1 diatonic/fixed chord engine and may not match Rings' `kNumChords` enumeration.
- `performance.tonic` and `performance.fm`: proposed E6/E7 source, but ranges, defaults and any relation to `P_ROOT` remain open. Do not double-apply `P_ROOT` or `P_TRANS`.

## Separate controls / routing

- FM-1 `P_LEVEL`, `P_PAN`, `P_MUTE`, DIST and INSERT remain in the existing stereo effects/mix stage; they are not encoded into Rings patch values.
- Clouds controls are not squeezed into Rings' eight engine slots. The product ABI has a separate Clouds parameter structure and mode selector; a dedicated UI/preset mapping is still required.
- Reverb remains downstream of the optional Clouds stage and outside this Rings engine-slot schema.
- Track 2 remains the existing DRUM engine path; no Rings parameter or dispatch logic is applied to it.

## Source-audited compatibility findings (2026-12-23)

The current FM-1 implementation makes the compatibility gate concrete:

- params.c defines modulation destinations E1..E8 as P_E0..P_E7. These are not unused IDs: the modulation matrix can target all eight engine-edit parameters, and their labels/ranges are supplied by the selected engine descriptors.
- Project motion records persist a parameter ID and signed value (the documented range is -64..127). Project migration explicitly moves historical engine-slot motion IDs when the project parameter count changes. A Rings descriptor therefore defines not only the editor display but also the range/fit behaviour of project loads and motion values.
- Project loading clamps every parameter through param_desc_of(engine, id). User-preset loading likewise obtains per-engine defaults and fits values through those descriptors (with explicit exceptions for retired DIGITAL/FM4 compatibility). Assigning Rings descriptors without a deliberate legacy/default policy can reinterpret or clamp values that were previously held under the reserved engine descriptor.
- track_t also keeps pe_old[8] while an engine switch fades. A future Rings part-level switch must define when the new Rings parameter snapshot becomes authoritative; it must not let legacy per-voice fade logic render Rings through engine_t.
- Engine ID 15 currently resolves to ENG_RESERVED. Keep it hidden until a dedicated part-level dispatch and explicit preset/project compatibility policy are ready.

Consequences for the proposal:

1. Treat modulation-matrix destinations E1..E8 as part of the public Rings control schema. Decide whether MODEL and POLY are modulatable; if yes, define safe discrete enum stepping and block-boundary application. If no, the modulation UI/runtime needs an explicit exclusion rather than silently accepting a destination that cannot affect the DSP safely.
2. Define load defaults and migration for Rings projects/presets before changing the engine descriptor. Test round trips and old-project loads, including motion records targeting each E slot.
3. Do not claim the existing P_E0..P_E7 layout is compatibility-safe merely because it does not move parameter IDs. The IDs are stable, but their meanings, ranges, defaults and modulation behaviour are engine-specific.
## Compatibility and implementation gates

1. Confirm E6/E7 native ranges/defaults and the fixed performance flag/chord policy with Chat 1 (DSP) and the upstream pinned Rings source.
2. Confirm project/preset loading, round-trip behaviour, and modulation-matrix semantics for every E1..E8 destination, including discrete MODEL/POLY behaviour and explicit migration/default handling.
3. Add Rings-specific `param_desc_t` descriptors, including model/polyphony enum labels and model-aware edit labels, only after agreement.
4. Implement a pure no-storage typed conversion helper. Test all five model IDs, all three polyphony choices, patch endpoint conversions, invalid values, and Track 2 DRUM isolation.
5. Only then prototype the CPU1 part-level dispatch behind a disabled gate. Do not add static buffers or enlarge stack arrays; current combined target memory margins are very narrow.
6. Keep engine ID 15 out of generic `ENGINE_ORDER`; the dedicated part-level path must bypass legacy per-voice allocation/render for Track 1.

## Review requests

- Chat 1: confirm the five model enum order, E6/E7 interpretation and ranges, performance flag defaults, and the Rings chord policy.
- Chat 2: confirm the existing `P_E0..P_E7` storage and modulation-matrix compatibility implications; no producer code change requested.
- User: approve or revise the proposed eight-slot layout before UI/preset implementation.

No production source, project format, engine registration or audio routing is changed by this proposal.
