/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "project_runtime_adapter.h"

static ric_project_bundle_state_t captured, scratch, expected;
static int16_t drum_params[P_COUNT], bpm, swing, clock_source, tune, route, rings_channel, drums_channel;
static step_t drum_steps[NSTEP];
static uint32_t drum_engine = ENGI_DRUM;
static marbles_control_t marbles_control;
static marbles_engine_t marbles_engine;
static char project_name[RIC_GLOBAL_PROJECT_NAME_SIZE + 1u];

static int capture(void)
{
    return ric_project_runtime_capture(&captured, &scratch, drum_params, drum_steps,
        drum_engine, project_name, bpm, swing, clock_source, tune, route, rings_channel, drums_channel,
        &marbles_control, &marbles_engine);
}
static int apply(const ric_project_bundle_state_t *s)
{
    return ric_project_runtime_apply(s, drum_params, drum_steps, drum_engine, project_name,
        &bpm, &swing, &clock_source, &tune, &route, &rings_channel, &drums_channel,
        &marbles_control, &marbles_engine);
}
static int equal_bundle(const ric_project_bundle_state_t *a, const ric_project_bundle_state_t *b)
{
    uint8_t aw[RIC_PROJECT_BUNDLE_SIZE], bw[RIC_PROJECT_BUNDLE_SIZE];
    size_t an = 0u, bn = 0u;
    return ric_project_bundle_encode(aw, sizeof aw, a, &an) &&
           ric_project_bundle_encode(bw, sizeof bw, b, &bn) &&
           an == bn && memcmp(aw, bw, an) == 0;
}

int ric_project_runtime_adapter_test(void)
{
    ric_rings_project_state_t rings = {0.21f, 0.43f, 0.65f, 0.87f, 4u, 3u, 0u};
    ric_clouds_state_t clouds = {};
    ric_project_bundle_state_t sentinel;
    unsigned i;
    memset(&captured, 0, sizeof captured);
    memset(&scratch, 0, sizeof scratch);
    memset(&expected, 0, sizeof expected);
    if (!ric_rings_control_state_set(&rings)) return 1;
    clouds.params.position=.11f; clouds.params.size=.22f; clouds.params.pitch=-3.0f;
    clouds.params.density=.33f; clouds.params.texture=.44f; clouds.params.dry_wet=.55f;
    clouds.params.stereo_spread=.66f; clouds.params.feedback=.17f; clouds.params.reverb=.28f;
    clouds.params.freeze=1u; clouds.options.mode=RIC_CLOUDS_MODE_STRETCH; clouds.options.bypass=0u;
    {
        ric_clouds_project_state_t project_clouds = {
            {clouds.params.position, clouds.params.size, clouds.params.pitch,
             clouds.params.density, clouds.params.texture, clouds.params.dry_wet,
             clouds.params.stereo_spread, clouds.params.feedback, clouds.params.reverb,
             clouds.params.freeze},
            (uint8_t)clouds.options.mode, (uint8_t)clouds.options.bypass, 0u
        };
        if (!ric_clouds_control_state_set(&project_clouds)) return 2;
    }
    memset(drum_params, 0, sizeof drum_params);
    drum_params[P_E0]=2; drum_params[P_E1]=64; drum_params[P_E2]=70; drum_params[P_E3]=50;
    drum_params[P_E4]=60; drum_params[P_E5]=80; drum_params[P_E6]=1; drum_params[P_E7]=90;
    for (i=0;i<8u;i++) drum_params[P_LN0+i]=(int16_t)(80u+i);
    memset(drum_steps, 0, sizeof drum_steps);
    for (i=0;i<NSTEP;i++) {
        drum_steps[i].n=(uint8_t)(i%5u); drum_steps[i].time=(uint8_t)(i%3u);
        drum_steps[i].vel=100u; drum_steps[i].hit=(uint8_t)(i*3u);
        drum_steps[i].acc=(uint8_t)(drum_steps[i].hit & 0x55u);
        drum_steps[i].probability=(uint8_t)(i%113u);
        drum_steps[i].note[0]=36u; drum_steps[i].note[1]=37u;
        drum_steps[i].note[2]=38u; drum_steps[i].note[3]=39u;
    }
    marbles_control_init(&marbles_control);
    marbles_control.value[MARBLES_RANDOM_T]=12345u;
    marbles_control.bank=MARBLES_BANK_RANDOM;
    marbles_engine_init(&marbles_engine,0x12345678u);
    marbles_engine.step=7u; marbles_engine.memory_count=4u;
    for(i=0;i<MARBLES_SEQUENCE_MAX;i++){marbles_engine.memory_note[i]=(uint8_t)(60u+i%12u);marbles_engine.memory_gate[i]=(uint8_t)(i&1u);}
    strcpy(project_name,"RIC RUNTIME");
    bpm=128; swing=12; clock_source=2; tune=-7; route=5; rings_channel=3; drums_channel=17;
    if (!capture()) return 3;
    if (captured.rings.model!=4u || captured.clouds.mode!=RIC_CLOUDS_MODE_STRETCH ||
        captured.drums.engine_params[0]!=2u || captured.drums.step[63].hit!=189u ||
        captured.global.midi_route!=5u || captured.global.track_channel[0]!=3u ||
        captured.global.track_channel[1]!=17u || captured.marbles_control.value[MARBLES_RANDOM_T]!=12345u ||
        captured.marbles_engine.rng!=0x12345678u || captured.marbles_engine.step!=7u) return 4;
    expected=captured;
    /* Mutate every live module, then restore the captured whole-project state. */
    rings.model=0u; rings.polyphony=1u; if(!ric_rings_control_state_set(&rings))return 5;
    clouds.options.mode=RIC_CLOUDS_MODE_GRANULAR; clouds.params.position=.9f;
    {
        ric_clouds_project_state_t project_clouds = {
            {clouds.params.position, clouds.params.size, clouds.params.pitch,
             clouds.params.density, clouds.params.texture, clouds.params.dry_wet,
             clouds.params.stereo_spread, clouds.params.feedback, clouds.params.reverb,
             clouds.params.freeze},
            (uint8_t)clouds.options.mode, (uint8_t)clouds.options.bypass, 0u
        };
        if(!ric_clouds_control_state_set(&project_clouds))return 6;
    }
    drum_params[P_E0]=1; drum_steps[63].hit=0u;
    marbles_control.value[MARBLES_RANDOM_T]=1u; marbles_engine.rng=1u;
    strcpy(project_name,"MUTATED"); bpm=40; swing=0; clock_source=0; tune=0; route=0;
    rings_channel=0; drums_channel=0;
    if(!apply(&expected) || !capture() || !equal_bundle(&expected,&captured))return 7;
    /* Invalid full-bundle input must be rejected before changing any runtime destination. */
    sentinel=expected; sentinel.global.midi_route=6u;
    if(apply(&sentinel) || !capture() || !equal_bundle(&expected,&captured))return 8;
    /* A non-empty Song must not be partially applied before source-slot loading exists. */
    sentinel=expected; sentinel.song.count=1u;
    sentinel.song.row[0]=(ric_song_chain_row_t){0u,1u,1u};
    if(apply(&sentinel) || !capture() || !equal_bundle(&expected,&captured))return 12;
    /* A failed capture leaves the caller's output unchanged. */
    captured=expected; drum_params[P_E0]=128;
    if(capture() || !equal_bundle(&expected,&captured))return 9;
    /* Caller-provided scratch/output must be distinct. */
    if(ric_project_runtime_capture(&captured,&captured,drum_params,drum_steps,
       drum_engine,project_name,bpm,swing,clock_source,tune,route,rings_channel,drums_channel,
       &marbles_control,&marbles_engine))return 10;
    drum_engine=0u; captured=expected;
    if(capture() || !equal_bundle(&expected,&captured) || apply(&expected))return 11;
    return 0;
}
