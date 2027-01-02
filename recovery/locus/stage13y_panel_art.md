# Stage 13Y RESONANT SKY panel guide artwork

The guide cover images come from the project's own 240x240 simulator LCD output, not from the original hardware manufacturer. The verified Stage 13T source checkpoint is the unchanged instrument-panel UI baseline for Stage 13X and Stage 13Y.

Captured at stopped transport with the startup settings (Resonator 1 / Sky Grains bank / Orbiter T bank). The capture used the host simulator only; a redundant `static` token was removed from a temporary host compile copy for GCC compatibility and the original source was restored. The native build is unchanged except the handbook artwork patch.

The guide already supplies its own title, so the top 24 pixels are cropped; the remaining image is proportionally scaled to 213x192 and indexed to 64 RGB565 colours. Row-bounded run encoding is generated from the indexed pixels. The built-in display reads these directly into the shared canvas, no new full-screen buffer. The pictures illustrate example control values, not a live copy of the current sound.

| Panel | Original 240x240 PPM SHA-256 | Encoded bytes |
|---|---|---|
| resonator | 994d7da984f2915dc94be2a910ee316e17476c63fa24474242ac9a673cc691c9 | 13621 |
| sky | f1a1f5162ea937fd75cfd82f630dbc4e52927a241530e77820a15c054883dc53 | 17877 |
| orbiter | ed81830d4e27512e440e61534bd5b0746ee2c1840877eb83419e694b1d5bc1c8 | 14744 |

Capture recipe: master 800, 150 frames, capture Resonator 1; tap FX then 10 frames, capture Sky; tap SEQ then 10 frames, capture Orbiter. The firmware images are owned by the project and do not embed the Stage 13X third-party photographs. All prior lowercase handbook text remains unchanged.
