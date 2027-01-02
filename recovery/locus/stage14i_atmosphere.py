# SPDX-License-Identifier: GPL-3.0-only
"""Fourth original model kit plus five existing ambient/experimental presets.

No samples or new renderer. Existing model kit IDs and project ABI stay intact.
"""
import re,struct

def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)

KIT=r'''
    {   /* ATMOSPHERE: original low pulses, resonant dust and metal tails. */
        /* 42 Hz soft sub pulse with a restrained pitch drop and soft attack. */
        {DVT_PUNCH, 64, 459, 650, 2850, {20, 200, 0, 160, 0, 0, 0, 4096, 24, 0, 0, 0, 0}},
        /* Soft low shell and dusty band-limited noise. */
        {DVT_SNARE, 43, 780, 550, 4850, {128, 12, 160, 40, 8000, 7500, 1470, 8500, 60, 2000, 21500, 0, 1660}},
        /* Sparse metallic-grain bursts through a narrow resonant filter. */
        {DVT_CLAP, 52, 1490, 430, 6800, {0, 8300, 1720, 1500, 16500, 18000, 42, 540, 3, 0, 0, 0, 0}},
        /* Dry glass/metal tick. */
        {DVT_HATC, 42, 940, 88, 7600, {1750, 4200, 1810, 1980, 1350, 23000, 4500, 5, 1, 0, 0, 0, 0}},
        /* Shimmering inharmonic cymbal wash, with a slower decay. */
        {DVT_CYM, 49, 1030, 2700, 6500, {1840, 5300, 1510, 5000, 24500, 8500, 180, 25000, 5000, 1, 0, 0, 0}},
        /* Resonating low gong / tom. */
        {DVT_TOM, 55, 650, 1450, 3200, {9, 110, 1280, 1100, 500, 0, 0, 0, 0, 0, 0, 0, 0}},
        /* Short woody, inharmonic click. */
        {DVT_CLAVE, 30, 1340, 55, 3400, {95, 28000, 9000, 4096, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
        /* Long, quiet, filtered metal chime. */
        {DVT_BELL, 54, 1078, 950, 2900, {145, 275, 2800, 10000, 65, 2100, 0, 0, 0, 0, 0, 0, 0}},
    },
'''
# (name, drum level, reverb send, per-part level, sparse step masks, alternate step masks,
# ADSR ms/sustain, envelope destination/amount, trigger source).
PATCHES={
 2:("Frozen Cathedral",230,440,[76,40,35,35,54,68,40,72],{0:1,6:128,11:16},{0:1,7:32,13:128},(650,1600,44000,2100),10,18,2),
 15:("Living Sky",235,410,[70,40,45,36,58,67,38,64],{0:1,5:8,10:16,14:128},{0:1,6:32,11:8,15:128},(380,1100,39000,1650),10,17,2),
 21:("Shree Gongs",240,480,[54,35,40,38,55,82,50,75],{0:32,5:64,9:128,13:16},{0:32,6:128,10:64,15:32},(480,1350,41000,1800),10,18,2),
 29:("Dust Bloom",245,320,[70,54,64,58,46,60,68,45],{0:1,3:4,7:64,10:1,13:8},{0:1,4:2,8:64,11:4,14:16},(160,670,28000,1000),10,14,2),
 52:("Bronze Ritual",320,340,[88,65,50,60,53,72,65,76],{0:1,2:8,4:32,6:64,8:1,11:8,13:128},{0:1,3:64,5:4,8:1,10:32,12:8,15:128},(90,540,32000,1150),10,15,1),
}
SLOTS=sorted(PATCHES)

def apply_app(s):
    s=rep(s,'N_DRUM_KIT[] = { "STANDARD","80","PERC" }','N_DRUM_KIT[] = { "STANDARD","80","PERC","ATMOS" }')
    s=rep(s,'{ "KIT", B_APP, A_DRUM_KIT, F_ENUM, 0, 2, 1, N_DRUM_KIT }','{ "KIT", B_APP, A_DRUM_KIT, F_ENUM, 0, 3, 1, N_DRUM_KIT }')
    s=rep(s,'le_drum_kit=project_clamp(p->kit,0,2);','le_drum_kit=project_clamp(p->kit,0,3);')
    s=rep(s,'"Stage 14H",RS_PANEL_CHAMP','"Stage 14I",RS_PANEL_CHAMP')
    names=re.findall(r'"([^"]+)"',re.search(r'rs_factory_names\[64\]=\{([^\n]+)\};',s)[1])
    records=list(re.finditer(r'\{\.raw=\{([0-9,]+)\}\}',s))
    assert len(records)==len(names)==64
    for slot,p in PATCHES.items():
        name,level,send,parts,steps,variant,env,dest,amount,source=p
        assert names[slot-1]==name
        m=records[slot-1];b=bytearray(map(int,m[1].split(',')))
        assert len(b)==1184 and b[1108:1120]==bytes(12)
        # Use the existing drum sequencer with sparse variations; retain all melodic
        # step bytes, Orbiter pitch/Resonator routing, models and Sky modes.
        orb=struct.unpack_from('<H',b,632)[0];struct.pack_into('<H',b,632,(orb&~3)|1)
        struct.pack_into('<3h',b,660,3,level,send)
        for pat in range(8):
            length=b[82+68*pat+64]
            assert length>=16
            drum=bytearray(32)
            for i,mask in (steps if pat%2==0 else variant).items():drum[i]=mask
            b[668+32*pat:668+32*(pat+1)]=drum
        # Tagged per-part mixer values from Stage14H; no mutes.
        b[1108:1120]=b'DRM\x01'+bytes(parts)
        # Contour Env retriggers from Orbiter T1 (or existing standard melody for
        # Bronze Ritual); one-shot mode provides a swell even for brief gates.
        if source==2:
            assert b[1059]==0
            b[1059]=4 # ORB_ENV in free T1 fourth route; keep other destinations.
        b[1054]=source
        count=b[981]
        assert count<24
        routes=[struct.unpack_from('<BBb',b,982+j*3) for j in range(count)]
        assert not any(r[:2]==(8,dest) for r in routes)
        struct.pack_into('<HHHHBB',b,972,*env,1,count+1)
        struct.pack_into('<BBb',b,982+count*3,8,dest,amount)
        s=rep(s,m[0],'{.raw={'+','.join(map(str,b))+'}}')
    return s

def apply_engine(s):
    s=rep(s,'#define DV_NKIT 2                                        /* RESONANT SKY: 80 and PERC only */','#define DV_NKIT 3                                        /* 80, PERC, ATMOSPHERE */')
    s=rep(s,'DV_KIT_ACC[DV_NKIT] = {120, 70};','DV_KIT_ACC[DV_NKIT] = {120, 70, 58};')
    a=s.index('static const dv_kit_t DV_KIT[DV_NKIT][DV_NLANE]')
    b=s.index('\n};',a)
    s=s[:b]+ '\n'+KIT.rstrip()+s[b:]
    return s

def patch(s):return apply_app(previous.patch(s))
def engine_patch(s):return apply_engine(previous.engine_patch(s))
def header_patch(s):return previous.header_patch(s)
COMMAND="stage14icheck"
PASS_TAG="STAGE14I PASS"
TEST=r'''
    if(str_eq(cmd,"stage14icheck")){
        #define ICHECK(c) do {if(!(c)){fprintf(stderr,"Stage14I fail %d slot %d\n",__LINE__,project_slot+1);abort();}}while(0)
        static const int slots[]={1,14,20,28,51};
        for(unsigned i=0;i<5;i++){
            project_slot=slots[i];ICHECK(project_load_slot());
            ICHECK(le_drum_kit==3&&le_drum_volume&&le_drum_send&&rs_orb_source(OP_DRUM)==1);
            unsigned first,eligible;
            ICHECK(rs_env_assignments(&first,&eligible)>0&&eligible>0);
            ICHECK(mod_ui.env_mode==1&&mod_ui.env_source==(i==4?1:2));
            if(i<4)ICHECK(rs_orb_has_dest(0,ORB_ENV));
            unsigned drum_mask=0;for(unsigned j=0;j<16;j++)drum_mask|=ls_drums[0][j];
            ICHECK(drum_mask);
            uint8_t before[8];for(unsigned j=0;j<8;j++)before[j]=le_visual_drum_hit[j];
            ls_param[LS_PLAY]=1;
            unsigned hi=0,lo=65535;unsigned triggered=0;
            for(unsigned j=0;j<600;j++){
                host_frames(1);
                unsigned v=le_visual_effective[10];
                if(v){if(v>hi)hi=v;if(v<lo)lo=v;}
                if(le_env_transport_snapshot(mod_ui.env_source)>>1)triggered=1;
            }
            unsigned seen=0;for(unsigned j=0;j<8;j++)if(le_visual_drum_hit[j]!=before[j])seen|=1u<<j;
            ICHECK((seen&drum_mask)==drum_mask&&triggered&&hi>lo+10);
            printf("ATMOS slot %d drum mask %u ENV blend range %u..%u\n",project_slot+1,seen,lo,hi);
            ls_param[LS_PLAY]=0;
        }
        project_slot=64;ICHECK(project_save());
        project_slot=rs_category_slot(0);ICHECK(project_load_slot()&&le_drum_kit!=3);
        project_slot=64;ICHECK(project_load_slot()&&le_drum_kit==3);
        page=P_DRUM;shown_page=-1;draw_page();host_write_ppm("build/host/atmosphere.ppm");
        puts("STAGE14I PASS five Atmosphere patches, actual drum hits, ENV modulation, kit persistence");
        #undef ICHECK
    }
'''
def update_host(s):
    s=rep(s,'if(lane>=8||level>256||kit>2)abort();','if(lane>=8||level>256||kit>3)abort();')
    s=rep(s,'project_slot=rs_category_slot(1);DCHECK(project_load_slot());','project_slot=rs_category_slot(2);DCHECK(project_load_slot());')
    return s+TEST
try:import stage14h_drum_mixer as previous
except ModuleNotFoundError:previous=None
if previous:HOST=update_host(previous.HOST)
