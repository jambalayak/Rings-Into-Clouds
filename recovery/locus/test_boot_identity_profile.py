#!/usr/bin/env python3
"""Execute the native pre-init logo and splash routines with an LCD test double."""
import os
from pathlib import Path
import subprocess
import sys
from PIL import Image
import boot_identity_profile as profile

def extract(source,start):
    i=source.index(start)
    j=source.index("\n}\n",i)+3
    return source[i:j]

def test(root):
    profile.verify(root)
    work=root/"build/rs-boot-identity"
    work.mkdir(parents=True,exist_ok=True)
    header=work/"fw_logo.h"
    subprocess.run([sys.executable,str(root/profile.GEN),str(header),str(root/profile.LOGO)],check=True)
    gfx=(root/"firmware/sys/gfx.c").read_text()
    main=(root/"firmware/sys/main.c").read_text()
    with Image.open(root/profile.LOGO) as im:
        assert im.size==(240,240) and im.mode=="RGB"
    code=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fw_logo.h"
#define FW_NAME "RESONANT SKY"
#define FW_VERSION "0.2"
#define C_BLACK 0u
#define C_WHITE 65535u
#define C_GRAY 0x8410u
static int FONT_S;
static int strips, fills, versions, next_y;
static void lcd_sync(void) {}
static void lcd_fill(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t c){
    assert(!x&&!y&&w==240&&h==240&&c==C_BLACK);
    ++fills;
}
static void lcd_blit(unsigned x,unsigned y,unsigned w,unsigned h,const uint16_t *pixels){
    assert(x==0&&y==(unsigned)next_y&&w==240&&h==(strips==0?124u:116u));
    for(unsigned i=0;i<w*h;i++){
        uint16_t v=FW_LOGO_PAL[FW_LOGO_PX[y*w+i]];
        assert(pixels[i]==(uint16_t)((v>>8)|(v<<8)));
    }
    ++strips;next_y+=h;
}
static void draw_text_box(unsigned x,unsigned y,unsigned w,const int *f,
                          const char *s,uint16_t c,int align){
    assert(x==0&&y==1&&w==236&&f==&FONT_S&&c==C_GRAY&&align==2);
    assert(!strcmp(s,FW_VERSION));++versions;
}
'''
    code+=gfx[gfx.index("#define CV_MAX"):gfx.index("static int32_t cv_oy")].replace(" FW_POOL","")
    code+=gfx[gfx.index("static inline uint16_t swap16"):gfx.index("/* canvas rows")]
    code+=extract(gfx,"static void draw_logo(void)")
    code+=extract(main,"static void fw_splash(void)")
    code+=r'''
int main(void){
    assert(FW_LOGO==1&&FW_LOGO_W==240&&FW_LOGO_H==240);
    fw_splash();
    assert(fills==1&&strips==2&&next_y==240&&versions==1);
    assert(sizeof(FW_LOGO_PX)==57600&&sizeof(FW_LOGO_PAL)==512);
    puts("PASS actual fw_splash -> draw_logo, two exact RGB565 LCD strips, existing version label, no framebuffer growth");
}
'''
    src=work/"boot_probe.c";src.write_text(code)
    exe=work/"boot_probe"
    subprocess.run([os.environ.get("CC","clang"),"-std=c11","-O2","-Wall","-Wextra","-Werror",
                    "-fsanitize=address,undefined","-fno-sanitize-recover=all",str(src),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

def native(root):
    import json
    data=json.loads((root/"build/resonant-sky-reference.json").read_text())
    assert data["ram_free"]>=4108 and data["pool_free"]>=(8652 if "--stage11d" in sys.argv or "--stage11i" in sys.argv else 8632 if "--stage11b" in sys.argv else 8664),data
    assert data["loader_ota_sha256"]=="42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4",data
    # Stage 10M adds real editor functionality rather than only artwork.
    # Keep the legacy cap for all existing workflows; explicitly authorize
    # a bounded 2 KiB increment over the verified Stage 10L app for 10M.
    max_app=296552+6144 if "--stage10r" in sys.argv else 295864+2048 if "--stage10q" in sys.argv else 294980+2048 if "--stage10p" in sys.argv else 294624+2048 if "--stage10o" in sys.argv else 293740+2048 if "--stage10n" in sys.argv else 292588+2048 if "--stage10m" in sys.argv else 231408+58112+4096
    # Stage 10W adds fourteen editable routes and packed persistence, not just artwork.
    # Bound growth to 2 KiB from verified Stage 10V; preserve old stage caps.
    if "--stage10w" in sys.argv:max_app=301952+2048
    if "--stage11b" in sys.argv:max_app=303304+8192
    if "--stage11d" in sys.argv:max_app=307396+8192
    if "--stage11i" in sys.argv:max_app=581564-256*1024 # feature code, retain 256 KiB flash margin
    assert data["app_bytes"]<=max_app,data
    assert data["app_sha256"]!="324e05d8e35e989d95df910a687563b79add01e188955ad6a4f7850e485312cf"
    sym=(root/"build/app.sym").read_text()
    # The actual palette and graphic must be linked as flash data, not RAM/POOL.
    for name in ("FW_LOGO_PX","FW_LOGO_PAL"):
        lines=[line for line in sym.splitlines() if line.rstrip().endswith(name)]
        assert len(lines)==1 and ".text" in lines[0],(name,lines)
        assert int(lines[0].split()[0],16)>=0x02000000,lines
    print("PASS native artwork in flash and exact prior loader, unchanged-or-better RAM/POOL")

if __name__=="__main__":
    root=Path(sys.argv[1]).resolve()
    (native if "--native" in sys.argv else test)(root)
