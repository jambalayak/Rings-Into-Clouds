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

## Legacy storage that must not be confused with the arrangement

`chain_config_t` is the frozen four-lane FUN10 representation (84 bytes), not the desired native representation. Its rows contain four project-slot selectors and one repeat count. The conversion helpers in `core.h` map only project Track 1 to Rings and Track 4 to Drums.

`chain_pattern_t` in `song_chain.c` also holds the contents of each of the four source slots: per-track 64-step patterns, sequence timing, quantization, and motion automation. These source-slot performances are distinct from the 16-row arrangement. Persisting only the row list would therefore not preserve the complete song-chain feature.

The legacy FUN10 path also supports older chain representations (FUN6..FUN9 conversion). Those compatibility paths are not part of the desired clean-break native format and must not be carried forward as import behavior.

## Native format requirements

The current native project bundle has five required sections (Rings, Marbles, Clouds, Drums, Global) and does not include song-chain state. Do not switch project save/load, autosave, or boot restore to that bundle until song-chain persistence is specified and tested.

A complete native design must decide and document:
1. Whether song-chain arrangement and its four source-slot performances are stored in a dedicated Song section or whether source slots become independently stored native projects referenced by the arrangement.
2. The stable field-wise representation for the two live row slots and repeat count, including validation of count, slot values, and repeat values.
3. How all four source-slot Rings/Drums patterns, their sequence timing/quantization, and motion automation are persisted without retaining retired Track 2/3 data.
4. How references to missing/erased source slots are handled, and how save/load remains failure-atomic.
5. The section and envelope versioning, maximum encoded size, flash-slot capacity, and round-trip/malformed-input tests.

Do not serialize native C structs, pointers, padding, legacy four-lane rows, or transient ISR state. Do not discard chain source-slot data or silently reset arrangements during native project migration.

## Required acceptance tests

- Round-trip all 16 rows, both live lanes, silent slots, and repeat values 1 and 16.
- Reject count > 16, slot > 4, repeat 0 or > 16, duplicate/malformed section records, truncation, and CRC errors without mutating destination state.
- Round-trip every source-slot Rings/Drums step, timing, quantization, and motion event.
- Prove retired project Tracks 2/3 are neither serialized nor restored as live lanes.
- Verify save, load, rename, erase, autosave, and boot restore preserve the arrangement and all source-slot performance data.
