/* SPDX-License-Identifier: MPL-2.0
 * Original upstream Rings Part, mono STRING, at its native 48 kHz.
 * A 160/147 linear stereo converter is a deliberately temporary foundation
 * simplification; not the production FIR or a bit-exact replacement.
 */
#include "rings_backend.h"
#include "plat.h"
#include "rings/dsp/part.h"
#include <new>

namespace {
constexpr unsigned kFrames = rings::kMaxBlockSize;
static_assert(kFrames == 24, "Unexpected upstream block");
alignas(rings::Part) static unsigned char part_store[sizeof(rings::Part)] PLAT_POOL;
static uint16_t unused_reverb[32768] PLAT_POOL;
static rings::Part *part;
static rings::PerformanceState perf;
static rings::Patch patch;
static float input[kFrames], left[kFrames], right[kFrames];
static unsigned pos, phase;
static bool ready, pending, primed;
static float a_l, a_r, b_l, b_r;
static void next(float &l, float &r)
{
    if (pos == kFrames) {
        perf.strum = pending;
        pending = false;
        part->Process(perf, patch, input, left, right, kFrames);
        pos = 0;
    }
    l = left[pos]; r = right[pos++];
}
}
extern "C" void sky_rings_init(void)
{
    part = new (part_store) rings::Part();
    part->Init(unused_reverb);
    part->set_polyphony(1);
    part->set_model(rings::RESONATOR_MODEL_STRING);
    perf = {}; perf.internal_exciter = true;
    perf.note = 60.0f;
    patch.structure = 0.3f; patch.brightness = 0.6f;
    patch.damping = 0.65f; patch.position = 0.3f;
    for (unsigned i = 0; i < kFrames; ++i) input[i] = 0.0f;
    ready = pending = primed = false; pos = kFrames; phase = 0;
}
extern "C" void sky_rings_note(int note)
{
    if (note < 0 || note > 127) return;
    perf.note = (float)note;
    pending = true;
    ready = true;
}
extern "C" void sky_rings_sample(float *l, float *r)
{
    if (!ready) { *l = *r = 0.0f; return; }
    if (!primed) {
        next(a_l, a_r); next(b_l, b_r); primed = true;
    }
    float alpha = (float)phase * (1.0f / 147.0f);
    *l = a_l + (b_l - a_l) * alpha;
    *r = a_r + (b_r - a_r) * alpha;
    phase += 160u;
    while (phase >= 147u) {
        phase -= 147u;
        a_l = b_l; a_r = b_r; next(b_l, b_r);
    }
}
