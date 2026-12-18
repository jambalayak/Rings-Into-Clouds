// SPDX-License-Identifier: GPL-3.0-only
// Compile-time target sizeof measurements for the five-model FM-1 overlay and stream state.
// The separate POOL probe uses this exact stream sizeof for linker placement validation.
#include "rings/dsp/part.h"
#include "rings/dsp/string.h"
#include "rings/dsp/strummer.h"
#include "clouds/dsp/granular_processor.h"
#include "rings_stream_bridge.h"

static_assert(rings::RESONATOR_MODEL_LAST == 5, "RINGS INTO CLOUDS exposes exactly five original Rings models");
static_assert(sizeof(rings::String) < 7000,
              "diagnostic compact Q3.13 String storage must remain below 7 KB");
static_assert(sizeof(rings::Part) < 70000,
              "diagnostic compact Rings Part storage must remain below 70 KB");
static_assert(clouds::PLAYBACK_MODE_GRANULAR == 0 &&
              clouds::PLAYBACK_MODE_STRETCH == 1 &&
              clouds::PLAYBACK_MODE_LOOPING_DELAY == 2 &&
              clouds::PLAYBACK_MODE_SPECTRAL == 3 &&
              clouds::PLAYBACK_MODE_LAST == 4,
              "RINGS INTO CLOUDS retains all four original Clouds playback modes");
typedef void (clouds::GranularProcessor::*CloudsModeSetter)(clouds::PlaybackMode);
__attribute__((used)) static CloudsModeSetter const ric_five_clouds_mode_setter =
    &clouds::GranularProcessor::set_playback_mode;

extern "C" {
__attribute__((used)) unsigned char ric_five_size_rings_part[sizeof(rings::Part)];
__attribute__((used)) unsigned char ric_five_size_rings_string[sizeof(rings::String)];
__attribute__((used)) unsigned char ric_five_size_rings_strummer[sizeof(rings::Strummer)];
__attribute__((used)) unsigned char ric_five_size_clouds_processor[sizeof(clouds::GranularProcessor)];
__attribute__((used)) unsigned char ric_five_size_rings_stream[sizeof(ric_rings_stream_t)];
}
