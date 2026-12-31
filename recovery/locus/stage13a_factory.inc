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
 {"Glass Orbits",0,128,0,0,4,16,0,0,75,85,25,0,65,50,50,20,0,35},
 {"Frozen Cathedral",1,60,0,1,8,16,3,2,58,35,95,3,80,22,40,0,54,80},
 {"Velvet Machine",1,76,1,0,7,8,1,2,42,31,89,1,50,34,50,4,44,48},
 {"Broken Satellites",7,132,1,5,3,7,2,0,72,87,35,2,62,86,27,29,24,25},
 {"Celestial Organ",1,68,0,2,7,12,3,2,46,42,92,1,70,31,50,2,65,65},
 {"Silver Rain",0,114,2,0,4,11,0,1,65,72,55,0,52,72,35,11,0,39},
 {"Tidal Drift",2,48,0,3,8,8,1,2,36,29,94,1,72,18,46,0,21,74},
 {"Clockwork Garden",4,108,2,4,4,12,4,1,48,64,60,2,44,53,50,7,29,27},
 {"Binary Stars",4,102,0,2,5,9,2,1,54,61,64,0,37,58,62,3,50,38},
 {"Ghost Choir",1,66,1,1,7,16,3,2,64,27,91,3,75,27,48,1,70,68},
 {"Lunar Machinery",6,126,2,4,3,8,3,0,72,78,28,2,28,65,52,12,0,18},
 {"Pelog Moon",0,92,3,0,5,13,0,1,82,68,52,0,50,58,49,6,0,45},
 {"Fractured Memory",3,112,1,5,4,5,2,1,63,52,62,0,85,82,50,16,25,32},
 {"Submerged Piano",2,55,1,1,7,12,4,2,30,26,86,1,72,25,45,0,30,68},
 {"Living Sky",7,84,0,3,6,16,1,2,53,50,83,3,63,58,41,12,48,68},
 {"Deep Space",2,42,2,2,8,16,3,2,79,23,98,3,88,16,50,0,52,90},
 {"Copper Chimes",0,118,0,1,5,8,0,0,68,77,40,4,0,45,54,3,0,24},
 {"Porcelain Steps",0,96,2,2,4,10,4,1,31,67,31,2,38,52,50,4,0,28},
 {"Ice Mallets",0,139,0,4,3,6,0,0,85,90,20,0,30,66,38,5,0,20},
 {"Bhairav Bells",0,80,4,3,6,13,0,1,66,62,68,1,50,43,50,6,15,50},
 {"Shree Gongs",0,72,5,5,7,5,2,1,87,68,80,3,44,35,42,8,0,54},
 {"Harmonic Lantern",1,82,0,0,6,8,4,2,51,56,82,4,0,30,50,2,60,47},
 {"Wooden Organ",1,92,1,4,6,6,1,2,36,42,75,2,36,40,52,0,50,28},
 {"Amber Choir",1,58,2,2,8,16,3,2,54,28,96,3,70,25,50,0,70,72},
 {"Slow Aurora",2,50,0,3,8,12,1,2,40,34,96,0,67,39,35,2,34,74},
 {"Clouded Strings",2,64,1,0,7,16,2,2,58,29,92,1,76,34,55,0,25,70},
 {"Midnight Glass",2,70,2,4,7,9,0,1,72,44,90,3,77,30,50,0,23,75},
 {"Blue Horizon",2,52,5,1,8,8,4,2,40,24,94,1,63,22,45,0,39,82},
 {"Dust Bloom",3,98,0,2,4,8,0,1,65,73,47,0,82,70,38,11,0,30},
 {"Grain Fossil",3,76,1,5,5,7,2,1,81,55,59,0,85,57,50,13,20,40},
 {"Loop of Light",3,120,2,1,4,16,4,1,40,61,46,2,66,48,50,2,0,32},
 {"Shimmer Tapes",3,86,0,0,6,13,1,2,46,58,78,1,78,34,55,3,35,50},
 {"Spectral Ash",3,74,4,3,7,12,3,1,74,34,83,3,79,46,35,7,0,63},
 {"Micro Mosaic",3,146,2,4,2,5,0,0,83,92,22,0,62,84,37,16,0,24},
 {"Rain on Glass",3,104,5,5,4,14,2,1,65,69,56,0,65,79,61,23,28,40},
 {"Orbit Weaver",4,116,0,1,4,16,4,1,55,63,55,2,44,48,50,0,38,30},
 {"Three Moons",4,96,1,3,5,9,1,2,44,55,72,0,49,62,50,5,42,48},
 {"Clock Division",4,112,2,2,4,10,0,1,76,67,42,2,30,63,54,0,29,27},
 {"Uncertain Paths",4,90,3,5,5,11,2,1,60,58,65,1,55,75,31,22,32,50},
 {"Locked Garden",4,105,4,0,4,16,4,2,50,57,74,0,36,51,50,1,46,35},
 {"Solar Pendulum",4,124,5,4,4,8,3,1,58,71,50,2,42,46,67,3,29,30},
 {"Prism Keys",5,112,0,0,4,8,0,1,68,80,60,0,35,50,50,0,0,35},
 {"Fifth Avenue",5,100,0,0,4,8,4,2,45,62,74,2,33,50,50,0,0,27},
 {"Violet Harp",5,88,1,0,4,8,1,2,36,65,79,1,43,50,50,0,0,42},
 {"Glass Staircase",5,132,2,0,4,8,0,1,75,86,39,4,0,50,50,0,0,20},
 {"Neon FM",5,125,1,0,4,8,3,1,70,73,51,2,30,50,50,0,0,19},
 {"Snowfall",5,76,3,0,4,8,4,2,50,42,86,3,60,50,50,0,0,58},
 {"Velour Keys",5,94,0,0,4,8,1,2,28,48,86,4,0,50,50,0,0,29},
 {"Random Lanterns",5,110,5,0,4,8,2,1,66,72,62,0,48,50,50,0,0,37},
 {"Analog Dawn",6,105,0,0,5,8,4,1,48,55,56,2,25,45,49,0,0,20},
 {"Circuit Shuffle",6,122,1,2,3,16,0,0,72,70,30,4,0,50,51,8,0,16},
 {"Bronze Ritual",6,88,3,4,4,12,0,1,82,76,52,0,40,65,50,10,0,37},
 {"Eight Bit Dust",6,144,2,5,3,7,2,0,78,83,25,0,38,88,33,27,0,15},
 {"Soft Percussion",6,86,0,1,5,8,1,1,36,42,51,1,26,35,49,1,0,30},
 {"Splinter Beat",6,136,5,3,4,5,3,0,63,77,28,2,40,74,44,12,0,23},
 {"Rim Constellation",6,110,4,4,4,13,0,1,73,82,46,0,35,61,56,5,0,25},
 {"Phase Garden",7,96,0,2,4,13,2,1,57,64,66,2,60,57,50,6,35,42},
 {"Hollow Comets",7,81,1,1,6,11,3,1,81,35,82,3,74,48,68,12,44,61},
 {"Magnetic Dust",7,128,2,5,3,7,0,0,88,78,32,0,71,100,24,31,24,25},
 {"Falling Orbits",7,70,3,3,6,16,4,2,46,44,89,1,77,39,57,9,41,75},
 {"Engine of Dreams",7,104,4,4,4,8,3,2,62,59,70,0,50,61,50,17,52,47},
 {"Last Resonance",7,46,5,0,8,16,1,2,40,30,97,3,87,18,50,0,46,88},
 {"Ocean of Bells",2,62,3,2,7,16,0,2,74,42,94,3,73,35,50,0,32,75},
 {"Night Organ",1,70,5,3,7,8,3,2,51,30,95,1,65,23,48,1,64,71}
};
typedef char rs_recipe_count[(sizeof rs_recipes/sizeof rs_recipes[0]==64)?1:-1];

/* Host-only project authoring. Every sound starts from the same pristine
 * captured project, so no preset inherits state from the previous sound. */
static void rs_make_factory(unsigned n) {
    const rs_factory_recipe_t *r=&rs_recipes[n];
    const unsigned f=r->family, v=n%8u;
    le_param[LP_RES_MODEL]=r->model;
    le_param[LP_RES_POLY]=r->poly;
    le_param[LP_RES_STRUCT]=r->structure*10;
    le_param[LP_RES_BRIGHT]=r->bright*10;
    le_param[LP_RES_DAMP]=r->damp*10;
    le_param[LP_RES_POS]=180+v*83;
    le_param[LP_RES_TUNE]=f==2?-12:0;
    le_param[LP_RES_EXCITE]=0;
    le_param[LP_RES_OUT]=r->r2?500:750;
    le_param[LP_RES_LOC]=r->sky<4?700:0;
    le_param[LP_LOC_OUT]=r->sky<4?650:0;
    le_sky_enabled=r->sky<4;
    le_param[LP_LOC_MODE]=r->sky<4?r->sky:0;
    le_param[LP_LOC_QUALITY]=(f==3||f==7)&&v==2?2:0;
    le_param[LP_LOC_BLEND]=r->mix*10;
    le_param[LP_LOC_POS]=220+v*70;
    le_param[LP_LOC_SIZE]=f==0?180+v*25:f==3?100+v*85:450+v*45;
    le_param[LP_LOC_DENS]=f==0?500:300+v*65;
    le_param[LP_LOC_TEX]=f==0?750:250+v*65;
    le_param[LP_LOC_PITCH]=(f==1||f==2)?(v%2?-12:0):f==3?(int)(v%3)*12-12:0;
    le_param[LP_LOC_SPREAD]=400+v*65;
    le_param[LP_LOC_FB]=r->sky==2?350+v*30:180+v*25;
    le_param[LP_LOC_FREEZE]=0;
    le_master_mix=r->wet*10;
    le_master_amount=350+r->wet*4;
    le_master_decay=f==1||f==2?900:350+v*58;
    le_drum_kit=v%3;le_drum_volume=f==6?550:350;
    le_drum_send=f==6?200:0;
    le_r2_set(LE_R2_VOLUME,r->r2*10);
    le_r2_set(LE_R2_STRUCTURE,350+v*60);
    le_r2_set(LE_R2_BRIGHTNESS,(r->bright>55?55:r->bright)*10);
    le_r2_set(LE_R2_DAMPING,(f==1||f==2)?900:r->damp*10);
    le_r2_set(LE_R2_POSITION,300+v*50);
    le_r2_set(LE_R2_POLY,(f==1||f==2)?2:1);
    le_r2_set(LE_R2_FX,v&1u);
    le_r2_set(LE_R2_TUNE,v%3==0?-12:0);
    le_mfx_set(0,(f==1||f==2)?1+(v%3):f==7?(v%4):0);
    le_mfx_set(1,(f==1||f==2)?30+v*4:20+v*3);
    le_mfx_set(2,40+v*6);
    ls_param[LS_BPM]=r->bpm;ls_param[LS_SWING]=f==6?100+v*35:0;
    ls_param[LS_PATTERN]=0;ls_param[LS_TRANSPOSE]=(f==1||f==2)?-12:0;
    ls_param[LS_PLAY]=0;
    ls_param[LS_CHANCE]=f==5?1+(v%4):0;
    ls_param[LS_RATE]=f==5?2+(v%3):3;
    ls_param[LS_TARGET]=f==5?1+(v%4):1;
    ls_param[LS_SHAPE]=f==5?1030+v*8:1050;
    /* Separate autonomous, standard pattern and held-key ARP recipes. */
    const unsigned standard=(f==6&&(v&1u));
    const unsigned orb=f!=5&&!standard;
    rs_orb_set_source(OP_STRUM,orb);rs_orb_set_source(OP_PITCH,orb);
    rs_orb_set_source(OP_DRUM,f==6?(standard?1u:2u):0u);
    rs_r2_standard=standard&&r->r2?3:0;
    rs_orb_set_control(OP_RATE,rs_orb_rate_anchor[r->rate]);
    rs_orb_set_control(OP_JITTER,r->jitter*10);
    rs_orb_set_control(OP_DEJA,r->deja*10);
    rs_orb_set_control(OP_DENSITY,400+v*25);
    rs_orb_set_control(OP_LENGTH,((r->length-1u)*1000u+7u)/15u);
    rs_orb_set_control(OP_STEPS,f==1||f==2?850:f==7&&v==2?260:650+v*25);
    rs_orb_set_control(OP_SPREAD,r->spread*10);
    rs_orb_set_control(OP_BIAS,350+v*45);
    rs_orb_set_scale(r->scale);rs_orb_set_tmode(r->tmode);
    for(unsigned i=0;i<7;i++)for(unsigned j=0;j<4;j++)rs_orb_set_route(i,j,ORB_OFF);
    if(orb){
        rs_orb_set_route(0,0,ORB_STRUM);rs_orb_set_route(1,0,ORB_CLOCK);
        rs_orb_set_route(3,0,2); /* X1 R1 PIT */
        if(r->r2){rs_orb_set_route(2,0,16);rs_orb_set_route(5,0,16);}
        if(r->sky==0||r->sky==2)rs_orb_set_route(2,1,ORB_SKY);
        if(f==0||f==3||f==7)rs_orb_set_route(5,1,8); /* X3 Sky position */
        if(f==1||f==2){rs_orb_set_route(6,0,4);if(r->r2)rs_orb_set_route(6,1,18);}
        else rs_orb_set_route(6,0,5);
        if(r->sky<4&&f==7){rs_orb_set_route(4,0,9);rs_orb_set_route(4,1,11);rs_orb_set_route(4,2,14);rs_orb_set_route(4,3,12);}
        if(f==6){rs_orb_set_route(1,1,ORB_KICK);rs_orb_set_route(2,2,ORB_KICK+1);rs_orb_set_route(0,2,ORB_KICK+3);}
    }
    rs_dv_set(0, f==4&&v==0?2:0);rs_dv_set(1,f==4&&v==4?1:0);
    rs_gate_width=f==1||f==2?75:35+v*4;
    rs_gate_random=f==6||f==7?10+v*3:0;
    rs_cv_range=(f==7&&v==2)?1:0; /* a single experimental voltage-range patch */
    if(n==0){ /* exact Glass Orbits design, plus explicit hat and grain hits */
        rs_orb_set_control(OP_DENSITY,500);
        le_param[LP_LOC_SIZE]=250;le_param[LP_LOC_FB]=450;
        le_param[LP_LOC_DENS]=500;le_param[LP_LOC_TEX]=750;
        rs_orb_set_source(OP_DRUM,2);rs_orb_set_route(2,2,ORB_KICK+3);
        le_drum_volume=220;le_drum_send=120;
    }
    /* Optional Orbiter percussion on every factory sound. Reserve rows 3/4
       for drums; leave every melodic/FX route intact. Source OFF stays OFF.
       Existing rhythm presets retain their selected Standard/Orbiter source. */
    for(unsigned t=0;t<3;t++){
        unsigned d=rs_orb_route(t,1);
        if(d>=ORB_KICK&&d<ORB_KICK+8){
            rs_orb_set_route(t,1,ORB_OFF);
            if(rs_orb_route(t,2)==ORB_OFF)rs_orb_set_route(t,2,d);
            else rs_orb_set_route(t,3,d);
        }
        if(rs_orb_route(t,2)==ORB_OFF){
            const unsigned airy=f==1||f==2;
            const unsigned lane=t==0?(airy?6:0):t==1?3:(airy?7:1);
            rs_orb_set_route(t,2,ORB_KICK+lane);
        }
        if(rs_orb_route(t,3)==ORB_OFF){
            const unsigned lane=t==0?(f==6?5:3):t==1?(f==1||f==2?7:6):(f==6?4:2);
            if(rs_orb_route(t,2)!=ORB_KICK+lane)rs_orb_set_route(t,3,ORB_KICK+lane);
        }
    }
    /* Original pattern recipes, no borrowed melodies. Keep all eight pattern
       banks editable; the autonomous/ARP patches have silent standard lanes. */
    static const uint8_t intervals[4][8]={{0,7,12,4,7,0,9,4},{0,3,7,10,7,3,0,12},{0,7,2,9,4,7,12,2},{0,5,7,12,5,2,7,0}};
    for(unsigned p=0;p<LS_PATTERNS;p++){
        ls_pat[p].length=16;
        for(unsigned j=0;j<LS_STEPS;j++){
            ls_pat[p].step[j].note=48+intervals[(n+p)%4][(j+p)%8];
            ls_pat[p].step[j].flags=0;ls_drums[p][j]=0;
            if(standard&&j<16){
                if((j%4)==0||(j+v+p)%7==0)ls_pat[p].step[j].flags=LS_ON|((j%8)==0?LS_ACCENT:0)|((j%7)==0?(1u<<LS_MELODY_RAT_SHIFT):0);
                ls_drums[p][j]=(j%4==0?1u:0u)|(j%8==4?2u:0u)|(j%2==0?8u:0u)|(j%8==7?16u:0u);
                if(j%8==6)ls_pat[p].step[j].flags|=1u<<LS_DRUM_RAT_SHIFT;
            }
        }
    }
    mod_defaults(&mod_ui);
    /* Four independently routed LFOs: restrained in acoustic patches, more
       obvious in textures. Tempo sync and free-running waveforms coexist. */
    const unsigned dest[4]={2,4,r->sky<4?6:1,r->sky<4?11:3};
    for(unsigned k=0;k<4;k++){
        mod_ui.lfo[k].increment=(12u+11u*k+v*3u)*42950u;
        mod_ui.lfo[k].waveform=(v+k)%4;
        mod_ui.lfo[k].depth=32767;
        mod_ui.lfo[k].unipolar=(f==4||f==6)&&k==0?2u:0u;
        mod_ui.route[k]=(le_mod_route_t){(uint8_t)(4+k),(uint8_t)dest[k],(int8_t)((f==7?12:4)+k*2+v%3)};
    }
    mod_ui.count=4;
    if(r->model==3){
        mod_ui.env_source=orb?2:standard?1:0;
        mod_ui.env_mode=f==2?2:0;
        mod_ui.attack=f==1||f==2?1200:30;
        mod_ui.decay=f==1||f==2?1800:280;
        mod_ui.sustain=45000;
        mod_ui.release=f==1||f==2?2600:400;
        mod_ui.route[4]=(le_mod_route_t){8,2,20};mod_ui.count=5;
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
