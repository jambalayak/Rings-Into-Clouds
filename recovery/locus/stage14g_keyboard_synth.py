# SPDX-License-Identifier: GPL-3.0-only
"""Eight keyboard-first patches in existing factory slots; no new DSP or storage."""
import re,struct
from collections import Counter
# Existing raw record IDs are one-based here; preserve every other ID.
# name, R1 model/poly/structure/brightness/damp/position/tune, octave,
# Sky enabled/mode/position/size/pitch/density/texture/blend/spread/feedback,
# reverb mix/decay, FX mode/mix, ENV settings/routes.
PATCHES={
 19:("Bass Ember", (3,0,310,420,660,360,0),-1,(0,0,400,300,0,400,400,0,300,0),70,350,4,20,(30,180,720,200),[(8,2,25)]),
 26:("Bass Subglass",(1,0,160,200,790,500,0),-1,(0,0,400,300,0,400,400,0,300,0),45,300,0,0,(0,100,700,180),[]),
 30:("Lead Prism",(3,0,630,735,620,420,0),0,(1,2,440,320,0,350,360,190,690,170),170,520,2,24,(10,260,780,260),[(8,2,18)]),
 59:("Lead Wire",(2,0,540,850,690,235,0),0,(0,0,400,320,0,500,400,0,500,0),120,420,4,18,(0,180,700,220),[]),
 24:("Pad Aurora",(0,2,360,400,920,490,0),0,(1,0,470,800,0,620,460,430,850,180),335,850,2,32,(450,490,800,820),[(8,10,25),(4,6,10)]),
 32:("Pad Halo",(1,2,620,340,960,520,0),0,(1,1,510,720,0,420,550,360,850,130),310,800,2,30,(500,500,850,850),[(8,10,22),(4,6,10)]),
 42:("Pluck Quartz",(0,1,750,820,280,330,0),0,(0,0,400,300,0,500,400,0,500,0),130,420,0,0,(0,160,300,180),[]),
 63:("Pluck Silk",(2,1,330,410,400,560,0),0,(1,0,390,270,0,480,450,160,760,70),190,490,2,15,(0,220,300,180),[]),
}
SLOTS=sorted(PATCHES)
def rep(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
def fields(s,field):
    m=re.search(r'\b'+field+r'\[\d+\]=\{([^\n]+)\};',s)
    assert m,field
    return m
def apply_synth(s):
    nm=fields(s,'rs_factory_names');names=re.findall(r'"([^"]+)"',nm[1]);assert len(names)==64
    cat=fields(s,'rs_factory_category');cats=list(map(int,cat[1].split(',')))
    order=fields(s,'rs_factory_order');old_order=list(map(int,order[1].split(',')))
    matches=list(re.finditer(r'\{\.raw=\{([0-9,]+)\}\}',s))
    assert len(matches)==64
    raw=[bytes(map(int,m[1].split(','))) for m in matches]
    assert all(len(x)==1184 for x in raw)
    # Keep exact ABI and default LFO clock configuration; replace musical controls.
    replacements=[]
    for slot,p in PATCHES.items():
        name,r,octave,sky,rev,decay,fx,fxmix,env,routes=p
        i=slot-1;names[i]=name;cats[i]=6
        b=bytearray(raw[i])
        en,mode,pos,size,pitch,dens,tex,blend,spread,fb=sky
        model,poly,structure,bright,damp,position,tune=r
        struct.pack_into('<26h',b,8,model,poly,structure,bright,damp,position,0,tune,
                         mode,0,pos,size,pitch,dens,tex,blend,spread,fb,0,0,0,0,0,1000 if en else 0,760,700)
        struct.pack_into('<9h',b,60,0,100,0,0,0,0,3,1050,1)
        b[79]=0;b[80]=octave&255
        for pat in range(8):b[82+68*pat:82+68*(pat+1)]=bytes([0,60]*32+[16,0,0,0])
        # All seven outputs explicitly OFF, not legacy default routes.
        struct.pack_into('<12h',b,628,0x444,0x444,4,200,0,0,500,500,500,0,500,0)
        struct.pack_into('<8h',b,652,en,rev,850,decay,0,0,0,0)
        b[668:924]=bytes(256)
        # Use independent unsynchronised LFOs (sine, approximately slow).
        for j in range(4):struct.pack_into('<IIHBB',b,924+12*j,42950*8,0,12000,0,0)
        struct.pack_into('<HHHHBB',b,972,*env,0,len(routes))
        b[982:1056]=bytes(74)
        for j,route in enumerate(routes):struct.pack_into('<BBb',b,982+j*3,*route)
        b[1056:1084]=bytes([1]*28)
        struct.pack_into('<8h',b,1084,650,structure,bright,damp,position,tune,poly,1)
        b[1100]=0;b[1101:1104]=bytes([fx,fxmix,50])
        b[1104:1184]=bytes(80)
        replacements.append((matches[i][0],'{.raw={'+','.join(map(str,b))+'}}'))
    for a,b in replacements:s=rep(s,a,b)
    new_order=[i for i in old_order if i+1 not in PATCHES]+sorted((i-1 for i in PATCHES),key=lambda i:names[i])
    offsets=[sum(c<group for c in cats) for group in range(1,8)]
    for field,values in [('rs_factory_names',[f'"{n}"' for n in names]),('rs_factory_category',cats),('rs_factory_order',new_order),('rs_category_offsets',offsets)]:
        m=fields(s,field);s=rep(s,m[0],f'{field}[{len(values)}]={{'+','.join(map(str,values))+'};')
    for a,b in [
      ('"Colour","User"','"Colour","Synth","User"'),('"COL","USR"','"COL","SYN","USR"'),
      ('if(slot>=RS_FACTORY_COUNT)return 6;','if(slot>=RS_FACTORY_COUNT)return 7;'),
      ('delta%6+6)%6+1','delta%7+7)%7+1'),('c==6?RS_FACTORY_COUNT','c==7?RS_FACTORY_COUNT'),
      ('project_category=6;project_slot=RS_FACTORY_COUNT;','project_category=7;project_slot=RS_FACTORY_COUNT;'),
      ('"Stage 14F",RS_PANEL_CHAMP','"Stage 14G",RS_PANEL_CHAMP')]:
        s=rep(s,a,b)
    s=rep(s,'typedef char rs_factory_project_size[','typedef char rs_synth_core_patterns_offset[(__builtin_offsetof(store_t,pat)==82 && sizeof(ls_pattern_t)==68)?1:-1];\ntypedef char rs_factory_project_size[')
    return s

def patch(s):return apply_synth(previous.patch(s))
def update_host(s):
    a=s.index('    if(str_eq(cmd,"stage14echeck"))')
    b=s.index('    if(str_eq(cmd,"stage14fcheck"))',a)
    t=s[a:b]
    t=t.replace('"Colour","User"','"Colour","Synth","User"').replace('"COL","USR"','"COL","SYN","USR"')
    t=t.replace('"build/host/category-user.ppm"','"build/host/category-synth.ppm","build/host/category-user.ppm"')
    t=t.replace('{12,14,17,12,9,16}','{11,12,13,12,8,8,16}').replace('i<6;i++','i<7;i++')
    t=t.replace('six renamed categories, unchanged membership','seven categories, keyboard Synth membership')
    return s[:a]+t+s[b:]
COMMAND="stage14gcheck"
PASS_TAG="STAGE14G PASS"
TEST=r'''
    if(str_eq(cmd,"stage14gcheck")){
        for(int i=56;i<64;i++){
            project_slot=rs_category_slot(i);
            if(rs_slot_category(project_slot)!=6||!project_load_slot())abort();
            if(ls_param[LS_PLAY]||ls_param[LS_CHANCE]||rs_r2_standard||le_drum_volume||le_drum_send)abort();
            for(unsigned p=0;p<LS_PATTERNS;p++){
                if(ls_pat[p].length!=16)abort();
                for(unsigned j=0;j<LS_STEPS;j++)if(ls_pat[p].step[j].flags||ls_drums[p][j])abort();
            }
            for(unsigned o=0;o<7;o++)for(unsigned r=0;r<4;r++)if(rs_orb_route(o,r)!=ORB_OFF)abort();
            for(unsigned j=0;j<3;j++)if(rs_orb_source(j))abort();
            if(35+text_w(&FONT_S,rs_factory_names[project_slot])>190)abort();
        }
        puts("STAGE14G PASS eight keyboard patches, empty sequences and drums, all Orbiter routes off");
    }
'''
try:
    import stage14f_contour_env as previous
except ModuleNotFoundError:
    previous=None
if previous:
    engine_patch=previous.engine_patch
    header_patch=previous.header_patch
    HOST=update_host(previous.HOST)+TEST
