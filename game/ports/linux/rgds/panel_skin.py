"""Build the RG DS static artwork atlas from the installed OpenPAL4 UI."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageOps, ImageFilter, ImageEnhance
import numpy as np
import math, random

root=Path(__file__).resolve().parents[5]
ui=root/'deps/hd-ui-1.0.0'
out=root/'stage/openpal4'
out.mkdir(parents=True,exist_ok=True)
def art(f):
    return Image.open(ui/(f+'.tga')).convert('RGBA')
def put(im,a,x,y):
    im.paste(a,(round(x),round(y)),a)
def text(im,x,y,s,size,c,font='hgxk',stroke=0):
    face=ImageFont.truetype(str(ui/'fonts'/('pal4-'+font+'.ttf')),size)
    pen=ImageDraw.Draw(im)
    l,t,r,b=pen.textbbox((0,0),s,font=face)
    pen.text((round(x-(l+r)/2),round(y-(t+b)/2)),s,font=face,fill=c,stroke_width=stroke,stroke_fill='#0a304f')
def gradient(w,h,stops):
    return Image.fromarray(np.broadcast_to(np.array([[np.interp(i/(h-1),[a for a,c in stops],[c[j] for a,c in stops]) for j in range(3)] for i in range(h)],dtype='uint8')[:,None,:],(h,w,3)).copy())
def diamond(p,x,y,r,color):
    p.polygon([(x-r,y),(x,y-r),(x+r,y),(x,y+r)],fill=color)

def landscape(title=True):
    rng=random.Random(426)
    a=gradient(428,452,[(0,(48,104,164)),(.39,(175,220,242)),(.67,(247,249,231)),(1,(51,128,158))])
    yy,xx=np.mgrid[:452,:428]
    def glow(a,x,y,r,c,alpha):
        q=np.clip(1-np.hypot((xx-x)/r,(yy-y)/r),0,1)**2*alpha
        return Image.fromarray((np.asarray(a)*(1-q[:,:,None])+np.array(c)*q[:,:,None]).astype('uint8'))
    a=glow(a,315,90,143,(255,255,245),1.0)
    p=ImageDraw.Draw(a)
    p.ellipse((282,57,348,123),'#effcfa')
    for j in range(4):
        cloud=Image.new('L',a.size)
        for i in range(240):
            x=rng.randint(-40,450);y=rng.randint(64,140)+j*76+int(math.sin(x*.023)*15)
            ImageDraw.Draw(cloud).ellipse((x-54,y-5,x+44,y+4),rng.randint(18,110))
        a.paste((242,251,255),(0,0,428,452),cloud.filter(ImageFilter.GaussianBlur(6)))
        ridge=Image.new('L',a.size)
        rp=ImageDraw.Draw(ridge)
        height=[250,302,365,435][j]
        for i in range(17):
            x=rng.randint(-70,500);w=rng.randint(35,105)
            peak=height-rng.randint(20,114)+50*math.exp(-((x-210)/75)**2)
            def branch(x0,y0,x1,y1):
                if x1-x0<2:return [(x0,y0)]
                m=(x0+x1)/2
                v=(y0+y1)/2+rng.uniform(-1,1)*(x1-x0)**.77
                return branch(x0,y0,m,v)+branch(m,v,x1,y1)
            line=branch(x-w,height+25,x,peak)+branch(x,peak,x+w,height+25)
            rp.polygon(line+[(x+w,452),(x-w,452)],255)
        fog=np.clip((height+38-yy)/83,0,1)
        a.paste(['#77a5bd','#5086a6','#275d7e','#123857'][j],(0,0,428,452),Image.fromarray((np.asarray(ridge)*fog).astype('uint8')))
    a=glow(a,211,181,170,(248,253,251),.94)
    p=ImageDraw.Draw(a)
    for x,y,z in [(65,109,8),(89,96,6),(100,119,4),(361,156,5),(373,147,3)]:
        p.line([(x-z,y-4),(x-2,y-2),(x,y+1),(x+2,y-2),(x+z,y-3)],'#325477',1)
    logo=art('skins/main-menu-logo-hd')
    logo.thumbnail((157,300),Image.Resampling.LANCZOS)
    if title:put(a,logo,214-logo.width/2,34)
    for prefix,x,y in [('e79474',-9,298),('a40fe9',306,-4)]:
        leaf=Image.open(next((ui/'sprites').glob(prefix+'*'))).convert('RGBA')
        leaf.thumbnail((133,167))
        put(a,leaf,x,y)
    return a

def rim(a):
    p=ImageDraw.Draw(a)
    for i,c in [(0,'#051937'),(1,'#6dbbc5'),(2,'#d8f8e9'),(3,'#51889c'),(5,'#99d6d7')]:
        p.rounded_rectangle((8+i,8+i,449-i,471-i),radius=max(1,13-i),outline=c)
    for x,sx in [(12,1),(445,-1)]:
        for y,sy in [(12,1),(467,-1)]:
            for k in [0,4]:
                p.line([(x+sx*48,y+sy*k),(x+sx*24,y+sy*k),(x+sx*20,y+sy*(k+4)),(x+sx*12,y+sy*(k+4)),(x+sx*4,y+sy*(k+12)),(x+sx*4,y+sy*23)],'#fff0bf')
            diamond(p,x+sx*4,y+sy*4,5,'#123852')
            diamond(p,x+sx*4,y+sy*4,3,'#f3d498')

def footer(mode):
    im=gradient(428,44,[(0,(20,63,94)),(1,(9,31,58))])
    p=ImageDraw.Draw(im)
    p.line((0,0,427,0),'#7cbdcf')
    if mode==2:
        for x in [122,306]:
            diamond(p,x,22,4,'#ebd9a6')
        text(im,214,22,'云 游 四 方',24,'#ffedbd')
    else:
        icon=art('skins/minimap-compass-0').resize((33,38),Image.Resampling.LANCZOS)
        put(im,icon,21,1)
        text(im,104,22,['区域图','近景图'][mode],25,'#fff0c2')
        p.line((167,22,231,22),'#5392a9')
        diamond(p,199,22,4,'#c0e8eb')
        text(im,324,22,['轻触放大','轻触缩小'][mode],21,'#c3e9f1','lishu')
    return im

def button(n,enabled,depth):
    name=['zhuantai','wupin','zhuanbei','juqing','duanzao','renwu','duqu'][n]
    icon=art('toolbar/'+name+'-frame-'+str([1,2,3][depth]))
    icon=icon.crop(icon.getbbox())
    icon.thumbnail((71,41),Image.Resampling.LANCZOS)
    w,h=172-depth*4,58-depth*3
    stops=[(0,(218,249,255)),(.15,(151,213,238)),(.58,(202,241,247)),(1,(93,171,201))]
    if depth:stops=[(0,(107,194,212)),(.44,(254,247,185)),(1,(212,171,99))]
    a=gradient(w,h,stops)
    p=ImageDraw.Draw(a)
    for i,c in enumerate(['#051e3b','#72a1c4','#f4fffd','#27788c','#a8f4ef']):
        p.rounded_rectangle((i,i,w-1-i,h-1-i),radius=14-i,outline=c)
    put(a,icon,40-icon.width/2,h/2-icon.height/2)
    for y in [12,h-13]:
        diamond(p,80,y,2,'#357793')
    text(a,120,h/2+1,['队列','物品','装备','技能','锻冶','任务','系统'][n],30,'#e9ffff')
    text(a,120,h/2,['队列','物品','装备','技能','锻冶','任务','系统'][n],30,'#082a50')
    if not enabled:
        a=ImageOps.colorize(ImageOps.grayscale(a),'#071d38','#9cbecf' if not depth else '#d1cbad')
    mask=Image.new('L',(w,h))
    ImageDraw.Draw(mask).rounded_rectangle((0,0,w-1,h-1),14,255)
    tile=Image.new('RGB',(172,60),'#0a213b')
    tile.paste(a,(depth*2,1+depth*3),mask)
    return tile

base=Image.new('RGB',(640,480),'#0a213b')
base.paste(landscape(),(14,14))
base.paste(footer(2),(14,423))
rim(base)
tiles=[button(n,e,d) for e in range(2) for d in range(3) for n in range(7)]
for n in range(7):base.paste(tiles[n],(456,12+66*n))
base.save(root/'build/standby.png')
# Muted map backing uses the landscape without the title lettering.
bed=ImageOps.colorize(ImageOps.grayscale(landscape(False).crop((0,0,428,409))),'#0b233b','#234969')
with (out/'assistant.bin').open('wb') as fp:
    fp.write(b'PAL4ART3')
    for im in [base,*tiles,footer(0),footer(1),bed]:
        fp.write(im.tobytes('raw','BGRX'))
demo=base.copy()
demo.paste(bed,(14,14))
demo.paste(footer(0),(14,423))
for n in range(7):demo.paste(tiles[(0 if n==4 else 21)+n],(456,12+66*n))
demo.save(root/'build/map-art.png')
