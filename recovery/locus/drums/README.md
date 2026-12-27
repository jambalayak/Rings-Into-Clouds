# Stage 4a: standalone drum DSP checkpoint

Stage 3 optimized V4 (Harbor listening approved) is pinned at 944df3683d379efff03fd45bfd38b4706338566e. This branch does not change its mixer, reverb, Sky, or Resonator signal path.

The existing eight-lane Felucca drum engine is retained, including all eight model kits plus STD. Source: `rings-into-clouds-development:firmware/src/drum_voice.c`, blob `d3fab42fee04d190fc7afd9a823eb08997beb438` (GPL-3.0-only). The fixed-point helper subset is from hugelton/Felucca-Engines `src/dsp.c` blob `bab47c5e752c36686e0408c9657c509145bcb1ff` (MIT); original notices retained. Tables are regenerated at 48 kHz using the upstream sine, phase increment, SVF and tanh formulas.

Changes: 48 kHz phase/filter tables and decay constants; 16-frame control blocks (three per 48-frame audio tick); kick hold and clap spacing rescaled from 44.1 kHz / 32 frames; state reset with memset; bounded lane/kit/velocity inputs, one voice per lane, closed hat choke, idle lane skipping, and unclipped signed 32-bit sum. Output is not a DAC signal until headroom is allocated in the production mixer. Host state size 1864 bytes; native placement and reserves remain to be verified.

Run:
```sh
cd recovery/locus/drums
cc -std=c11 -O2 -fno-strict-aliasing -fsanitize=address,undefined -fno-sanitize-recover=all test_drum_track.c -o /tmp/rs-drums-test
ASAN_OPTIONS=detect_leaks=0 /tmp/rs-drums-test
```

Tests cover 72 kit/lane defaults, silence, pitch increment, velocity, retrigger determinism, natural tail, choke, invalid hit/kit and full-kit sum. Full parameter-corner and reference sound comparisons are still required.

Next: audio-core-owned event transport, separate drum dry path and independent master reverb send (no Sky on drums), controls, then native compilation and memory/performance checks. Preserve the exact Stage 3 output when the drum track is inactive. No packaging or merge at this checkpoint.

## Stage 4b: mixer integration

Enter HOME then EDIT to access DRUMS. First eight white keys trigger KICK, SNARE, CLAP, HAT CL, HAT OP, TOM, RIM, BELL. SELECT = kit; ALGO = drum volume; PRESET = drum master reverb send. HOME returns to Resonator. GLOBAL REV enables both sends; its existing REV SEND remains specific to Resonator+Sky. Drum hit transport uses a separate bounded single-producer FIFO, batched by lane before the worker renders. Closed hat wins simultaneous hits. Kit changes apply on the next hit. Drum settings are volatile in this diagnostic stage, no MIDI drum or sequencer routing yet. The mono drum bus is guarded and level-smoothed, added after Sky and sent independently into the existing FDN. No extra reverb. Drum-only sends wake the cold network; inactive drum audio must remain exact to V4. Native compile-only CI and production integration tests must pass before packaging.

## Three-kit profile (user-approved restriction)

The approved Stage 4 sound remains unchanged. Only Standard, 80 and Perc are selectable (IDs 0, 1 and 2; formerly 0, 1 and 8); six unused model-kit rows were removed. Tests verify 24 full 12-second per-lane PCM hashes against the approved nine-kit source, integrated kit selection and end stops. Settings are still volatile. The original tested Stage 4 package and branch are preserved. No new package created without authorization.
