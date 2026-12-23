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
- `performance.internal_exciter=1` is recommended for the self-excited instrument. `internal_strum=0` and `internal_note=0` remain reserved; the pinned renderer does not read them.
- `performance.chord=0` is recommended (OCT); values 0..10 select the pinned Quantized Sympathetic String chord table only. Keep it Rings-owned if exposed; do not reuse FM-1 `P_CHRD`.
- `performance.tonic` and `performance.fm`: proposed E6/E7 source, but ranges, defaults and any relation to `P_ROOT` remain open. Do not double-apply `P_ROOT` or `P_TRANS`.

## DSP-owner review received (2026-12-23)

Chat 1 reviewed the proposal against pinned upstream Rings submodule commit `08460a69a7e1f7a81c5a2abcc7189c9a6b7208d` and supplied these source-grounded clarifications:

- **MODEL order confirmed:** 0 Modal; 1 Sympathetic String; 2 String (product label Inharmonic String); 3 FM Voice; 4 Quantized Sympathetic String. No FM6 relationship.
- **TONIC and FM units confirmed:** both are additive semitone offsets in `note + tonic + fm`, not Hz or normalised values. The DSP defines no product UI min/max. Recommend neutral default 0 for each. Product range and stored-value conversion remain a UI/preset-owner decision; do not invent them. Adapter must reject values outside the eventual documented bounds.
- **Performance flags:** block-level `strum=0`; owner-addressed NOTE_ON/strum transitions are authoritative. Recommend `internal_exciter=1` for this self-excited instrument. `internal_strum=0` and `internal_note=0` remain reserved because the pinned renderer does not read them.
- **CHORD:** integer index 0..10 into the Quantized Sympathetic String chord table only; index 0 is OCT. Recommend default 0. Keep as a Rings-owned selector if exposed; do not alias legacy FM-1 `P_CHRD`.
- **Review status:** Chat 1's DSP semantics review is ACKNOWLEDGED. The E0..E5 proposal is DSP-compatible. Chat 2's preset/project and modulation-matrix review remains OPEN; no descriptor or production adapter implementation is authorized by this review alone.

### Revised performance-state defaults (proposal)

| Field | Proposed base value | Notes |
|---|---:|---|
| `strum` | 0 | Triggers come from owner-addressed events. |
| `internal_exciter` | 1 | Self-excited Rings instrument path. |
| `internal_strum` | 0 | Reserved / unused by pinned renderer. |
| `internal_note` | 0 | Reserved / unused by pinned renderer. |
| `tonic` | 0 semitones | Neutral; product range still open. |
| `fm` | 0 semitones | Neutral; product range still open. |
| `chord` | 0 | OCT voicing; relevant only to Quantized Sympathetic String. |

## Additional modulation-matrix source audit (2026-12-23)

`mod.c` confirms E1..E8 are generic per-block parameter destinations, not note-rate controls. `mod_begin(t)` computes each destination from the saved base value plus its modulation offset, clamps to the selected engine descriptor's min/max, and writes the temporary result into `t->p`; `mod_end(t)` restores the stored base values after the part block. For engine slots, the descriptor is taken from `ENGINES[t->engine]->edit[]`.

Implications for the proposed enum slots:

- If MODEL is 0..4 and POLY is 0..2, the modulation engine writes integer values clamped to those exact bounds. It does not call the UI enum-step helper, but every integer in those contiguous ranges is a valid declared enum value. Therefore modulation can select any legal model/polyphony value at the part-block boundary; it cannot generate an out-of-range enum value if descriptors are correct.
- The adapter must snapshot the modulated `t->p[]` values after `mod_begin()` and apply model/polyphony changes only once at the block boundary. It must not change model or polyphony from inside the 24-frame DSP chunk loop.
- The Rings adapter must call `mod_end()` exactly once after the block, including deterministic failure/silence and no-effect-tail exits. The existing `mix_rings_stereo_effects()` helper already closes the modulation tick on its continuation and stop paths; a special `mix_part()` branch must not close it a second time.
- If product policy decides MODEL or POLY must not be modulatable, the generic E1..E8 destination table and modulation UI need an explicit Rings-specific exclusion; simply ignoring a destination after `mod_begin()` would be misleading because the matrix would appear to work while the DSP state did not follow.
- Existing `ENG_RESERVED` edit descriptors are zero-range placeholders, so the current Rings ID 15 cannot meaningfully modulate its engine slots today. The above behaviour applies only after a deliberate Rings descriptor/schema and project/preset migration are approved.

Chat 2's compatibility review is received and acknowledged (2026-12-23). The review confirms that existing parameter IDs and record shapes remain stable, but engine-specific descriptors change fitting, defaults and interpretation; therefore the proposal is not automatically backward-compatible. E1..E8 remain generic per-block modulation destinations. MODEL (0..4) and POLY (0..2) are technically safe stepped destinations only if product policy explicitly approves them; the adapter must snapshot after mod_begin() and apply at the part-block boundary through the dedicated Rings API. Otherwise exclude them explicitly from both matrix UI and runtime. E2..E5 can use 0..127 mapped to [0,1]. E6/E7 are signed additive semitone offsets with neutral zero, but product bounds/scaling remain undefined and must not be guessed.

For legacy engine-15 projects/presets predating the Rings schema, the compatibility recommendation is an explicit schema version/migration that initialises E0..E7 to documented Rings defaults rather than interpreting dormant reserved-slot bytes as intentional Rings settings. Existing E1..E8 motion records must be deliberately cleared/neutralised during migration or preserved under an explicitly approved mapping; never silently activate dormant automation as new Rings controls. Add old-project, old-preset, per-E-slot motion and load/save round-trip tests. Preserve all non-Rings engine E-slot behaviour. Retired IDs 1 and 12 remain silent and unmapped.

This resolves Chat 2's owner review request, not the product decisions or migration implementation.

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

1. Choose and document bounded product UI/storage ranges and conversions for E6/E7; DSP units and neutral defaults are now confirmed by Chat 1.
2. **Chat 2 compatibility review RESOLVED; product policy/migration implementation OPEN.** Obtain approval for whether MODEL/POLY are modulatable, choose the explicit old engine-15 project/preset default and dormant-motion migration policy, then add load/round-trip/motion tests before changing descriptors.
3. Add Rings-specific `param_desc_t` descriptors, including model/polyphony enum labels and model-aware edit labels, only after agreement.
4. Implement a pure no-storage typed conversion helper. Test all five model IDs, all three polyphony choices, patch endpoint conversions, invalid values, and Track 2 DRUM isolation.
5. Only then prototype the CPU1 part-level dispatch behind a disabled gate. Do not add static buffers or enlarge stack arrays; current combined target memory margins are very narrow.
6. Keep engine ID 15 out of generic `ENGINE_ORDER`; the dedicated part-level path must bypass legacy per-voice allocation/render for Track 1.

## Review requests

- Chat 1: DSP review received; model order, E6/E7 units, neutral defaults, performance flag recommendations and chord semantics are documented above.
- Chat 2: compatibility review received and acknowledged. No producer code change requested. Product approval of MODEL/POLY modulation, E6/E7 bounds, and legacy migration/default policy remains open.
- User: approve or revise the proposed eight-slot layout before UI/preset implementation.

No production source, project format, engine registration or audio routing is changed by this proposal.


## User-approved provisional baseline (2026-12-24)

The product owner approved this provisional baseline for the Rings track:

- STRUCT, BRITE, DAMP and POS each default to 0.5. Stored E2..E5 values remain 0..127 and map linearly to [0,1]; the default raw value is the documented midpoint (64), whose exact normalised result is 64/127.
- Performance base state: `strum=0`, `internal_exciter=1`, `internal_strum=0`, `internal_note=0`, `tonic=0`, `fm=0`, `chord=0` (OCT).
- Marbles X1/X2 pitch span defaults to ±12 semitones around the generated base note; keep the producer's existing configurability. This is a note-event pitch span, not an E6/E7 range.

This approval does **not** define E6 TONIC/E7 FM non-neutral bounds or scaling, does not approve MODEL/POLY modulation, and does not decide legacy engine-15 project/preset/motion migration. Do not infer those decisions from the approved defaults. Keep the legacy migration gate closed until its policy and regression tests are approved. No production descriptors, UI, preset loader or audio dispatch are changed by this approval record alone.
