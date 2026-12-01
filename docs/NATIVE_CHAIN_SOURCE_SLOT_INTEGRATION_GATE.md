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


## Runtime adapter constraints confirmed from the current firmware (Dec 1)

The destination is the existing `chain_pattern_t` in `song_chain.c`, not a new serialized structure. Its arrays remain indexed by frozen project tracks 0 (Rings) and 3 (Drums), even though the runtime arrangement has two lanes.

### Step conversion

The native sequence and drum step records each contain the same logical eleven fields as runtime `step_t`, but their velocity/accent member names differ. Conversion must assign fields explicitly for all 64 steps:

- `note[4]`, `n`, `time`, and `flags` retain their values.
- native `velocity` becomes runtime `vel`.
- `hit` is copied for both records (Rings validation requires it to be zero).
- native `accent` becomes runtime `acc`.
- `probability` is copied unchanged; runtime uses 0 for legacy 100%, 1..100 for chance, 101 for never, and 102..112 for the eleven sequence conditions.

Do not copy either native step array wholesale into `step_t[]`: the field layout is similar but the velocity/accent names differ, and explicit assignments make the mapping auditable. Do not run the legacy FUN `proj_steps()` as a substitute for native validation; the native codecs must reject malformed source records before conversion.

### Timing adapter validation

The native sequence codec now enforces the runtime division range directly (0..9); the boundary tests accept 9 and reject 10 and 31 for both Rings and Drums. The adapter must still reject (not clamp) any timing values outside these exact runtime ranges before conversion/publication:

| Field | Runtime parameter | Accepted range |
|---|---|---:|
| Length | `P_SLEN` | 1..64 |
| Division | `P_SDIV` | 0..9 (the ten `N_DIV` values) |
| Swing | `P_SSWING` | 0..100 |
| Gate | `P_SGATE` | 1..127 |
| Quantize | `P_SQNT` | 0 or 1 |

The four numeric values are stored in `chain_pattern_t.timing[project_track][0..3]` in LEN/DIV/SWING/GATE order. Quantize is stored separately in `qnt[project_track]`. The native timing validator's `division <= 31` is not sufficient for the firmware adapter; values 10..31 must fail preparation rather than being silently clamped by `param_fit()`.

### Motion adapter validation and filtering

The extractor already expands the compact native motion enable mask to runtime project-track bits 0 and 3 and rewrites event places to those tracks. The runtime adapter must additionally:

- preserve `param` including `MOTION_LOCK` and preserve the signed `int8_t` value;
- reject any masked parameter ID outside the runtime `P_COUNT` range before indexing descriptors;
- retain common parameter events only when their parameter is valid for the current runtime policy;
- apply the existing chain policy for engine-specific values: an event at or above `P_E0`, or in the retired DIGITAL operator range `P_FM1_ATK..P_FM4_LEVEL`, is discarded when its source instrument does not match the currently loaded instrument;
- never allow events for project tracks 1 or 2 into the staged cache.

The native motion codec validates part/step, duplicates, reserved values and signed value range, but it does not validate firmware parameter IDs. That remaining check belongs in the firmware adapter, before any parameter descriptor lookup.

### Publication boundary

The native song section is the authoritative two-lane arrangement. It must be converted into a temporary `chain_runtime_config_t` using `rings_slot` and `drums_slot` directly; it must not be reconstructed from legacy four-track FUN rows. Convert all rows and all referenced source patterns first. Only then, under the existing IRQ-excluded publication boundary, copy the staged cache/config and set `chain.armed` / `transport_req`. The currently loaded sound patches remain authoritative; the source slot's Rings, Clouds, Marbles, Drum kit, Global and mix sections are validated as part of the full bundle but are not applied by chain preparation.

## Production chain_prepare() audit (Dec 1 follow-up)

A direct inspection of the current `firmware/src/project.c::chain_prepare()` confirms the native helper is not wired in and identifies the exact unsafe publication order in the legacy path:

- It validates and reads referenced slots through `project_used()` / `proj_import()` (legacy FUN), then writes `chain.config` before the later per-slot imports have all succeeded.
- It writes each `chain.source[i]` in place while iterating source slots. A later slot import failure can therefore leave the previously prepared cache/config partially replaced.
- It copies legacy `p->t[project_track].step` arrays and runs `proj_steps()`; it clamps all four timing values with `clamp(...TP[].min, TP[].max)` instead of rejecting invalid native values.
- It copies source motion then removes events for non-live tracks. Its engine-specific filter compares the source slot's `p->t[owner].engine` with the current `trk[owner].eng_req`; the native path must instead validate the masked parameter ID first and apply ownership against the currently loaded Rings/Drums instrument, without importing source sound patches.
- Only after these in-place writes does it call `RING_PUBLISH()`, set `chain.armed`, and set `transport_req`. The new path must instead build a complete temporary `chain_runtime_config_t` and all four converted `chain_pattern_t` entries, validate every source/row, and copy them together at this boundary. Any failure must leave the prior cache/config unchanged and both request flags clear.

The parameter descriptor lookup `param_desc_of(engine, id)` is a file-local static function in `params.c`; it indexes `TP[id]` for common parameters and `ENGINES[engine]->edit[id - P_E0]` for engine parameters. A native adapter placed in the same firmware translation unit can call it only after checking the masked ID is below `P_COUNT`. For engine-specific IDs, resolve the descriptor using the *currently loaded* track engine (`trk[project_track].eng_req`), never a source-slot engine field. The current runtime's `motion_param()` accepts a broader set of IDs than the native chain adapter should blindly trust, so the adapter must also explicitly enforce the sound-parameter eligibility policy and reject malformed IDs before any descriptor access.

## Fresh verification and remaining adapter gates (Dec 1, run 46573975137)

The follow-up CI run completed. The native codec focused tests, linked Rings/Clouds ABI and lifecycle tests, rate/FIR pipeline, firmware build, and lean target diagnostic all passed. The host regression suite still exits non-zero on exactly the two outstanding FM6 UI assertions recorded in the project status. The linked Rings/Clouds memory diagnostic remains blocked: image 581,932 bytes exceeds the app slot by 368 bytes, and POOL free space is 6,784 bytes against the 8,192-byte minimum. RAM data+bss is 58,400/73,728 bytes. This diagnostic is not a release image and no audio routing gate is lifted.

### Additional code-level constraints confirmed during adapter review

- The live chain_prepare() is in firmware/src/project.c (not song_chain.c). It currently reads legacy proj_slot[] via project_used() / proj_import() and immediately writes chain.config before converting source patterns. It then writes chain.source[i] in place. The native replacement must stage the entire arrangement and all four possible source records separately before entering the existing RING_PUBLISH() boundary.
- st_load() is a file-local function in storage.c; it returns the exact stored byte length, or -1 on missing/oversize/read failure. The native read callback must require exactly RIC_PROJECT_BUNDLE_SIZE, not merely a nonnegative return, so empty and legacy FUN objects are rejected.
- P_COUNT, P_E0, and the parameter enum are declared in core.h; there is no params.h in this tree. param_desc_of(engine,id) is file-local in params.c and indexes TP[id] or ENGINES[engine]->edit[id-P_E0]. The adapter must first mask MOTION_LOCK, reject id >= P_COUNT, and establish the ID is an eligible sound parameter before calling it. It must also validate eng_req < NENGINES before resolving an engine descriptor; eng_idx() silently maps an invalid engine to engine 0 and is not a validation substitute.
- motion_param() is file-local in motion.c; its accepted sound-parameter policy currently includes the common sound ranges, the retired FM operator parameter range, drum lane levels, insert controls, and engine parameters. The native adapter should mirror or expose this predicate rather than duplicate an incomplete range list. Parameter values must be checked against the descriptor for the currently loaded track engine, not the engine stored in the source slot. Events in retired FM operator parameter space remain subject to the existing instrument-mismatch discard policy.
- track_t.eng_req is the UI-requested engine and track_t.engine is the currently rendered engine. The established chain policy compares source instrument identity with the current requested instrument; the native adapter must not accidentally validate against the source slot's sound patch or change the active instrument.
- HALF_FRAMES is 128 in this branch. The earlier 2.9 ms budget must be treated as a timing target to measure, not as measured performance.

No runtime adapter or production chain path was changed by this review. The native helper remains staging-only; production chain preparation remains legacy FUN until the complete replacement passes the stated failure-atomicity, timing, motion, memory and target tests.
### Runtime step conversion contract confirmed from current codecs

- `ric_sequence_step_t` and the drum step codec both carry 11 semantic bytes in the order `note[4], n, time, flags, velocity, hit, accent, probability`; the runtime `step_t` carries `note[4], n, time, flags, vel, hit, acc, probability`. Conversion is field-wise: `velocity -> vel`, `accent -> acc`; do not `memcpy` between the different C struct types even if their byte extents match.
- The Rings codec validates all 64 Rings steps with `hit == 0` and `accent == 0`; the drum codec validates drum hit/accent semantics. Preserve all fields and all 64 steps. Do not run legacy `proj_steps()` normalization on native source data unless its exact transformations are proven to preserve native semantics.
- Both native timing tuples are already validated to LEN 1..64, DIV 0..9, SWING 0..100, GATE 1..127, and QUANTIZE 0/1 by `ric_sequence_project_valid()`. The runtime conversion should still copy each field explicitly to project tracks 0 and 3 and set `qnt[0]` / `qnt[3]`; it must not use the old four-track `P_SLEN + j` clamp loop.
- Native motion eligibility mirrors `motion_param()` in motion.c: `id <= P_REL`, `P_ED_FLT..P_LD_AMP`, `P_DIST..P_REV`, `P_GLIDE`, `P_PAN`, `P_DETUNE`, `P_FM1_ATK..P_FM4_LEVEL`, `P_LN0..P_LN7`, `P_SPRD`, `P_ITYPE..P_IMIX`, or `id >= P_E0`, with `id < P_COUNT` required first. This policy intentionally includes retired FX-send IDs and FM6 operator IDs because the common serialized parameter namespace still reserves them; source-to-current-instrument applicability is a separate filtering decision.
- For each retained event, resolve `param_desc_of(current_track->eng_req, id)` only after validating `eng_req < NENGINES`, `id < P_COUNT`, and motion eligibility. Reject values outside the descriptor range or the motion int8 range [-64,127]; never clamp malformed native motion. Preserve `MOTION_LOCK` and the signed value. Engine-specific IDs (id >= P_E0) and retired FM6 operator IDs are discarded when the source instrument differs from the currently requested instrument, matching the current chain policy without importing any source-slot sound patch.
- The helper `ric_native_chain_source_extract()` currently performs only codec validation and part remapping. It does not perform these runtime step/timing/motion conversions or firmware descriptor checks. Keep this explicit distinction in tests and status reports.

## Source staging and publication memory plan (Dec 1 follow-up)

The earlier concern that native chain preparation necessarily needs a second full runtime cache is avoidable. The current linked-DSP diagnostic reports .data + .bss at 58,400 / 73,728 bytes (15,328 bytes free), separately from POOL at 361,856 / 368,640 bytes (6,784 bytes free). Do not allocate another runtime-sized chain_pattern_t[4] bank in POOL.

The existing ric_native_chain_source_t has a bounded layout:

- Rings steps: 64 x 11 = 704 bytes.
- Drums steps: 64 x 11 = 704 bytes.
- Two timing records: 2 x 10 = 20 bytes.
- Native motion state: 2 header bytes + 128 x 3 = 386 bytes.
- Total: 1,814 bytes per source; four source slots require 7,256 bytes before any target-specific alignment.

A four-source native staging array in ordinary .bss would therefore leave approximately 8,072 bytes of the current 15,328-byte .data + .bss headroom. This is a candidate allocation, not yet a measured target-link result; confirm its actual section placement and the resulting stack/RAM margin in CI before accepting it. Keep the bundle decode workspace and encoded envelope in their existing .pool allocations and reuse them sequentially for each referenced slot.

A safe no-second-runtime-bank sequence is possible because chain_prepare() runs only while transport is stopped and publishes the start request after its cache writes:

1. Validate the native Song arrangement and derive a temporary chain_runtime_config_t.
2. Load each distinct referenced source slot exactly once into the four-entry ric_native_chain_source_t staging array. Require st_load() to return exactly RIC_PROJECT_BUNDLE_SIZE; validate the complete eight-section envelope and extract only the playback fields.
3. Preflight every staged source completely: all 64 steps are already codec-validated; recheck the two timing tuples against runtime descriptors; validate every motion ID before descriptor access; validate parameter value ranges against the currently requested track engine; apply the fixed Rings/Drums source-instrument ownership filter; and validate every place, count and enable bit. No live cache bytes are changed in this phase.
4. Once all possible failures have been ruled out, perform a deterministic field-wise conversion from the four staged native sources directly into the existing chain.source[4] cache. This conversion must contain no storage reads, descriptor lookups that can fail, allocation, or other fallible operations.
5. Convert all native arrangement rows into the temporary runtime config, then issue RING_PUBLISH() and set chain.armed and transport_req last. RING_PUBLISH() is a compiler memory barrier, not an IRQ-disable primitive. The safety argument is that chain_prepare() rejects a busy transport and the ISR must not consume the newly written cache until the final start request is published. Verify this consumer ordering in the final integration test.

This approach preserves the old cache/config on any flash, envelope, codec, timing or motion-validation failure, while avoiding a second full runtime cache. It is still a design plan: no production chain runtime conversion or native slot callback has been connected by this documentation update. The production project-slot format remains legacy FUN until the separate persistence migration gate is completed.


## Runtime field-conversion adapter (Dec 1 implementation)

Added `firmware/src/native_chain_runtime_adapter.h` and `tests/native_chain_runtime_adapter_test.c`, wired into `tests/run_tests.sh`.

The adapter now provides a bounded preflight plus deterministic conversion primitive:

- Preflight validates both timing tuples against LEN 1..64, DIV 0..9, SWING 0..100, GATE 1..127 and quantize 0/1; no clamping is performed.
- It validates all 64 Rings and Drums step fields before destination writes.
- It validates motion ownership (runtime project tracks 0 and 3), value lower bound, enable mask and capacity. A caller-supplied motion policy returns retain / valid-but-inapplicable / reject, allowing descriptor and current-instrument checks to remain firmware-owned.
- Retained motion preserves the lock bit, signed value and remapped place. The staged `motion_store_t` is assigned only after the complete preflight succeeds.
- Conversion maps every step field explicitly, including native velocity -> runtime `vel` and accent -> runtime `acc`; it maps timing and quantize into the frozen project track slots supplied by the caller.
- The conversion function has no failure path and performs no I/O or callbacks, so a caller can preflight all source slots before writing the existing cache.

CI run `46582227703` has passed the firmware build and focused native-project host-test step, which includes this new adapter test. The full host regression suite is still running at the time of this update.

This adapter is not yet connected to production `chain_prepare()`: production project slots still use FUN persistence, and the native slot callback, firmware descriptor policy, all-source preflight orchestration and atomic runtime publication remain gated. No claim is made that the chain playback path now reads native slots.


## All-source preflight implementation (Dec 1 follow-up)

The runtime adapter now includes an all-source preflight and a combined, non-publishing preparation boundary:

- `ric_native_chain_sources_preflight()` derives the exact distinct A-D source mask from the native Song arrangement, requires the loaded mask to match exactly, and preflights every referenced source before any runtime cache is touched.
- `ric_native_chain_song_to_runtime()` stages the native two-lane arrangement and converts it to the frozen `chain_live_row_t` representation. Invalid arrangements leave the caller's count and rows unchanged.
- `ric_native_chain_sources_prepare()` composes exact-size slot loading, all-source motion/step/timing preflight, and arrangement conversion. Count, rows and loaded mask are published to the caller only after all stages succeed. Partial native staging remains disposable on failure.
- Motion filtering is now compacted in-place in each disposable `ric_native_chain_source_t` after its complete preflight succeeds. This avoids allocating four additional 388-byte runtime motion records beside the four-source staging array. The final runtime motion conversion is field-wise and deterministic.
- The source-store regression now exercises the combined preparation boundary, including unique-slot loading and the two-lane row mapping.

The combined helper is still a staging seam, not production chain playback. It is not called by `chain_prepare()`; project flash slots still contain the legacy FUN record, and production persistence migration, target RAM/stack measurement of the four-source staging array, and final transport-consumer publication proof remain outstanding. The existing playback cache is not written by any of these helpers.


The firmware-side current-instrument motion policy is now present in `project.c` as `project_native_chain_motion_policy()`. It rejects invalid/masked IDs before descriptor access, applies the existing `motion_param()` eligibility policy, drops retired FM6 operator automation, validates engine indices before engine-specific descriptor lookup, and rejects values outside the current descriptor range. It is intentionally not called from legacy `chain_prepare()`; the source loader and production persistence migration must be switched together.
