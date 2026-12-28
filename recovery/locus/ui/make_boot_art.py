#!/usr/bin/env python3
"""Original RESONANT SKY splash, constructed at 4x for native 240x240 RGB565.
Artwork is based on the user's three-interwoven-visualiser brief. No fonts,
external assets, or runtime state. Output is a normal 240x240 RGB PNG.
"""
import argparse
from pathlib import Path
from math import sin, cos, pi, sqrt, exp
from random import Random
from PIL import Image, ImageDraw, ImageFilter

N=240
S=4
JADE=(115,231,224)
LAV=(188,165,247)
GOLD=(245,211,146)
WHITE=(220,250,246)
def mul(c,k):return tuple(max(0,min(255,round(v*k))) for v in c)
def make():
    # Petrol-black, with enough contrast in the soft halos for RGB565.
    low=Image.new("RGB",(N,N))
    low.putdata([(
        round(3+7*exp(-((x-120)**2+(y-136)**2)/5600)),
        round(7+19*exp(-((x-120)**2+(y-136)**2)/5600)),
        round(11+25*exp(-((x-120)**2+(y-136)**2)/5600))
    ) for y in range(N) for x in range(N)])
    bg=low.resize((N*S,N*S),Image.Resampling.BICUBIC)
    glow=Image.new("RGB",bg.size)
    gd=ImageDraw.Draw(glow)
    fg=Image.new("RGBA",bg.size)
    d=ImageDraw.Draw(fg)
    def poly(points,c,w=0.7,halo=False):
        pts=[(round(x*S),round(y*S)) for x,y in points]
        d.line(pts,fill=(*c,255),width=max(1,round(w*S)),joint="curve")
        if halo:
            gd.line(pts,fill=mul(c,.65),width=max(1,round(2.0*S)),joint="curve")
    def dot(x,y,r,c,halo=False):
        box=tuple(round(v*S) for v in (x-r,y-r,x+r,y+r))
        d.ellipse(box,fill=(*c,255))
        if halo:gd.ellipse(box,fill=mul(c,.75))
    def oval(x,y,rx,ry,c,w=.7,angle=0,halo=False):
        a=angle*pi/180
        poly([(x+rx*cos(t)*cos(a)-ry*sin(t)*sin(a),
               y+rx*cos(t)*sin(a)+ry*sin(t)*cos(a))
               for i in range(181) for t in [2*pi*i/180]],c,w,halo)
    # Widely spaced custom monoline title: compact and legible without a font asset.
    glyphs={
        'R': [[(0,1),(0,0),(0.62,0),(0.92,.12),(0.92,.40),(0.62,.51),(0,.51)],[(.49,.51),(1,1)]],
        'E': [[(1,0),(0,0),(0,1),(1,1)],[(0,.5),(.8,.5)]],
        'S': [[(1,.08),(.75,0),(.20,0),(0,.17),(0,.35),(.22,.48),(.80,.56),(1,.72),(1,.87),(.78,1),(.2,1),(0,.91)]],
        'O': [[(.22,0),(.78,0),(1,.20),(1,.80),(.78,1),(.22,1),(0,.80),(0,.20),(.22,0)]],
        'N': [[(0,1),(0,0),(1,1),(1,0)]],
        'A': [[(0,1),(.5,0),(1,1)],[(.2,.62),(.8,.62)]],
        'T': [[(0,0),(1,0)],[(.5,0),(.5,1)]],
        'K': [[(0,0),(0,1)],[(1,0),(0,.53),(1,1)]],
        'Y': [[(0,0),(.5,.5),(1,0)],[(.5,.5),(.5,1)]],
    }
    def word(t,cy,w,h,gap):
        x=120-(len(t)*w+(len(t)-1)*gap)/2
        for letter in t:
            for p in glyphs[letter]:poly([(x+a*w,cy+b*h) for a,b in p],WHITE,1.0,True)
            x+=w+gap
    word("RESONANT",23,12.8,15,7.4)
    word("SKY",45,13.5,15,10)
    poly([(47,52),(80,52)],mul(JADE,.58),.65)
    poly([(160,52),(193,52)],mul(JADE,.58),.65)
    # Outer dotted orbit and faint circular field integrate the three modules.
    for i in range(108):
        t=2*pi*i/108
        dot(120+65*cos(t),132+65*sin(t),.56,mul(JADE,.55+.26*(.5+.5*sin(t*3))))
    oval(120,132,60,60,mul(JADE,.31),.55)
    # Orbiter: three spheres on intersecting orbital planes.
    oval(120,103,32,32,JADE,.95,halo=True)
    oval(120,103,27,13,mul(JADE,.78),.75,-25)
    oval(120,103,24,17,mul(JADE,.62),.7,32)
    oval(120,103,19,25,mul(JADE,.48),.65,-14)
    for t,a,rx,ry in [(3.7,-25,27,13),(0.65,32,24,17),(4.9,-14,19,25)]:
        a*=pi/180
        x=120+rx*cos(t)*cos(a)-ry*sin(t)*sin(a)
        y=103+rx*cos(t)*sin(a)+ry*sin(t)*cos(a)
        dot(x,y,2.15,JADE,True)
        dot(x-.62,y-.62,.65,WHITE)
    # Resonator: nested fine rings with a standing-wave mesh through the centre.
    oval(91,151,33,33,GOLD,.95,halo=True)
    for r in [5,10,15,20,25]:
        oval(91,153,r,r,mul(GOLD,.46+.012*r),.63)
    for k in range(6):
        amp=4+3.7*k
        poly([(59+i*.5,155+amp*sin(2*pi*(i*.5)/64)*sin(pi*i/128))
              for i in range(129)],mul(GOLD,.5+.08*k),.66)
        poly([(59+i*.5,155-amp*.65*sin(2*pi*(i*.5)/64)*sin(pi*i/128))
              for i in range(129)],mul(GOLD,.34+.06*k),.55)
    poly([(91,123),(91,182)],mul(GOLD,.63),.65)
    for y in [130,140,151,162,172]:dot(91,y,.9,GOLD)
    # Sky: two granular spiral arms plus sparse background particles, clipped
    # within its circle. Seeded for reproducible artwork, not firmware RNG.
    rng=Random(1618)
    oval(149,151,33,33,LAV,.95,halo=True)
    for arm in (0,pi):
        for i in range(138):
            u=(i+.7)/138
            r=4+26*u
            t=arm+u*6.9+rng.uniform(-.13,.13)
            spread=.4+1.45*u
            x=149+r*cos(t)+rng.uniform(-spread,spread)
            y=151+0.86*r*sin(t)+rng.uniform(-spread,spread)
            if (x-149)**2+(y-151)**2<31**2:
                dot(x,y,.30+.42*rng.random(),mul(LAV,.42+.53*rng.random()))
    for _ in range(100):
        r=30*sqrt(rng.random());t=2*pi*rng.random()
        dot(149+r*cos(t),151+r*sin(t),.25+rng.random()*.34,mul(LAV,.35+.38*rng.random()))
    # A common convergence point, joined to the lower signal waves.
    dot(120,135,1.45,WHITE,True)
    poly([(120,135),(120,196)],mul(JADE,.50),.55)
    for k in range(8):
        pts=[]
        for x in range(8,233):
            a=2*pi*x/121
            y=201+(k-3.5)*2.15+(9+k*.80)*sin(a+k*.17)+4*sin(x*.074-1.2)
            pts.append((x,y))
        color=mul(JADE,.37+.054*k) if k!=2 else mul(GOLD,.59)
        poly(pts,color,.58,halo=(k==5))
    # Draw the glow underneath the crisp linework; there is no runtime effect.
    from PIL import ImageChops
    bg=ImageChops.add(bg,glow.filter(ImageFilter.GaussianBlur(2.0*S)))
    im=Image.alpha_composite(bg.convert("RGBA"),fg).convert("RGB")
    return im.resize((N,N),Image.Resampling.LANCZOS)
if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("output",type=Path)
    a=p.parse_args()
    make().save(a.output,optimize=True)
