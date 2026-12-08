#!/usr/bin/env python3
"""Original Win16 display resources. No donor file or payload is read.

The checked-in profile contains ABI metadata only. This file defines
all artwork, colors, encoding and version information.
"""
import argparse
import json
from pathlib import Path
import struct

from win31_trial_resources import encode_id, resources

PROFILE = Path(__file__).resolve().parent.parent/'windows/win31/resources/profile-96dpi.json'
# Conventional 4-bit RGB roles, independently selected.
PALETTE = [(0,0,0),(128,0,0),(0,128,0),(128,128,0),
           (0,0,128),(128,0,128),(0,128,128),(192,192,192),
           (128,128,128),(255,0,0),(0,255,0),(255,255,0),
           (0,0,255),(255,0,255),(0,255,255),(255,255,255)]
BW = [PALETTE[0],PALETTE[15]]


class Canvas:
    def __init__(self,w,h,fill):
        self.w,self.h=w,h
        self.rows=[[fill]*w for _ in range(h)]

    def pixel(self,x,y,c):
        if 0<=x<self.w and 0<=y<self.h:
            self.rows[y][x]=c

    def rect(self,x,y,w,h,c):
        for j in range(y,y+h):
            for i in range(x,x+w): self.pixel(i,j,c)

    def frame(self,x,y,w,h,c):
        self.rect(x,y,w,1,c); self.rect(x,y+h-1,w,1,c)
        self.rect(x,y,1,h,c); self.rect(x+w-1,y,1,h,c)

    def line(self,x0,y0,x1,y1,c):
        dx,dy=abs(x1-x0),-abs(y1-y0)
        sx=1 if x0<x1 else -1; sy=1 if y0<y1 else -1
        err=dx+dy
        while True:
            self.pixel(x0,y0,c)
            if (x0,y0)==(x1,y1):break
            e=2*err
            if e>=dy:err+=dy;x0+=sx
            if e<=dx:err+=dx;y0+=sy

    def circle(self,x,y,r,c,fill=False):
        for j in range(-r,r+1):
            for i in range(-r,r+1):
                d=i*i+j*j
                if d<=r*r and (fill or d>=(r-1)*(r-1)):
                    self.pixel(x+i,y+j,c)

    def poly(self,points,c):
        # Integer point-in-polygon, then explicit edges.
        for y in range(min(p[1] for p in points),max(p[1] for p in points)+1):
            for x in range(min(p[0] for p in points),max(p[0] for p in points)+1):
                inside=False
                for (a,b),(d,e) in zip(points,points[1:]+points[:1]):
                    if (b>y)!=(e>y):
                        lhs=(x-a)*(e-b);rhs=(d-a)*(y-b)
                        if (lhs<rhs if e>b else lhs>rhs):inside=not inside
                if inside:self.pixel(x,y,c)
        for p,q in zip(points,points[1:]+points[:1]):self.line(*p,*q,c)

    def paste(self,other,x,y):
        for j,row in enumerate(other.rows):
            for i,c in enumerate(row):self.pixel(x+i,y+j,c)


def arrow(a,x,y,d,c,r=4):
    if d=='up': pts=[(x,y-r),(x-r,y+r-1),(x+r,y+r-1)]
    elif d=='down':pts=[(x,y+r),(x-r,y-r+1),(x+r,y-r+1)]
    elif d=='left':pts=[(x-r,y),(x+r-1,y-r),(x+r-1,y+r)]
    else:pts=[(x+r,y),(x-r+1,y-r),(x-r+1,y+r)]
    a.poly(pts,c)


def button(w,h,kind,depth,pressed=False,inactive=False):
    a=Canvas(w,h,7 if depth==4 else 1)
    if depth==4:
        hi,lo=(8,15) if pressed else (15,8)
        a.frame(0,0,w,h,0)
        a.rect(1,1,w-2,1,hi);a.rect(1,1,1,h-2,hi)
        a.rect(1,h-2,w-2,1,lo);a.rect(w-2,1,1,h-2,lo)
        ink=8 if inactive else 0
    else:
        a.frame(0,0,w,h,0)
        ink=0
    x=w//2+(1 if pressed else 0);y=h//2+(1 if pressed else 0)
    if kind in ('up','down','left','right'):arrow(a,x,y,kind,ink)
    elif kind=='min':a.rect(x-4,y+3,9,2,ink)
    elif kind=='max':
        a.frame(x-5,y-4,11,9,ink);a.rect(x-4,y-3,9,1,ink)
    elif kind=='restore':
        a.frame(x-3,y-5,9,7,ink)
        a.rect(x-5,y-1,9,7,7 if depth==4 else 1)
        a.frame(x-5,y-1,9,7,ink)
    elif kind=='menu':a.rect(x-5,y-1,11,3,ink)
    return a


# Map public OBM identifiers to meaning, not donor pixels.
ARROWS={32765:'up',32764:'down',32763:'right',32762:'left',
        32753:'up',32752:'down',32751:'right',32750:'left',
        32743:'up',32742:'down',32741:'right',32740:'left',
        32737:'up',32736:'down',32735:'right',32734:'left'}
TITLE={32755:'restore',32756:'max',32757:'min',32747:'restore',
       32748:'max',32749:'min',32744:'restore',32745:'max',32746:'min'}


def bitmap(e):
    n,w,h,d=(e[k] for k in ('id','width','height','bpp'))
    if n in ARROWS:return button(w,h,ARROWS[n],d,32740<=n<=32743,32734<=n<=32737)
    if n in TITLE:return button(w,h,TITLE[n],d,32744<=n<=32746)
    if n in (32754,32767):
        a=Canvas(w,h,7 if d==4 else 1)
        a.paste(button(w//2,h,'menu',d),0,0)
        a.paste(button(w//2,h,'menu',d,True),w//2,0)
        return a
    a=Canvas(w,h,1)
    if n==32759: # 4 columns x 3 rows; 14x13 cells.
        for row in range(3):
            for col in range(4):
                b=Canvas(14,13,1)
                if row==1:
                    b.circle(6,6,5,0)
                    if col>=2:b.circle(6,6,4,0)
                    if col%2:b.circle(6,6,2,0,True)
                else:
                    b.frame(1,0,12,13,0)
                    if col>=2:b.frame(2,1,10,11,0)
                    if row==0 and col%2:
                        b.line(3,3,10,9,0);b.line(10,3,3,9,0)
                    if row==2 and col%2:
                        for y in range(2,11):
                            for x in range(3,11):
                                if (x+y)%2==0:b.pixel(x,y,0)
                a.paste(b,col*14,row*13)
    elif n==32760: # menu check
        a.line(2,6,5,10,0);a.line(5,10,11,3,0)
        a.line(2,7,5,11,0);a.line(5,11,11,4,0)
    elif n==32739:arrow(a,w//2,h//2,'right',0,3)
    elif n==32738:arrow(a,w//2,h//2,'down',0,3)
    elif n==32758:
        # Ordinary, default and solid clip corner motifs. Exact source
        # offsets/consumption in USER still require native validation.
        for cell,extent,stroke in ((0,6,1),(1,8,2)):
            x=cell*10
            a.frame(x+1,1,extent,extent,0)
            if stroke==2:a.frame(x+2,2,extent-2,extent-2,0)
            for i,j in ((0,0),(extent-1,0),(0,extent-1),(extent-1,extent-1)):
                a.pixel(x+1+i,1+j,1)
        a.rect(21,1,4,4,0)
    elif n in (32761,32766):
        # Sizing glyphs; keep one-bit black-on-white masks.
        for k in (3,6,9):a.line(w-2,k,w-2-k,h-2,0)
    else:raise ValueError('unimplemented bitmap %d'%n)
    return a


def stroked(a,points,x,y):
    # White outline around black strokes; transparency outside.
    for p,q in zip(points,points[1:]):
        for dx,dy in ((-1,0),(1,0),(0,-1),(0,1)):
            a.line(x+p[0]+dx,y+p[1]+dy,x+q[0]+dx,y+q[1]+dy,1)
    for p,q in zip(points,points[1:]):
        a.line(x+p[0],y+p[1],x+q[0],y+q[1],0)


def cursor(e,group_id):
    x,y=e['hotspot_x'],e['hotspot_y']
    a=Canvas(32,32,-1)
    if group_id==32512:
        pts=[(x,y),(x,y+21),(x+5,y+15),(x+10,y+25),(x+13,y+23),
             (x+8,y+13),(x+17,y+13)]
        a.poly(pts,1)
        for p,q in zip(pts,pts[1:]+pts[:1]):a.line(*p,*q,0)
    elif group_id==32514:
        a.rect(x-7,y-12,15,25,1)
        # Narrow waist, open corners: silhouette stays visible on light
        # and dark canvases without an opaque rectangular background.
        for j in range(-8,9):
            span=max(1,abs(j))
            for i in range(-7,8):
                if abs(i)>min(7,span):a.pixel(x+i,y+j,-1)
        a.rect(x-6,y-11,13,2,0);a.rect(x-6,y+10,13,2,0)
        a.poly([(x-5,y-8),(x+5,y-8),(x,y),(x+5,y+8),(x-5,y+8),(x,y)],0)
        a.rect(x-3,y-7,7,1,1);a.rect(x-2,y+6,5,1,1)
    elif group_id==32513:
        stroked(a,[(-4,-10),(0,-8),(4,-10)],x,y)
        stroked(a,[(0,-8),(0,8)],x,y);stroked(a,[(-4,10),(0,8),(4,10)],x,y)
    elif group_id==32515:
        stroked(a,[(-9,0),(9,0)],x,y);stroked(a,[(0,-9),(0,9)],x,y)
    elif group_id==32516:
        a.poly([(x,y),(x-6,y+11),(x-2,y+11),(x-2,y+22),(x+2,y+22),(x+2,y+11),(x+6,y+11)],1)
        stroked(a,[(0,0),(-6,11),(-2,11),(-2,22),(2,22),(2,11),(6,11),(0,0)],x,y)
    elif group_id==32641:
        a.frame(x-5,y-5,11,11,0);a.rect(x-4,y-4,9,9,1)
        a.rect(x-2,y-2,5,5,0)
    else:
        if group_id==32642: axes=[(1,1)]
        elif group_id==32643:axes=[(-1,1)]
        elif group_id==32644:axes=[(1,0)]
        elif group_id==32645:axes=[(0,1)]
        else:axes=[(1,0),(0,1)]
        # Anchor the active point; asymmetric room for historical hotspots.
        for dx,dy in axes:
            low=min(10,x if dx>0 else 31-x if dx<0 else 10,y if dy>0 else 31-y if dy<0 else 10)
            high=min(10,31-x if dx>0 else x if dx<0 else 10,31-y if dy>0 else y if dy<0 else 10)
            p=(-low*dx,-low*dy);q=(high*dx,high*dy)
            stroked(a,[p,q],x,y)
            for px,py,s in ((p[0],p[1],1),(q[0],q[1],-1)):
                stroked(a,[(px+s*dx*4-dy*3,py+s*dy*4+dx*3),(px,py),
                           (px+s*dx*4+dy*3,py+s*dy*4-dx*3)],x,y)
    return a


def icon(e,group_id,variant):
    w,h,d=e['width'],e['height'],e['bpp']
    a=Canvas(w,h,-1)
    white=1 if d==1 else 15
    if group_id==32512:
        # Original application emblem: framed window and stylized P.
        a.rect(8,10,48,44,0);a.rect(10,12,44,40,white)
        a.rect(12,14,40,7,0);a.rect(20,27,5,20,0)
        a.frame(24,27,17,12,0);a.rect(25,28,15,10,white)
        a.rect(25,29,2,8,0)
        return a
    # 8-color variants use indices 0..7 only. 16-color variants may
    # use bright colors; monochrome uses a white field and black mark.
    white=1 if d==1 else (7 if variant==8 else 15)
    hue=white if d==1 else ({32513:1,32514:4,32515:3,32516:6}[group_id] if variant==8 else {32513:9,32514:12,32515:11,32516:14}[group_id])
    # Light mark on a dark field; black mark on light fields.
    ink=white if d==4 and (variant==8 and group_id!=32515 or group_id==32514) else 0
    if group_id==32515:
        a.poly([(16,2),(30,28),(2,28)],0)
        a.poly([(16,5),(27,26),(5,26)],hue)
        a.rect(14,11,4,9,ink);a.rect(14,22,4,3,ink)
    elif group_id==32513:
        a.poly([(9,2),(23,2),(30,9),(30,23),(23,30),(9,30),(2,23),(2,9)],0)
        a.poly([(10,4),(22,4),(28,10),(28,22),(22,28),(10,28),(4,22),(4,10)],hue)
        for k in range(-1,2):
            a.line(9,9+k,23,23+k,ink);a.line(23,9+k,9,23+k,ink)
    else:
        a.circle(16,16,14,0,True);a.circle(16,16,12,hue,True)
        if group_id==32514:
            a.rect(11,8,10,3,ink);a.rect(10,10,3,4,ink)
            a.rect(19,11,3,5,ink);a.rect(15,15,6,3,ink)
            a.rect(14,18,4,3,ink);a.rect(14,23,4,3,ink)
        else:
            a.circle(16,9,2,ink,True);a.rect(14,14,4,10,ink);a.rect(11,23,10,2,ink)
    return a


def pack_rows(rows,depth):
    w=len(rows[0]);stride=((w*depth+31)//32)*4
    out=bytearray()
    for row in reversed(rows):
        data=bytearray(stride)
        for x,v in enumerate(row):
            if not 0<=v<(1<<depth):raise ValueError('pixel outside palette')
            bit=x*depth
            data[bit//8]|=v<<(8-depth-bit%8)
        out.extend(data)
    return bytes(out)


def dib(a,depth,header,masked=False):
    palette=BW if depth==1 else PALETTE
    h=a.h*(2 if masked else 1)
    xor=pack_rows([[0 if p<0 else p for p in row] for row in a.rows],depth)
    andmask=pack_rows([[int(p<0) for p in row] for row in a.rows],1) if masked else b''
    if header==12:
        hd=struct.pack('<I4H',12,a.w,h,1,depth)
        pal=b''.join(bytes((b,g,r)) for r,g,b in palette)
    elif header==40:
        hd=struct.pack('<IiiHHIIiiII',40,a.w,h,1,depth,0,0,0,0,0,0)
        pal=b''.join(bytes((b,g,r,0)) for r,g,b in palette)
    else:raise ValueError('unsupported header')
    return hd+pal+xor+andmask


def rgbquad(r,g,b):
    # COLORREF, little endian, unlike DIB RGBQUAD.
    return bytes((r,g,b,0))


def config(e):
    # 21 system-color slots; original base scheme ensures readable
    # foreground/background contrasts, using standard VGA color roles.
    colors=[7,6,4,8,7,15,0,0,0,15,7,7,8,4,15,7,8,8,0,15,15]
    return struct.pack('<9H',*e['metric_words'])+b''.join(rgbquad(*PALETTE[i]) for i in colors)


def font_data(e):
    fields=('height','width','escapement','orientation','weight','italic',
            'underline','strikeout','charset','out_precision','clip_precision',
            'quality','pitch_and_family')
    return b''.join(struct.pack('<5h8B',*(f[k] for k in fields))+
                    f['face'].encode('ascii')+b'\0' for f in e['fonts'])


def color_table():
    # 48 original swatches: 16 VGA colors and a deterministic RGB grid.
    colors=PALETTE+[(r,g,b) for r in (0,85,170,255) for g in (32,160)
                   for b in (0,85,170,255)]
    assert len(colors)==48
    return struct.pack('<H',len(colors))+b''.join(rgbquad(*c) for c in colors)


def padded(value):
    return value+bytes((-len(value))%4)


def version_block(key,value=b'',children=()):
    head=padded(bytes(4)+key.encode('ascii')+b'\0')
    block=head+padded(value)+b''.join(padded(child) for child in children)
    return struct.pack('<HH',len(block),len(value))+block[4:]


def version(name):
    fixed=struct.pack('<13I',0xFEEF04BD,0x00010000,0,200,0,200,0x3f,0,0x00010001,3,4,0,0)
    strings=[('FileDescription','Palettium Windows 3.1 Display'),
             ('FileVersion','v0200'),('ProductName','Palettium'),
             ('InternalName','DISPLAY'),('OriginalFilename',name+'.DRV'),
             ('LegalCopyright','Copyright 2026 Barry DeZonia')]
    st=version_block('StringFileInfo',children=[version_block('040904E4',children=[
        version_block(k,v.encode('ascii')+b'\0') for k,v in strings])])
    var=version_block('VarFileInfo',children=[version_block('Translation',struct.pack('<HH',0x409,1252))])
    return version_block('VS_VERSION_INFO',fixed,[st,var])


def create(name):
    entries=json.loads(PROFILE.read_text())['entries']
    parent={}
    for e in entries:
        if e['type'] in (12,14):
            for m in e['members']:parent[(1 if e['type']==12 else 3,m['child_id'])]=(e['id'],m)
    out={}
    for e in entries:
        t,n=e['type'],e['id']
        if t==2:p=dib(bitmap(e),e['bpp'],e['header_size'])
        elif t==1:
            p=struct.pack('<2H',e['hotspot_x'],e['hotspot_y'])+dib(cursor(e,parent[(t,n)][0]),1,40,True)
        elif t==3:
            group,member=parent[(t,n)]
            p=dib(icon(e,group,member['color_count_byte']),e['bpp'],40,True)
        elif t in (12,14):
            p=struct.pack('<3H',0,2 if t==12 else 1,len(e['members']))
            for m in e['members']:
                if t==12:p+=struct.pack('<4HIH',m['width'],m['height'],m['planes'],m['bpp'],m['declared_bytes'],m['child_id'])
                else:p+=struct.pack('<4B2HIH',m['width'],m['height'],m['color_count_byte'],m['reserved'],m['planes'],m['bpp'],m['declared_bytes'],m['child_id'])
        elif t==16:p=version(name)
        elif t=='OEMBIN':
            p=config(e) if n==1 else color_table() if n==2 else font_data(e)
        else:raise ValueError('unexpected resource')
        if 'logical_size' in e and len(p)!=e['logical_size']:raise ValueError('wrong image size %r'%n)
        key=(t.encode('ascii') if isinstance(t,str) else t,n.encode('ascii') if isinstance(n,str) else n)
        if key in out:raise ValueError('duplicate resource')
        out[key]=(e['flags'],p)
    for (t,n),(flags,p) in out.items():
        if t in (1,3):
            m=parent[(t,n)][1]
            if len(p)!=m['declared_bytes']:raise ValueError('group length mismatch')
    return out


def encode(items):
    return b''.join(encode_id(t)+encode_id(n)+struct.pack('<HI',f,len(p))+p for (t,n),(f,p) in items.items())


def verify(expected,actual):
    if expected.keys()!=actual.keys():raise ValueError('resource identities differ')
    for key,(f,p) in expected.items():
        g,q=actual[key]
        if f!=g or not q.startswith(p) or any(q[len(p):]):
            raise ValueError('bound resource differs: %r'%(key,))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--name',choices=('PET4K31','PS3T6431'),default='PET4K31')
    p.add_argument('--output',type=Path)
    p.add_argument('--verify',type=Path,help='verify native bound NE against generated original data')
    a=p.parse_args()
    if not(a.output or a.verify):p.error('specify --output or --verify')
    items=create(a.name)
    if a.output:
        a.output.write_bytes(encode(items))
        print('PASS: generated %d original Win16 resources: %s'%(len(items),a.output))
    if a.verify:
        verify(items,resources(a.verify))
        print('PASS: all %d original resource identities, flags and payloads verified'%len(items))


if __name__=='__main__':main()
