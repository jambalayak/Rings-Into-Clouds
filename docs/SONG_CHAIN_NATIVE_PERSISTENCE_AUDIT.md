# Song-chain native persistence audit

Status: implementation gate; no live persistence changes made by this audit.

## Runtime representation

The song-chain implementation is in `firmware/src/song_chain.c`; the shared types are in `firmware/src/core.h`.

- The runtime chain has at most 16 rows (`CHAIN_ROWS`).
- Each runtime row has exactly two slots: Rings and Drums, plus a repeat count.
- A slot value is 0..3 (project slots A..D), or 4 (`CHAIN_SILENT`).
- Repeat count is 1..16.
- The runtime config has a count byte, three reserved bytes, and 16 `chain_live_row_t` values. The native codec must serialize fields explicitly; it must not persist this C struct or its padding.
- The live section clock is Rings when its slot is active, otherwise Drums when active, otherwise Rings as the silent-section timing reference.
- Rows for retired project Tracks 2 and 3 are not part of the live runtime arrangement.

## How source-slot performance data is owned

The four song source slots are the four independently saved project slots (A..D). They are not embedded in the arrangement record.

`chain_prepare()` validates the arrangement, checks that every referenced project slot exists, and loads the referenced slot's live Rings and Drums steps, timing, quantization, and applicable motion into the RAM-only `chain.source[slot]` cache. It filters motion to the two live project tracks and excludes engine-specific motion that does not match the currently loaded instrument.

Therefore, a complete native migration must do both:
1. Persist the two-lane arrangement in each project's native state.
2. Ensure each of the four project slots independently persists its Rings/Drums performance state and motion data, so the arrangement's references still resolve after reboot.

The RAM-only `chain_pattern_t` cache is transient playback preparation state; it should be rebuilt by `chain_prepare()`, not serialized as a second copy of the source projects.

## Legacy representation and conversion

`chain_config_t` is the frozen four-lane FUN10 representation (84 bytes), not the desired native representation. Its rows contain four project-slot selectors and one repeat count. The conversion helpers in `core.h` map only project Track 1 to Rings and Track 4 to Drums.

The legacy FUN10 path also supports older chain representations (FUN6..FUN9 conversion). Those compatibility paths are not part of the desired clean-break native format and must not be carried forward as import behavior.

## Native format requirements

The native project bundle now has six required sections (Rings, Marbles, Clouds, Drums, Global, Song). The fixed-size Song section is integrated into bundle encode/decode and slot-store validation. Do not switch project save/load, autosave, or boot restore to that bundle until live chain capture/apply and all four referenced source slots are preserved and tested.

The native Song section should encode the live arrangement field-by-field:
- one count byte (0..16);
- up to 16 rows, each containing Rings slot (0..4), Drums slot (0..4), and repeat count (1..16).

Do not encode retired project Tracks 2/3. Do not serialize native C structs, pointers, padding, legacy four-lane rows, the RAM-only `chain.source` cache, or transient ISR state.

A complete migration must also ensure each native project slot preserves the source data used by `chain_prepare()`: the Rings patch/performance, Drums kit/pattern, both tracks' sequence timing and quantization, and live-track motion automation. Missing or erased referenced slots must be reported before arming the chain; they must never be silently replaced with empty patterns.

## Required acceptance tests

- Round-trip all 16 arrangement rows, both live lanes, silent slots, and repeat values 1 and 16.
- Reject count > 16, slot > 4, repeat 0 or > 16, duplicate/malformed section records, truncation, and CRC errors without mutating destination state.
- Round-trip all four native project slots' Rings/Drums steps, timing, quantization, and applicable motion events.
- Verify `chain_prepare()` rebuilds its RAM cache from the correct referenced native project slots and rejects missing slots before arming.
- Prove retired project Tracks 2/3 are neither serialized nor restored as live lanes.
- Verify save, load, rename, erase, autosave, and boot restore preserve the arrangement and all source-slot performance data.

## First native codec implementation

`firmware/src/song_chain_project_codec.h` defines a field-wise arrangement codec. Its version-1 Song section is fixed at 49 bytes: one count byte followed by three bytes per used row (Rings slot, Drums slot, repeat), with unused bytes required to be zero. It validates count 0..16, slot values 0..4 and repeat values
1..16. Decode stages and validates all rows before publishing the destination,
and clears unused rows deterministically.

`tests/song_chain_project_codec_test.c` covers a full 16-row round trip,
silent slots, repeat values 1..16, empty arrangements, truncation, invalid
count/slot/repeat values, insufficient output capacity, and destination
failure-atomicity. The test is registered in `tests/run_tests.sh`.

The arrangement codec is now integrated as required section ID 6 in the six-section bundle and the fixed-size native project slot-store validator. Bundle size is 1002 bytes. The firmware-facing live capture bridge now maps the current two-lane arrangement from the sequencer's chain configuration into the native Song state. Runtime apply deliberately rejects non-empty arrangements until source-slot existence checks and playback-cache rebuilding can be performed atomically. Project save/load, autosave and boot restore remain on the legacy path.
Do not treat native song-chain persistence as complete until that integration
and the four referenced project slots' native performance data are verified.


## Source-slot payload completeness audit (Dec 1 follow-up)

The current six-section native bundle is **not yet a complete chain source-slot format**. A source-slot audit against `chain_prepare()`, `chain_pattern_t`, `step_t` and `motion_store_t` found these exact gaps:

| Runtime data consumed by `chain_prepare()` | Current native storage | Status |
|---|---|---|
| Rings patch/model/polyphony/bypass | Rings section, 19 bytes | Present |
| Rings 64-step note/performance pattern | No section | Missing |
| Drums kit, lane levels and 64-step hit pattern | Drums section, 720 bytes | Present |
| Rings and Drums sequence timing (LEN, DIV, SWING, GATE) | No section | Missing |
| Rings and Drums quantization (P_SQNT) | No section | Missing |
| Live-track automation and parameter locks | No section | Missing |
| Clouds and Marbles module settings | Their own sections | Present, but not source-cache data |
| Prepared `chain.source[4]` cache | RAM-only | Correctly transient; rebuild it |

The current Rings section stores only the four resonator floats, model, polyphony and bypass. It does not store the Rings `step_t[64]` pattern. The Drums section stores its complete 64-step grid, but neither track's four sequence-timing parameters or quantization flag are stored. The current bundle has no motion section, although the runtime chain cache copies each source project's motion and filters it to the two live tracks.

### Required next schema increment

Add two required, field-wise sections before native source-slot loading is enabled:

- **Section 7 — Sequencing (722 bytes):** 64 Rings steps × 11 bytes (four note bytes, note count, time, flags, velocity, hit, accent, probability); then four signed 16-bit timing values for Rings (LEN, DIV, SWING, GATE), four for Drums, and one quantization flag per live part. The Drums steps remain in section 4 and are not duplicated.
- **Section 8 — Motion (388 bytes):** count, two-bit live-part enable mask, two zero reserved bytes, and 128 fixed three-byte events. Each event stores a remapped live-part/step place byte (live part 0=Rings, 1=Drums; low six bits are step), parameter ID with the lock bit, and signed value. Unused records must be all zero. The codec must reject retired-track references, duplicate (part, step, parameter) records, invalid values, and nonzero reserved/unused bytes.

The section 7 timing values are stored as signed 16-bit fields and validated against the authoritative `TP[P_SLEN..P_SGATE]` descriptors at the firmware adapter boundary; DIV is an enum and must be range-checked against the firmware's `N_DIV` value, not guessed by the standalone codec. Quantization is a strict 0/1 flag. Step fields use the same semantic constraints as the existing Drums step codec, with the Rings pattern requiring no duplicated drum lane-hit semantics at apply time.

With sections 7 and 8, the envelope becomes 2,128 bytes: current 1,002-byte envelope + 8-byte Sequencing header + 722 bytes + 8-byte Motion header + 388 bytes. This remains below the existing 3,840-byte flash object payload. The six-section experimental format must not be treated as a shipped compatibility target; all eight required sections should be introduced as one coordinated schema update, with matching bundle, section-validator, slot-store, docs and tests.

### Chain preparation safety requirements for native slots

Native source-slot loading must stage and validate every distinct referenced A–D slot before publishing any part of `chain.source[]`. For each slot, decode its complete native bundle, extract Rings steps, Drums steps, both timing tuples, both quantization flags and live motion, and only then copy into the transient cache. Keep the current filter that excludes engine-specific motion if the source project's instrument engine does not match the currently loaded instrument. Missing, corrupt or unsupported source slots must fail before `chain.armed` or `transport_req` is set. Do not partially overwrite a previously prepared cache on a failed attempt.

The source slot's native Rings sound patch is not switched by chain playback: the current runtime design keeps the current instruments and only loads pattern/timing/motion. The native source bundle still contains its sound state for ordinary project recall; chain preparation must intentionally extract only the performance fields described above.


### Standalone performance codec progress

Two additional field-wise codecs now exist, with focused host tests registered in `tests/run_tests.sh`:

- `firmware/src/sequence_project_codec.h` — fixed 722-byte candidate Section 7. It stores 64 Rings steps (11 bytes each), then both live parts' four timing values as signed 16-bit little-endian fields plus quantization and a zero reserved byte in the in-memory state. The wire record is 9 bytes per part. The division field is range-limited conservatively in the standalone codec; the firmware adapter must validate it against the authoritative `N_DIV` / `TP[P_SDIV]` descriptor.
- `firmware/src/motion_project_codec.h` — fixed 388-byte candidate Section 8. It stores a two-bit live-part mask and up to 128 three-byte events. The place byte uses live part 0/1 plus the six-bit step index; retired project Tracks 2/3 cannot be represented. Decode validates duplicate parameter records, values, reserved bytes and zero-filled unused event slots.

The corresponding tests are `tests/sequence_project_codec_test.c` and `tests/motion_project_codec_test.c`. They are registered but have not yet been executed in a verified CI run. These are standalone codec candidates only: Sections 7 and 8 are not yet part of `project_sections.h`, `project_bundle.h`, the slot-store envelope, or the live runtime adapters. The eight-section/2128-byte bundle now includes both candidate codecs; its runtime mapping and source-slot cache integration remain outstanding.


### Live performance bridge progress

`ric_project_runtime_capture_live()` now snapshots the Rings 64-step pattern, Rings/Drums LEN/DIV/SWING/GATE and quantization values, and the two-live-part motion events into Sections 7 and 8. It remaps legacy runtime track indices 0/3 to native live-part indices 0/1 and deliberately omits retired Tracks 2/3. `ric_project_runtime_apply_live()` prevalidates all sections, stops transport, restores old motion bases, then applies the Rings pattern, both timing tuples, quantization and remapped motion as one IRQ-excluded operation.

The live bridge still rejects non-empty Song arrangements. The next implementation must load each distinct referenced A–D slot from the native slot store, decode and validate its eight-section bundle into staging, and only then publish the prepared `chain.source[]` cache and arm playback. The actual project save/load/autosave/boot paths still use legacy FUN storage, so the new native slot-store helper remains a tested boundary rather than the active persistence path.
