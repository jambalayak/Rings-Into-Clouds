/* Stage 6: two projects per existing A/B storage object. The legacy LOC1
 * record is retained inside each project and is migrated without a flash-map change. */
#define BANK_MAGIC 0x52535032u
typedef struct {
    store_t core;
    int16_t orb[OP_COUNT];
    int16_t sky, rev, send, decay, kit, volume, drum_send, clock;
    uint8_t drums[LS_PATTERNS][LS_STEPS];
} project_t;
typedef struct {
    uint32_t magic, epoch;
    uint16_t size;
    uint8_t valid, active;
    project_t p[2];
} bank_t;
static bank_t bank FW_POOL;
typedef char bank_fits[(sizeof(bank_t)<=FW_STORE_MAX)?1:-1];
static uint32_t project_epoch;
static int project_slot, project_action, project_result;
static int16_t project_clamp(int v,int lo,int hi){return (int16_t)(v<lo?lo:v>hi?hi:v);}
static void capture_core(store_t* st)
{
    int i;
    memset(st,0,sizeof *st);
    st->magic=STORE_MAGIC;st->size=sizeof *st;
    for(i=0;i<LP_COUNT;i++)st->le[i]=le_param[i];
    st->le[LP_LOC_FREEZE]=0;st->le[LP_LOC_VERB]=0;
    for(i=0;i<LS_COUNT;i++)st->ls[i]=ls_param[i];
    st->ls[LS_PLAY]=0;
    st->midi_ch=(uint8_t)midi_ch;st->keys_grain=(uint8_t)keys_grain;st->key_oct=(int8_t)key_oct;
    memcpy(st->pat,ls_pat,sizeof st->pat);
}
static int valid_core(const store_t* st){return st->magic==STORE_MAGIC&&st->size==sizeof *st;}
static void restore_core(const store_t* st)
{
    int i,j;
    ls_param[LS_PLAY]=0;
    for(i=0;i<LP_COUNT;i++){
        for(j=0;j<PRM_COUNT;j++)if(PRM[j].bank==B_LE&&PRM[j].idx==i){
            le_param[i]=project_clamp(st->le[i],PRM[j].lo,PRM[j].hi);break;
        }
    }
    le_param[LP_LOC_FREEZE]=0;le_param[LP_LOC_VERB]=0;
    ls_param[LS_BPM]=project_clamp(st->ls[LS_BPM],30,300);
    ls_param[LS_SWING]=project_clamp(st->ls[LS_SWING],0,700);
    ls_param[LS_PATTERN]=project_clamp(st->ls[LS_PATTERN],0,LS_PATTERNS-1);
    ls_param[LS_TRANSPOSE]=project_clamp(st->ls[LS_TRANSPOSE],-24,24);
    midi_ch=project_clamp(st->midi_ch,0,16);keys_grain=!!st->keys_grain;
    key_oct=project_clamp(st->key_oct,-2,2);
    memcpy(ls_pat,st->pat,sizeof st->pat);
    for(i=0;i<LS_PATTERNS;i++){
        ls_pat[i].length=project_clamp(ls_pat[i].length,1,LS_STEPS);
        for(j=0;j<LS_STEPS;j++){
            ls_pat[i].step[j].note=project_clamp(ls_pat[i].step[j].note,12,120);
            ls_pat[i].step[j].flags&=LS_ON|LS_ACCENT|LS_GRAIN;
        }
    }
}
static void capture_extra(project_t* p)
{
    int i,j;
    for(i=0;i<OP_COUNT;i++)p->orb[i]=orb_param[i];
    p->sky=le_sky_enabled;p->rev=le_master_enabled;p->send=le_master_amount;p->decay=le_master_decay;
    p->kit=le_drum_kit;p->volume=le_drum_volume;p->drum_send=le_drum_send;p->clock=ls_clock_mode;
    for(i=0;i<LS_PATTERNS;i++)for(j=0;j<LS_STEPS;j++)p->drums[i][j]=ls_drums[i][j];
}
static void restore_project(const project_t* p)
{
    int i,j;
    restore_core(&p->core);
    for(i=0;i<OP_COUNT;i++)orb_param[i]=project_clamp(p->orb[i],0,i==OP_STRUM||i==OP_PITCH?1:i==OP_DRUM?2:1000);
    le_sky_enabled=!!p->sky;le_master_enabled=!!p->rev;
    le_master_amount=project_clamp(p->send,0,1000);le_master_decay=project_clamp(p->decay,0,1000);
    le_drum_kit=project_clamp(p->kit,0,2);le_drum_volume=project_clamp(p->volume,0,1000);
    le_drum_send=project_clamp(p->drum_send,0,1000);le_rev_monitor=0;
    for(i=0;i<LS_PATTERNS;i++)for(j=0;j<LS_STEPS;j++)ls_drums[i][j]=p->drums[i][j];
    ls_clock_mode=project_clamp(p->clock,0,1);ls_transport_reset++;
    sel_step=step_page=0;
}
static void read_bank(unsigned n)
{
    int len=fw_store_load(n,&bank,sizeof bank);
    if(len==(int)sizeof bank&&bank.magic==BANK_MAGIC&&bank.size==sizeof bank&&bank.active<2&&(bank.valid&~3u)==0){
        for(unsigned i=0;i<2;i++)if(!valid_core(&bank.p[i].core))bank.valid&=(uint8_t)~(1u<<i);
        return;
    }
    /* The old slot zero may hold a Stage 5 LOC1 record. Move backwards
       to avoid an extra record or a large stack allocation. */
    if(n==0&&len==(int)sizeof(store_t)&&bank.magic==STORE_MAGIC&&((uint16_t)bank.epoch)==sizeof(store_t)){
        uint8_t* src=(uint8_t*)&bank;
        uint8_t* dst=(uint8_t*)&bank.p[0].core;
        for(unsigned i=sizeof(store_t);i>0;i--)dst[i-1]=src[i-1];
        memset((uint8_t*)&bank.p[0]+sizeof(store_t),0,sizeof(project_t)-sizeof(store_t));
        memset(&bank.p[1],0,sizeof(project_t));
        capture_extra(&bank.p[0]);bank.valid=1;
    }else{memset(&bank,0,sizeof bank);}
    bank.magic=BANK_MAGIC;bank.size=sizeof bank;bank.epoch=0;bank.active=0;
}
static int write_bank(unsigned n,unsigned local)
{
    bank.active=(uint8_t)local;bank.epoch=project_epoch+1u;
    if(fw_store_save(n,&bank,sizeof bank))return 0;
    project_epoch=bank.epoch;return 1;
}
static int project_save(void)
{
    unsigned n=(unsigned)project_slot/2u, local=(unsigned)project_slot&1u;
    ls_param[LS_PLAY]=0;ls_transport_reset++;
    read_bank(n);
    capture_core(&bank.p[local].core);capture_extra(&bank.p[local]);
    bank.valid|=(uint8_t)(1u<<local);
    return write_bank(n,local);
}
static int project_load_slot(void)
{
    unsigned n=(unsigned)project_slot/2u,local=(unsigned)project_slot&1u;
    read_bank(n);
    if(!(bank.valid&(1u<<local)))return 0;
    if(!write_bank(n,local))return 0;
    restore_project(&bank.p[local]);
    return 1;
}
static void project_load(void)
{
    unsigned chosen=0;
    int found=0;
    for(unsigned n=0;n<2;n++){
        read_bank(n);
        if((bank.valid&(1u<<bank.active))&&(!found||(int32_t)(bank.epoch-project_epoch)>0)){
            found=1;chosen=n;project_epoch=bank.epoch;
        }
    }
    if(found){read_bank(chosen);project_slot=(int)(chosen*2u+bank.active);restore_project(&bank.p[bank.active]);}
}
