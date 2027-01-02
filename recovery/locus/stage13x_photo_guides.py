# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13X: genuine CC BY-SA 3.0 front-panel pictures, readable guide copy.

The separate photo data is an adaptation of the original images by
Mutable Instruments / Emilie Gillet, documentation licensed CC BY-SA 3.0:
https://github.com/pichenettes/mutable-instruments-documentation
docs/modules/{rings,clouds,marbles}/images/front_small.jpg
Photos resized to 176 rows, 64-colour palette, bounded row RLE. The
image adaptations remain CC BY-SA 3.0, not GPL; see stage13x_photo_credits.md.
No additional pixel, decode, or frame buffer is allocated.
"""
import base64,hashlib,json,re
from pathlib import Path
import stage13w_settings_guides as previous
DATA_PATH=Path(__file__).with_name("stage13x_guides_data.json")
DATA_SHA="799f4173d2a832944080742b224f104f3d12b1fbd0b7ca046dd3d663f7e891f9"
raw=DATA_PATH.read_bytes()
assert hashlib.sha256(raw).hexdigest()==DATA_SHA,"guide data provenance mismatch"
DATA=json.loads(raw)
MODS=("rings","clouds","marbles")

def carray(typ,name,vals,width):
    return "static const "+typ+" "+name+"[]={\n"+",\n".join(",".join(str(x) for x in vals[i:i+width]) for i in range(0,len(vals),width))+"\n};\n"

def photo_source():
    out=["/* Actual Mutable Instruments front-panel artwork; CC BY-SA 3.0. See credits in source repository. */"]
    hashes=[]
    for m in MODS:
        a=DATA["assets"][m]
        w,h=a["width"],a["height"];p=a["palette"];b=base64.b64decode(a["rle_b64"],validate=True)
        assert 0<w<=240 and h==176 and len(p)==64 and len(b)==a["encoded_bytes"]
        assert all(0<=c<=65535 for c in p)
        pixels=bytearray();pos=0;fnv=2166136261
        for y in range(h):
            x=0
            while x<w:
                v=b[pos];pos+=1
                n=(v>>6)+1
                assert x+n<=w
                pixels.extend([v&63]*n);x+=n
                for _ in range(n):fnv=((fnv^p[v&63])*16777619)&0xffffffff
        assert pos==len(b) and hashlib.sha256(pixels).hexdigest()==a["pixels_sha256"]
        hashes.append(fnv)
        out.append(carray("uint16_t","rs_photo_"+m+"_pal",p,12))
        out.append(carray("uint8_t","rs_photo_"+m+"_rle",b,32))
    out.append("typedef struct {const uint16_t* pal;const uint8_t* rle;unsigned width,len;} rs_guide_photo_t;\n")
    out.append("static const rs_guide_photo_t rs_photos[]={\n"+",\n".join("{rs_photo_"+m+"_pal,rs_photo_"+m+"_rle,"+str(DATA["assets"][m]["width"])+",sizeof rs_photo_"+m+"_rle}" for m in MODS)+"\n};\n")
    return "\n".join(out),hashes

PHOTO_ARRAYS,PHOTO_HASHES=photo_source()
DECODER=r'''
/* Decode one row-bounded run at a time into the existing byte-swapped LCD
 * strip. Every run has 1..4 pixels and a six-bit palette index. */
static void rs_help_cover(void){
    const rs_guide_photo_t* p=&rs_photos[page-P_GUIDE_RES];
    unsigned at=0,left=(240u-p->width)/2u;
    for(unsigned strip=0;strip<2;strip++){
        cv_begin(240,88,C_BG);
        for(unsigned y=0;y<88;y++){
            unsigned x=0;
            while(x<p->width){
                if(at>=p->len)return;
                unsigned code=p->rle[at++],n=(code>>6)+1u;
                if(n>p->width-x)return;
                uint16_t color=swap16(p->pal[code&63u]);
                for(unsigned i=0;i<n;i++)cv_px[y*240u+left+x+i]=color;
                x+=n;
            }
        }
        cv_blit(0,24+strip*88);le_prepare();
    }
    cv_begin(240,16,C_BG);
    const char* credit="MUTABLE INSTRUMENTS - CC BY-SA 3.0";
    cv_text((240-text_w(&FONT_O,credit))/2,1,&FONT_O,credit,C_GRAY);
    cv_blit(0,200);le_prepare();
}
'''
def patch(source):
    s=previous.patch(source)
    def rep(a,b):
        nonlocal s
        assert s.count(a)==1,a
        s=s.replace(a,b)
    rep("const char* c;} rs_help_t;","const char* c;const char* d;} rs_help_t;")
    for name in ("res","sky","orb"):
        pattern=r"static const rs_help_t rs_help_"+name+r"\[\]=\{.*?\n\};"
        rows=DATA["entries"][name]
        assert len(rows)=={"res":11,"sky":15,"orb":17}[name]
        assert all(len(row)==5 for row in rows)
        new="static const rs_help_t rs_help_"+name+"[]={\n"+",\n".join(" {"+",".join(json.dumps(x,ensure_ascii=True) for x in row)+"}" for row in rows)+"\n};"
        assert len(re.findall(pattern,s,re.S))==1
        s=re.sub(pattern,lambda _:new,s,flags=re.S)
    begin=s.index("/* Native, labelled miniature")
    end=s.index("static void rs_help_draw(void)",begin)
    s=s[:begin]+PHOTO_ARRAYS+DECODER+s[end:]
    rep("else for(unsigned row=0;row<3;row++){","else for(unsigned row=0;row<2;row++){")
    rep("""        cv_begin(240,64,C_BG);
        if(i<n){
            cv_text(6,2,&FONT_S,e[i].title,RS_PANEL_JADE);
            cv_text(6,19,&FONT_O,e[i].a,C_WHITE);
            cv_text(6,33,&FONT_O,e[i].b,C_WHITE);
            cv_text(6,47,&FONT_O,e[i].c,C_WHITE);
        }
        cv_rect(0,63,240,1,C_LINE);cv_blit(0,24+row*64);le_prepare();""","""        cv_begin(240,96,C_BG);
        if(i<n){
            cv_text(6,3,&FONT_S,e[i].title,RS_PANEL_JADE);
            cv_text(6,22,&FONT_S,e[i].a,C_WHITE);
            cv_text(6,39,&FONT_S,e[i].b,C_WHITE);
            cv_text(6,56,&FONT_S,e[i].c,C_WHITE);
            cv_text(6,73,&FONT_S,e[i].d,C_WHITE);
        }
        cv_rect(0,95,240,1,C_LINE);cv_blit(0,24+row*96);le_prepare();""")
    rep('"Stage 13W",RS_PANEL_CHAMP','"Stage 13X",RS_PANEL_CHAMP')
    return s

COMMAND="stage13xcheck"
PASS_TAG="STAGE13X PASS"
HOST=previous.HOST.replace('"stage13wcheck"','"stage13xcheck"').replace("STAGE13W PASS","STAGE13X PASS")
old='''                    WCHECK(text_w(&FONT_O,a[j].a)<=228&&text_w(&FONT_O,a[j].b)<=228&&text_w(&FONT_O,a[j].c)<=228);
                    const char* lines[]={a[j].a,a[j].b,a[j].c};
                    for(unsigned k=0;k<3;k++)for(const char* ch=lines[k];*ch;ch++)WCHECK(*ch>=32&&*ch<=90);'''
new='''                    const char* lines[]={a[j].a,a[j].b,a[j].c,a[j].d};
                    unsigned lower=0;
                    for(unsigned k=0;k<4;k++){
                        WCHECK(text_w(&FONT_S,lines[k])<=228);
                        for(const char* ch=lines[k];*ch;ch++){WCHECK(*ch>=32&&*ch<=126);if(*ch>='a'&&*ch<='z')lower++;}
                    }
                    WCHECK(lower>0);'''
assert HOST.count(old)==1
HOST=HOST.replace(old,new)
anchor="                WCHECK(n>=10&&rs_help_scroll==0);"
check=r'''
                /* Capture the stable guide heading, after the normal 2 s preset banner. */
                if(rs_banner_active){rs_banner_start=fm1_ms-2000u;app_frame(&in);}
                const rs_guide_photo_t* ph=&rs_photos[page-P_GUIDE_RES];
                const uint32_t expected[]={PHOTO_HASH_VALUES};
                uint32_t hash=2166136261u;
                for(unsigned y=0;y<176;y++)for(unsigned x=0;x<ph->width;x++){
                    hash=(hash^host_fb[(24+y)*240+(240-ph->width)/2+x])*16777619u;
                }
                WCHECK(hash==expected[page-P_GUIDE_RES]);
                const char* covers[]={"build/host/guide-res-cover.ppm","build/host/guide-sky-cover.ppm","build/host/guide-orb-cover.ppm"};
                const char* pages[]={"build/host/guide-res-text.ppm","build/host/guide-sky-text.ppm","build/host/guide-orb-text.ppm"};
                host_write_ppm(covers[page-P_GUIDE_RES]);
'''.replace("PHOTO_HASH_VALUES",",".join(str(x)+"u" for x in PHOTO_HASHES))
assert HOST.count(anchor)==1
HOST=HOST.replace(anchor,anchor+check)
anchor="                    WCHECK(rs_help_scroll==j+1);"
assert HOST.count(anchor)==1
HOST=HOST.replace(anchor,anchor+"\n                    if(j==0)host_write_ppm(pages[page-P_GUIDE_RES]);")
