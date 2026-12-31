"""Icons for the HUD: flare and defibrillator, drawn without a source picture.

usage: python3 hudicons.py game/baselynx/texture
"""
from PIL import Image, ImageDraw
import math,sys
K=8
def new(w,h): i=Image.new('RGBA',(w*K,h*K),(0,0,0,0)); return i,ImageDraw.Draw(i)
def rot(pts,a,cx,cy): c,s=math.cos(a),math.sin(a); return [((x*c-y*s+cx)*K,(x*s+y*c+cy)*K) for x,y in pts]
def outline(d,p,w,fill,line=(20,20,20,255)):
    d.line(p+[p[0],p[1]],fill=line,width=w*K,joint='curve')
    for x,y in p: d.ellipse([x-w*K/2,y-w*K/2,x+w*K/2,y+w*K/2],fill=line)
    d.polygon(p,fill=fill)
def save(i,name,w,h): i.resize((w,h),Image.LANCZOS).save(name)
D=sys.argv[1]
# flare: stick with a red star of light
i,d=new(130,160); a=math.radians(28)
star=[]
for k in range(20):
    r=(44 if k%4==0 else 36) if k%2==0 else 20; t=math.tau*k/20+.1; star.append(((77+r*math.cos(t))*K,(50+r*math.sin(t))*K))
outline(d,star,9,(226,28,30,255))
s2=[((77+(x/K-77)*.6)*K,(50+(y/K-50)*.6)*K) for x,y in star]; d.polygon(s2,fill=(255,120,90,255))
body=rot([(-12,0),(12,0),(12,98),(-12,98)],a,73,60)
outline(d,body,9,(255,255,255,255)); d.polygon(rot([(-12,30),(12,30),(12,80),(-12,80)],a,73,60),fill=(226,28,30,255))
d.polygon(rot([(-12,84),(12,84),(12,98),(-12,98)],a,73,60),fill=(20,20,20,255))
d.ellipse([(77-11)*K,(50-11)*K,(77+11)*K,(50+11)*K],fill=(255,244,225,255))
save(i,D+'/hud_flare.png',130,160)
# defibrillator: heart with a lightning bolt
i,d=new(166,150)
h=[]
for k in range(120):
    t=math.tau*k/120; h.append(((83+4.35*16*math.sin(t)**3)*K,(66-4.35*(13*math.cos(t)-5*math.cos(2*t)-2*math.cos(3*t)-math.cos(4*t)))*K))
outline(d,h,12,(226,28,30,255))
b=[(96,22),(54,80),(78,80),(66,122),(112,60),(86,60)]
outline(d,[(x*K,y*K) for x,y in b],9,(255,205,40,255))
save(i,D+'/hud_defib.png',166,150)
