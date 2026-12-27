/* Read-only bank mapping. The visible slot never moves when a bank changes.
 * Physical SELECT is navigation; K1..K4 are the only parameter encoders. */
static uint8_t panel_bank,home_track;
static unsigned panel_bank_count(int p)
{
    if(p==P_RES)return 3;
    unsigned lower=0,upper=0;
    for(int i=0;i<7;i++)if(PAGE_PRM[p][i]>=0){
        if(i<3)upper=1;else lower=1;
    }
    return 1u+(upper&&lower);
}
static unsigned panel_slot_key(int p,unsigned bank,int slot)
{
    if(slot<0||slot>=7||PAGE_PRM[p][slot]<0)return 0;
    if(p==P_RES){
        if(bank==0)return slot>=3?(unsigned)slot-2u:0;
        if(bank==1)return slot==2?1u:0;
        return bank==2&&slot<2?(unsigned)slot+1u:0;
    }
    unsigned lower=0;
    for(int i=3;i<7;i++)if(PAGE_PRM[p][i]>=0)lower=1;
    if(lower&&bank==0)return slot>=3?(unsigned)slot-2u:0;
    return slot<3?(unsigned)slot+1u:0;
}
static int panel_key_slot(int p,unsigned bank,unsigned key)
{
    if(key<1||key>4)return -1;
    for(int i=0;i<7;i++)if(panel_slot_key(p,bank,i)==key)return i;
    return -1;
}
static const char* panel_bank_name(void)
{
    if(page==P_RES)return panel_bank==0?"SHAPE 1/3":panel_bank==1?"FREQ 2/3":"MODEL 3/3";
    return panel_bank?"BANK 2/2":"BANK 1/2";
}
