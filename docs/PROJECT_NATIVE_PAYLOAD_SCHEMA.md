# Native project payload schema (draft contract)

Status: schema contract for implementation; not yet connected to live instrument state or project save/load.

## Envelope

The transport envelope is implemented in `firmware/src/project_native.h`:
- magic: `RICP` (little-endian integer `0x50434952`)
- version: 1
- header size: 16 bytes
- payload byte count: exact, excluding the envelope
- CRC-32/IEEE: over the first 12 header bytes followed by the complete payload
- reject wrong magic/version/header size, zero payload, truncation, trailing bytes, insufficient destination, or checksum mismatch before copying payload data.

## Payload: tagged sections

Payload is a sequence of little-endian section records. Every record has an 8-byte header followed by exactly `length` bytes:

| Offset | Width | Field |
|---:|---:|---|
| 0 | 2 | section ID |
| 2 | 2 | section schema version |
| 4 | 4 | section payload length |
| 8 | length | section data |

Section IDs:
- `0x0001` — Rings instrument state (required)
- `0x0002` — Marbles sequencing/randomness/modulation state (required)
- `0x0003` — Clouds processor state, including mode and freeze/buffer controls (required)
- `0x0004` — Drums kit, lane levels and patterns (required)
- `0x0005` — Global project state: project name, tempo, swing, clock source, master tuning and MIDI input routing (required)
- `0x0006` — Song arrangement: up to 16 two-lane Rings/Drums rows, slot references A–D or silent, and repeat counts (required)
- `0x0007` — Sequencing performance: 64 Rings steps, Rings/Drums timing tuples and quantization flags (required)
- `0x0008` — Motion: two-live-part automation and parameter locks (required)

Each known section begins at schema version 1. Section-specific field encoding must use explicit fixed-width little-endian integers or documented byte arrays; never persist native C structs, pointers, padding, enums without fixed widths, or compiler-dependent bitfields.

### Marbles section version 1 field layout

The current standalone Marbles control/generator codec is implemented in
`firmware/src/marbles_project_codec.h`. Its fixed payload is 88 bytes:

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 16 | Eight control values, unsigned 16-bit little-endian, in `marbles_control.h` enum order |
| 16 | 1 | Selected bank (0 CLOCK, 1 RANDOM) |
| 17 | 1 | Enabled flag (0 or 1) |
| 18 | 4 | Generator PRNG state, unsigned 32-bit little-endian |
| 22 | 1 | Generator step index (0..31) |
| 23 | 1 | Generator memory count (0..32) |
| 24 | 32 | Remembered MIDI notes (0..127) |
| 56 | 32 | Remembered gate values (0 or 1) |

The encoder and decoder validate ranges and the exact payload size. Decode
stages the complete state and only assigns it after every field passes. The
codec writes fields individually and never serializes native structure layout.
Its host test covers round-trip, truncation, invalid bank and invalid step.

This codec captures the currently implemented original Marbles-style control
model and lightweight generator memory; it is not the official Mutable
Instruments Marbles DSP. Transport countdowns, pending event backlog and
active gate countdown are transient runtime state and are reset at project
load, not persisted as part of this first section version. The codec is not
yet connected to project save/load.

### Clouds section version 1 settings layout

The standalone settings codec is implemented in `firmware/src/clouds_project_codec.h`.
Its fixed payload is 40 bytes:

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 36 | Nine IEEE-754 binary32 parameter bit patterns, little-endian, in ABI order: position, size, pitch, density, texture, dry/wet, stereo spread, feedback, reverb |
| 36 | 1 | Freeze flag (0 or 1) |
| 37 | 1 | Playback mode: 0 granular, 1 stretch, 2 looping delay, 3 spectral |
| 38 | 1 | Bypass flag (0 or 1) |
| 39 | 1 | Fixed recording profile marker: only 0 is accepted (stock 32 kHz, stereo, 16-bit) |

The codec rejects non-finite/out-of-range parameter values, unknown modes,
invalid flags, and every profile marker except the fixed full-quality stereo setting. This byte is a format invariant, not a user-selectable quality option. Decode
stages all fields and updates the destination only after complete validation.
The codec persists settings, not the large live recording buffers or internal
DSP histories; those need a separately specified memory-persistence design.

### Global section version 1 metadata and active settings layout

The native global codec is implemented in `firmware/src/global_project_codec.h`.
Its fixed payload is 22 bytes:

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 12 | Project name, uppercase printable ASCII, zero-padded |
| 12 | 2 | BPM, unsigned little-endian (40..240) |
| 14 | 1 | Global swing (0..100) |
| 15 | 1 | Clock source: 0 internal, 1 USB, 2 TRS |
| 16 | 2 | Master tuning, signed little-endian cents (-50..50) |
| 18 | 1 | MIDI input route: 0 CH1-4, 1 selected track, 2 CH5-8, 3 CH9-12, 4 CH13-16, 5 per-track |
| 19 | 1 | Rings part MIDI channel offset (0..15), OMNI (16), or OFF (17) |
| 20 | 1 | Drums part MIDI channel offset (0..15), OMNI (16), or OFF (17) |
| 21 | 1 | Reserved; must be zero in version 1 |

The layout follows the active global parameters in `core.h` and `params.c`.
Retired `G_MIDI` and placeholder `G_SYNC` values are not serialized because
they have no active project semantics. Track scale/root/quantization remain
track parameters, not global settings. Transport runtime state is not persisted
in this section. Decode stages and validates the full section before assignment.

## Validation and forward compatibility

- Exactly one of each required section (IDs 1..8) must be present.
- Duplicate required or known section IDs are invalid.
- The high bit of the 16-bit section ID is the optional flag. Unknown IDs with bit 15 set are skipped; unknown IDs with bit 15 clear are required and rejected. Known IDs are defined with bit 15 clear; setting the optional bit on a known ID is invalid.
- Unknown section versions are rejected for known required sections. They must not be partially interpreted.
- Every section length must fit in the remaining payload; integer arithmetic must be checked before advancing.
- All eight sections are validated into staging state before any live state is changed.
- After full validation, apply the staged state atomically at the project-load boundary. On any failure, leave the currently loaded project unchanged.
- Missing optional fields inside a known section receive documented defaults; required fields must be present.
- The schema contains no legacy FUN1..FUNA records, FM6 patches, DIGITAL conversion, SLOOP track arrays, or import path.

## State ownership

- Rings section: exactly one Rings instance and its five supported models.
- Marbles section: clock, random generators, sequence/gate/CV state, quantization and modulation source configuration; it is not an audio part.
- Clouds section: one bypassable stereo processor fed internally by Rings, with all four Clouds modes; no external-input selector or quality option, and it is not a separate audio part.
- Drums section: dedicated eight-lane drum performance state and its kit/pattern data.
- Global section: project name, BPM, swing, clock source, master tuning and MIDI input routing. Track scale settings remain with the Rings part; transient transport state is reset.

The two audio parts remain Rings (part 0) and Drums (part 1). Marbles and Clouds remain module state, not additional parts. Song is arrangement metadata, not an audio part.

## Implementation gate

Before this schema is wired to firmware:
1. Inventory the exact runtime state owners and stable serialization APIs for Rings, Marbles, Clouds and Drums.
2. Define field-by-field section codecs and defaults, with bounded maximum sizes.
3. Add section-level encode/decode and malformed-input tests.
4. Add whole-project round-trip tests that compare every field.
5. Only then replace the current FUN project implementation as one coherent clean break.

### Rings section version 1 patch layout

The standalone patch codec is implemented in `firmware/src/rings_project_codec.h`.
Its fixed payload is 19 bytes:

| Offset | Bytes | Field |
|---:|---:|---|
| 0 | 4 | Structure, IEEE-754 binary32 bit pattern, little-endian (0..1) |
| 4 | 4 | Brightness, IEEE-754 binary32 bit pattern, little-endian (0..1) |
| 8 | 4 | Damping, IEEE-754 binary32 bit pattern, little-endian (0..1) |
| 12 | 4 | Position, IEEE-754 binary32 bit pattern, little-endian (0..1) |
| 16 | 1 | Resonator model: 0 Modal, 1 Sympathetic String, 2 String, 3 FM Voice, 4 Quantized Sympathetic String |
| 17 | 1 | Polyphony (1..4) |
| 18 | 1 | Bypass flag (0 or 1) |

The codec validates finite normalized patch values, the five approved model IDs,
polyphony and bypass, and uses staged decoding. The upstream sixth
String-and-Reverb model is deliberately excluded because the approved product
uses Clouds for its own reverb. The Rings model named FM Voice remains included;
it is not the separate FM6 six-operator synth engine.

Only stable patch/configuration state is saved. Rings voice buffers, active
notes, resonator histories, transient performance state and Strummer onset/
inhibit detector history are not serialized and must be reset/reinitialized
when loading. This codec is standalone and is not yet connected to live DSP
state or project save/load.

### Drums section version 1 kit and pattern layout

The standalone codec is implemented in `firmware/src/drum_project_codec.h`.
Its fixed payload is 720 bytes: 16 bytes of kit/lane settings followed by 64
steps of 11 bytes each.

The first eight bytes are the DRUM engine parameters in order:
KIT (0..11), TUNE, TONE, DECY, SNAP, ACC (each 0..127), KICK (0..1),
and DRV (0..127). The next eight bytes are lane levels KICK through BELL
(each 0..127).

Each step stores four MIDI note bytes, note count (0..4), time
(0 NOTE, 1 TIE, 2 REST), flags (preserved as a bitfield, including ratchet
and nudge), velocity (0..127), eight lane-hit bits, eight accent bits
(accent must be a subset of hit), and probability/condition (0..112).
This preserves the complete 64-step pattern including polyphonic notes,
DRUM lane hits, accents, ratchets, nudges, chance and conditions.

The codec excludes transient drum voice buffers, lane ownership, active
metal/noise sources, mute performance state, choke state and envelope history;
these are initialized/reset when a project is loaded. It does not yet persist
track-wide sequencing timing, MIDI routing, mix/effects or motion automation;
those belong to the native Global/Rings/Marbles project sections and runtime
integration work. This is a standalone codec, not connected to live project
save/load or audio DSP.


## Global runtime adapter

`firmware/src/global_project_adapter.h` is the field-wise boundary between the live global song values and the 22-byte Global section. It captures the 12-byte project name and active BPM, swing, clock source, tuning, MIDI input route, and the independent channel offsets for the two live parts (Rings and Drums). Retired global effect/MIDI placeholders and UI-only fields are deliberately excluded. Capture stages and validates the entire section before publishing it; apply validates the complete section before writing any destination. The caller must perform apply inside the project's stopped-transport/audio-IRQ-excluded restore transaction. The focused host test covers live-value mapping, name padding, codec round-trip, invalid route/channel rejection and failure atomicity.


The eight-section bundle is 2,112 bytes of payload (64 bytes of section headers plus 2,048 bytes of section data), or 2,128 bytes including the 16-byte envelope. The Global section includes both live-part MIDI channel assignments; the codec rejects channel values outside 0..17 and requires its final reserved byte to remain zero.


## Complete runtime adapter boundary

`firmware/src/project_runtime_adapter.h` composes the Rings, Clouds, Drums and Global adapters with the live Marbles control/generator structs. The firmware-facing capture bridge also maps the current two-lane song arrangement from the sequencer's chain configuration. The runtime apply adapter explicitly rejects non-empty Song arrangements until it can validate every referenced source slot and rebuild the playback cache; this prevents a partial load that silently discards the arrangement. Native project load remains gated. Capture and apply require stopped transport and audio-IRQ exclusion.

`firmware/src/project.c` now exposes the firmware-facing staging boundary declared in `firmware/src/project_runtime_live.h`: `ric_project_runtime_capture_live()` snapshots the two-part runtime into a caller-provided bundle, using pool-backed scratch storage and the DRUM track's motion base values; `ric_project_runtime_apply_live()` stops the sequencer, validates/applies a decoded bundle, resets Marbles' transient scheduler/event queue, and arms the one-time saved-generator resume on the next PLAY. Both operations require stopped transport and exclude the audio IRQ while touching live state. The live boundary still does not replace the legacy FUN10 save/load or flash path, and it does not activate the Rings/Clouds audio route or add UI save/load workflows.

### Song section version 1 arrangement layout

The standalone field-wise codec is `firmware/src/song_chain_project_codec.h`. The required section has a fixed 49-byte payload so the native bundle and A/B flash-store record remain fixed-size. Byte 0 is the row count (0..16). Bytes 1..48 contain 16 three-byte row slots: Rings project slot (0..4), Drums project slot (0..4), repeat count (1..16). Used rows are validated; every unused byte must be zero. Slot values 0..3 reference the four independently saved native project slots A..D; value 4 is silent. The RAM-only prepared source cache is not serialized.

With this addition, the section headers occupy 48 bytes, section data 938 bytes, payload 986 bytes, and the complete RICP envelope is 1002 bytes. This remains within the existing 3840-byte flash object payload. The project envelope version remains 1 because this native format is still experimental and has not been shipped; do not treat earlier five-section experimental bundles as compatible.

The arrangement is now included in standalone whole-bundle encode/decode and flash-slot validation tests. Runtime capture/apply must still be extended to read/write the live two-lane chain configuration, and each referenced source slot must preserve Rings/Drums patterns, timing, quantization and live motion before the legacy FUN save/load path can be retired.


### Sequencing section version 1 (candidate)

`firmware/src/sequence_project_codec.h` defines a 722-byte fixed field-wise record: 64 Rings steps × 11 bytes, followed by two 9-byte timing records. Each step stores four note bytes, note count, time, flags, velocity, hit, accent and probability. Rings hit/accent fields are required to be zero. Each timing record stores LEN, DIV, SWING and GATE as signed 16-bit little-endian values, then the quantization flag. DIV receives an authoritative enum-range check against the firmware parameter descriptor at the live adapter boundary. The codec has focused tests registered in the host runner.

### Motion section version 1 (candidate)

`firmware/src/motion_project_codec.h` defines a 388-byte fixed record: count, two-bit live-part enable mask, two reserved zero bytes, then 128 three-byte events. The event place byte stores live part 0 (Rings) or 1 (Drums) in bit 6 and step 0..63 in bits 0..5; the next byte is parameter ID with the high lock bit; the final byte is signed value. Retired Tracks 2/3 cannot be represented. Duplicate (part, step, parameter) records, invalid values, nonzero reserved bytes and nonzero unused records are rejected.

These two codecs are integrated into the eight-section bundle and slot-store envelope. The firmware-facing live bridge captures and applies the Rings step pattern, Rings/Drums timing and quantization, and two-part motion. It still rejects non-empty song arrangements until native A-D source-slot loading can validate and rebuild the chain cache. The native project save/load, autosave and boot path still uses the legacy project implementation.
