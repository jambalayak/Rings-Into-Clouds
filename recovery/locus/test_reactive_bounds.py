#!/usr/bin/env python3
"""Check bounded screen geometry from the exact applied production renderer."""
import os,sys,subprocess
from pathlib import Path
import visual_depth_profile as profile

HEADER = '#include <assert.h>\n#include <stdint.h>\n#include <stdio.h>\n#define RGB(r,g,b) ((uint16_t)(((r)>>3)<<11|((g)>>2)<<5|((b)>>3)))\n#define C_BG RGB(8,21,25)\n#define VIS_H 96\n#define VIS_Y 144\nenum {LP_RES_MODEL,LP_RES_POS,LP_RES_STRUCT,LP_RES_BRIGHT,LP_RES_DAMP,LP_RES_POLY,LP_RES_TUNE};\nstatic int le_param[7],W,H;\nstatic uint32_t fm1_ms;static uint8_t le_visual_res_hit;static uint16_t le_visual_res_position,le_visual_res_peak;static int32_t ab_gain_target=32768;\nstatic unsigned long calls;\nstatic void cv_begin(unsigned w,unsigned h,uint16_t c){(void)c;W=w;H=h;}\nstatic void cv_rect(int x,int y,int w,int h,uint16_t c){(void)c;if(!(x>=0&&y>=0&&w>0&&h>0&&x+w<=W&&y+h<=H)){fprintf(stderr,"bad %d %d %d %d W=%d H=%d model=%d pos=%d struct=%d bright=%d damp=%d poly=%d tune=%d time=%u\\n",x,y,w,h,W,H,le_param[0],le_param[1],le_param[2],le_param[3],le_param[4],le_param[5],le_param[6],fm1_ms);assert(0);}calls++;}\nstatic void cv_line(int x,int y,int x1,int y1,uint16_t c){cv_rect(x,y,1,1,c);cv_rect(x1,y1,1,1,c);}\nstatic void cv_blit(unsigned x,unsigned y){assert(x+W<=240&&y+H<=240);}\nstatic void rs_disk(int x,int y,int r,uint16_t c){cv_rect(x-r,y-r,r*2+1,r*2+1,c);}\n'
FOOTER = 'int main(void){\n int last=0;for(unsigned p=0;p<=32767;p++){le_visual_res_peak=p;int energy=rs_v_energy();assert(energy>=last&&energy<=10);last=energy;}assert(last==10);ab_gain_target=0;assert(rs_v_energy()==0);ab_gain_target=32768;\n for(int model=0;model<5;model++)for(int mask=0;mask<16;mask++)for(int poly=0;poly<3;poly++)for(int tune=-24;tune<=24;tune+=24){\n  le_param[LP_RES_MODEL]=model;le_param[LP_RES_POS]=(mask&1)?1000:0;le_param[LP_RES_STRUCT]=(mask&2)?1000:0;\n  le_param[LP_RES_BRIGHT]=(mask&4)?1000:0;le_param[LP_RES_DAMP]=(mask&8)?1000:0;le_param[LP_RES_POLY]=poly;le_param[LP_RES_TUNE]=tune;\n  fm1_ms+=1000;le_visual_res_peak=32767;le_visual_res_position=le_param[LP_RES_POS];++le_visual_res_hit;\n  draw_resonator();\n  for(unsigned age=0;age<=990;age+=30){\n   fm1_ms=rs_res_strike_ms+age;le_visual_res_peak=age<330?32767:age<660?512:0;draw_resonator();\n   for(int strip=0;strip<240;strip+=120){cv_begin(240,120,C_BG);rs_reactive_resonator(strip,rs_res_age());}\n  }\n }\n printf("PASS %lu bounded line/rect operations across all five models, shape extremes, voice counts, tune and strike phases\\n",calls);\n}\n'

def main(root):
    profile.verify(root)
    app=(root/profile.sky.APP).read_text()
    front=app[app.index("/* Handbook geometry"):app.index("static void draw_home(")]
    start=app.index("static void living_line(int strip,int x0,int y0,int x1,int y1,uint16_t c)\n{")
    living=app[start:app.index("static void living_background(",start)]
    work=root/"build/rs-reactive-bounds"
    work.mkdir(parents=True,exist_ok=True)
    src=work/"bounds.c"
    src.write_text(HEADER+front+living+FOOTER)
    exe=work/"bounds"
    subprocess.run([os.environ.get("CC","cc"),"-std=c11","-O2","-Wall","-Wextra","-Werror","-fsanitize=address,undefined","-fno-sanitize-recover=all",str(src),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True,timeout=60)

if __name__=="__main__":main(Path(sys.argv[1]).resolve())
