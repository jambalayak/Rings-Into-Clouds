#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13I: 30 original, individually authored factory patch replacements.

Keep 34 exact immutable records at their previous slots, preserve all 16 user
slots. Generator and tests are host-only; native only changes factory data.
"""
import argparse,hashlib,importlib.util,json,re,subprocess,sys,wave
from pathlib import Path
from stage13a_presets import build_host,run
from stage13c_factory_qa import stats

# slot, previous name, new name, character; then independently authored:
# bpm swing, R1 model poly struct bright damp pos level, R2 level tune struct
# bright damp poly, Sky mode blend feedback size density texture POS spread
# pitch, master FX mode mix character, reverb mix decay send, drum kit level,
# root, Orbiter scale, trigger mode, rate, loop length, spread, bias, deja,
# R1 source, R2 source, and original 16-step melody + drum lane bit masks.
# R1 source: 0 Standard, 1 Orbiter. R2 source: 0 Standard, 1 Orbiter.
# Melody: semitones from root, '-' rest, optional ! accent / * double ratchet.
# Percussion: K kick, S snare, H closed hat, O open hat, T tom, C clap, B bell, R rim.
DATA = r"""
5|Celestial Organ|Rust Engine|Gritty|Tight dirty FM bass, serrated metallic echoes|118 100|3 0 69 67 36 28 59|18 12 51 45 62 0|2 30 58 28 50 72 36 70 -12|4 31 56|17 42 33|1 34|40 1 2 4 8 42 48 50 0 0|0! - 0 7 3 - 0 10 0! - 7 0 3 - 5 7|K H KH H SH H K H K H KH H S H K O
7|Tidal Drift|Feedback Alley|Gritty|Dub-like cello grit with offbeat recycling and a sparse rim|96 120|2 1 71 49 64 62 59|22 7 72 39 79 1|2 36 65 54 42 58 46 86 7|4 27 48|22 65 42|2 25|38 1 0 2 12 38 43 43 1 1|0 - - 7 - 10 - 3 0 - - 5 - 7 - 10|K - H - R - H K - - H - R - O -
18|Porcelain Steps|Tape Ruins|Gritty|Weathered granular fragments with a sub-octave return|78 50|1 1 56 38 77 69 57|27 -12 38 29 84 1|0 38 55 19 56 73 57 78 -12|4 24 38|29 72 48|0 0|45 1 5 1 7 39 45 54 0 1|0 - - 3 - 7 - - 10 - 7 - 5 - - 3|K - H - S - - H K - - H S - - O
22|Harmonic Lantern|Iron Teeth|Gritty|Fast inharmonic metal hits with short distorted repeat tails|142 40|2 0 88 79 25 19 52|0 0 48 38 53 0|2 26 60 17 54 80 24 62 0|4 35 61|12 32 25|2 32|36 2 4 4 8 63 49 48 0 0|0! 0 7 - 3* - 10 0 0! - 7 3 - 12* - 5|KH H K H SH H K H KH H K H SH H T O
24|Amber Choir|Static Bloom|Gritty|Irregular FM shards across a moving granular cloud|106 90|3 1 82 58 43 37 55|17 12 64 37 62 1|0 42 50 12 72 81 63 88 12|4 30 50|20 55 36|0 24|43 2 5 3 7 66 52 58 1 1|0 - 7 - 3 0 - 10 - 0 12 - 7 - 3 -|K H - H R - K H K - H - S H - O
25|Slow Aurora|Furnace Dub|Gritty|Low plucks with long spring-like repeats, strong midrange drive|92 160|4 1 39 48 57 52 62|16 12 48 32 78 0|2 44 68 62 46 48 38 92 7|4 26 44|24 65 41|2 32|38 1 0 2 16 37 37 50 0 0|0! - - 7 - 3 - 10 0 - 0 - 5 - 7 -|K - H - S - K H K - H - S - - O
26|Clouded Strings|Broken Circuit|Gritty|Ratchet stutters and chopped subharmonic fragments|132 65|3 0 76 74 28 23 54|10 -12 68 50 42 0|0 30 49 9 76 85 29 56 -12|4 37 64|10 29 24|1 33|41 1 2 4 5 55 50 50 0 0|0! 0* - 7 3 - 0* 10 0 - 12* - 3 - 7 -|K H KH H S H KH H K H KH H S H K O
28|Blue Horizon|Black Coil|Gritty|Slow low resonant coil, dark octave ghosts and self-recycling delay|84 20|1 2 65 35 88 76 53|35 -12 69 26 91 1|2 38 63 74 38 66 62 83 0|4 22 42|33 81 53|2 0|40 1 0 0 16 29 37 50 1 1|0 - - - 7 - - - 3 - - - 10 - - -|K - - - R - H - K - - - R - H -
33|Spectral Ash|Shattered Glass|Gritty|Bright modal fragments with jagged grain trails and compact drums|126 80|0 1 81 84 39 26 52|13 12 57 49 58 0|0 39 48 14 70 87 40 83 12|4 25 46|14 43 28|2 28|52 2 3 3 11 60 55 47 0 1|0! - 7 12 - 3 - 10 0 - 15 - 7 3 - 12|KH H - H RH H K H KH H - H RH - K O
35|Rain on Glass|Corroded Pulse|Gritty|Two detuned registers, controlled ringing repeats and heavy pulse|112 70|3 1 63 59 55 44 57|28 12 66 41 70 1|2 33 57 41 50 70 56 72 -12|4 32 54|19 55 38|1 29|36 1 4 3 9 43 46 50 0 1|0! - 0 7 - 10 3 - 0! - 12 7 - 5 3 -|K H - H S H K H K H KH H S H - O
36|Orbit Weaver|Pocket Wire|Groove|Swung muted-string octave bass, kick and ghost rims|108 185|2 0 40 53 32 37 64|12 12 45 39 43 0|2 14 19 24 50 47 32 59 0|4 12 20|11 35 25|0 37|40 1 0 4 8 34 43 50 0 0|0! - 0 12 - 3 5 - 7 - 10 7 - 5 3 -|KH H - H SR H K H K H KH H S H R O
37|Three Moons|Velvet Pocket|Groove|Relaxed syncopated sympathetic bass with a warm backbeat|96 210|1 1 32 42 49 48 67|15 12 35 32 61 0|1 16 12 34 40 35 43 72 0|2 14 23|14 47 29|0 34|45 1 0 3 8 31 48 50 0 0|0! - - 7 - 10 12 - 0 - 3 - 5 7 - 10|K - H H S - KH H K H - H S R - O
38|Clock Division|Rubber City|Groove|Springy FM bass, syncopated sevenths and short drum fills|118 155|3 0 50 56 38 22 60|12 0 48 35 48 0|2 12 16 19 48 47 31 64 5|4 17 27|10 32 23|1 36|41 1 2 4 8 38 47 50 0 0|0! 0 - 10 7 - 0 3 - 12 - 10 7 - 5 -|KH H K H S H - H KH H - H S H K O
39|Uncertain Paths|Disco Relay|Groove|Four-on-floor dance bass with octave skips and bright hats|122 90|4 1 49 61 48 42 60|20 12 40 43 61 1|2 18 23 32 49 49 39 83 7|2 20 34|19 49 34|1 38|43 0 0 4 16 36 46 50 0 0|0! 12 0 - 7 12 7 - 5 12 5 - 10 12 10 -|K H H O KS H H O K H H O KS H H O
41|Solar Pendulum|Backbeat Bloom|Groove|Round chordal chanks between kick and snare, moving bright accents|104 170|4 2 48 49 56 46 59|22 7 43 38 68 1|0 16 19 22 52 45 43 76 7|2 16 29|19 48 32|0 35|48 0 0 4 8 33 47 50 0 0|0 - 4 - 7 9 - 7 0 - 2 4 - 7 - 11|K H H - S H K H K - H H S H R O
43|Fifth Avenue|Sidewalk Skip|Groove|Staccato rim-and-clap groove with chromatic approach notes|114 130|0 1 60 58 31 27 63|12 12 47 38 46 0|2 13 20 24 44 49 33 66 0|4 12 22|12 36 26|2 35|38 2 1 4 8 39 50 50 0 0|0! - 3 4 - 7 - 10 0 1 - 3 7 - 6 7|KH H - R SC H K H K H R H SC - K O
45|Glass Staircase|Syncopated Sun|Groove|Marimba-like modal groove with hand-percussion and a major sixth|112 145|0 2 46 66 50 35 65|19 12 38 45 64 1|0 21 15 27 54 50 31 79 12|2 12 25|20 55 34|2 31|50 0 0 3 12 47 52 50 0 0|0! - 7 9 - 4 7 - 2 - 5 7 - 9 12 -|K H R H T H - B K H R H T H C O
48|Velour Keys|Midnight Shuffle|Groove|Laid-back minor bass with swung hats and snare ghost fills|92 235|1 1 43 38 56 61 65|16 0 39 27 65 1|2 20 26 38 40 38 50 80 -5|4 10 18|17 57 31|0 35|40 1 0 3 8 29 44 50 0 0|0! - - 3 7 - 10 - 0 - 5 7 - 3 - 2|K H - H S H R H K H - H SR H - O
49|Random Lanterns|Clap Theory|Groove|Funky octave figure and bright claps punctuated by ratchets|120 120|3 1 56 62 37 34 58|15 12 56 38 52 0|0 17 18 16 58 52 42 71 7|4 15 25|12 37 25|1 36|43 1 2 4 8 37 50 50 0 0|0! - 12 10 - 7 3 0 - 0* 12 - 7 10 - 5|KH H K H C H KH H K H - H SC H K O
50|Analog Dawn|Golden Meter|Groove|Loose half-time groove with ringing string harmonics and deep bass|102 155|2 1 46 45 64 52 63|24 12 44 33 74 1|1 24 24 46 44 44 52 84 5|2 22 36|24 65 41|0 34|45 1 0 3 16 38 49 50 0 0|0 - 7 - - 10 - 12 0 - - 3 - 5 - 7|K H - H R H K H SH H - H R H K O
51|Circuit Shuffle|Neon Highway|Synthwave|Driving minor octave bass, big electronic snare and chorus|116 0|3 0 52 55 49 37 57|29 12 46 38 75 1|2 24 35 35 46 44 38 88 7|2 24 44|27 66 44|1 36|40 1 0 4 16 32 50 50 0 0|0! 12 0 12 0 12 3 12 8 12 8 12 10 12 10 12|KH H H H S H H O KH H H H S H H O
54|Soft Percussion|Chrome Sunset|Synthwave|Warm major-seventh arpeggio with soft octave strings|92 0|4 2 42 48 83 50 56|35 12 36 32 92 2|1 34 24 56 40 39 45 91 12|2 29 48|38 82 57|1 23|48 0 0 2 16 30 48 50 0 0|0 4 7 11 12 11 7 4 5 9 12 16 17 16 12 9|K H - H S - H - K H - H S - H O
55|Splinter Beat|Night Drive|Synthwave|Dark FM bass ostinato and octave answers, steady retro drums|108 0|3 0 46 49 52 42 60|23 12 54 33 67 1|2 22 33 40 44 44 45 82 0|4 18 28|22 64 38|1 37|38 1 0 4 16 29 47 50 0 0|0! 0 12 0 7 0 12 0 8 8 15 8 10 10 17 10|KH H H H S H H O KH H KH H S H H O
56|Rim Constellation|Laser Arcade|Synthwave|Brisk bright FM arpeggios and climbing octave stabs|128 0|3 1 68 72 44 27 54|21 12 62 45 61 1|0 19 22 18 56 62 36 77 12|2 18 33|18 49 31|1 32|48 1 0 4 16 45 50 50 0 0|0 7 12 15 19 15 12 7 3 10 15 19 22 19 15 10|K H KH H S H H O K H KH H S H H O
57|Phase Garden|VHS Memory|Synthwave|Soft pitch-shifted strings, gentle wow and a half-time groove|83 40|1 2 38 31 92 59 55|38 12 36 26 95 2|1 40 27 74 41 33 53 91 12|2 30 52|43 88 62|1 22|45 1 0 1 16 24 45 50 0 0|0 - 7 - 12 - 15 - 8 - 12 - 19 - 15 -|K - H - - - H - S - H - K - H O
58|Hollow Comets|Purple Horizon|Synthwave|Broad minor sustained fifths with slow celestial chorus|76 0|2 2 30 34 95 55 52|39 7 39 29 96 2|3 44 20 82 35 32 62 95 0|2 32 52|49 92 65|1 0|43 1 0 0 16 25 43 50 0 0|0 - - - 7 - - - 3 - - - 10 - - -|K - - - S - H - K - - - S - H -
60|Falling Orbits|Digital Romance|Synthwave|Bright major arpeggio with rising sixths and broad tape echoes|110 0|4 2 49 61 68 39 56|31 12 41 41 86 2|2 31 38 47 44 43 42 92 7|2 25 47|35 78 52|1 28|45 0 0 4 16 33 52 50 0 0|0 4 7 12 9 7 4 7 5 9 12 17 14 12 9 12|KH H H O S H H O K H KH H S H H O
61|Engine of Dreams|Turbo Palace|Synthwave|Energetic repeating bass with gated-style short reverb and bright octave|124 0|3 1 65 63 40 34 55|26 12 52 46 65 1|2 20 31 26 52 54 34 79 0|4 19 32|19 46 34|1 38|41 1 0 4 16 37 50 50 0 0|0! 12 0 7 0 12 3 7 8 15 8 12 10 17 10 14|KH H H H SC H KH O KH H H H SC H KH O
62|Last Resonance|Afterglow City|Synthwave|Slow melodic retro ballad with a wide fifth and light clap|88 0|0 2 44 47 85 49 54|34 12 36 31 94 2|1 34 21 62 42 37 49 94 12|2 28 42|44 89 61|1 25|48 1 0 1 16 29 47 50 0 0|0 - 7 12 - 15 - 12 8 - 12 19 - 15 - 12|K - H - C - H - K - H - C - H O
63|Ocean of Bells|Electric Dawn|Synthwave|Ascending minor-to-major broken chords and wide strummed octaves|100 0|4 2 56 52 74 57 58|30 12 48 37 88 2|2 28 33 48 48 43 43 89 5|2 26 45|36 81 54|1 30|43 0 0 3 16 35 50 50 0 0|0 3 7 12 7 3 7 10 5 9 12 17 12 9 12 16|K H H O S H H O KH H H O S H H O
"""

def load_designs():
    rows=[]
    for line in DATA.strip().splitlines():
        parts=line.split('|');assert len(parts)==15,(parts[2],len(parts))
        slot,old,name,group,why,*settings,melody,drums=parts
        vals=[list(map(int,part.split())) for part in settings]
        assert [len(v) for v in vals]==[2,7,6,9,3,3,2,10],(name,[len(v) for v in vals])
        root=vals[-1][0];notes=[];flags=[]
        for tok in melody.split():
            if tok=='-': notes.append(root);flags.append(0);continue
            f=1|(2 if '!' in tok else 0)|(8 if '*' in tok else 0)
            notes.append(root+int(tok.rstrip('!*')));flags.append(f)
        bits={x:1<<i for i,x in enumerate('KSTHOCBR')}
        drum=[sum(bits[ch] for ch in tok) if tok!='-' else 0 for tok in drums.split()]
        assert len(notes)==len(flags)==len(drum)==16 and all(12<=x<=120 for x in notes)
        assert all(0<=x<=255 for x in drum)
        rows.append(dict(slot=int(slot),old=old,name=name,group=group,why=why,settings=vals,notes=notes,flags=flags,drums=drum))
    assert len(rows)==len({r['slot'] for r in rows})==len({r['name'] for r in rows})==30
    assert [sum(r['group']==g for r in rows) for g in ('Gritty','Groove','Synthwave')]==[10,10,10]
    return rows

def carray(x):return '{'+','.join(map(str,x))+'}'
def author_source(rows):
    data=[]
    for r in rows:
        group=('Gritty','Groove','Synthwave').index(r['group'])
        data.append('{'+str(r['slot']-1)+','+str(group)+','+','.join(carray(v) for v in r['settings']+[r['notes'],r['flags'],r['drums']])+'}')
    return r'''
typedef struct {
    uint8_t slot,group;
    int16_t tempo[2],r1[7],r2[6],sky[9],fx[3],rev[3],dr[2],orb[10];
    uint8_t notes[16],flags[16],drums[16];
} rs13i_recipe_t;
static const rs13i_recipe_t rs13i_recipes[] = {RECIPES};
static void rs13i_make(const rs13i_recipe_t* r){
    const int16_t *a=r->r1,*b=r->r2,*s=r->sky,*o=r->orb;
    const unsigned group=r->group,orb=o[8],r2orb=o[9];
    project_slot=r->slot;if(!project_load_slot())abort();
    ls_param[LS_PLAY]=0;ls_param[LS_BPM]=r->tempo[0];ls_param[LS_SWING]=r->tempo[1];
    ls_param[LS_PATTERN]=0;ls_param[LS_TRANSPOSE]=orb?o[0]-60:0;
    ls_param[LS_CHANCE]=0;ls_param[LS_RATE]=2;ls_param[LS_TARGET]=1;ls_param[LS_SHAPE]=1050;
    ls_clock_mode=0;keys_grain=0;key_oct=0;
    le_param[LP_RES_MODEL]=a[0];le_param[LP_RES_POLY]=a[1];
    le_param[LP_RES_STRUCT]=a[2]*10;le_param[LP_RES_BRIGHT]=a[3]*10;
    le_param[LP_RES_DAMP]=a[4]*10;le_param[LP_RES_POS]=a[5]*10;
    le_param[LP_RES_TUNE]=0;le_param[LP_RES_EXCITE]=0;le_param[LP_RES_OUT]=a[6]*10;
    le_param[LP_USB_RES]=le_param[LP_USB_LOC]=le_param[LP_USB_OUT]=0;
    le_sky_enabled=1;le_param[LP_RES_LOC]=group==0?570:group==1?520:610;
    le_param[LP_LOC_OUT]=group==0?400:group==1?380:480;
    le_param[LP_LOC_MODE]=s[0];le_param[LP_LOC_QUALITY]=0;
    le_param[LP_LOC_BLEND]=s[1]*10;le_param[LP_LOC_FB]=s[2]*10;
    le_param[LP_LOC_SIZE]=s[3]*10;le_param[LP_LOC_DENS]=s[4]*10;
    le_param[LP_LOC_TEX]=s[5]*10;le_param[LP_LOC_POS]=s[6]*10;
    le_param[LP_LOC_SPREAD]=s[7]*10;le_param[LP_LOC_PITCH]=s[8];
    le_param[LP_LOC_FREEZE]=0;le_param[LP_LOC_VERB]=0;
    le_r2_set(LE_R2_VOLUME,b[0]*10);le_r2_set(LE_R2_TUNE,b[1]);
    le_r2_set(LE_R2_STRUCTURE,b[2]*10);le_r2_set(LE_R2_BRIGHTNESS,b[3]*10);
    le_r2_set(LE_R2_DAMPING,b[4]*10);le_r2_set(LE_R2_POLY,b[5]);
    le_r2_set(LE_R2_POSITION,(100-a[5])*10);le_r2_set(LE_R2_FX,0);
    le_mfx_set(0,r->fx[0]);le_mfx_set(1,r->fx[1]);le_mfx_set(2,r->fx[2]);
    le_master_mix=r->rev[0]*10;le_master_decay=r->rev[1]*10;le_master_amount=r->rev[2]*10;
    le_drum_kit=r->dr[0];le_drum_volume=r->dr[1]*10;le_drum_send=group==2?150:group==1?80:100;
    /* No implicit source routing; one explicit source per pitch/strum. */
    rs_orb_set_source(OP_STRUM,orb);rs_orb_set_source(OP_PITCH,orb);
    rs_orb_set_source(OP_DRUM,r->dr[1]?1:0);rs_r2_standard=r2orb?0:3;
    for(unsigned i=0;i<7;i++)for(unsigned j=0;j<4;j++)rs_orb_set_route(i,j,ORB_OFF);
    rs_orb_set_route(0,0,ORB_STRUM);rs_orb_set_route(1,0,ORB_CLOCK);
    rs_orb_set_route(3,0,2);rs_orb_set_route(2,0,RS_ORB_R2_STR);rs_orb_set_route(5,0,RS_ORB_R2_PIT);
    if(orb&&o[2]==5)rs_orb_set_route(1,1,ORB_STRUM);
    if(group==0&&s[0]==0)rs_orb_set_route(2,1,ORB_SKY);
    rs_orb_set_route(0,2,ORB_KICK);rs_orb_set_route(1,2,ORB_KICK+3);
    rs_orb_set_route(2,2,ORB_KICK+1);
    if(group==1||group==2)rs_orb_set_route(2,3,ORB_KICK+5);
    rs_orb_set_control(OP_RATE,rs_orb_rate_anchor[o[3]]);
    rs_orb_set_control(OP_JITTER,group==0?28:group==1?12:0);
    rs_orb_set_control(OP_DEJA,o[7]*10);
    rs_orb_set_control(OP_DENSITY,group==0?420:480);
    rs_orb_set_control(OP_LENGTH,((o[4]-1)*1000+7)/15);
    rs_orb_set_control(OP_STEPS,group==0?720:group==1?800:850);
    rs_orb_set_control(OP_SPREAD,o[5]*10);rs_orb_set_control(OP_BIAS,o[6]*10);
    rs_orb_set_scale(o[1]);rs_orb_set_tmode(o[2]);rs_y_migrate();
    rs_dv_set(0,0);rs_dv_set(1,0);rs_gate_width=group==0?36:group==1?31:54;
    rs_gate_random=group==0?5:group==1?2:0;rs_cv_range=0;
    /* Original 16-step phrases. Pattern 2 adds an octave turnaround,
       patterns 3/4 add alternate drum fills, 5–8 add a last-beat variation. */
    for(unsigned p=0;p<LS_PATTERNS;p++){
        ls_pat[p].length=16;memset(ls_pat[p].pad,0,sizeof ls_pat[p].pad);
        for(unsigned j=0;j<LS_STEPS;j++){
            ls_pat[p].step[j].note=j<16?r->notes[j]:o[0];
            ls_pat[p].step[j].flags=j<16?r->flags[j]:0;
            ls_drums[p][j]=j<16?r->drums[j]:0;
            if(j>=16)continue;
            if(p==1&&j>=12&&(r->flags[j]&LS_ON))ls_pat[p].step[j].note+=12;
            if((p==2||p==3)&&j==15)ls_drums[p][j]|=p==2?4:32;
            if(p>=4&&j==14){ls_pat[p].step[j].note=o[0]+7;ls_pat[p].step[j].flags=LS_ON;}
            if(p>=4&&j==15)ls_drums[p][j]|=16;
            if((r->flags[j]&LS_ACCENT)&&ls_drums[p][j])ls_pat[p].step[j].flags|=LS_DRUM_ACCENT;
        }
    }
    /* Limited modulation (no uncontrolled feedback or pitch wobble). */
    mod_defaults(&mod_ui);
    const uint16_t lfo_rate[3][4]={{18,29,43,71},{14,22,33,47},{7,12,19,31}};
    const int8_t amount[3][4]={{8,5,11,4},{6,4,5,3},{4,3,7,4}};
    for(unsigned k=0;k<4;k++){
        mod_ui.lfo[k].increment=lfo_rate[group][k]*42950u;
        mod_ui.lfo[k].waveform=(group==0&&k==3)?4:k==1?1:0;
        mod_ui.lfo[k].depth=32767;
        mod_ui.lfo[k].offset=0x40000000u*k;
        unsigned dest=k==0?4:k==1?2:k==2?5:group==0?12:11;
        mod_ui.route[k]=(le_mod_route_t){(uint8_t)(4+k),(uint8_t)dest,amount[group][k]};
    }
    mod_ui.count=4;
    if(orb||r2orb){
        mod_ui.route[mod_ui.count++]=(le_mod_route_t){3,9,4};
    }
    if(a[0]==3){
        mod_ui.env_source=orb?2:1;mod_ui.env_mode=0;
        mod_ui.attack=group==2?40:17;mod_ui.decay=group==2?260:135;
        mod_ui.sustain=group==2?37000:23000;mod_ui.release=group==2?460:180;
        mod_ui.route[mod_ui.count++]=(le_mod_route_t){8,2,group==0?10:7};
        if(orb)rs_orb_set_route(0,1,ORB_ENV);
    }
    if(!le_mod_valid(&mod_ui))abort();
}
static void rs13i_dump(void){
    for(unsigned i=0;i<sizeof rs13i_recipes/sizeof rs13i_recipes[0];i++){
        project_t p={0};rs13i_make(&rs13i_recipes[i]);
        capture_core(&p.core);capture_extra(&p);
        printf("RS13I %u ",(unsigned)rs13i_recipes[i].slot+1);
        const uint8_t* b=(const uint8_t*)&p;
        for(unsigned j=0;j<sizeof p;j++)printf("%02x",b[j]);
        printf("\n");
    }
}
'''.replace('RECIPES',',\n'.join(data))

def records(s):
    matches=list(re.finditer(r'\{\.raw=\{([0-9,]+)\}\}',s))
    assert len(matches)==64
    return matches,[bytes(map(int,m.group(1).split(','))) for m in matches]

def patch(root,rows,work):
    a=root/'firmware/apps/locus/app.c';h=root/'host/sim.c'
    s=a.read_text();base_h=h.read_text()
    prior=json.loads((root/'build/stage13h/overdrive-presets.json').read_text())
    matches,old=records(s);assert len(prior)==64
    for i,b in enumerate(old):
        assert len(b)==1184 and hashlib.sha256(b).hexdigest()==prior[i]['sha256'],i
    names=[r['name'] for r in prior];selected={r['slot']:r for r in rows}
    for r in rows:assert names[r['slot']-1]==r['old'],r
    assert base_h.count('#include "app.c"')==1
    anchor='    if(str_eq(cmd,"stage13hcheck")){';assert base_h.count(anchor)==1
    h.write_text(base_h.replace('#include "app.c"','#include "app.c"\n'+author_source(rows)).replace(anchor,'    if(str_eq(cmd,"stage13idump"))rs13i_dump();\n'+anchor))
    try:
        build_host(root,work);out=run(root,['stage13idump']).stdout
    finally:h.write_text(base_h)
    rec={int(i):bytes.fromhex(v) for i,v in re.findall(r'^RS13I (\d+) ([0-9a-f]+)$',out,re.M)}
    assert set(rec)==set(selected) and all(len(b)==1184 for b in rec.values()),out[-1000:]
    final=list(old)
    for slot,b in rec.items():
        r=selected[slot];names[slot-1]=r['name'];final[slot-1]=b
        assert b[1101:1104]==bytes(r['settings'][4]),(slot,list(b[1101:1104]))
    assert len(set(names))==len(set(final))==64
    for i,m in reversed(list(enumerate(matches))):
        if i+1 in selected:s=s[:m.start(1)]+','.join(map(str,final[i]))+s[m.end(1):]
    s,n=re.subn(r'static const char\* const rs_factory_names\[64\]=\{[^\n]+\};',
        'static const char* const rs_factory_names[64]={'+','.join(json.dumps(n) for n in names)+'};',s)
    assert n==1
    a.write_text(s)
    _,verify=records(s)
    assert verify==final and sum(x!=y for x,y in zip(old,final))==30
    checks=[]
    for r in rows:
        t,r1,r2,sky,fx,rev,dr,orb=r['settings']
        checks.append('{'+','.join(map(str,[r['slot']-1,t[0],t[1],r1[0],sky[0],sky[2]*10,sky[8],fx[0],fx[1],fx[2],orb[8],0 if orb[9] else 3,1 if dr[1] else 0]))+'}')
    test=r'''
    if(str_eq(cmd,"stage13icheck")){
        static const int16_t v[][13]={CHECKS};
        uint32_t epoch=project_epoch;
        for(int i=0;i<64;i++){
            project_slot=i;if(!project_load_slot()||ls_param[LS_PLAY]||35+text_w(&FONT_S,rs_factory_names[i])>190)abort();
            if(!valid_core(&rs_factory_records[i].p.core)||!le_mod_valid(&mod_ui))abort();
        }
        for(unsigned k=0;k<sizeof v/sizeof v[0];k++){
            const int16_t* e=v[k];project_slot=e[0];if(!project_load_slot())abort();
            if(ls_param[LS_BPM]!=e[1]||ls_param[LS_SWING]!=e[2]||
               le_param[LP_RES_MODEL]!=e[3]||le_param[LP_LOC_MODE]!=e[4]||
               le_param[LP_LOC_FB]!=e[5]||le_param[LP_LOC_PITCH]!=e[6]||
               le_mfx_get(0)!=e[7]||le_mfx_get(1)!=e[8]||le_mfx_get(2)!=e[9]||
               prm_get(O_STRUM)!=e[10]||prm_get(O_PITCH)!=e[10]||
               rs_r2_standard!=e[11]||prm_get(O_DRUM)!=e[12])abort();
            if(ls_pat[0].length!=16)abort();
        }
        if(epoch!=project_epoch)abort();
        puts("STAGE13I PASS 30 collection patches, all 64 valid, no factory recall writes");
    }
'''.replace('CHECKS',','.join(checks))
    h.write_text(base_h.replace(anchor,test+anchor))
    report=[]
    for i,b in enumerate(final):
        r=dict(selected.get(i+1,{}))
        r.update(slot=i+1,name=names[i],changed=i+1 in selected,sha256=hashlib.sha256(b).hexdigest(),before_sha256=hashlib.sha256(old[i]).hexdigest())
        report.append(r)
    return report

def main(root):
    work=root/'build/stage13i';work.mkdir(parents=True,exist_ok=True)
    prev=json.loads((root/'build/stage13h/verification.json').read_text())
    assert prev['overdrive_presets']==13 and prev['factory_rendered']==64
    report=patch(root,load_designs(),work);build_host(root,work)
    result=run(root,['stage13icheck']).stdout;print(result,flush=True);assert 'STAGE13I PASS' in result
    # R2 source and navigation are still checked on the unchanged engine.
    for k in range(4):
        result=run(root,[f'stage13hsource {k}']).stdout;assert 'SOURCE PASS' in result
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    pcm_hashes=set()
    for r in report:
        i=r['slot']-1;path=work/'render.wav'
        lines=['master 800','frames 10',f'knob PRESET {i+1}','frames 3']
        if not r['changed'] and 41<=i<=48:
            third=10 if i in (43,45) else 11
            lines+=['key 7 down',f'key {third} down','key 14 down','frames 600','key 7 up',f'key {third} up','key 14 up','frames 140']
        else:lines+=tap('PLAY')+[f'frames {1000 if r.get("group")=="Gritty" else 650}']+tap('PLAY')+['frames 150']
        run(root,lines+[f'wav {path}'])
        v=stats(path);r.update(v)
        assert v['peak']>=40 and v['rms']>=3 and not v['clip_samples'],(r['slot'],r['name'],v)
        with wave.open(str(path),'rb') as w:
            digest=hashlib.sha256(w.readframes(w.getnframes())).hexdigest()
        assert digest not in pcm_hashes,r['name'];pcm_hashes.add(digest)
        print(r['slot'],r['name'],r.get('group','Retained'),v['peak'],v['rms'],flush=True)
    path.unlink()
    (work/'factory-collections.json').write_text(json.dumps(report,indent=2)+'\n')
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=prev['ram_free'] and pool>=prev['pool_free'],(ram,pool,prev)
    assert not list(build.OUT.rglob('*.fwsc'))
    result=dict(replaced=30,retained_exact=34,collections={'Gritty':10,'Groove':10,'Synthwave':10},
       rendered=64,unique_pcm=len(pcm_hashes),all_audible=True,clipping_samples=0,user_abi_unchanged=True,
       ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest())
    (work/'verification.json').write_text(json.dumps(result,indent=2)+'\n');print(result)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())
