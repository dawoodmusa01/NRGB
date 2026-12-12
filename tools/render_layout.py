#!/usr/bin/env python3
"""N/RGB layout previews (design renders, NOT screenshots of the running
app) - they mirror the shipped Win32 UI (win32_main.cpp) layout:
soft dark-navy gradient, card shadows, animated-toggle look, LED count
(manual) steppers, colour preset swatches, HEX/RGB readout, App Running
pill, selected channels / devices, dark effect picker. English only,
no RAM row."""
import colorsys, math, os
from PIL import Image, ImageDraw, ImageFont

S = 3
W, H = 1280, 820
OUT = os.path.expanduser("~/workspace/your_files/nrgb-layout")
os.makedirs(OUT, exist_ok=True)

BG=(9,13,27); SIDE=(12,18,34); CARD=(17,24,43); CARD2=(13,21,40); BORDER=(34,45,73)
TEXT=(237,241,255); MUTED=(137,148,179); FAINT=(116,126,168)
PURPLE=(129,120,237); PURPLE2=(139,92,255); LILAC=(177,140,255); CYAN=(34,195,238)
GREEN=(112,227,165); AMBER=(255,184,77); RED=(255,107,107); TRACK=(41,53,80)
FD="/usr/share/fonts/truetype/noto/"
def font(size,bold=False,semi=False,med=False):
    n="NotoSans-Bold.ttf" if bold else "NotoSans-SemiBold.ttf" if semi else "NotoSans-Medium.ttf" if med else "NotoSans-Regular.ttf"
    return ImageFont.truetype(FD+n,int(size*S))

class C:
    def __init__(self):
        self.img=Image.new("RGB",(W*S,H*S),BG); self.d=ImageDraw.Draw(self.img,"RGBA")
        for i in range(48):
            t=i/47; col=tuple(int((11,16,34)[k]+((7,10,22)[k]-(11,16,34)[k])*t) for k in range(3))
            self.rect([0,H*i/48,W,H*(i+1)/48],fill=col)
    def rr(self,box,r,**kw): self.d.rounded_rectangle([v*S for v in box],radius=r*S,**kw)
    def rect(self,box,**kw): self.d.rectangle([v*S for v in box],**kw)
    def line(self,pts,fill,w=2): self.d.line([(x*S,y*S) for x,y in pts],fill=fill,width=max(1,int(w*S)),joint="curve")
    def poly(self,pts,**kw): self.d.polygon([(x*S,y*S) for x,y in pts],**kw)
    def ellipse(self,box,**kw): self.d.ellipse([v*S for v in box],**kw)
    def text(self,xy,s,f,fill=TEXT,anchor="la"): self.d.text((xy[0]*S,xy[1]*S),s,font=f,fill=fill,anchor=anchor)
    def tw(self,s,f): return self.d.textlength(s,font=f)/S
    def save(self,name,out_w=W,out_h=H):
        # Same design canvas rendered at any window size: this is
        # the app's auto-scale (big window = big UI, small = small).
        self.img.resize((out_w,out_h),Image.LANCZOS).save(os.path.join(OUT,name)); print(name,out_w,out_h)

# ---- icons: one consistent filled style on a 24px grid ----
def icon_home(c,cx,cy,size,color):
    u=size/24
    c.poly([(cx,cy-10*u),(cx+9.5*u,cy-1.5*u),(cx+7.2*u,cy-1.5*u),(cx+7.2*u,cy+9*u),
            (cx-7.2*u,cy+9*u),(cx-7.2*u,cy-1.5*u),(cx-9.5*u,cy-1.5*u)],fill=color)
    c.rr([cx-2.6*u,cy+2.2*u,cx+2.6*u,cy+9*u],2.4*u,fill=(18,20,52))
def icon_gear(c,cx,cy,size,color):
    u=size/24; pts=[]
    for i in range(32):
        ang=math.pi*i/16-math.pi/2; r=(10.2 if i%4 in(0,1) else 7.6)*u
        pts.append((cx+r*math.cos(ang),cy+r*math.sin(ang)))
    c.poly(pts,fill=color)
    c.ellipse([cx-4.6*u,cy-4.6*u,cx+4.6*u,cy+4.6*u],fill=(18,20,52))
    c.ellipse([cx-2.2*u,cy-2.2*u,cx+2.2*u,cy+2.2*u],fill=color)
def icon_info(c,cx,cy,size,color):
    u=size/24
    c.ellipse([cx-9.5*u,cy-9.5*u,cx+9.5*u,cy+9.5*u],outline=color,width=int(2.4*u*S))
    c.ellipse([cx-1.5*u,cy-5.6*u,cx+1.5*u,cy-2.6*u],fill=color)
    c.rr([cx-1.4*u,cy-0.6*u,cx+1.4*u,cy+5.6*u],1.4*u,fill=color)
def icon_chip(c,cx,cy,size,color):
    u=size/24
    for i in range(-2,3):
        o=i*3.4*u
        c.line([(cx+o,cy-10*u),(cx+o,cy-6.6*u)],color,1.9*u)
        c.line([(cx+o,cy+6.6*u),(cx+o,cy+10*u)],color,1.9*u)
        c.line([(cx-10*u,cy+o),(cx-6.6*u,cy+o)],color,1.9*u)
        c.line([(cx+6.6*u,cy+o),(cx+10*u,cy+o)],color,1.9*u)
    c.rr([cx-6.8*u,cy-6.8*u,cx+6.8*u,cy+6.8*u],2*u,outline=color,width=int(2.2*u*S))
    c.rr([cx-3*u,cy-3*u,cx+3*u,cy+3*u],1.2*u,fill=color)
def icon_header(c,cx,cy,size,color):
    u=size/24
    c.rr([cx-8.5*u,cy-1*u,cx+8.5*u,cy+7.5*u],2*u,outline=color,width=int(2.2*u*S))
    for i in(-1,0,1):
        x=cx+i*5*u
        c.line([(x,cy-9*u),(x,cy-1*u)],color,2.2*u)
        c.ellipse([x-1.5*u,cy+2.2*u,x+1.5*u,cy+5.2*u],fill=color)
def icon_keyboard(c,cx,cy,size,color):
    u=size/24
    c.rr([cx-10.5*u,cy-6.5*u,cx+10.5*u,cy+6.5*u],2.4*u,outline=color,width=int(2.1*u*S))
    for yy in(-3.2,0.2):
        for i in range(5):
            x=cx+(i-2)*3.9*u
            c.rr([x-1.3*u,cy+yy*u-1.1*u,x+1.3*u,cy+yy*u+1.1*u],0.7*u,fill=color)
    c.rr([cx-5.5*u,cy+3.2*u,cx+5.5*u,cy+5*u],0.9*u,fill=color)
def icon_mouse(c,cx,cy,size,color):
    u=size/24
    c.rr([cx-6*u,cy-10*u,cx+6*u,cy+10*u],6*u,outline=color,width=int(2.2*u*S))
    c.line([(cx,cy-10*u),(cx,cy-3.4*u)],color,1.8*u)
    c.rr([cx-1.3*u,cy-7.6*u,cx+1.3*u,cy-4.2*u],1.3*u,fill=color)
def icon_check(c,cx,cy,size,color,w=3.2):
    u=size/24
    c.line([(cx-6*u,cy+0.5*u),(cx-1.8*u,cy+5*u),(cx+6.5*u,cy-5.5*u)],color,w*u)
def icon_chev(c,cx,cy,color=MUTED,size=14):
    u=size/24
    c.line([(cx-5*u,cy-2.5*u),(cx,cy+3*u),(cx+5*u,cy-2.5*u)],color,2.2*u)
def logo(c,x,y,size):
    # N logo: two uprights and a diagonal, cyan-to-purple gradient.
    lw=max(3,size*0.14); top=y+lw/2; bot=y+size*0.92
    left=x+lw/2; right=x+size-lw/2
    for i in range(61):
        t=i/60; col=tuple(int(CYAN[k]+(PURPLE2[k]-CYAN[k])*t) for k in range(3))
        ly=bot+(top-bot)*t
        c.ellipse([left-lw/2,ly-lw/2,left+lw/2,ly+lw/2],fill=col)
        c.ellipse([right-lw/2,ly-lw/2,right+lw/2,ly+lw/2],fill=col)
        dx=left+(right-left)*t; dy=top+(bot-top)*t
        c.ellipse([dx-lw/2,dy-lw/2,dx+lw/2,dy+lw/2],fill=col)

def sidebar(c,active):
    for i in range(48):
        t=i/47; col=tuple(int((14,20,40)[k]+((9,13,27)[k]-(14,20,40)[k])*t) for k in range(3))
        c.rect([0,H*i/48,218,H*(i+1)/48],fill=col)
    c.line([(218,0),(218,H)],BORDER,1)
    logo(c,28,34,44)
    c.text((86,40),"N/",font(27,bold=True))
    c.text((86+c.tw("N/",font(27,bold=True)),40),"RGB",font(27,bold=True),fill=PURPLE)
    y=128
    for name,fn in [("Home",icon_home),("Settings",icon_gear),("About",icon_info)]:
        if name==active:
            c.rr([12,y,206,y+54],14,fill=(32,35,69),outline=(52,54,109),width=int(1*S))
            c.rr([12,y+13,16,y+41],2,fill=PURPLE2)
            fn(c,46,y+27,25,(255,255,255)); c.text((74,y+16),name,font(16.5,bold=True))
        else:
            fn(c,46,y+27,25,MUTED)
            c.text((74,y+17),name,font(16.5,med=True),fill=MUTED)
        y+=68
    c.rr([16,H-126,202,H-24],14,fill=(16,23,44),outline=BORDER,width=int(1*S))
    c.ellipse([32,H-106,42,H-96],fill=GREEN)
    c.ellipse([29,H-109,45,H-93],outline=(112,227,165,70),width=int(2*S))
    c.text((52,H-110),"App Running",font(14,med=True),fill=(201,205,234))
    c.text((32,H-82),"Offline - No account",font(12),fill=MUTED)
    c.text((32,H-56),"Version 0.14.0",font(12),fill=MUTED)

def window_chrome(c):
    for i,g in enumerate(("min","max","close")):
        cx=W-128+i*44; cy=30
        if g=="min": c.line([(cx-7,cy),(cx+7,cy)],MUTED,2)
        elif g=="max": c.rr([cx-6,cy-6,cx+6,cy+6],2,outline=MUTED,width=int(1.8*S))
        else:
            c.line([(cx-6,cy-6),(cx+6,cy+6)],MUTED,2); c.line([(cx+6,cy-6),(cx-6,cy+6)],MUTED,2)
    c.ellipse([W-148,52,W-136,64],fill=GREEN)
    c.text((W-128,50),"App Running",font(14,med=True),fill=(201,205,234))

def badge(c,x,y,label,color):
    f=font(10.5,bold=True); w=c.tw(label,f)+22
    c.rr([x,y,x+w,y+24],12,outline=color,width=int(1.2*S))
    c.text((x+w/2,y+5),label,f,fill=color,anchor="ma"); return w
def toggle(c,x,y,on,enabled=True):
    if on and enabled:
        c.rr([x-3,y-3,x+55,y+31],17,fill=(129,120,237,42))
        c.rr([x,y,x+52,y+28],14,fill=PURPLE)
        c.rr([x+2,y+2,x+50,y+14],12,fill=(255,255,255,34))
    else:
        c.rr([x,y,x+52,y+28],14,fill=TRACK if enabled else (32,40,64))
        c.rr([x+1,y+1,x+51,y+27],13,outline=(52,64,102),width=int(1*S))
    kx=x+38 if on else x+14
    c.ellipse([kx-10,y+6,kx+10,y+26],fill=(4,6,14,90))
    c.ellipse([kx-10,y+4,kx+10,y+24],fill=(255,255,255) if enabled else (150,158,188))
    c.ellipse([kx-6,y+6,kx+2,y+13],fill=(255,255,255,120))
def card(c,box):
    for dy,alpha in [(10,26),(7,38),(4,52),(2,66)]:
        c.rr([box[0]-1,box[1]+dy,box[2]+1,box[3]+dy],18,fill=(2,3,9,alpha))
    c.rr(box,18,fill=CARD,outline=BORDER,width=int(1*S))
    c.line([(box[0]+18,box[1]+1),(box[2]-18,box[1]+1)],(52,64,102),1)
def title_block(c,title,sub):
    c.text((248,36),title,font(30,bold=True)); c.text((248,78),sub,font(14),fill=MUTED)
def rainbow_bar(c,x,y,w,h=30,pos=0.86):
    from PIL import Image as _Im, ImageDraw as _Dr
    strip=_Im.new("RGB",(int(w*S),int(h*S)))
    sd=_Dr.Draw(strip)
    for i in range(int(w*S)):
        r,g,b=colorsys.hsv_to_rgb(i/(w*S),1,1)
        sd.line([(i,0),(i,h*S)],fill=(int(r*255),int(g*255),int(b*255)))
    mask=_Im.new("L",(int(w*S),int(h*S)),0)
    _Dr.Draw(mask).rounded_rectangle([0,0,w*S-1,h*S-1],radius=int(h/2*S),fill=255)
    c.img.paste(strip,(int(x*S),int(y*S)),mask)
    c.rr([x,y,x+w,y+h],h/2,outline=(255,255,255,36),width=int(1*S))
    kx=x+pos*w
    c.ellipse([kx-13,y+h/2-11,kx+13,y+h/2+15],fill=(4,6,14,90))
    c.ellipse([kx-13,y+h/2-13,kx+13,y+h/2+13],outline=(255,255,255),width=int(3*S))
def slider(c,x,y,w,frac):
    c.rr([x,y,x+w,y+8],4,fill=TRACK)
    for i in range(int(w*frac)):
        t=i/max(1,w); c.rect([x+i,y,x+i+1,y+8],fill=(int(177-68*t),int(140-66*t),255))
    kx=x+frac*w
    c.ellipse([kx-10,y-3,kx+10,y+17],fill=(4,6,14,90))
    c.ellipse([kx-10,y-6,kx+10,y+14],fill=(226,214,255),outline=(255,255,255),width=int(2*S))

DEVICES=[
 ("Motherboard","Onboard RGB - Controller detected",icon_chip,AMBER,True,True,False),
 ("ARGB Header 1","5V ARGB - Fan or strip unknown",icon_header,AMBER,True,True,True),
 ("ARGB Header 2","5V ARGB - Fan or strip unknown",icon_header,AMBER,True,True,True),
 ("ARGB Header 3","5V ARGB - Fan or strip unknown",icon_header,AMBER,True,True,True),
 ("Keyboard","USB - Unsupported, no commands are sent",icon_keyboard,RED,False,False,False),
 ("Mouse","USB - Detected only, lighting test pending",icon_mouse,AMBER,False,False,False),
 ("RAM DIMM 1","16 GB - G.SKILL RGB - DETECTED ONLY",icon_chip,AMBER,False,False,False),
 ("RAM DIMM 2","16 GB - G.SKILL RGB - DETECTED ONLY",icon_chip,AMBER,False,False,False),
]

# 1 Home - polished dashboard: hover row, grouped LED stepper,
# segmented selected count, applies-to chips, honest status lines.
c=C(); sidebar(c,"Home")
c.text((246,16),"Control Center",font(22,bold=True))
c.text((246,46),"ASUS motherboards only for now - other motherboards coming soon  |  Sync Center: selected devices only",font(12.5),fill=MUTED)
c.rr([1092,18,1252,52],17,fill=(20,43,41),outline=(36,80,68),width=int(1*S))
c.ellipse([1108,30,1118,40],fill=GREEN); c.text((1126,26),"App Running",font(13.5,bold=True),fill=GREEN)

# status strip
card(c,[246,68,1252,164])
c.rr([274,92,322,140],14,fill=(24,61,54)); icon_check(c,300,116,34,GREEN)
c.text((346,90),"Controller detected",font(20,bold=True))
c.text((346,122),"Select a device, then choose an effect. Lighting is not verified yet.",font(13),fill=MUTED)
c.line([(838,88),(838,144)],BORDER,1)
c.text((862,84),"Selected channels / devices",font(11.5),fill=MUTED)
c.text((862,102),"4 of 8",font(25,bold=True))
c.text((862+c.tw("4 of 8",font(25,bold=True))+10,114),"selected",font(13),fill=MUTED)
for i in range(8):  # segmented meter: 4 selected, rest not selectable
    sx=862+i*21
    c.rr([sx,140,sx+16,146],3,fill=PURPLE if i<4 else TRACK)
c.line([(1018,88),(1018,144)],BORDER,1)
c.text((1046,86),"Profile",font(12.5),fill=MUTED)
c.rr([1046,108,1224,148],11,fill=CARD2,outline=BORDER,width=int(1*S))
c.text((1062,119),"Default",font(15,med=True)); icon_chev(c,1198,128)

# devices
card(c,[246,180,786,792])
c.text((274,196),"Devices",font(19.5,bold=True))
c.text((274,224),"8 detected \u00b7 LED count (manual) per ARGB header",font(12),fill=MUTED)
c.text((700,200),"Select all",font(13,med=True),fill=(201,205,234),anchor="ra")
c.text((700,220),"selectable only",font(11),fill=FAINT,anchor="ra")
c.rr([712,196,738,222],7,fill=PURPLE); icon_check(c,725,209,18,(255,255,255),w=3)
c.line([(274,246),(758,246)],BORDER,1)
PILLS={"Motherboard":("TEST PENDING",AMBER),"Keyboard":("UNSUPPORTED",RED),
       "Mouse":("DETECTED ONLY",AMBER)}
y=252
for idx,(name,sub,fn,col,on,enabled,is_header) in enumerate(DEVICES):
    hover=(name=="ARGB Header 1")  # hover-state hint on one row
    if hover:
        c.rr([266,y+3,766,y+69],13,fill=(2,3,9,70))
    c.rr([266,y,766,y+50],13,fill=(25,33,60) if hover else CARD2,
         outline=(86,78,160) if hover else BORDER,width=int(1*S))
    if hover:
        c.rr([266,y+12,270,y+54],2,fill=PURPLE2)
    cy=y+25
    c.rr([278,cy-23,326,cy+23],12,fill=(30,38,68) if hover else CARD)
    fn(c,302,cy,30,LILAC if enabled else FAINT)
    c.text((342,cy-20),name,font(16.5,semi=True),fill=TEXT if enabled else MUTED)
    c.ellipse([342,cy+8,350,cy+16],fill=col)
    sub={"Keyboard":"USB - No commands are sent",
         "Mouse":"USB - Lighting test pending"}.get(name,sub)
    c.text((358,cy+2),sub,font(12),fill=MUTED)
    if is_header:
        c.text((532,cy-7),"LEDs",font(11,med=True),fill=MUTED)
        c.rr([574,cy-15,690,cy+15],9,fill=CARD,outline=(86,78,160) if hover else BORDER,width=int(1*S))
        if hover:  # hovered + button
            c.rr([652,cy-15,690,cy+15],9,fill=PURPLE)
            c.rect([652,cy-15,664,cy+15],fill=PURPLE)
        c.line([(612,cy-15),(612,cy+15)],BORDER,1)
        c.line([(652,cy-15),(652,cy+15)],BORDER,1)
        c.text((593,cy-9),"-",font(14,bold=True),anchor="ma")
        c.text((632,cy-9),"60",font(13,bold=True),anchor="ma")
        c.text((671,cy-9),"+",font(14,bold=True),anchor="ma")
    elif name in PILLS:
        label,pcol=PILLS[name]; f=font(10,bold=True); w=c.tw(label,f)+22
        badge(c,690-w,cy-12,label,pcol)
    toggle(c,706,cy-14,on,enabled)
    if hover:  # cursor arrow over the + button
        px,py=676,cy+8
        c.poly([(px,py),(px,py+19),(px+5.5,py+14.5),(px+8.5,py+21),(px+11.5,py+19.5),
                (px+8.5,py+13),(px+15,py+13)],fill=(255,255,255),outline=(10,12,26))
    y+=57
c.line([(274,716),(758,716)],BORDER,1)
c.text((274,730),"Only detected devices are shown. Headers detected: 3.",font(12),fill=MUTED)
c.text((274,752),"A connected fan or strip can't be detected.",font(12),fill=MUTED)
c.rr([612,728,758,764],10,fill=(32,35,69),outline=PURPLE,width=int(1*S))
c.text((685,738),"Check again",font(13.5,bold=True),anchor="ma")

# lighting control
card(c,[802,180,1252,792])
c.text((834,196),"Lighting control",font(19.5,bold=True))
c.text((834,224),"Applies to selected channels / devices only",font(12.5),fill=MUTED)
c.text((834,252),"Effect",font(12,bold=True),fill=MUTED)
c.rr([834,272,1220,330],13,fill=(19,26,50),outline=(52,64,102),width=int(1*S))
for a in range(0,360,4):
    r,g,b=colorsys.hsv_to_rgb(a/360,1,1)
    x1=866+12*math.cos(math.radians(a)); y1=301+12*math.sin(math.radians(a))
    c.ellipse([x1-3.4,y1-3.4,x1+3.4,y1+3.4],fill=(int(r*255),int(g*255),int(b*255)))
c.text((896,282),"Rainbow",font(16,med=True))
c.text((896,306),"Firmware effect",font(11.5),fill=FAINT)
icon_chev(c,1194,301)
c.text((834,344),"Colour",font(12,bold=True),fill=MUTED)
rainbow_bar(c,834,362,332,30)
r,g,b=colorsys.hsv_to_rgb(0.75,1,1)
c.ellipse([1178,361,1210,393],fill=(255,255,255),
          outline=BORDER,width=int(1*S))
# colour preset swatches (click to set) + HEX/RGB readout
for i,hue in enumerate([0.0,0.083,0.167,0.333,0.5,0.667,0.75,0.917]):
    pr,pg,pb=colorsys.hsv_to_rgb(hue,1,1)
    px=834+i*38
    c.ellipse([px,402,px+26,428],fill=(int(pr*255),int(pg*255),int(pb*255)),
              outline=(255,255,255) if hue==0.75 else BORDER,
              width=int((3 if hue==0.75 else 1)*S))
c.text((1220,404),"#8000FF",font(13,bold=True),fill=(201,205,234),anchor="ra")
c.text((1220,424),"RGB 128, 0, 255",font(11.5),fill=MUTED,anchor="ra")
c.text((834,446),"Brightness",font(15,med=True)); c.text((1220,446),"100%",font(14),fill=MUTED,anchor="ra")
slider(c,834,474,386,1.0)
c.text((834,506),"Speed",font(15,med=True)); c.text((1220,506),"50%",font(14),fill=MUTED,anchor="ra")
slider(c,834,534,386,0.5)
c.line([(834,564),(1220,564)],BORDER,1)
c.text((834,576),"Applies to selected channels / devices",font(14,semi=True))
c.text((1220,576),"4 selected",font(13,med=True),fill=LILAC,anchor="ra")
chips=["Motherboard","ARGB Header 1","ARGB Header 2","ARGB Header 3"]
for i,label in enumerate(chips):
    cx=834+(i%2)*198; cyy=604+(i//2)*40
    c.rr([cx,cyy,cx+188,cyy+32],10,fill=CARD2,outline=BORDER,width=int(1*S))
    c.ellipse([cx+14,cyy+12,cx+22,cyy+20],fill=PURPLE)
    c.text((cx+32,cyy+7),label,font(13,med=True))
c.line([(834,692),(1220,692)],BORDER,1)
c.ellipse([834,710,842,718],fill=AMBER)
c.text((850,704),"Lighting is not verified yet \u2014 hardware test pending.",font(12.5),fill=MUTED)
c.text((850,726),"Firmware effects use the controller's own colours and speed.",font(12.5),fill=MUTED)
c.text((850,748),"Hover a control for a tooltip. Ctrl+Left/Right cycles presets.",font(12.5),fill=FAINT)
# Default window opens large (most of a 1920x1080 work area);
# dragging smaller auto-scales everything down at the same ratio.
c.save("01-home-dashboard.png",1600,1025)
c.save("01-home-dashboard-small.png",880,564)

# 2 Effects
c=C(); sidebar(c,"Home"); window_chrome(c)
title_block(c,"Effects","16 effects  \u2022  Current: Rainbow  \u2022  Hardware verification pending")
effects=["Rainbow","Static","Breathing","Spectrum Cycle","Wave","Chase","Chase Fade",
 "Spectrum Chase","Spectrum Chase Fade","Chase Rainbow","Flashing","Random Flicker",
 "Music","Spectrum Breathing","Direct","Off"]
for i,name in enumerate(effects):
    col,row=i%4,i//4; x=248+col*256; y=128+row*92; cur=name=="Rainbow"
    c.rr([x,y,x+240,y+80],14,fill=CARD,outline=PURPLE2 if cur else BORDER,width=int((2 if cur else 1)*S))
    for j in range(3):
        r,g,b=colorsys.hsv_to_rgb((i*0.09+j*0.14)%1,1,1)
        c.ellipse([x+20+j*30,y+14,x+42+j*30,y+36],fill=(int(r*255),int(g*255),int(b*255)))
    c.text((x+20,y+44),name,font(15,semi=True))
    if cur:
        badge(c,x+150,y+44,"CURRENT",GREEN)
card(c,[248,512,1248,756])
c.text((276,536),"Effect settings",font(18,bold=True))
c.text((276,578),"Colour",font(14,med=True)); rainbow_bar(c,276,606,430,28)
for i,hue in enumerate([0.0,0.083,0.167,0.333,0.5,0.667,0.75,0.917]):
    pr,pg,pb=colorsys.hsv_to_rgb(hue,1,1)
    px=276+i*38
    c.ellipse([px,644,px+26,670],fill=(int(pr*255),int(pg*255),int(pb*255)),
              outline=(255,255,255) if hue==0.75 else BORDER,
              width=int((3 if hue==0.75 else 1)*S))
c.text((276,680),"#8000FF  \u00b7  RGB 128, 0, 255  \u00b7  Selected colour",font(12.5),fill=MUTED)
c.text((748,578),"Brightness  100%",font(14,med=True)); slider(c,748,620,200,1.0)
c.text((988,578),"Speed  50%",font(14,med=True)); slider(c,988,620,220,0.5)
c.text((276,706),"Firmware effects use the controller's own colours and speed. Direct uses each header's LED count.",font(13),fill=MUTED)
c.save("02-effects.png")

# 3 Profiles
c=C(); sidebar(c,"Settings"); window_chrome(c)
title_block(c,"Profiles","Saved device selection, effect, colour, brightness and speed")
card(c,[248,128,1248,330])
c.text((276,152),"Default",font(23,bold=True))
badge(c,392,156,"ACTIVE",GREEN); badge(c,500,156,"DEFAULT PROFILE",PURPLE2)
c.text((276,200),"6 detected devices  \u2022  4 selected  \u2022  Rainbow  \u2022  Brightness 100%  \u2022  Speed 50%",font(14.5),fill=MUTED)
c.text((276,226),"Profile preview: Default \u00b7 Rainbow \u00b7 #8000FF \u00b7 Brightness 100% \u00b7 Speed 50% \u00b7 4 selected channel(s)/device(s) saved",font(12.5),fill=MUTED)
for i,(label,primary) in enumerate([("Save",True),("Rename",False),("Duplicate",False),("Set as default",False),("Delete",False)]):
    x=276+i*168
    c.rr([x,248,x+148,298],12,fill=PURPLE if primary else CARD2,outline=None if primary else BORDER,width=int(1*S))
    c.text((x+74,261),label,font(15,semi=True),anchor="ma")
card(c,[248,354,1248,580])
c.text((276,374),"Profile actions",font(18,bold=True))
for i,label in enumerate(["New profile","Import","Export","Load (delete asks to confirm first)"]):
    x=276+(i%2)*480; y=420+(i//2)*72
    c.rr([x,y,x+452,y+56],12,fill=CARD2,outline=BORDER,width=int(1*S))
    c.text((x+24,y+15),label,font(15.5,med=True))
card(c,[248,604,1248,756])
c.text((276,624),"Safe saving",font(18,bold=True))
c.text((276,660),"Profiles are saved safely with a backup. If a profile file is damaged,",font(14.5),fill=MUTED)
c.text((276,686),"N/RGB restores the backup and shows a warning instead of guessing.",font(14.5),fill=MUTED)
c.save("03-profiles.png")

# 4 Compatibility
c=C(); sidebar(c,"Settings"); window_chrome(c)
title_block(c,"Compatibility Center","Only detected devices  \u2022  Plain names only  \u2022  No model names  \u2022  Identification is not support")
card(c,[248,128,1248,664])
for x,t in [(276,"Device"),(560,"Status"),(842,"Selectable"),(968,"Reason")]:
    c.text((x,152),t,font(13.5,bold=True),fill=MUTED)
c.line([(276,186),(1220,186)],BORDER,1)
reasons=["Hardware test pending","Connected fan or strip can't be detected",
 "Connected fan or strip can't be detected","Connected fan or strip can't be detected",
 "No commands are sent to this device","Lighting test pending"]
y=200
for (name,sub,fn,col,on,enabled,is_header),reason in zip(DEVICES,reasons):
    fn(c,296,y+22,28,LILAC if enabled else FAINT)
    c.text((328,y+10),name,font(16,semi=True))
    badge(c,560,y+10,"UNSUPPORTED" if name=="Keyboard" else "DETECTED ONLY" if name=="Mouse" else "TEST PENDING",col)
    c.text((842,y+10),"Yes" if enabled else "No",font(15,med=True))
    c.text((968,y+10),reason,font(12.5),fill=MUTED)
    y+=57; c.line([(276,y-14),(1220,y-14)],(28,35,70),1)
c.text((248,688),"Backends: 43 registered \u2022 1 partially supported (ASUS AURA) \u2022 34 detected only \u2022 2 unknown (Colorful, Biostar)",font(14.5,semi=True),fill=TEXT)
c.text((248,716),"Identification is not support \u2014 unknown or unverified hardware never receives a command.",font(14.5),fill=MUTED)
c.text((248,744),"5V ARGB (3-pin, addressable) and 12V RGB (4-pin, analog) are never interchanged. No vendor SDK DLL is bundled.",font(14.5),fill=AMBER)
c.save("04-compatibility.png")

# 5 Settings
c=C(); sidebar(c,"Settings"); window_chrome(c)
title_block(c,"Settings","Everything is optional \u2014 nothing turns on by itself after install")
card(c,[248,128,1248,756])
rows=[("Start with Windows","Open N/RGB automatically when Windows starts",False),
 ("Start minimized","Open minimized in the system tray on startup",False),
 ("Minimize to tray","Minimizing hides the window in the system tray",False),
 ("Background mode","Closing the window keeps N/RGB in the tray. Exit from the tray menu.",False),
 ("Automatic detection","Detect connected devices automatically",True),
 ("Automatic profile loading","Load the saved profile automatically",True),
 ("Event-driven detection","Use hot-plug events first; polling only as a fallback",True)]
y=146
for label,note,on in rows:
    c.text((276,y),label,font(16,semi=True))
    c.text((276,y+26),note,font(13),fill=MUTED)
    toggle(c,1168,y+8,on); y+=62
    c.line([(276,y-10),(1220,y-10)],(28,35,70),1)
c.text((276,y+4),"Logging level",font(16,semi=True))
c.rr([920,y-4,1220,y+40],10,fill=CARD2,outline=BORDER,width=int(1*S))
c.text((940,y+6),"Info",font(15,med=True)); icon_chev(c,1194,y+18)
y+=66
c.text((276,y),"Polling interval",font(16,semi=True))
c.text((1220,y),"2000 ms",font(15),anchor="ra")
y+=48
c.rr([276,y-6,476,y+42],12,fill=CARD2,outline=BORDER,width=int(1*S))
c.text((376,y+6),"Reset settings",font(15,semi=True),anchor="ma")
c.text((560,y),"Recent activity log",font(16,semi=True))
c.text((1220,y),"nrgb.log",font(15),anchor="ra")
c.save("05-settings.png")

# 6 Logs
c=C(); sidebar(c,"Settings"); window_chrome(c)
title_block(c,"Logs","Every issue is recorded here with the date and time")
card(c,[248,128,1248,664])
for x,t in [(276,"Time"),(500,"Level"),(640,"Module"),(820,"Message")]:
    c.text((x,152),t,font(13.5,bold=True),fill=MUTED)
c.line([(276,186),(1220,186)],BORDER,1)
logs=[("2026-12-12 12:00:01","INFO",GREEN,"detection","Motherboard controller detected"),
 ("2026-12-12 12:00:01","INFO",GREEN,"detection","ARGB headers detected \u2014 shown count matches hardware"),
 ("2026-12-12 12:00:02","WARN",AMBER,"selection","Keyboard is unsupported \u2014 no command sent"),
 ("2026-12-12 12:00:02","WARN",AMBER,"selection","Mouse is detected only \u2014 lighting test pending"),
 ("2026-12-12 12:00:03","INFO",GREEN,"safety","Command validation passed for selected devices"),
 ("2026-12-12 12:00:04","WARN",AMBER,"safety","Hardware test pending \u2014 \u201cRGB ON\u201d is not claimed"),
 ("2026-12-12 12:01:10","INFO",GREEN,"profile","Profile \u201cDefault\u201d saved")]
y=208
for t,lvl,col,mod,msg in logs:
    c.text((276,y+6),t,font(13.5),fill=MUTED); badge(c,500,y,lvl,col)
    c.text((640,y+4),mod,font(14.5,med=True)); c.text((820,y+4),msg,font(14))
    y+=62; c.line([(276,y-16),(1220,y-16)],(28,35,70),1)
c.text((248,692),"If anything goes wrong, control stops first and the issue is recorded here.",font(14.5),fill=MUTED)
c.save("06-logs.png")

# 7 About
c=C(); sidebar(c,"About"); window_chrome(c)
logo(c,698,118,110)
c.text((753,252),"N/RGB",font(40,bold=True),anchor="ma")
c.text((753,306),"Version 0.14.0",font(15),fill=MUTED,anchor="ma")
c.text((753,356),"Lightweight RGB control for Windows. Fully offline \u2014",font(15.5),fill=MUTED,anchor="ma")
c.text((753,382),"no account, no telemetry, no advertisements.",font(15.5),fill=MUTED,anchor="ma")
card(c,[448,438,1058,756])
points=["Motherboard safety comes first","Only detected devices are shown",
 "Unknown hardware never receives a command",
 "Compatibility Center: 43 backends \u2022 1 partially supported \u2022 identification is not support",
 "5V ARGB and 12V RGB are never interchanged \u2022 Hardware test pending"]
y=458
for p in points:
    c.ellipse([482,y+6,494,y+18],fill=GREEN)
    c.text((514,y),p,font(15.5,med=True)); y+=38
c.line([(482,y+2),(1024,y+2)],BORDER,1)
c.text((482,y+16),"Owner: Dawood Musa",font(15.5,bold=True))
c.text((482,y+44),"Copyright (C) 2026 Dawood Musa",font(14),fill=MUTED)
c.text((482,y+70),"Licensed under GPL-3.0 \u00b7 Credit to Dawood Musa is required",font(14),fill=MUTED)
c.save("07-about.png")
print("done")
