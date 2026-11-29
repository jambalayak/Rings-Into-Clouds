# Two-track architecture transition

Status: implementation contract for the isolated `rings-clouds-no-fm6-probe` branch.
This document does not claim that the runtime has already been converted.

## Target instrument model

- Track 1: one Mutable Instruments Rings instrument.
- Track 2: DRUM.
- Marbles is the sequencer/modulation source for Rings, not an independent track.
- Clouds is an optional/bypassable processor for Rings, not an independent track.
- SLICE remains available as retained functionality, but it is not a third musical track in the target two-track layout.
- FM6, DIGITAL/FM4, and unrelated standalone synth engines are not part of the target instrument set.

## Important distinction: tracks versus engine-memory parts

The current firmware equates these concepts:

`core.h` currently defines `NPART 4` and `NTRK NPART`.
This is not merely a UI setting. `NPART` sizes the per-part engine-memory arrays
(`eng_mem[NPART]`, `eng_mem_owner[NPART]`) and is also used by second-core
render-state sizing. Changing it to two before auditing those users can change
memory allocation and render-state layout at the same time as changing the
song's track count.

The transition must introduce a distinct track-count constant and keep the
engine-memory-part count independently defined until every consumer is classified.
The final musical track count is two; the engine-memory count must be derived
from the retained engines' actual per-part requirements, not assumed to be two.

## Current source constraints confirmed

- `firmware/src/core.h`: `NPART` and `NTRK` are currently aliases.
- `firmware/src/engines.c`: `eng_mem` and `eng_mem_owner` are sized by
  `NPART`; `eng_mem_claim()` maps a track pointer to a part index.
- `firmware/src/engines.c`: the current power-on table has four entries and
  assigns FM6 to the second entry and DRUM to the fourth.
- `firmware/src/project.c`: project capture, restore, song-chain and autosave
  paths iterate over `NTRK`; project records and their validation currently
  encode the old track layout and FM6 patch data.

## Required implementation order

1. Separate the logical track count from engine-memory-part capacity, without
   changing either runtime value in this preparatory step.
2. Convert all track-indexed runtime arrays, MIDI routing, UI selection,
   sequencer state, song-chain rows, project records and editor protocol to two
   logical tracks. Keep engine-memory indexing independently bounded.
3. Replace the old project schema with a clean Rings/Drums/Global schema.
   Do not migrate or load legacy FM6 projects; do not retain old project-format
   compatibility paths. Keep generic sequencer/song features only where they
   remain meaningful for the two-track model.
4. Replace the four-entry power-on engine table with Rings on Track 1 and DRUM
   on Track 2; remove the other standalone synth engines from the dedicated
   build profile.
5. Remove FM6 DSP, patch editor, bank, user-preset sidecars, project patch
   payloads, conversion code, generated assets and FM6-only tests after all
   callers are removed.
6. Run host tests and all target link configurations. Do not create an
   installable firmware package or flash hardware as part of this branch.

## Non-goals and safeguards

- Do not renumber serialized engine IDs or editor command IDs merely to close
  gaps; retired values remain reserved where numeric stability requires it.
- Do not delete flash records or erase user storage during the transition.
- Do not connect Rings audio to Clouds or change DSP routing in this schema work.
- Do not modify protected branches, merge, or produce an installable package.
