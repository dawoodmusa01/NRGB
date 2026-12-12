#!/usr/bin/env python3
"""N/RGB layout previews - mirrors the shipped Win32 UI (win32_main.cpp):
soft dark-navy gradient, card shadows, animated-toggle look, LED steppers,
selected-colour preview, dark effect picker. English only, no RAM row."""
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
    def save(self,name):
        self.img.resize((W,H),Image.LANCZOS).save(os.path.join(OUT,name)); print(name)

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
    top=(x+size/2,y); bl=(x,y+size*0.92); br=(x+size,y+size*0.92); lw=max(3,size*0.13)
    for i in range(61):
        t=i/60; col=tuple(int(CYAN[k]+(PURPLE2[k]-CYAN[k])*t) for k in range(3))
        lx=bl[0]+(top[0]-bl[0])*t; ly=bl[1]+(top[1]-bl[1])*t; rx=br[0]+(top[0]-br[0])*t
        c.ellipse([lx-lw/2,ly-lw/2,lx+lw/2,ly+lw/2],fill=col)
        c.ellipse([rx-lw/2,ly-lw/2,rx+lw/2,ly+lw/2],fill=col)
        bx=bl[0]+(br[0]-bl[0])*t
        c.ellipse([bx-lw/2,bl[1]-lw/2,bx+lw/2,bl[1]+lw/2],fill=col)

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
            c.rr([12,y,206,y+54],12,fill=(32,35,69),outline=(52,54,109),width=int(1*S))
            fn(c,46,y+27,25,(255,255,255)); c.text((74,y+16),name,font(16.5,bold=True))
        else:
            fn(c,46,y+27,25,MUTED)
            c.text((74,y+17),name,font(16.5,med=True),fill=MUTED)
        y+=68
    c.line([(28,H-118),(190,H-118)],BORDER,1)
    c.ellipse([28,H-96,38,H-86],fill=GREEN)
    c.text((46,H-100),"Running",font(14),fill=MUTED)
    c.text((28,H-72),"Offline - No account",font(12),fill=MUTED)
    c.text((28,H-48),"Version 0.9.0",font(12),fill=MUTED)

def window_chrome(c):
    for i,g in enumerate(("min","max","close")):
        cx=W-128+i*44; cy=30
        if g=="min": c.line([(cx-7,cy),(cx+7,cy)],MUTED,2)
        elif g=="max": c.rr([cx-6,cy-6,cx+6,cy+6],2,outline=MUTED,width=int(1.8*S))
        else:
            c.line([(cx-6,cy-6),(cx+6,cy+6)],MUTED,2); c.line([(cx+6,cy-6),(cx-6,cy+6)],MUTED,2)
    c.ellipse([W-148,52,W-136,64],fill=GREEN)
    c.text((W-128,50),"Running",font(14,med=True),fill=(201,205,234))

def badge(c,x,y,label,color):
    f=font(10.5,bold=True); w=c.tw(label,f)+22
    c.rr([x,y,x+w,y+24],12,outline=color,width=int(1.2*S))
    c.text((x+w/2,y+5),label,f,fill=color,anchor="ma"); return w
def toggle(c,x,y,on,enabled=True):
    c.rr([x,y,x+52,y+28],14,fill=PURPLE if(on and enabled) else TRACK)
    kx=x+38 if on else x+14
    c.ellipse([kx-10,y+4,kx+10,y+24],fill=(255,255,255) if enabled else (170,178,205))
def card(c,box):
    c.rr([box[0]+2,box[1]+7,box[2]+2,box[3]+7],16,fill=(5,7,16))
    c.rr([box[0]+1,box[1]+4,box[2]+1,box[3]+4],16,fill=(7,10,21))
    c.rr(box,16,fill=CARD,outline=BORDER,width=int(1*S))
def title_block(c,title,sub):
    c.text((248,36),title,font(30,bold=True)); c.text((248,78),sub,font(14),fill=MUTED)
def rainbow_bar(c,x,y,w,h=30,pos=0.86):
    for i in range(int(w)):
        r,g,b=colorsys.hsv_to_rgb(i/w,1,1)
        c.rect([x+i,y,x+i+1,y+h],fill=(int(r*255),int(g*255),int(b*255)))
    kx=x+pos*w
    c.ellipse([kx-14,y+h/2-14,kx+14,y+h/2+14],outline=(255,255,255),width=int(3*S))
def slider(c,x,y,w,frac):
    c.rr([x,y,x+w,y+8],4,fill=TRACK)
    for i in range(int(w*frac)):
        t=i/max(1,w); c.rect([x+i,y,x+i+1,y+8],fill=(int(177-68*t),int(140-66*t),255))
    kx=x+frac*w; c.ellipse([kx-10,y-6,kx+10,y+14],fill=(217,200,255))

DEVICES=[
 ("Motherboard","Onboard RGB - Controller detected",icon_chip,AMBER,True,True,False),
 ("ARGB Header 1","ARGB - Fan or strip unknown",icon_header,AMBER,True,True,True),
 ("ARGB Header 2","ARGB - Fan or strip unknown",icon_header,AMBER,True,True,True),
 ("ARGB Header 3","ARGB - Fan or strip unknown",icon_header,AMBER,True,True,True),
 ("Keyboard","USB - Unsupported, no commands are sent",icon_keyboard,RED,False,False,False),
 ("Mouse","USB - Detected only, lighting test pending",icon_mouse,AMBER,False,False,False),
]

# 1 Home - same geometry as paintHome() in win32_main.cpp
c=C(); sidebar(c,"Home")
c.text((246,16),"Control Center",font(22,bold=True))
c.text((246,44),"Manage your connected lighting devices",font(12.5),fill=MUTED)
c.rr([1136,18,1252,52],17,fill=(20,43,41),outline=(36,80,68),width=int(1*S))
c.ellipse([1152,30,1162,40],fill=GREEN); c.text((1170,26),"Running",font(13.5,bold=True),fill=GREEN)
card(c,[246,64,1252,160])
c.rr([276,88,324,136],14,fill=(24,61,54)); icon_check(c,300,112,34,GREEN)
c.text((348,86),"Controller detected",font(20,bold=True))
c.text((348,118),"Select a device, then choose an effect. Lighting is not verified yet.",font(13),fill=MUTED)
c.line([(852,84),(852,140)],BORDER,1)
c.text((876,84),"Selected devices",font(13),fill=MUTED)
c.text((876,106),"4 / 6",font(26,bold=True))
c.line([(1010,84),(1010,140)],BORDER,1)
c.text((1034,84),"Profile",font(13),fill=MUTED)
c.rr([1034,106,1224,146],10,fill=CARD2,outline=BORDER,width=int(1*S))
c.text((1050,116),"Default",font(15,med=True)); icon_chev(c,1196,126)
card(c,[246,176,786,788])
c.text((274,196),"Devices",font(19.5,bold=True))
c.text((636,200),"Select all",font(13),fill=MUTED)
c.rr([712,196,738,222],7,fill=PURPLE); icon_check(c,725,209,18,(255,255,255),w=3)
c.line([(274,236),(758,236)],BORDER,1)
y=248
for name,sub,fn,col,on,enabled,is_header in DEVICES:
    c.rr([266,y,766,y+68],11,fill=CARD2,outline=BORDER,width=int(1*S))
    cy=y+34
    c.rr([274,cy-24,322,cy+24],12,fill=CARD)
    fn(c,298,cy,30,LILAC if enabled else FAINT)
    c.text((338,cy-20),name,font(16.5,semi=True),fill=TEXT if enabled else MUTED)
    c.ellipse([338,cy+9,346,cy+17],fill=col)
    c.text((354,cy+3),sub,font(12),fill=MUTED)
    if is_header:
        c.text((552,cy-8),"LEDs",font(11),fill=MUTED)
        for bx,label in [(596,"-"),(660,"+")]:
            c.rr([bx,cy-14,bx+26,cy+14],7,fill=CARD,outline=BORDER,width=int(1*S))
            c.text((bx+13,cy-9),label,font(14,bold=True),anchor="ma")
        c.text((641,cy-9),"60",font(13,bold=True),anchor="ma")
    toggle(c,706,cy-14,on,enabled)
    y+=80
c.line([(274,722),(758,722)],BORDER,1)
c.text((274,736),"Only detected devices are shown.",font(12),fill=MUTED)
c.text((274,756),"Headers detected: 3. Fan/strip occupancy can't be detected.",font(12),fill=MUTED)
card(c,[802,176,1252,788])
c.text((834,196),"Lighting control",font(19.5,bold=True))
c.text((834,224),"Changes apply only to selected devices",font(12.5),fill=MUTED)
c.rr([834,250,1220,306],12,fill=CARD2,outline=BORDER,width=int(1*S))
for a in range(0,360,4):
    r,g,b=colorsys.hsv_to_rgb(a/360,1,1)
    x1=866+12*math.cos(math.radians(a)); y1=278+12*math.sin(math.radians(a))
    c.ellipse([x1-3.4,y1-3.4,x1+3.4,y1+3.4],fill=(int(r*255),int(g*255),int(b*255)))
c.text((896,266),"Rainbow",font(16,med=True)); icon_chev(c,1194,278)
rainbow_bar(c,834,330,332)
c.ellipse([1178,330,1210,360],fill=(245,246,255),outline=BORDER,width=int(1*S))
c.text((834,386),"Brightness",font(15,med=True)); c.text((1220,386),"100%",font(14),fill=MUTED,anchor="ra")
slider(c,834,418,386,1.0)
c.text((834,466),"Speed",font(15,med=True)); c.text((1220,466),"50%",font(14),fill=MUTED,anchor="ra")
slider(c,834,498,386,0.5)
# selected-colour preview panel
c.rr([834,532,1220,596],12,fill=CARD2,outline=BORDER,width=int(1*S))
r,g,b=colorsys.hsv_to_rgb(0.75,1,1)
c.ellipse([852,546,888,582],fill=(int(r*255),int(g*255),int(b*255)),outline=(90,100,140),width=int(1*S))
c.text((902,544),"Selected colour",font(14.5,semi=True))
c.text((902,568),"#8000FF  -  Rainbow  -  100%",font(12.5),fill=MUTED)
c.line([(834,616),(1220,616)],BORDER,1)
c.text((834,626),"This effect uses the controller's own colours.",font(12.5),fill=MUTED)
c.text((834,646),"Speed is set by the controller for firmware effects.",font(12.5),fill=MUTED)
c.ellipse([834,678,842,686],fill=AMBER)
c.text((850,672),"Controller detected with 3 ARGB headers.",font(12.5),fill=MUTED)
c.text((850,692),"Tick a device, then choose an effect.",font(12.5),fill=MUTED)
c.save("01-home-dashboard.png")

# 2 Effects
c=C(); sidebar(c,"Home"); window_chrome(c)
title_block(c,"Effects","14 effects  \u2022  Current: Rainbow  \u2022  Hardware verification pending")
effects=["Static","Rainbow","Breathing","Wave","Color Cycle","Gradient","Flash","Strobe","Pulse","Meteor","Reactive","Temperature","Music","Custom"]
for i,name in enumerate(effects):
    col,row=i%4,i//4; x=248+col*256; y=128+row*108; cur=name=="Rainbow"
    c.rr([x,y,x+240,y+94],14,fill=CARD,outline=PURPLE2 if cur else BORDER,width=int((2 if cur else 1)*S))
    for j in range(3):
        r,g,b=colorsys.hsv_to_rgb((i*0.09+j*0.14)%1,1,1)
        c.ellipse([x+20+j*30,y+16,x+42+j*30,y+38],fill=(int(r*255),int(g*255),int(b*255)))
    c.text((x+20,y+46),name,font(16,semi=True))
    badge(c,x+max(118,24+c.tw(name,font(16,semi=True))),y+52,"CURRENT" if cur else "TEST PENDING",GREEN if cur else AMBER)
card(c,[248,584,1248,756])
c.text((276,604),"Effect settings",font(18,bold=True))
c.text((276,646),"Colour",font(14,med=True)); rainbow_bar(c,276,680,430,28)
c.text((748,646),"Brightness  100%",font(14,med=True)); slider(c,748,688,200,1.0)
c.text((988,646),"Speed  50%",font(14,med=True)); slider(c,988,688,220,0.5)
c.save("02-effects.png")

# 3 Profiles
c=C(); sidebar(c,"Settings"); window_chrome(c)
title_block(c,"Profiles","Saved device selection, effect, colour, brightness and speed")
card(c,[248,128,1248,330])
c.text((276,152),"Default",font(23,bold=True))
badge(c,392,156,"ACTIVE",GREEN); badge(c,500,156,"DEFAULT PROFILE",PURPLE2)
c.text((276,200),"5 detected devices  \u2022  3 selected  \u2022  Rainbow  \u2022  Brightness 100%  \u2022  Speed 50%",font(14.5),fill=MUTED)
for i,(label,primary) in enumerate([("Load",True),("Rename",False),("Duplicate",False),("Delete",False)]):
    x=276+i*168
    c.rr([x,248,x+148,298],12,fill=PURPLE if primary else CARD2,outline=None if primary else BORDER,width=int(1*S))
    c.text((x+74,261),label,font(15,semi=True),anchor="ma")
card(c,[248,354,1248,580])
c.text((276,374),"Profile actions",font(18,bold=True))
for i,label in enumerate(["New profile","Import","Export","Set as default"]):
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
title_block(c,"Compatibility","Only detected devices  \u2022  Plain names only  \u2022  No model names")
card(c,[248,128,1248,664])
for x,t in [(276,"Device"),(560,"Status"),(842,"Selectable"),(968,"Reason")]:
    c.text((x,152),t,font(13.5,bold=True),fill=MUTED)
c.line([(276,186),(1220,186)],BORDER,1)
reasons=["Hardware test pending","Connected fan or strip can't be detected",
 "Connected fan or strip can't be detected","No commands are sent to this device","Lighting test pending"]
y=206
for (name,sub,fn,col,on,enabled,is_header),reason in zip(DEVICES,reasons):
    fn(c,296,y+22,28,LILAC if enabled else FAINT)
    c.text((328,y+10),name,font(16,semi=True))
    badge(c,560,y+10,"UNSUPPORTED" if name=="Keyboard" else "DETECTED ONLY" if name=="Mouse" else "TEST PENDING",col)
    c.text((842,y+10),"Yes" if enabled else "No",font(15,med=True))
    c.text((968,y+10),reason,font(12.5),fill=MUTED)
    y+=88; c.line([(276,y-16),(1220,y-16)],(28,35,70),1)
c.text((248,692),"Unknown or unverified hardware never receives a command.",font(14.5),fill=MUTED)
c.text((248,718),"A device becomes supported only after real hardware testing.",font(14.5),fill=MUTED)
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
c.text((560,y),"Animation FPS cap",font(16,semi=True))
c.text((1220,y),"30",font(15),anchor="ra")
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
 ("2026-12-12 12:00:04","WARN",AMBER,"safety","Hardware test pending \u2014 \u201cRGB ON\u201d is not claimed")]
y=208
for t,lvl,col,mod,msg in logs:
    c.text((276,y+6),t,font(13.5),fill=MUTED); badge(c,500,y,lvl,col)
    c.text((640,y+4),mod,font(14.5,med=True)); c.text((820,y+4),msg,font(14))
    y+=72; c.line([(276,y-18),(1220,y-18)],(28,35,70),1)
c.text((248,692),"If anything goes wrong, control stops first and the issue is recorded here.",font(14.5),fill=MUTED)
c.save("06-logs.png")

# 7 About
c=C(); sidebar(c,"About"); window_chrome(c)
logo(c,698,118,110)
c.text((753,252),"N/RGB",font(40,bold=True),anchor="ma")
c.text((753,306),"Version 0.9.0",font(15),fill=MUTED,anchor="ma")
c.text((753,356),"Lightweight RGB control for Windows. Fully offline \u2014",font(15.5),fill=MUTED,anchor="ma")
c.text((753,382),"no account, no telemetry, no advertisements.",font(15.5),fill=MUTED,anchor="ma")
card(c,[448,438,1058,700])
points=["Motherboard safety comes first","Only detected devices are shown",
 "Unknown hardware never receives a command",
 "Keyboard: unsupported  \u2022  Mouse: detected only","Hardware test pending"]
y=466
for p in points:
    c.ellipse([482,y+6,494,y+18],fill=GREEN)
    c.text((514,y),p,font(15.5,med=True)); y+=46
c.save("07-about.png")
print("done")
