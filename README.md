# RESONANT SKY

**Resonant granular synthesis and generative sequencing, inspired by Mutable Instruments' Rings, Clouds & Marbles.**

RESONANT SKY is a new instrument built on the Felucca firmware platform for the M-VAVE FM-1. Its musical centre is a playable physical-modeling resonator followed by a rich granular processor: resonant strings, struck objects, metallic tones, frozen grains, evolving textures and spacious ambient soundscapes.

This repository is an independent project. It is not affiliated with or endorsed by Mutable Instruments, M-VAVE, or the Felucca maintainers.

## Project direction

- **One original Rings resonator:** five approved models (Modal, Sympathetic Strings, String, FM Voice and Quantized Sympathetic Strings), with expressive excitation and performance controls.
- **Clouds-inspired granular processor:** live granular processing, texture, freeze, stretch and buffer manipulation.
- **Signal routing:** the single Rings output feeds the shared Clouds processor by default; additional routing is considered only where it does not duplicate DSP state or undermine the measured resource budget.
- **Generative performance:** a Marbles-inspired random CV/trigger system, a separate arpeggiator, and a conventional step sequencer.
- **Two live tracks:** Rings on Track 1 and drums on Track 2, with no additional synth engines.
- **Effects and modulation:** bypassable Clouds and master reverb, plus performance modulation.
- **Performance-first controls:** the FM-1 keyboard and physical controls remain central; deep editing is organised into clear module pages.

The intended first playable milestone is a reliable keyboard-playable resonator → granular signal path with working audio, usable presets and a coherent interface. Generative features and production validation follow in measured stages.

## Visual direction

The interface takes inspiration from Mutable Instruments' visual language: distinctive module identities, bold but disciplined colour palettes, playful technical illustration, clear typography, compact parameter groupings and panel-like layouts.

All RESONANT SKY artwork, icons, typography treatments and screen compositions will be original. Mutable Instruments graphics, logos, panel artwork and other assets are visual references only and are not copied into this project.

## Development status

This is an early development fork. At this stage the repository contains the Felucca FM-1 hardware/platform foundation; the new RESONANT SKY sound architecture and interface are under development and are not yet validated as a complete instrument. Do not install experimental builds on hardware unless a release is explicitly marked for testing.

See [docs/REFERENCE_PATCH_MINIMALIST.md](docs/REFERENCE_PATCH_MINIMALIST.md) for the Marbles → Rings → Clouds reference patch and its FM-1 adaptation, [docs/PROJECT_DIRECTION.md](docs/PROJECT_DIRECTION.md) for the staged plan, [docs/MEMORY_PROFILE_OPTIONS.md](docs/MEMORY_PROFILE_OPTIONS.md) for the memory trade-offs, and [docs/MODULAR_REVERB_PLAN.md](docs/MODULAR_REVERB_PLAN.md) for the future optional reverb design.

## Build foundation

The project currently inherits Felucca's build system and hardware support. Start with [BUILDING.md](BUILDING.md) and follow its prerequisites, including the JieLi toolchain and AC79 SDK. The firmware uses submodules; obtain the complete source with:

```sh
git clone --recurse-submodules https://github.com/jambalayak/Rings-Into-Clouds.git
cd Rings-Into-Clouds
```

The inherited build instructions describe the current Felucca package and firmware identity. The project-specific release identity and installer branding will be changed only after the first project build is verified.

## Upstream platform and licensing

This project is derived from [Felucca](https://github.com/hugelton/Felucca), open-source FM-1 firmware by Leo Kuroshita / Hügelton Instruments. The inherited platform is licensed under GPL-3.0-only, with third-party components retaining their own licences. See [LICENSE](LICENSE), [LICENSING.md](LICENSING.md), [CREDITS.md](CREDITS.md), and the licence files in [LICENSES](LICENSES).

Any new DSP integration must preserve its upstream licence, notices and attribution. Do not assume that all Mutable Instruments modules share one licence: check the exact source revision and files before importing or adapting code.