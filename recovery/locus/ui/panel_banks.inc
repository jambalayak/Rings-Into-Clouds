/* Read-only bank mapping. The visible slot never moves when a bank changes.
 * HOME cycles Resonator; SELECT navigates other banks. K1..K4 edit parameters. */
static uint8_t panel_bank,home_track;
/* Shared cache: only one full-panel surface is visible at a time. */
static int16_t panel_values[14];
/* Sky uses one stable surface: its input gain is the existing Resonator-to-Sky
 * route level, not a new DSP stage. Master reverb remains on its own FX page. */
static int panel_is_sky(int p){return p==P_LOC_A||p==P_LOC_B;}
static int panel_is_orbiter(int p){return p==P_CHANCE||p==P_ORB_MOD;}
/* Fixed panel order: central memory, t generator left, X generator right,
 * then the six FM-1-specific routing/transport settings. */
static const uint8_t orb_panel_prm[]={O_DEJA,O_RATE,O_SPREAD,O_LENGTH,O_DENSITY,O_BIAS,O_JITTER,O_STEPS,
    O_STRUM,O_PITCH,O_DRUM,O_MOD,S_BPM,S_TRANSPOSE};
static const uint8_t sky_panel_prm[]={L_POS,L_SIZE,L_PITCH,O_RES_LOC,L_DENS,L_TEX,L_BLEND,L_SPREAD,L_FB,L_MODE,L_QUALITY};
static int panel_dedicated_slot(int p,int slot){return panel_is_sky(p)&&slot==9;}
static int panel_slot_count(int p){return panel_is_orbiter(p)?14:panel_is_sky(p)?11:7;}
static int panel_param(int p,int slot){
    if(slot<0||slot>=panel_slot_count(p))return -1;
    return panel_is_orbiter(p)?orb_panel_prm[slot]:panel_is_sky(p)?sky_panel_prm[slot]:PAGE_PRM[p][slot];
}
static unsigned panel_bank_count(int p)
{
    if(p==P_RES)return 2;
    if(panel_is_orbiter(p))return 4;
    if(panel_is_sky(p))return 3;
    unsigned lower=0,upper=0;
    for(int i=0;i<7;i++)if(PAGE_PRM[p][i]>=0){
        if(i<3)upper=1;else lower=1;
    }
    return 1u+(upper&&lower);
}
static unsigned panel_slot_key(int p,unsigned bank,int slot)
{
    if(panel_param(p,slot)<0||panel_dedicated_slot(p,slot))return 0;
    if(panel_is_orbiter(p)){
        static const uint8_t keys[4][14]={
            {4,1,0,0,2,0,3,0,0,0,0,0,0,0},
            {0,0,1,4,0,2,0,3,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,1,2,3,4,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,1,2}
        };
        return bank<4?keys[bank][slot]:0;
    }
    if(panel_is_sky(p)){
        static const uint8_t keys[3][11]={
            {1,2,0,0,3,4,0,0,0,0,0},
            {0,0,1,0,0,0,2,3,4,0,0},
            {0,0,0,2,0,0,0,0,0,0,1}
        };
        return bank<3?keys[bank][slot]:0;
    }
    if(p==P_RES){
        if(bank==0)return slot>=3?(unsigned)slot-2u:0;
        return bank==1&&slot<3?(unsigned)slot+1u:0;
    }
    unsigned lower=0;
    for(int i=3;i<7;i++)if(PAGE_PRM[p][i]>=0)lower=1;
    if(lower&&bank==0)return slot>=3?(unsigned)slot-2u:0;
    return slot<3?(unsigned)slot+1u:0;
}
static int panel_key_slot(int p,unsigned bank,unsigned key)
{
    if(key<1||key>4)return -1;
    for(int i=0;i<panel_slot_count(p);i++)if(panel_slot_key(p,bank,i)==key)return i;
    return -1;
}
static const char* panel_bank_name(void)
{
    if(page==P_RES)return panel_bank==0?"SHAPE 1/2":"MODEL 2/2";
    if(panel_is_orbiter(page))return panel_bank==0?"T 1/4":panel_bank==1?"X 2/4":panel_bank==2?"ROUTE 3/4":"TEMPO 4/4";
    if(panel_is_sky(page))return panel_bank==0?"GRAINS 1/3":panel_bank==1?"BLEND 2/3":"SETUP 3/3";
    return panel_bank?"BANK 2/2":"BANK 1/2";
}

