/* SPDX-License-Identifier: GPL-3.0-only
 * RESONANT SKY Stage 4: standalone audio-core drum track. 48 kHz.
 * Only the audio core owns this state. No heap, locks, or sample-loop floating point.
 */
#ifndef RS_DRUM_TRACK_H
#define RS_DRUM_TRACK_H
#include "drum_helpers.h"
#include "drum_voice.c"
typedef struct {
    dv_coef_t coef[DV_NLANE];
    dv_voice_t voice[DV_NLANE];
    dv_metal_t metal[DV_NLANE];
    uint8_t velocity[DV_NLANE];
    int32_t sample[CTL], metallic[CTL];
} rs_drums_t;
static const uint8_t rs_drum_own[DV_NLANE] =
    {DVT_PUNCH,DVT_SNARE,DVT_CLAP,DVT_HATC,DVT_HATO,DVT_TOM,DVT_RIM,DVT_BELL};
/* kit 0 = Standard; 1 = 80; 2 = Perc. Changing kit is an explicit reset. */
static int rs_drums_init(rs_drums_t *d, unsigned kit) {
    if (kit > DV_NKIT) return 0;
    memset(d,0,sizeof(*d));
    for (unsigned i=0;i<DV_NLANE;i++) {
        dv_param_t p;
        dv_default(&p,kit ? DV_KTYPE(kit,i) : rs_drum_own[i]);
        dv_setup(&d->coef[i],&p);
        dv_init(&d->voice[i],d->coef[i].type);
        dv_metal_tune(&d->metal[i],&d->coef[i]);
    }
    return 1;
}
static int rs_drums_hit(rs_drums_t *d, unsigned lane, unsigned velocity) {
    if (lane>=DV_NLANE || velocity>127 || !velocity) return 0;
    d->velocity[lane]=(uint8_t)velocity;
    if (lane==DV_HATC) dv_choke(&d->voice[DV_HATO]);
    memset(d->metal[lane].ph,0,sizeof(d->metal[lane].ph));
    dv_trigger(&d->voice[lane]);
    return 1;
}
/* Unclipped Q15 sum in int32, not final DAC output. Exactly 48 samples.
 * Each lane may reach nearly 32768; final mix must allocate headroom.
 */
static void rs_drums_render(rs_drums_t *d, int32_t out[48]) {
    memset(out,0,48*sizeof(*out));
    for (unsigned off=0;off<48;off+=CTL) {
        for (unsigned lane=0;lane<DV_NLANE;lane++) {
            dv_voice_t *v=&d->voice[lane];
            if (!v->live && !v->trig) continue;
            const dv_coef_t *c=&d->coef[lane];
            if (dv_uses_metal(c->type)) dv_metal_run(&d->metal[lane],d->metallic,CTL);
            dv_run(c,v,d->metallic,d->sample,CTL);
            for (unsigned i=0;i<CTL;i++)
                out[off+i]+=d->sample[i]*(int32_t)d->velocity[lane]/127;
        }
    }
}
#endif

