from PIL import ImageFont, Image
D='/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf'
import sys
def render(px):
    f=ImageFont.truetype(D,px,layout_engine=ImageFont.Layout.BASIC)
    asc,desc=f.getmetrics()
    cw=int(round(f.getlength('M'))); ch=asc+desc
    rows=[]
    for cp in range(32,127):
        m=f.getmask(chr(cp),mode='1'); w,h=m.size
        bb=f.getbbox(chr(cp),anchor='la') if w else (0,0,0,0)
        g=[[0]*cw for _ in range(ch)]
        if w and h:
            px_=list(m)
            x0=bb[0]; y0=bb[1]
            for y in range(h):
                for x in range(w):
                    yy=y0+y; xx=x0+x
                    if 0<=yy<ch and 0<=xx<cw and px_[y*w+x]: g[yy][xx]=1
        rows.append(g)
    return cw,ch,rows
if __name__=='__main__':
    sizes=[int(a) for a in sys.argv[1:]]
    img=Image.new("L",(600,60*len(sizes)),0)
    y=0
    for s in sizes:
        cw,ch,rows=render(s); print(s,cw,ch)
        txt="Hello World_ file.txt 0123 gjpqy {}()"
        for i,c in enumerate(txt):
            g=rows[ord(c)-32]
            for yy in range(ch):
                for xx in range(cw):
                    if g[yy][xx]: img.putpixel((i*cw+xx,y+yy),255)
        y+=ch+4
    img=img.resize((img.width*2,img.height*2),Image.NEAREST); img.save('prev.png')
