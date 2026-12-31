/* SPDX-License-Identifier: GPL-3.0-only
 * Factory sound recipes for RESONANT SKY. This file is compiled into the
 * host-only generator; the native app receives immutable project records. */
typedef struct {
    const char *name;
    uint8_t family,bpm,scale,tmode,rate,length,model,poly,structure,bright,damp;
    uint8_t sky,mix,spread,deja,jitter,r2,wet;
} rs_factory_recipe_t;
/* family: 0 metallic, 1 organ, 2 pad, 3 grain, 4 generative,
 * 5 keyboard arp, 6 rhythm, 7 experimental. Rate is the native rate index.
 * Sky 0..3 modes, 4 bypass. All continuous fields are percentages. */
static const rs_factory_recipe_t rs_recipes[]={
 {"Glass Orbits",0,128,0,0,4,16,0,0,75,78,43,0,35,45,50,5,0,26},
 {"Frozen Cathedral",1,60,0,5,0,8,3,2,44,32,94,3,52,26,48,0,54,55},
 {"Velvet Machine",1,76,1,0,1,8,1,2,31,35,88,1,34,29,41,2,38,36},
 {"Broken Satellites",7,132,1,5,3,7,2,0,72,74,43,2,37,64,62,8,24,24},
 {"Celestial Organ",1,68,0,0,0,12,3,2,38,40,93,1,36,25,43,0,48,45},
 {"Silver Rain",0,114,2,0,2,12,0,1,58,73,62,0,28,52,45,3,0,25},
 {"Tidal Drift",2,48,0,5,0,8,1,2,38,26,94,1,43,24,46,1,31,46},
 {"Clockwork Garden",4,108,2,4,2,12,4,1,44,61,62,2,27,50,47,1,26,24},
 {"Binary Stars",4,102,0,0,2,8,2,1,47,59,70,0,23,34,50,1,40,29},
 {"Ghost Choir",1,66,1,5,0,12,3,2,56,28,95,3,58,23,44,0,52,50},
 {"Lunar Machinery",6,126,2,2,4,16,3,0,64,67,36,2,20,44,50,2,0,18},
 {"Pelog Moon",0,92,3,0,2,12,0,1,77,59,72,0,33,45,41,2,0,31},
 {"Fractured Memory",3,112,1,5,3,7,2,1,61,49,64,0,55,72,57,8,24,28},
 {"Submerged Piano",2,55,1,5,0,8,4,2,30,31,90,1,42,30,48,0,25,42},
 {"Living Sky",7,84,0,3,1,16,1,2,45,44,84,3,44,36,48,3,38,47},
 {"Deep Space",2,42,2,5,0,16,3,2,59,21,98,3,59,16,48,0,40,62},
 {"Copper Chimes",0,118,0,0,2,8,0,0,61,69,54,4,0,48,45,2,0,21},
 {"Porcelain Steps",0,96,2,0,2,10,4,1,36,60,46,2,21,38,50,2,0,20},
 {"Ice Mallets",0,139,0,0,4,8,0,0,83,85,30,0,19,50,44,1,0,17},
 {"Bhairav Bells",0,80,4,5,1,12,0,1,68,57,78,1,28,34,46,2,18,36},
 {"Shree Gongs",0,72,5,5,0,8,2,1,78,48,83,3,26,37,46,2,0,39},
 {"Harmonic Lantern",1,82,0,0,1,8,4,2,45,48,83,4,0,32,50,1,38,31},
 {"Wooden Organ",1,92,1,0,1,8,1,2,35,38,80,2,19,32,45,1,32,23},
 {"Amber Choir",1,58,2,5,0,12,3,2,43,29,94,3,45,24,46,0,50,49},
 {"Slow Aurora",2,50,0,5,0,12,1,2,35,28,96,0,44,26,49,1,29,48},
 {"Clouded Strings",2,64,1,0,0,16,2,2,51,30,90,1,40,27,48,0,29,40},
 {"Midnight Glass",2,70,2,5,0,9,0,1,64,37,92,3,46,27,45,0,20,45},
 {"Blue Horizon",2,52,5,5,0,8,4,2,36,24,94,1,49,25,44,0,31,50},
 {"Dust Bloom",3,98,0,2,2,8,0,1,58,67,51,0,43,49,48,4,0,27},
 {"Grain Fossil",3,76,1,5,1,7,2,1,74,45,68,0,52,55,52,6,19,33},
 {"Loop of Light",3,120,2,0,2,16,4,1,41,58,52,2,37,42,50,0,0,25},
 {"Shimmer Tapes",3,86,0,0,1,12,1,2,40,51,77,1,42,36,52,2,24,36},
 {"Spectral Ash",3,74,4,5,0,12,3,1,62,34,83,3,57,37,44,3,0,48},
 {"Micro Mosaic",3,146,2,0,4,5,0,0,76,79,28,0,40,55,44,5,0,16},
 {"Rain on Glass",3,104,5,3,2,14,2,1,58,58,65,0,38,53,55,5,22,32},
 {"Orbit Weaver",4,116,0,4,2,16,4,1,46,60,60,2,28,39,50,0,27,24},
 {"Three Moons",4,96,1,3,1,9,1,2,43,47,79,0,27,42,53,2,32,35},
 {"Clock Division",4,112,2,4,2,10,0,1,68,64,48,2,24,48,50,0,22,22},
 {"Uncertain Paths",4,90,3,1,1,11,2,1,55,52,72,1,32,63,56,4,25,36},
 {"Locked Garden",4,105,4,0,2,16,4,2,47,54,77,0,25,35,50,1,31,31},
 {"Solar Pendulum",4,124,5,4,2,8,3,1,51,62,55,2,25,38,50,1,25,23},
 {"Prism Keys",5,112,0,0,2,8,0,1,63,71,65,0,22,34,50,0,0,27},
 {"Fifth Avenue",5,100,0,0,2,8,4,2,41,53,77,2,22,29,50,0,0,26},
 {"Violet Harp",5,88,1,0,2,8,1,2,34,60,81,1,29,25,50,0,0,36},
 {"Glass Staircase",5,132,2,0,4,8,0,1,71,77,47,4,0,43,50,0,0,17},
 {"Neon FM",5,125,1,0,4,8,3,1,60,56,48,2,24,29,50,0,0,19},
 {"Snowfall",5,76,3,0,1,8,4,2,45,35,91,3,40,22,50,0,0,42},
 {"Velour Keys",5,94,0,0,2,8,1,2,30,42,87,4,0,24,50,0,0,26},
 {"Random Lanterns",5,110,5,0,2,8,2,1,58,56,71,0,31,37,50,0,0,29},
 {"Analog Dawn",6,105,0,2,4,8,4,1,39,48,51,2,18,32,50,1,0,18},
 {"Circuit Shuffle",6,122,1,2,4,16,0,0,65,62,36,4,0,44,50,2,0,14},
 {"Bronze Ritual",6,88,3,2,2,12,0,1,73,57,65,0,23,35,50,2,0,27},
 {"Eight Bit Dust",6,144,2,5,4,7,2,0,70,74,32,0,22,61,46,6,0,14},
 {"Soft Percussion",6,86,0,0,2,8,1,1,32,34,58,1,20,35,50,2,0,25},
 {"Splinter Beat",6,136,5,2,4,5,3,0,58,67,31,2,22,51,50,3,0,16},
 {"Rim Constellation",6,110,4,2,4,13,0,1,65,66,49,0,22,39,50,2,0,23},
 {"Phase Garden",7,96,0,4,2,13,2,1,52,48,75,2,26,45,50,1,28,35},
 {"Hollow Comets",7,81,1,5,0,11,3,1,67,28,91,3,49,39,48,4,35,46},
 {"Magnetic Dust",7,128,2,5,4,7,0,0,79,73,36,0,42,83,59,8,24,23},
 {"Falling Orbits",7,70,3,3,0,16,4,2,42,38,89,1,44,33,49,3,31,49},
 {"Engine of Dreams",7,104,4,4,2,8,3,2,54,53,77,0,36,46,50,3,37,36},
 {"Last Resonance",7,46,5,5,0,16,1,2,31,26,98,3,57,22,48,0,32,60},
 {"Ocean of Bells",2,62,3,5,0,16,0,2,66,37,93,3,45,32,49,1,25,48},
 {"Night Organ",1,70,5,5,0,8,3,2,44,28,95,1,35,24,47,0,46,47}
};
/* Curated per-sound parameters: no modulo-derived macro variation.
   Motion profiles: 0 struck metals, 1 organ, 2 slow pad, 3 pulse/counterpoint,
   4 groove, 5 grain fragments, 6 experimental atmosphere, 7 live keys. */
typedef struct {
    uint8_t steps,tbias,xbias; int8_t transpose;
    uint8_t position,r1; int8_t r2tune;
    uint8_t r2str,r2bright,r2damp,skypos,size,density,texture,feedback,stereo;
    int8_t skypitch; uint8_t decay,send,motion;
} rs_sound_detail_t;
static const rs_sound_detail_t rs_details[]={
 {77,48,54,0,32,72,0,48,42,60,32,24,50,68,29,68,0,48,46,0} /* Glass Orbits: Clear metallic strikes, recurring major-scale figure, short grains answer the dry attack. */,
 {91,44,45,-12,35,52,12,43,30,93,42,78,40,45,18,80,0,87,60,1} /* Frozen Cathedral: Spacious organ, fifth-and-octave pitch family, soft sustained upper voices and a long spectral tail. */,
 {85,42,48,-12,38,62,0,32,33,91,30,62,44,37,14,63,0,75,49,2} /* Velvet Machine: Low minor sympathetic strings with gently chorused body and softened attacks. */,
 {74,37,53,0,26,64,12,67,48,54,58,24,44,72,32,71,0,48,40,5} /* Broken Satellites: Sparse offbeat string fragments and short recirculating delay, deliberate occasional disorder. */,
 {85,46,46,-12,47,58,12,40,32,92,44,71,42,47,18,70,0,82,55,1} /* Celestial Organ: Major seventh colour, warm low register, stable fifths above a lightly stretched body. */,
 {78,42,57,0,43,73,0,50,45,60,40,18,46,62,20,74,12,59,42,0} /* Silver Rain: Pentatonic droplets; longer decay and bright octave grains, not a continuous wash. */,
 {91,42,43,-12,52,61,12,35,26,95,60,82,38,36,20,79,0,87,55,2} /* Tidal Drift: Slow tidal swell with sparse tonic/fifth events, a high halo and no drum attack. */,
 {79,44,51,0,35,65,12,45,46,65,34,42,45,55,30,57,0,48,39,3} /* Clockwork Garden: Stable interlocking clock ratios, pentatonic chime chords and repeating echo. */,
 {85,50,48,0,28,58,12,45,42,69,45,38,46,45,19,71,0,60,45,3} /* Binary Stars: Two complementary strings alternate on T1/T3; related chord tones rather than unrelated wide melodies. */,
 {85,42,43,-12,45,53,12,51,24,96,51,77,33,46,22,82,0,90,63,1} /* Ghost Choir: Dark minor choir with quiet upper formant, slow vowel shifts and spacious spectral sustain. */,
 {78,39,46,-12,30,65,0,42,40,58,26,22,45,61,23,47,0,38,35,4} /* Lunar Machinery: Tight mechanical FM bass accents with programmed trigger backbeat, small delay and clear drums. */,
 {75,38,47,0,41,68,0,47,36,70,36,35,45,55,24,76,0,68,45,0} /* Pelog Moon: Pelog-derived bell colours, relaxed attacks, round overtones and gently scattered grains. */,
 {72,43,49,0,29,59,0,55,41,68,57,15,64,70,32,73,-12,55,42,5} /* Fractured Memory: Short fractured grains reveal a minor string figure instead of drowning it. */,
 {85,42,44,-12,49,62,12,36,33,90,59,66,43,33,20,74,0,84,55,2} /* Submerged Piano: Low chordal struck body with washed upper strings; retain a recognizable piano-like transient. */,
 {86,43,49,-12,42,58,12,43,35,88,45,74,47,43,21,83,0,84,58,2} /* Living Sky: Open major field that evolves between two registers, subtle spectral breathing and broad stereo. */,
 {93,43,44,-12,41,53,-12,40,21,97,66,87,33,31,19,87,0,94,65,1} /* Deep Space: Extremely slow tonic/fifth drone, dark FM and long diffuse decay; leave room between strums. */,
 {79,40,52,0,30,77,0,48,40,65,38,30,45,45,0,50,0,51,44,0} /* Copper Chimes: Dry warm copper bells, small spatial reverb, full transient preserved. */,
 {78,45,55,0,49,73,0,42,37,55,31,27,46,48,23,61,0,48,40,0} /* Porcelain Steps: Short porcelain chord tones separated by a small stereo echo. */,
 {77,39,54,0,21,67,0,47,48,50,28,12,49,75,16,63,0,36,35,0} /* Ice Mallets: Fast precise icy attacks, a few subtle micrograins, metallic sparkle without harshness. */,
 {78,38,49,0,44,67,12,47,33,79,48,49,39,45,19,75,0,73,47,0} /* Bhairav Bells: Bhairav-derived weighted pitches, deliberate resonant bell phrasing and gentle high response. */,
 {78,35,44,-12,48,72,0,72,32,80,42,68,39,42,13,73,0,78,51,0} /* Shree Gongs: Low slow struck strings evoke gong overtones with space to develop. */,
 {85,43,49,-12,42,62,12,40,36,88,45,50,40,44,0,58,0,74,47,1} /* Harmonic Lantern: Dry chordal organ layers, gentle ensemble-like reverb; striking harmonics have room. */,
 {85,40,46,-12,39,64,0,30,31,85,33,35,42,42,22,59,0,58,40,2} /* Wooden Organ: Warm wooden minor pipes with close-register companion and a subtle echo. */,
 {89,37,47,-12,49,53,12,40,29,94,59,75,36,43,16,82,0,85,59,1} /* Amber Choir: Pentatonic warm choir, limited pitch movement, rich but restrained spectral ambience. */,
 {86,38,42,-12,46,60,12,34,29,94,62,82,50,38,20,83,0,90,59,2} /* Slow Aurora: Very gradual granulated strings; overlapping tails without frantic note generation. */,
 {85,43,46,-12,38,63,12,46,33,90,57,73,45,42,19,80,0,82,52,2} /* Clouded Strings: Minor string section with restrained pitch range and a soft stretched doubling. */,
 {87,39,45,-12,44,62,12,45,28,89,66,74,36,48,21,86,0,85,55,2} /* Midnight Glass: Dark glass bell pad, very sparse notes sustained by spectral processing. */,
 {86,41,44,-12,50,59,12,35,27,93,63,83,42,35,17,86,0,89,59,2} /* Blue Horizon: Shree-derived open chord space with a soft octave layer and ocean-like sustain. */,
 {77,47,54,0,33,70,0,43,40,64,45,22,55,54,30,70,0,56,43,5} /* Dust Bloom: Grain bursts on rhythmic gates, with a coherent bright modal core and restrained feedback. */,
 {78,40,47,-12,34,64,12,53,32,73,63,29,52,72,32,80,0,65,46,5} /* Grain Fossil: Weathered short grains over slower minor strings and occasional octave fragments. */,
 {78,43,51,0,41,71,0,42,38,61,31,42,48,54,42,62,0,50,42,3} /* Loop of Light: Stable locked phrase with looping delay, feedback high enough for repeats but not runaway. */,
 {85,40,47,0,48,62,12,39,39,78,52,62,42,42,25,75,12,74,49,2} /* Shimmer Tapes: Smooth tape-like stretch, subtle octave-up shimmer, generous dry string body. */,
 {80,35,44,-12,43,64,0,45,30,83,67,73,35,54,18,86,0,85,58,6} /* Spectral Ash: A sparse Bhairav-like FM tone disperses into dark spectral dust. */,
 {78,38,54,0,24,66,0,44,43,50,34,9,66,77,25,68,0,36,34,5} /* Micro Mosaic: Short interlocking micrograins, pentatonic mallets keep the rhythmic texture intelligible. */,
 {77,45,49,0,43,63,12,52,34,68,48,24,51,58,26,78,0,67,45,5} /* Rain on Glass: Independent droplet rhythms alternate acoustic glass strings and small grain reflections. */,
 {79,44,52,0,38,66,12,42,38,62,36,35,46,52,31,65,0,54,41,3} /* Orbit Weaver: Clock-ratio counterpoint on constrained major tones; dry chords anchor the delayed movement. */,
 {85,43,47,-12,49,60,12,38,35,81,48,42,43,45,20,75,0,73,49,3} /* Three Moons: Independent minor pulses and an octave companion move through three overlapping timescales. */,
 {79,43,51,0,31,70,12,43,39,59,29,31,45,58,27,57,0,48,40,3} /* Clock Division: A crisp asymmetric division generates counterpoint, not sixteenth-note noise. */,
 {78,55,48,-12,45,63,12,42,35,77,57,52,43,45,22,74,0,72,49,3} /* Uncertain Paths: Slow, gently changing ratios explore a Pelog-derived weighted note set. */,
 {85,49,49,0,43,62,12,39,34,80,42,40,43,42,20,70,0,66,46,3} /* Locked Garden: A locked 16-step memory becomes a stable tonal garden; vary texture rather than its notes. */,
 {79,56,49,0,35,64,12,45,36,66,32,28,46,51,30,58,0,50,38,3} /* Solar Pendulum: Repeated FM pulses with a counter-swinging octave answer and a short echo. */,
 {78,43,50,0,37,75,0,45,40,60,38,25,45,55,18,70,0,59,43,7} /* Prism Keys: Playable bright modal arpeggio, two-octave ascending notes; grains highlight the attack. */,
 {85,45,50,0,48,75,0,42,35,66,32,39,42,43,24,64,0,62,43,7} /* Fifth Avenue: Warm chord arpeggio with broad, unhurried stereo repeats. */,
 {85,42,50,0,39,74,0,40,35,72,42,59,42,40,17,73,0,74,50,7} /* Violet Harp: Long ringing harp strings, up/down played chords, not random pitch modulation. */,
 {78,44,52,0,25,76,0,45,37,58,37,26,41,55,0,50,0,44,37,7} /* Glass Staircase: Dry, quick descending chimes preserve articulation and finger control. */,
 {78,43,49,0,31,70,0,43,40,61,32,28,46,52,25,58,0,48,40,7} /* Neon FM: Focused FM arpeggio with a clear attack and tempo-related echoes. */,
 {79,41,50,0,45,69,0,44,30,85,56,78,37,38,16,82,0,84,55,7} /* Snowfall: Sparse, playable chord echoes with long decay and an airy spectral tail. */,
 {85,40,50,0,48,79,0,40,31,81,40,55,38,40,0,56,0,71,46,7} /* Velour Keys: Soft close-miked sympathetic strings, slow up/down arp and no granular smearing. */,
 {79,44,50,0,38,72,0,45,35,70,45,32,48,53,23,70,0,66,44,7} /* Random Lanterns: Held notes reordered randomly, subtle grain trail and warm string overtone. */,
 {85,24,45,-12,33,63,0,40,36,57,30,26,43,48,22,51,0,38,33,4} /* Analog Dawn: A steady kick/snare scaffold, pent-up chord bass and restrained stereo delay. */,
 {78,40,50,-12,27,65,0,42,38,53,34,25,40,55,0,50,0,35,30,4} /* Circuit Shuffle: Programmed kick/snare groove, short muted resonator accents and purposeful syncopation. */,
 {78,49,46,-12,43,64,0,46,36,67,40,32,43,54,20,63,0,61,42,4} /* Bronze Ritual: Low bronze bells and hand-percussion-style pulses, ritual rather than random drum spam. */,
 {78,36,52,-12,23,62,0,45,42,50,35,13,53,76,22,61,0,33,30,5} /* Eight Bit Dust: Dry choppy string bass, irregular seven-step loop and short lo-fi grain texture. */,
 {85,43,47,-12,46,65,0,38,31,63,47,39,38,40,15,63,0,59,39,4} /* Soft Percussion: Warm gentle groove with space between hand percussion and mellow string notes. */,
 {78,43,48,-12,27,63,0,42,40,53,28,20,46,65,28,48,0,36,31,4} /* Splinter Beat: Tight five-step FM accents against a stable drum grid, carefully shortened decay. */,
 {78,46,49,0,31,66,0,43,37,59,39,25,45,57,18,62,0,49,39,4} /* Rim Constellation: Sparse rim and bell percussion, a weighted modal phrase, and compact grain accents. */,
 {85,44,50,0,43,63,12,42,35,78,36,44,42,45,33,70,0,74,48,3} /* Phase Garden: Related clock ratios with slightly shifting string harmonics, spacious but steady phase patterns. */,
 {85,41,43,-12,49,57,12,56,27,93,62,75,35,57,23,85,0,88,59,6} /* Hollow Comets: Dark sparse FM formants, resonant minor fifths and a fading spectral comet tail. */,
 {77,34,52,0,24,62,12,61,42,58,48,11,60,75,28,74,0,44,37,5} /* Magnetic Dust: Intentional irregularity and metallic extremes, but pentatonic notes retain a musical center. */,
 {82,43,43,-12,48,59,12,39,30,90,55,76,39,41,20,82,0,86,59,6} /* Falling Orbits: Slow downward-weighted chord clouds with a quiet octave response. */,
 {86,53,47,-12,43,57,12,48,35,83,44,42,46,49,23,78,0,71,48,6} /* Engine of Dreams: Polyrhythmic FM and low/high formant layers, gentle moving grain density. */,
 {93,38,44,-12,54,59,12,34,24,97,70,88,33,36,19,89,0,95,64,2} /* Last Resonance: Long final echoes, stable fifths and near-still spectral space; silence between notes is intentional. */,
 {83,41,46,-12,47,63,12,43,28,92,66,76,40,45,20,85,0,88,59,2} /* Ocean of Bells: Oceanic bell pad with slow Pelog-derived phrases and a sparse upper register. */,
 {89,40,44,-12,49,57,0,39,26,94,56,78,42,38,19,80,0,88,58,1} /* Night Organ: Dark organ chords, constrained weighted notes, gentle stretch and sustained formant warmth. */
};
typedef char rs_recipe_count[(sizeof rs_recipes/sizeof rs_recipes[0]==64)?1:-1];

/* Host-only authoring of complete projects. New data only, no new DSP. */
static void rs_make_factory(unsigned n) {
    const rs_factory_recipe_t *r=&rs_recipes[n];
    const rs_sound_detail_t *d=&rs_details[n];
    const unsigned f=r->family, motion=d->motion;
    const unsigned standard=f==6&&(n==49||n==51||n==53||n==55);
    const unsigned orb=f!=5&&!standard;
    const unsigned pad=motion==1||motion==2, groove=f==6;
    le_param[LP_RES_MODEL]=r->model;
    le_param[LP_RES_POLY]=r->poly;
    le_param[LP_RES_STRUCT]=r->structure*10;
    le_param[LP_RES_BRIGHT]=r->bright*10;
    le_param[LP_RES_DAMP]=r->damp*10;
    le_param[LP_RES_POS]=d->position*10;
    le_param[LP_RES_TUNE]=0;
    le_param[LP_RES_EXCITE]=0;
    le_param[LP_RES_OUT]=d->r1*10;
    /* Keep an audible dry reference; Sky is a parallel texture, not a mask
       over all of the transients. No accidental USB/external excitation. */
    le_param[LP_RES_LOC]=r->sky<4?650:0;
    le_param[LP_LOC_OUT]=r->sky<4?(pad?560:480):0;
    le_sky_enabled=r->sky<4;
    le_param[LP_LOC_MODE]=r->sky<4?r->sky:0;
    le_param[LP_LOC_QUALITY]=n==33||n==51?2:0;
    le_param[LP_LOC_BLEND]=r->mix*10;
    le_param[LP_LOC_POS]=d->skypos*10;
    le_param[LP_LOC_SIZE]=d->size*10;
    le_param[LP_LOC_DENS]=d->density*10;
    le_param[LP_LOC_TEX]=d->texture*10;
    le_param[LP_LOC_PITCH]=d->skypitch;
    le_param[LP_LOC_SPREAD]=d->stereo*10;
    le_param[LP_LOC_FB]=d->feedback*10;
    le_param[LP_LOC_FREEZE]=0;
    le_master_mix=r->wet*10;
    le_master_amount=d->send*10;
    le_master_decay=d->decay*10;
    le_drum_kit=pad?2:groove?(n==49||n==51?1:n==52||n==55?2:0):f==0?2:0;
    le_drum_volume=pad?180:groove?380:260;
    le_drum_send=pad?100:groove?120:80;
    le_r2_set(LE_R2_VOLUME,r->r2*10);
    le_r2_set(LE_R2_STRUCTURE,d->r2str*10);
    le_r2_set(LE_R2_BRIGHTNESS,d->r2bright*10);
    le_r2_set(LE_R2_DAMPING,d->r2damp*10);
    le_r2_set(LE_R2_POSITION,(100-d->position)*10);
    le_r2_set(LE_R2_POLY,pad?2:1);
    le_r2_set(LE_R2_FX,0); /* a single formant model */
    le_r2_set(LE_R2_TUNE,d->r2tune);
    /* Master formant/chorus/ensemble only when the character benefits.
       Small parallel mixes preserve the defining resonator tone. */
    const unsigned mfx=(n==9||n==57)?1:
        (n==1||n==23||n==15||n==63)?3:
        (n==2||n==4||n==6||n==13||n==14||n==21||n==24||n==25||n==27||n==31||n==46||n==47||n==59)?2:0;
    le_mfx_set(0,mfx);
    le_mfx_set(1,mfx==1?13:mfx==2?14:mfx==3?19:0);
    le_mfx_set(2,mfx==1?39:mfx==2?27:mfx==3?44:50);
    ls_param[LS_BPM]=r->bpm;
    ls_param[LS_SWING]=n==49?160:n==53?110:n==55?70:n==51?40:0;
    ls_param[LS_PATTERN]=0;ls_param[LS_TRANSPOSE]=d->transpose;
    ls_param[LS_PLAY]=0;
    ls_param[LS_CHANCE]=0;ls_param[LS_RATE]=2;ls_param[LS_TARGET]=1;ls_param[LS_SHAPE]=1050;
    if(f==5){
        static const uint8_t mode[]={1,2,3,2,1,1,3,4};
        static const uint8_t rate[]={2,2,2,3,3,1,2,2};
        static const uint8_t oct[]={2,2,2,2,1,2,1,2};
        static const uint8_t gate[]={48,68,73,37,43,80,76,52};
        const unsigned k=n-41;
        ls_param[LS_CHANCE]=mode[k];ls_param[LS_RATE]=rate[k];
        ls_param[LS_TARGET]=oct[k];ls_param[LS_SHAPE]=1000+gate[k];
    }
    rs_orb_set_source(OP_STRUM,orb);rs_orb_set_source(OP_PITCH,orb);
    rs_orb_set_source(OP_DRUM,groove?(standard?1u:2u):n==0?2u:0u);
    rs_r2_standard=0;
    rs_orb_set_control(OP_RATE,rs_orb_rate_anchor[r->rate]);
    rs_orb_set_control(OP_JITTER,r->jitter*10);
    rs_orb_set_control(OP_DEJA,r->deja*10);
    rs_orb_set_control(OP_DENSITY,d->tbias*10);
    rs_orb_set_control(OP_LENGTH,((r->length-1u)*1000u+7u)/15u);
    rs_orb_set_control(OP_STEPS,d->steps*10);
    rs_orb_set_control(OP_SPREAD,r->spread*10);
    rs_orb_set_control(OP_BIAS,d->xbias*10);
    rs_orb_set_scale(r->scale);rs_orb_set_tmode(r->tmode);
    for(unsigned i=0;i<7;i++)for(unsigned j=0;j<4;j++)rs_orb_set_route(i,j,ORB_OFF);
    if(orb){
        rs_orb_set_route(0,0,ORB_STRUM);
        rs_orb_set_route(1,0,ORB_CLOCK);
        rs_orb_set_route(3,0,2); /* X1 R1 pitch, same weighted scale for R2 */
        /* Slow pads have a predictable quarter-note anchor in addition to
           sparse T1/T3 accents. The constrained X1 keeps the note stable. */
        if(pad&&r->tmode==5)rs_orb_set_route(1,1,ORB_STRUM);
        if(r->r2){
            rs_orb_set_route(2,0,16);
            rs_orb_set_route(5,0,16);
        }
        /* Grain triggers and broad direct CV are reserved for deliberate
           textures. Most modulation is range-limited through the patchbay. */
        if(r->sky==0&&(f==3||n==0||n==5||n==11||n==18||n==58))
            rs_orb_set_route(2,1,ORB_SKY);
        if(n==12||n==29||n==33||n==58)rs_orb_set_route(4,0,8);
    }
    rs_dv_set(0,n==39?2:0);
    rs_dv_set(1,n==39||n==0||n==18?2:0);
    rs_gate_width=pad?76:groove?30:motion==5?34:49;
    rs_gate_random=groove?3:motion==5?8:pad?1:3;
    rs_cv_range=0;
    /* Drum lines are separately switchable on all patches. Leave row 4 OFF
       where a double hit would obscure a melody; use paired layers only on
       the actual rhythmic or grain designs. T2 is the timekeeper. */
    unsigned lanes[3]={0,3,1};
    if(pad){lanes[0]=6;lanes[1]=3;lanes[2]=7;}
    if(f==0||f==3||f==5){lanes[0]=6;lanes[1]=3;lanes[2]=7;}
    if(n==0){lanes[0]=6;lanes[1]=3;lanes[2]=7;le_drum_volume=160;}
    if(n==52){lanes[0]=5;lanes[1]=6;lanes[2]=7;}
    if(n==55){lanes[0]=0;lanes[1]=6;lanes[2]=1;}
    if(n==51){lanes[0]=0;lanes[1]=3;lanes[2]=2;}
    for(unsigned t=0;t<3;t++)rs_orb_set_route(t,2,ORB_KICK+lanes[t]);
    if(n==10||n==48||n==49||n==51||n==54)rs_orb_set_route(2,3,ORB_KICK+ (lanes[2]==2?1:2));
    if(n==50||n==52||n==55)rs_orb_set_route(0,3,ORB_KICK+(lanes[0]==5?0:5));
    if(n==12||n==33||n==58)rs_orb_set_route(2,3,ORB_KICK+2);

    /* Four original, intentionally phrased step sequences, with syncopation
       and rests. Notes are stored above C3; transpose sets the bass register.
       All other patches retain a blank step grid for user-created patterns. */
    static const uint8_t motifs[4][16]={
        {0,0,7,0,3,0,10,7,0,0,7,10,3,0,5,7},
        {0,7,0,5,0,9,7,0,0,7,12,0,5,0,9,7},
        {0,0,4,7,0,0,2,4,0,0,7,9,4,0,2,7},
        {0,0,4,0,1,0,7,4,0,0,5,0,4,0,1,7}
    };
    static const uint16_t note_masks[]={0xa5a5,0x9525,0x9149,0x9295};
    const unsigned motif=n==49?0:n==51?1:n==53?2:3;
    for(unsigned p=0;p<LS_PATTERNS;p++){
        ls_pat[p].length=16;
        for(unsigned j=0;j<LS_STEPS;j++){
            ls_pat[p].step[j].note=60;
            ls_pat[p].step[j].flags=0;ls_drums[p][j]=0;
            if(standard&&j<16){
                unsigned pos=j;
                int note=60+motifs[motif][pos];
                if(p>=4&&j>=12&&j%2==0)note+=12;
                ls_pat[p].step[j].note=(uint8_t)note;
                const unsigned on=(note_masks[motif]>>j)&1u;
                if(on)ls_pat[p].step[j].flags=LS_ON|((j==0||j==8)?LS_ACCENT:0);
                if(n==51&&j==10)ls_pat[p].step[j].flags|=LS_ON|(1u<<LS_MELODY_RAT_SHIFT);
                unsigned kick=j==0||j==8||(n==49&&(j==6||j==11))||(n==51&&j==10);
                unsigned snare=j==4||j==12;
                unsigned hat=n==53?(j%4==2):(j%2==0);
                unsigned extra=p>=2&&(j==15||j==7);
                if(n==55)ls_drums[p][j]=(kick?1u:0u)|(snare?64u:0u)|(hat?8u:0u)|(extra?128u:0u);
                else if(n==53)ls_drums[p][j]=(kick?1u:0u)|(snare?64u:0u)|(hat?8u:0u)|(extra?32u:0u);
                else ls_drums[p][j]=(kick?1u:0u)|(snare?2u:0u)|(hat?8u:0u)|(extra?16u:0u);
                if(n==51&&p>=2&&j==14)ls_pat[p].step[j].flags|=1u<<LS_DRUM_RAT_SHIFT;
            }
        }
    }
    mod_defaults(&mod_ui);
    /* Motion is slow, bounded and purposeful. 4 LFOs are available; only
       musically useful destinations are connected. LFO rate is centi-Hz. */
    static const uint8_t rates[8][4]={
        {7,11,19,29},{3,5,9,13},{2,4,7,11},{8,13,21,34},
        {14,21,32,45},{12,19,29,43},{4,7,13,23},{6,10,16,26}
    };
    static const int8_t amounts[8][4]={
        {5,3,7,4},{4,3,7,3},{5,5,9,4},{6,4,9,5},
        {4,3,5,3},{7,5,14,8},{7,5,11,5},{4,3,5,3}
    };
    for(unsigned k=0;k<4;k++){
        mod_ui.lfo[k].increment=(uint32_t)rates[motion][k]*42950u;
        mod_ui.lfo[k].waveform=(motion==5&&k==3)?4:k==1?1:0;
        mod_ui.lfo[k].depth=32767;
        mod_ui.lfo[k].offset=0x40000000u*k;
        mod_ui.lfo[k].unipolar=(!pad&&motion==3&&k==2)?(7u<<1):0u;
        unsigned dest=k==0?4:k==1?2:k==2?(r->sky<4?5:1):(r->sky<4?11:3);
        mod_ui.route[k]=(le_mod_route_t){(uint8_t)(4+k),(uint8_t)dest,amounts[motion][k]};
    }
    mod_ui.count=4;
    if(orb){
        /* Slow Y changes a single timbral feature, never the root pitch. */
        mod_ui.route[mod_ui.count++]=(le_mod_route_t){3,(uint8_t)(pad?1:r->sky<4?9:4),(int8_t)(pad?5:motion==5?9:4)};
    }
    if(r->model==3){
        mod_ui.env_source=orb?2:standard?1:0;
        mod_ui.env_mode=0;
        mod_ui.attack=pad?650:25;
        mod_ui.decay=pad?1700:160;
        mod_ui.sustain=pad?44000:24500;
        mod_ui.release=pad?2000:320;
        mod_ui.route[mod_ui.count++]=(le_mod_route_t){8,2,(int8_t)(pad?8:13)};
        if(orb)rs_orb_set_route(0,1,ORB_ENV);
    }
    if(!le_mod_valid(&mod_ui))abort();
}
static void rs_factory_dump(void){
    project_t initial={0},p={0};
    printf("RSABI %u %u %u %u %u %u %u %u %u %u\n",(unsigned)sizeof(project_t),
        (unsigned)__builtin_offsetof(project_t,orb),(unsigned)__builtin_offsetof(project_t,drums),
        (unsigned)__builtin_offsetof(project_t,mod),(unsigned)__builtin_offsetof(project_t,extra),
        (unsigned)__builtin_offsetof(project_t,r2),(unsigned)__builtin_offsetof(project_t,orb_gate),
        (unsigned)__builtin_offsetof(store_t,le),(unsigned)__builtin_offsetof(store_t,ls),(unsigned)__builtin_offsetof(store_t,pat));
    capture_core(&initial.core);capture_extra(&initial);
    for(unsigned n=0;n<64;n++){
        restore_project(&initial);rs_make_factory(n);
        memset(&p,0,sizeof p);capture_core(&p.core);capture_extra(&p);
        printf("RSFACT %u ",n);
        const uint8_t* b=(const uint8_t*)&p;
        for(unsigned i=0;i<sizeof p;i++)printf("%02x",b[i]);
        printf("\n");
    }
}
