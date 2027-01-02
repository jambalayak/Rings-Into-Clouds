# SPDX-License-Identifier: GPL-3.0-only
"""Factory Gritty collection: deliberate, varied master overdrive."""
import re

# Stable internal factory slot (not displayed number): original name, wet mix, drive.
PATCHES_DRIVE={
 4:("Broken Satellites",56,77),
 5:("Rust Engine",68,88),
 7:("Feedback Alley",60,83),
 13:("Fractured Memory",48,70),
 18:("Tape Ruins",52,74),
 22:("Iron Teeth",72,92),
 25:("Furnace Dub",60,80),
 28:("Black Coil",61,84),
 29:("Dust Bloom",50,72),
 33:("Shattered Glass",56,82),
 34:("Micro Mosaic",50,76),
 35:("Corroded Pulse",66,87),
 53:("Eight Bit Dust",74,94),
}
GRITTY_SLOTS=sorted(PATCHES_DRIVE)
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)
def records(s):
    return list(re.finditer(r'\{\.raw=\{([0-9,]+)\}\}',s))
def apply_app(s):
    names=re.findall(r'"([^"]+)"',re.search(r'rs_factory_names\[64\]=\{([^\n]+)\};',s)[1])
    cat=list(map(int,re.search(r'rs_factory_category\[64\]=\{([0-9,]+)\}',s)[1].split(',')))
    assert [i+1 for i,c in enumerate(cat) if c==3]==GRITTY_SLOTS
    rows=records(s)
    assert len(rows)==len(names)==64
    for slot,(name,mix,drive) in PATCHES_DRIVE.items():
        assert names[slot-1]==name
        m=rows[slot-1];b=bytearray(map(int,m[1].split(',')))
        assert len(b)==1184 and b[1101] in (0,4) and b[1102]<mix
        b[1101:1104]=bytes((4,mix,drive))
        s=rep(s,m[0],'{.raw={'+','.join(map(str,b))+'}}')
    s=rep(s,'"Stage 14N",RS_PANEL_CHAMP','"Stage 14O",RS_PANEL_CHAMP')
    return s

COMMAND='stage14ocheck'
PASS_TAG='STAGE14O PASS'
TEST=r'''
    if(str_eq(cmd,"stage14ocheck")){
        #define OCHECK(c) do{if(!(c)){fprintf(stderr,"Stage14O fail line %d slot %d\n",__LINE__,project_slot+1);abort();}}while(0)
        int count=0;
        for(int i=0;i<64;i++)if(rs_slot_category(i)==3){
            project_slot=i;OCHECK(project_load_slot()&&!ls_param[LS_PLAY]);
            OCHECK(le_mfx_get(0)==4&&le_mfx_get(1)>=48&&le_mfx_get(2)>=70);
            printf("GRITTY %d %s MIX %d DRIVE %d\n",i+1,rs_factory_names[i],le_mfx_get(1),le_mfx_get(2));
            count++;
        }
        OCHECK(count==13);
        puts("STAGE14O PASS all 13 Gritty presets use deliberate overdrive");
        #undef OCHECK
    }
    if(str_eq(cmd,"stage14odry")){le_mfx_set(0,0);le_mfx_set(1,0);}
'''
try:import stage14n_horizons_first as previous
except ModuleNotFoundError:previous=None
if previous:
    HOST=previous.HOST+TEST
    def patch(s):return apply_app(previous.patch(s))
    engine_patch=previous.engine_patch
    header_patch=previous.header_patch
    SLOTS=previous.SLOTS
    PATCHES=previous.PATCHES
