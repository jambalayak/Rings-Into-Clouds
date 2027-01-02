# SPDX-License-Identifier: GPL-3.0-only
"""Living Sky: enlarged, overlapping signal-reactive fields; no DSP changes."""
import re

def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)

FIELDS=r'''/* Shared arcs borrow their neighbours' colours as they enter an adjacent
 * field. 32 segments per halo; bounded integer geometry, no new buffers. */
static uint16_t living_mix(uint16_t a,uint16_t b,unsigned w){
    unsigned v=32-w;
    return (uint16_t)(((((a>>11)*v+(b>>11)*w)>>5)<<11)|
        (((((a>>5)&63)*v+((b>>5)&63)*w)>>5)<<5)|
        (((a&31)*v+(b&31)*w)>>5));
}
static void living_fields(int strip,int energy,int r2,unsigned sky,unsigned pulse){
    const int x[4]={120,72,77,164},y[4]={88,125,158,132};
    const int r[4]={50+(int)pulse/5,55+energy/2+(int)sky/6,
                    34+r2/200,59+(int)sky/4+energy/4};
    const uint16_t ink[4]={RS_V_JADE,RS_V_GOLD,RS_V_ICE,RS_V_LAV};
    for(int j=0;j<4;j++){
        int px=x[j]+r[j],py=y[j],qx=px-3,qy=py;
        for(int a=2;a<=64;a+=2){
            int cos=rs_sin(a+16),sin=rs_sin(a);
            int nx=x[j]+cos*r[j]/64,ny=y[j]+sin*r[j]/64;
            int mx=x[j]+cos*(r[j]-3)/64,my=y[j]+sin*(r[j]-3)/64;
            if((ny>=strip||py>=strip||my>=strip||qy>=strip)&&(ny<strip+120||py<strip+120||my<strip+120||qy<strip+120)){
                uint16_t c=ink[j];
                for(int k=0;k<4;k++)if(k!=j){
                    int dx=nx-x[k],dy=ny-y[k],reach=r[k]+9;
                    int w=(reach*reach-dx*dx-dy*dy)/64;
                    if(w>0)c=living_mix(c,ink[k],(unsigned)(w>15?15:w));
                }
                int shade=43+(a>32?17:0)+(int)pulse/3;
                living_line(strip,px,py,nx,ny,rs_tint(c,(unsigned)shade));
                living_line(strip,qx,qy,mx,my,rs_tint(c,(unsigned)(shade+25)));
            }
            px=nx;py=ny;qx=mx;qy=my;
        }
    }
}
'''
def apply_app(s):
    # The shared resonator math stays unchanged; only the transformation
    # used by the combined view gets larger (standalone uses strip < 0).
    s=rep(s,'return 108+y*47/96;','return 87+y*76/96;')
    s=rep(s,'return 32+x*88/240;','return 10+x*124/240;')
    s=rep(s,'rx*88/240,ry*47/96','rx*124/240,ry*76/96')
    a=s.index('/* Three splash-inspired orbs')
    b=s.index('static int rs_living_level',a)
    s=s[:a]+FIELDS+'\n'+s[b:]
    s=rep(s,'    living_full_ring(strip,120,76,38,RS_V_JADE);\n    living_full_ring(strip,76,137,46,RS_V_GOLD);\n    living_full_ring(strip,164,137,46,RS_V_LAV);',
            '    living_fields(strip,energy,r2>1000?1000:r2,sky_pulse,pulse);')
    # Orbiter: cross strip boundary cleanly as its inner ellipses expand.
    s=rep(s,'if(strip==0)for(int j=0;j<3;j++){','for(int j=0;j<3;j++){')
    a=s.index('/* Orbiter: use true t event counters')
    b=s.index('/* Resonator 2',a)
    v=s[a:b].replace('py=76','py=88').replace('y=76','y=88').replace('dy=y-76','dy=y-88').replace('*31/64','*43/64').replace('*10/64','*15/64')
    s=s[:a]+v+s[b:]
    # R2 harmonic strings span their halo, reacting to the existing meter.
    s=rep(s,'int x=52+j*8,h=5+(j<4?j:6-j)*2,amp=level/250;','int x=47+j*10,h=10+(j<4?j:6-j)*2,amp=level/180;')
    s=rep(s,'*amp/64,y=161-h+k*(h+8)/8;','*amp/64,y=161-h+k*(h+16)/8;')
    s=rep(s,'int r=5+j%29,a=j*9+t, x=164+rs_sin(a+16)*r/64,y=137+rs_sin(a)*r/64;',
            'int r=6+j%43,a=j*9+t, x=164+rs_sin(a+16)*r/64,y=132+rs_sin(a)*r/64;')
    s=rep(s,'int px=132,py=119+j*7;','int px=117,py=105+j*10;')
    s=rep(s,'int x=132+k*64/20,y=119+j*7+rs_sin(k*5+t+j*7)*(4+(int)sky_pulse/3)/64;',
            'int x=117+k*94/20,y=105+j*10+rs_sin(k*5+t+j*7)*(6+(int)sky_pulse/3)/64;')
    s=rep(s,'living_ellipse(strip,164,137,j*9,j*7,','living_ellipse(strip,164,132,j*12,j*10,')
    s=rep(s,'int x=132+j*4,h=4+(rs_sin(j*11+t)+64)*(18+(int)sky_pulse)/128;',
            'int x=116+j*6,h=6+(rs_sin(j*11+t)+64)*(26+(int)sky_pulse)/128;')
    s=rep(s,'living_line(strip,x,137-h,x,137+h,','living_line(strip,x,132-h,x,132+h,')
    s=rep(s,'int px=5,py=193+','int px=5,py=184+')
    s=rep(s,'int x=5+k*230/32,y=193+','int x=5+k*230/32,y=184+')
    s=rep(s,'int x=j<4?17:223,y=72+(j%4)*29,r=12-living_drum_glow[j];',
            'int x=j<4?25:215,y=77+(j%4)*30,r=23-living_drum_glow[j]*2;')
    s=rep(s,'"Stage 14J",RS_PANEL_CHAMP','"Stage 14K",RS_PANEL_CHAMP')
    return s

COMMAND='stage14kcheck'
PASS_TAG='STAGE14K PASS'
TEST=r'''
    if(str_eq(cmd,"stage14kcheck")){
        #define KCHECK(c) do{if(!(c)){fprintf(stderr,"Stage14K fail line %d\n",__LINE__);abort();}}while(0)
        KCHECK(living_mix(RS_V_JADE,RS_V_LAV,0)==RS_V_JADE);
        KCHECK(living_mix(RS_V_JADE,RS_V_LAV,32)==RS_V_LAV);
        KCHECK(living_mix(RS_V_JADE,RS_V_LAV,16)!=RS_V_JADE&&living_mix(RS_V_JADE,RS_V_LAV,16)!=RS_V_LAV);
        // Actual shared canvas, before and after simulated maximum meter input.
        cv_begin(240,120,C_BG);living_fields(0,0,0,0,0);
        uint32_t dark=0;for(unsigned i=0;i<240u*120u;i++)dark=dark*33u+cv_px[i];
        cv_begin(240,120,C_BG);living_fields(0,10,1000,15,18);
        uint32_t bright=0;for(unsigned i=0;i<240u*120u;i++)bright=bright*33u+cv_px[i];
        KCHECK(dark!=bright);
        project_slot=rs_category_slot(2);KCHECK(project_load_slot());
        page=P_VIS;shown_page=-1;rs_banner_active=0;
        ls_param[LS_PLAY]=1;host_frames(90);
        le_event(LE_EV_STRUM|LE_EV_PITCH,60);le_r2_event(67,1);le_drum_hit(0,110);
        host_frames(9);host_write_ppm("build/host/living-overlap.ppm");
        puts("STAGE14K PASS overlapping field colour blending, meter response and live rendering");
        #undef KCHECK
    }
'''

try:import stage14j_drum_keys as previous
except ModuleNotFoundError:previous=None
if previous:
    HOST=previous.HOST+TEST
    def patch(s):return apply_app(previous.patch(s))
    engine_patch=previous.engine_patch
    header_patch=previous.header_patch
    SLOTS=previous.SLOTS
    PATCHES=previous.PATCHES
