# Native song-chain source-slot integration gate

Status: design/implementation gate. The native source-slot loader is not active.

## Confirmed current boundary

- The native project bundle is eight required sections (IDs 1–8), 2,128 bytes total.
- `project_slot_store.h` validates and decodes one exact native bundle through caller-supplied read/write callbacks. The flash payload limit is 3,840 bytes.
- The real firmware storage objects for project slots are `OBJ_PROJECT0 + slot`, with A/B atomic commits in `storage.c`.
- The current `chain_prepare()` in `project.c` still calls `project_used()`, `proj_import()`, and reads `.noinit` `proj_slot[]`. That is the legacy FUN path, not the native slot helper.
- Therefore, neither native source-slot loading nor native project save/load/autosave/boot migration is complete. Do not arm a native chain or claim persistence is complete until these are replaced and tested.

## Source extraction mapping

For each distinct referenced slot A–D, decode the complete `ric_project_bundle_state_t` into staging. Do not publish any `chain.source[]` member until every referenced slot has passed flash read, exact-length check, envelope CRC, required-section validation, and all eight section decoders.

Extract only performance data; chain playback intentionally keeps the currently loaded Rings and Drums instruments:

| Runtime cache destination | Native source |
|---|---|
| Rings steps, legacy runtime track 0 | `bundle.sequence.rings_step[64]` |
| Drums steps, legacy runtime track 3 | `bundle.drums.step[64]` |
| Rings timing LEN/DIV/SWING/GATE | `bundle.sequence.rings` |
| Drums timing LEN/DIV/SWING/GATE | `bundle.sequence.drums` |
| Rings quantization | `bundle.sequence.rings.quantize` |
| Drums quantization | `bundle.sequence.drums.quantize` |
| Two-part motion | `bundle.motion`, remapped live part 0→project track 0 and live part 1→project track 3 |

Map step fields explicitly: native `velocity`→runtime `vel`, `accent`→`acc`; copy note[4], n, time, flags, hit and probability field-wise. Do not use struct memcpy unless compile-time size/layout assertions prove exact compatibility; field-wise mapping is preferred.

Map native motion explicitly: low six bits of each event place are step 0–63; bit 6 is live part 0 (Rings) or 1 (Drums). Runtime project track indices are 0 and 3, so event places become `0<<6 | step` or `3<<6 | step`. The native enable mask is compact (`bit 0` Rings, `bit 1` Drums); the runtime `motion_store_t.on` mask must be expanded to project-track bits 0 and 3 (`bit 0` remains bit 0; `bit 1` shifts to bit 3). Preserve the parameter lock bit and signed value. Retain the current policy that drops engine-specific motion when its source instrument does not match the currently loaded instrument, but express that policy against native Rings/Drums ownership rather than retired four-track assumptions.

## Atomic preparation algorithm

1. Refuse if transport is busy or arrangement invalid/empty.
2. Derive the set of distinct non-silent A–D source slots referenced by all rows and both live lanes.
3. Read and decode each distinct slot into separate staging storage. A missing, legacy FUN, truncated, CRC-invalid, unsupported, or malformed slot is a hard failure.
4. Extract each slot's performance data into a separate staged `chain_pattern_t`. Validate timing against the firmware parameter descriptors and validate motion against current live-part and parameter rules.
5. Validate every row and staged source mapping again.
6. With audio excluded at the established publication boundary, copy the staged patterns and converted two-lane arrangement into the live chain cache/config.
7. Only after all publication succeeds may `chain.armed` and `transport_req` be set.

On any failure, leave the previous prepared cache/config unchanged and leave both `chain.armed` and `transport_req` clear. Never substitute an empty pattern for a missing source slot.

## Memory and flash constraints

- Keep large bundle and four-source staging buffers out of the audio stack; use bounded static `.pool` storage or a carefully reused single-slot staging buffer plus a separate staged cache.
- A full decoded bundle contains module settings that chain playback does not apply. Do not copy Rings, Clouds, Marbles, Global or Drum kit sound settings into the active instrument state during chain preparation.
- The A/B storage callback must use `st_load(OBJ_PROJECT0 + slot, ...)` and must return the exact native envelope length. It must not call legacy `proj_import()`.
- Do not share a staging buffer with autosave/editor transfer paths unless their main-loop exclusion is explicit.

### Measured-layout planning note (Dec 1 follow-up)

The compact one-slot extractor result is about 1,814 bytes: 64 Rings steps, 64 Drums performance steps, two timing tuples and up to 128 three-byte motion events. Four such results are about 7.3 KiB, substantially smaller than four full decoded project bundles. This makes a four-source staging array a plausible route to failure-atomic publication, but it is not yet approved for target use.

The current `ric_project_bundle_decode()` also allocates both a 2,112-byte payload array and a complete decoded bundle state as local variables. That is roughly 4.2 KiB of nested stack use before accounting for the caller. Do not call it from a deep UI/main-loop stack until this footprint is moved to explicit caller-owned/static scratch or proven safe against the target stack budget.

A caller-workspace alternative is now available: `ric_project_bundle_decode_scratch()` accepts a caller-owned payload buffer and disposable decoded state. `ric_project_slot_load_scratch()` wraps the exact-length flash read with that decoder. These functions deliberately do not promise destination preservation on failure; the caller must treat the decoded state as invalid unless the function returns success. The original failure-atomic decoder and slot helper remain available for non-constrained callers.

A lower-memory zero-copy variant is now also available: `ric_project_unpack_view()` validates the envelope CRC and returns a read-only pointer to its in-place payload; `ric_project_bundle_decode_view()` validates all section headers before decoding into disposable caller state; `ric_project_slot_load_view()` reads the exact-size envelope into one caller-owned 2,128-byte buffer and decodes from that buffer without a second 2,112-byte payload copy. The view is valid only while the encoded buffer remains unchanged. Its decoded state may be partially modified on failure and must be discarded. Unit fixtures now cover both workspace and zero-copy decode/load APIs.

This leaves the prospective chain preparation workspace to approximately one 2,128-byte encoded slot buffer, one decoded bundle state, and the four compact source records, plus the existing live chain cache. This is a substantially smaller and more defensible staging layout, but target linker/stack diagnostics are still required before allocating it in firmware.

The one-slot source extractor was also changed to validate all three relevant sections before touching its output, then write directly into caller-owned output. This removes its former approximately 1.8 KiB local staged record while retaining unchanged-output behavior for validation failures. Neither workspace API nor extractor is yet connected to `chain_prepare()`.

The last target diagnostic reported 15,424 bytes free in `.data + .bss` and 9,456 bytes free in POOL. A compact four-source staging array plus one bundle scratch may fit the former on paper, but padding, other static growth and stack use must be checked by a fresh target memory diagnostic. Do not assume the old margin is still available after adding it.

## Required tests before enabling the path

- Four native slots with different Rings and Drums patterns, timing, quantization and motion are extracted into the correct cache indices.
- Repeated references to one slot load it once and still resolve all rows.
- Silent lanes require no source-slot read.
- Missing, erased, legacy FUN, wrong-length, bad-CRC and malformed-section sources fail without changing the old cache.
- A failure in the last referenced slot leaves all earlier staged slots unpublished.
- Every motion place maps only to runtime tracks 0 or 3; retired tracks 1 and 2 cannot enter the cache.
- The chain does not change active Rings/Drums sound patches, Clouds settings, Marbles state or global mix.
- Chain preparation failure never sets `chain.armed` or `transport_req`.
- Run the complete host suite, target build and memory diagnostics after integration. Audio DSP routing remains separately gated.


## Field-wise source extractor added (Dec 1 follow-up)

`firmware/src/native_chain_source.h` now provides a pure, failure-atomic extractor for one already-decoded eight-section bundle. It copies only Rings steps, Drums steps, both timing/quantization tuples and live motion; it intentionally does not copy the Drums kit/lane settings or any Rings/Clouds/Marbles/global sound state. Motion places are remapped from native live-part 0/1 to the frozen runtime project-track indices 0/3, preserving lock bits and signed values. The compact native enable mask is also expanded to the runtime four-track mask (native `0b11` becomes runtime `0b1001`, `0x09`).

`tests/native_chain_source_test.c` exercises the extraction, last-step data, both timing tuples, motion lock/value preservation, Rings/Drums remapping and unchanged destination on malformed motion. It is registered in `tests/run_tests.sh`.

This is a tested-design seam, not yet the live `chain_prepare()` path. It handles one decoded source at a time and does not solve the all-slots atomic publication/memory budget. The live chain remains on legacy FUN until the complete source set can be staged or validated and published without partial cache mutation.

### All-source native staging helper added (Dec 1 follow-up)

`firmware/src/native_chain_source_store.h` adds `ric_native_chain_sources_load()`. It validates the native two-lane arrangement, derives the distinct non-silent A-D source mask, reads each required slot once through the native slot-store view loader, decodes the complete eight-section bundle, and extracts only its Rings/Drums performance data into caller-owned disposable staging. It leaves the live chain cache and arrangement entirely outside its write set. The caller may publish the complete staged set only after success; on failure it must discard the staging array. A successful `loaded_mask` identifies exactly the valid staging entries.

`tests/native_chain_source_store_test.c` covers distinct A-D sources, duplicate references loaded once, silent-lane handling, a missing final source, and the fact that the loader does not touch a separately held published-cache fixture. It is registered in `tests/run_tests.sh`. The fixture is authored but has not been run locally or by CI.

This helper does not yet perform the conversion into the existing `chain_pattern_t`, publish the two-lane runtime arrangement, validate timing against live parameter descriptors, filter instrument-specific motion against the currently loaded sound, or replace `chain_prepare()`. The live chain therefore still uses legacy FUN. No test execution or CI pass is claimed for this commit.
