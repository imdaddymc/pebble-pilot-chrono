import math, sys
from PIL import Image, ImageDraw, ImageFont
S=4  # supersample
W=260
TEAL=(0,170,170); WHITE=(255,255,255); DG=(85,85,85); LG=(170,170,170); BLK=(0,0,0)
B='/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'; Rg='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
def F(p,s): return ImageFont.truetype(p,int(s*S))
def render(active, hh,mm,ss, steps, hr, out):
    im=Image.new('RGB',(W*S,W*S),BLK); d=ImageDraw.Draw(im)
    c=(W/2,W/2); R=W//2; r=R-R*9//100
    def P(a,rad,cc=c): return ((cc[0]+math.sin(a)*rad)*S,(cc[1]-math.cos(a)*rad)*S)
    def line(p,q,col,w): d.line([p,q],fill=col,width=int(w*S))
    def circ(cc,rad,fill=None,outline=None,w=1): d.ellipse([(cc[0]-rad)*S,(cc[1]-rad)*S,(cc[0]+rad)*S,(cc[1]+rad)*S],fill=fill,outline=outline,width=int(w*S))
    def text(t,f,cc,col): d.text((cc[0]*S,cc[1]*S),t,font=f,fill=col,anchor='mm')
    tau=2*math.pi
    for i in range(60):
        if i%5: line(P(tau*i/60,R-3),P(tau*i/60,R-5),LG,1)
    for i in range(12): line(P(tau*i/12,R-2),P(tau*i/12,R-6),WHITE,2)
    circ(c,r+1,outline=DG,w=2)
    for i in range(60):
        if i%5: line(P(tau*i/60,r-2),P(tau*i/60,r-8),TEAL,1)
    for h in range(1,12):
        L=18 if h%3==0 else 11
        line(P(tau*h/12,r-3),P(tau*h/12,r-3-L),WHITE,4)
    top=r-3; d.polygon([(c[0]*S-9*S,(c[1]-top)*S),(c[0]*S+9*S,(c[1]-top)*S),(c[0]*S,(c[1]-top+17)*S)],fill=WHITE)
    off=tau*18/1000
    circ(P(off,r-7) and (c[0]+math.sin(off)*(r-7),c[1]-math.cos(off)*(r-7)),3,fill=WHITE)
    circ((c[0]-math.sin(off)*(r-7),c[1]-math.cos(off)*(r-7)),3,fill=WHITE)
    fn=F(B,27)
    for h,l in {1:'1',2:'2',4:'4',5:'5',7:'7',8:'8',10:'10',11:'11'}.items():
        a=tau*h/12; nr=r-36; text(l,fn,(c[0]+math.sin(a)*nr,c[1]-math.cos(a)*nr),WHITE)
    o=r*41//100; sr=r*26//100
    def sub(cc,typ):
        circ(cc,sr,fill=BLK)
        rr=sr*30//100
        while rr<sr*70//100: circ(cc,rr,outline=DG,w=1); rr+=4
        circ(cc,sr,outline=DG,w=1)
        for i in range(12):
            a=tau*i/12; maj=i%3==0
            line(P(a,sr-2,cc),P(a,sr-(7 if maj else 4),cc),WHITE,2 if maj else 1)
        frac=-1; val='--'; lab=''
        if typ=='sec':
            if active: frac=ss/60
            for i,n in enumerate(['60','20','40']):
                a=tau*i/3; text(n,F(B,13),(cc[0]+math.sin(a)*sr*.55,cc[1]-math.cos(a)*sr*.55),WHITE)
        else:
            if typ=='steps': lab='STEPS'; frac=min(steps/10000,1); val=str(steps)
            if typ=='alerts': lab='ALERTS'; frac=min(steps/10,1); val=str(steps)
            if typ=='hr':
                lab='BPM'
                if hr: frac=(hr-40)/160; val=str(hr)
            if frac>0:
                d.arc([(cc[0]-sr+1)*S,(cc[1]-sr+1)*S,(cc[0]+sr-1)*S,(cc[1]+sr-1)*S],-90,-90+360*frac,fill=TEAL,width=3*S)
            text(lab,F(Rg,10),(cc[0],cc[1]-sr*.45),TEAL)
            text(val,F(B,13),(cc[0],cc[1]+sr*.38),WHITE)
        if frac>=0:
            col=TEAL if typ=='sec' else WHITE
            line((cc[0]*S,cc[1]*S),P(tau*frac,sr-8,cc),col,3); circ(cc,3,fill=col)
        circ(cc,1,fill=DG)
    sub((c[0],c[1]-o),'alerts'); sub((c[0]-o,c[1]),'hr'); sub((c[0],c[1]+o),'sec')
    # date
    h=24; dw=40; nw=26; tot=dw+2+nw; cx=c[0]+r*50//100; x0=cx-tot/2
    for (x,w,t) in [(x0,dw,'SAT'),(x0+dw+2,nw,'28')]:
        d.rectangle([x*S,(c[1]-h/2)*S,(x+w)*S,(c[1]+h/2)*S],fill=BLK,outline=DG,width=S)
        text(t,F(B,14),(x+w/2,c[1]),TEAL)
    def hand(ang,L,wd,tail):
        pts=[(0,-L),(wd,-L+wd*3 if L<100 else -L+wd*5),(2,tail),(-2,tail),(-wd,-L+wd*3 if L<100 else -L+wd*5)]
        q=[((c[0]+x*math.cos(ang)-y*math.sin(ang))*S,(c[1]+x*math.sin(ang)+y*math.cos(ang))*S) for x,y in pts]
        d.polygon(q,fill=WHITE,outline=BLK,width=S)
    hand(tau*((hh%12)*60+mm)/720, r*52//100, 8, 12)
    hand(tau*(mm*60+(ss if active else 0))/3600, r*86//100, 6, 12)
    if active:
        a=tau*ss/60
        line(P(a+math.pi,20),P(a,(r-4)*.72),WHITE,2); line(P(a,(r-4)*.72),P(a,r-4),TEAL,3)
    circ(c,6,fill=DG); circ(c,2,fill=BLK)
    im=im.resize((W,W),Image.LANCZOS)
    mask=Image.new('L',(W,W),0); ImageDraw.Draw(mask).ellipse([0,0,W-1,W-1],fill=255)
    bg=Image.new('RGB',(W,W),(40,40,40)); bg.paste(im,(0,0),mask)
    bg.resize((W*2,W*2),Image.NEAREST).save(out)
render(False,10,8,0,2,0,'passive.png')
render(True,10,8,42,2,0,'active.png')
