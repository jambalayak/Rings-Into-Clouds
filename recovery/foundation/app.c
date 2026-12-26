/* SPDX-License-Identifier: MPL-2.0
 * Independent minimal app for fm1-base 2d8ed748. No device HAL access.
 * Audio callback owns all signal and input-edge state. UI only reads a
 * platform-locked snapshot and writes LEDs on actual changes.
 */
#include "app.h"
#include "fastmath.h"
#if SKY_RINGS
#include "../rings/rings_backend.h"
#endif

static struct {
    uint32_t keys, buttons, phase, blocks, notes, presses, peak;
    uint32_t step;
    int note, octave, key, midi_port;
    unsigned midi_channel;
    float level, gain;
    uint8_t halted, held;
} sky;
static uint32_t sky_draw_ms, sky_lit_keys, sky_lit_buttons;
static int sky_drawn;
static uint32_t sky_knob_turns;
static unsigned sky_band_next;

static void sky_note_on(int note, int key)
{
    sky.note = note;
    sky.key = key;
    sky.held = 1;
    sky.step = (uint32_t)(440.0f * fm_exp2f((float)(note - 69) / 12.0f)
                          * (4294967296.0f / 44100.0f));
    ++sky.notes;
#if SKY_RINGS
    sky_rings_note(note);
#endif
}
static void sky_inputs(void)
{
    uint32_t keys = plat_keys() & ((1u << NKEYS) - 1u);
    uint32_t buttons = plat_buttons() & ((1u << NB) - 1u);
    uint32_t down = buttons & ~sky.buttons;
    uint32_t new_keys = keys & ~sky.keys;
    for (unsigned b = 0; b < NB; ++b)
        if (down & (1u << b)) ++sky.presses;
    if ((down & (1u << B_OCTDN)) && sky.octave > -2) --sky.octave;
    if ((down & (1u << B_OCTUP)) && sky.octave < 2) ++sky.octave;
    if (sky.key >= 0 && !(keys & (1u << (unsigned)sky.key))) {
        sky.held = 0;
        sky.key = -1;
    }
    for (unsigned k = 0; k < NKEYS; ++k)
        if (new_keys & (1u << k)) sky_note_on(53 + (int)k + 12 * sky.octave, (int)k);
    sky.keys = keys;
    sky.buttons = buttons;
    /* MIDI handling is bounded: a flood cannot starve the audio callback.
       Last-note priority, release matches source and pitch. */
    for (unsigned i = 0; i < 16; ++i) {
        uint32_t pkt;
        int port;
        if (!plat_midi_in(&pkt, &port)) break;
        unsigned status = (pkt >> 8) & 255u, note = (pkt >> 16) & 127u;
        unsigned vel = (pkt >> 24) & 127u;
        if ((status & 0xf0u) == 0x90u && vel) {
            sky_note_on((int)note, -1);
            sky.midi_port = port; sky.midi_channel = status & 15u;
        }
        else if (((status & 0xf0u) == 0x80u || (status & 0xf0u) == 0x90u)
                 && sky.key < 0 && sky.midi_port == port && sky.midi_channel == (status & 15u) && sky.note == (int)note) sky.held = 0;
        else if ((status & 0xf0u) == 0xb0u && (note == 120u || note == 123u)
                 && sky.key < 0 && sky.midi_port == port && sky.midi_channel == (status & 15u)) sky.held = 0;
    }
}

void app_init(void)
{
    sky.note = 69;
#if SKY_RINGS
    sky_rings_init();
#endif
    sky.midi_port = -1;
    sky.key = -1;
    sky.held = 0;
    sky.halted = 0;
    sky.step = (uint32_t)(440.0f * (4294967296.0f / 44100.0f));
}
void app_panic(void)
{
    sky.halted = 1;
    sky.held = 0;
    sky.level = 0.0f;
    sky.gain = 0.0f;
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t peak = 0;
    if (sky.halted) {
        for (uint32_t i = 0; i < n; ++i) lr[2*i] = lr[2*i+1] = 0;
        return;
    }
    sky_inputs();
    /* 440 Hz while PLAY is held; keys produce a pitched triangle reference.
       Deliberately not a substitute synth engine. At full master peak <=25%. */
    int play = !!(sky.buttons & (1u << B_PLAY));
    uint32_t step = play ? (uint32_t)(440.0f * (4294967296.0f / 44100.0f)) : sky.step;
    float target = (play || sky.held) ? 1.0f : 0.0f;
    float gain = (float)(master_q12 > 4096u ? 4096u : master_q12) * (2000000.0f / 4096.0f);
    for (uint32_t i = 0; i < n; ++i) {
        int32_t s = 0;
#if SKY_RINGS
        if (play) {
#endif
        sky.phase += step;
        uint32_t p = sky.phase >> 16;
        int32_t triangle = (int32_t)(p < 32768u ? p : 65535u - p) * 2 - 32767;
        sky.level += (target - sky.level) * 0.004f;
        s = (int32_t)((float)triangle * (1.0f / 32768.0f) * sky.level * sky.gain);
#if SKY_RINGS
        }
#endif
        sky.gain += (gain - sky.gain) * 0.004f;
#if SKY_RINGS
        if (!play) {
            float l, r;
            sky_rings_sample(&l, &r);
            /* NaN-safe bound before int conversion. No gate on NOTE_OFF:
               original Rings decay continues after releasing the key. */
            if (!(l >= -1.0f && l <= 1.0f)) l = l > 1.0f ? 1.0f : l < -1.0f ? -1.0f : 0.0f;
            if (!(r >= -1.0f && r <= 1.0f)) r = r > 1.0f ? 1.0f : r < -1.0f ? -1.0f : 0.0f;
            lr[2*i] = (int32_t)(l * sky.gain);
            lr[2*i+1] = (int32_t)(r * sky.gain);
        } else
#endif
        lr[2*i] = lr[2*i+1] = s;
        for (unsigned ch = 0; ch < 2; ++ch) {
            int32_t sample = lr[2*i+ch];
            uint32_t a = (uint32_t)(sample < 0 ? -sample : sample);
            if (a > peak) peak = a;
        }
    }
    ++sky.blocks;
    sky.peak = peak;
}

static void sky_number(char *dst, uint32_t v)
{
    char rev[10]; unsigned n = 0;
    do { rev[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *dst++ = rev[--n];
    *dst = 0;
}
static void sky_band(int y, const char *label, uint32_t value)
{
    char number[11];
    sky_number(number, value);
    cv_begin(240, 40, RGB(10, 12, 16));
    cv_text(8, 4, &FONT_XS, label, RGB(205, 211, 221));
    cv_text(8, 19, &FONT_B, number, RGB(255, 188, 91));
    cv_blit(0, y);
}
void app_input_only(void)
{
    for (int role = 0; role < NE; ++role) {
        int32_t turns = plat_enc(role);
        sky_knob_turns += turns < 0 ? 0u - (uint32_t)turns : (uint32_t)turns;
    }
    uint32_t f = plat_lock();
    uint32_t keys = sky.keys, buttons = sky.buttons;
    plat_unlock(f);
    if (keys != sky_lit_keys || buttons != sky_lit_buttons) {
        sky_lit_keys = keys; sky_lit_buttons = buttons;
        plat_leds(buttons | (1u << B_HOME), keys);
    }
}
void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, RGB(10, 12, 16));
    sky_lit_keys = sky_lit_buttons = UINT32_MAX;
    sky_drawn = 0;
    sky_band_next = 0;
    app_input_only();
}
void app_frame(void)
{
    app_input_only();
    uint32_t now = plat_ms();
    /* At most one bounded band per frame; no UI work in audio render. */
    if (sky_drawn && sky_band_next == 0 && (uint32_t)(now - sky_draw_ms) < 250u) return;
    if (sky_band_next == 0) sky_draw_ms = now;
    uint32_t f = plat_lock();
    uint32_t blocks = sky.blocks, notes = sky.notes, presses = sky.presses, peak = sky.peak;
    plat_unlock(f);
    switch (sky_band_next++) {
    case 0:
        if (!sky_drawn) {
            cv_begin(240, 40, RGB(10, 12, 16));
            cv_text(8, 4, &FONT_B, APP_NAME, RGB(255, 188, 91));
            #if SKY_RINGS
            cv_text(8, 24, &FONT_XS, "RINGS MONO STRING", RGB(205, 211, 221));
#else
            cv_text(8, 24, &FONT_XS, "PLATFORM TEST", RGB(205, 211, 221));
#endif
            cv_blit(0, 0);
        }
        break;
    case 1: sky_band(40, "AUDIO CALLBACKS", blocks); break;
    case 2: sky_band(80, "NOTE ONS", notes); break;
    case 3: sky_band(120, "BUTTON PRESSES", presses); break;
    case 4: sky_band(160, "PCM PEAK (RENDERED)", peak); break;
    case 5: sky_band(200, "KNOB TURNS", sky_knob_turns); break;
    }
    if (sky_band_next == 6) {
        sky_band_next = 0;
        sky_drawn = 1;
    }
}
void app_say(const char *a, const char *b) { (void)a; (void)b; }
