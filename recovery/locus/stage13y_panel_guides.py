# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13Y: use actual Resonant Sky panel captures for the guide artwork.

Preserve Stage 13X sentence-case guide text. Replace all original-hardware
photographs with images from the project's own simulator, cropped only to
remove the duplicated instrument title and scaled proportionally to fit.
The artwork is encoded in flash; decode directly into the shared canvas.
"""
import base64,hashlib,json
from pathlib import Path
import stage13x_photo_guides as previous
DATA_PATH=Path(__file__).with_name("stage13y_panel_art.json")
raw=DATA_PATH.read_bytes()
assert hashlib.sha256(raw).hexdigest()=="d491e161abf49b346a83780e4d9118a64461f5eafe29100395f1009de22748f7"
DATA=json.loads(raw)
MODS=("resonator","sky","orbiter")

def art_source():
    chunks=["/* Actual RESONANT SKY firmware-panel captures; see stage13y_panel_art.md. */"]
    hashes=[]
    for m in MODS:
        a=DATA[m];w,h=a["width"],a["height"];p=a["palette"]
        b=base64.b64decode(a["rle_b64"],validate=True)
        assert w==213 and h==192 and len(p)==64 and len(b)==a["encoded_bytes"]
        assert all(0<=c<=65535 for c in p)
        pixels=bytearray();pos=0;fnv=2166136261
        for y in range(h):
            x=0
            while x<w:
                v=b[pos];pos+=1;n=(v>>6)+1
                if n==4:n+=b[pos];pos+=1
                assert x+n<=w
                pixels.extend([v&63]*n);x+=n
                for _ in range(n):fnv=((fnv^p[v&63])*16777619)&0xffffffff
        assert pos==len(b) and hashlib.sha256(pixels).hexdigest()==a["pixels_sha256"]
        assert fnv==a["rgb565_fnv"]
        hashes.append(fnv)
        chunks.append(previous.carray("uint16_t","rs_panel_"+m+"_pal",p,12))
        chunks.append(previous.carray("uint8_t","rs_panel_"+m+"_rle",b,32))
    chunks.append("typedef struct {const uint16_t* pal;const uint8_t* rle;unsigned width,len;} rs_guide_panel_t;\n")
    chunks.append("static const rs_guide_panel_t rs_guide_panels[]={\n"+",\n".join("{rs_panel_"+m+"_pal,rs_panel_"+m+"_rle,"+str(DATA[m]["width"])+",sizeof rs_panel_"+m+"_rle}" for m in MODS)+"\n};\n")
    return "\n".join(chunks),hashes

ART,HASHES=art_source()
DRAW=r'''
/* Six-bit palette, 1..3 pixels inline; run tag 3 reads one extension
 * byte (length 4..259). No run crosses a source row. No decode buffer. */
static void rs_help_cover(void){
    const rs_guide_panel_t* p=&rs_guide_panels[page-P_GUIDE_RES];
    unsigned at=0,left=(240u-p->width)/2u;
    for(unsigned strip=0;strip<2;strip++){
        cv_begin(240,96,C_BG);
        for(unsigned y=0;y<96;y++){
            unsigned x=0;
            while(x<p->width){
                if(at>=p->len)return;
                unsigned code=p->rle[at++],n=(code>>6)+1u;
                if(n==4u){if(at>=p->len)return;n+=p->rle[at++];}
                if(n>p->width-x)return;
                uint16_t color=swap16(p->pal[code&63u]);
                for(unsigned i=0;i<n;i++)cv_px[y*240u+left+x+i]=color;
                x+=n;
            }
        }
        cv_blit(0,24+strip*96);le_prepare();
    }
}
'''
def patch(source):
    s=previous.patch(source)
    start=s.index("/* Actual Mutable Instruments front-panel artwork;")
    end=s.index("static void rs_help_draw(void)",start)
    s=s[:start]+ART+DRAW+s[end:]
    assert s.count('"Stage 13X",RS_PANEL_CHAMP')==1
    s=s.replace('"Stage 13X",RS_PANEL_CHAMP','"Stage 13Y",RS_PANEL_CHAMP')
    assert "rs_photo_rings_rle" not in s and "MUTABLE INSTRUMENTS - CC BY-SA 3.0" not in s
    return s

COMMAND="stage13ycheck"
PASS_TAG="STAGE13Y PASS"
HOST=previous.HOST.replace('"stage13xcheck"','"stage13ycheck"').replace("STAGE13X PASS","STAGE13Y PASS")
assert HOST.count("const rs_guide_photo_t* ph=&rs_photos[page-P_GUIDE_RES];")==1
HOST=HOST.replace("const rs_guide_photo_t* ph=&rs_photos[page-P_GUIDE_RES];","const rs_guide_panel_t* ph=&rs_guide_panels[page-P_GUIDE_RES];")
old=",".join(str(x)+"u" for x in previous.PHOTO_HASHES)
new=",".join(str(x)+"u" for x in HASHES)
assert HOST.count(old)==1
HOST=HOST.replace(old,new)
assert HOST.count("y<176;y++")==1
HOST=HOST.replace("y<176;y++","y<192;y++")
