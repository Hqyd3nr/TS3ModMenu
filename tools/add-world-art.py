# Teleport > Worlds artwork without Pillow, for entries changed after add-world-loading.py last ran: each is the
# game's own loading screen (assets/ui/loadingscreen/loadingscreen.zip, already decoded to world-loading/*.png by
# add-world-loading.py), made the same way as the other world thumbnails: 256x144, Lanczos, 8 px rounded corners
# (16 at this size) in the alpha. The PNG decoder and the Lanczos filter are written out here.
# Run from the workspace root; re-runnable (updates each entry in place).
import hashlib,json,math,re,struct,zlib
from pathlib import Path
A=Path('outputs/CompleteEdition/ModMenu/assets');SRC=Path('work/CompleteEdition/mod-menu/world-loading')
# (icon name, asset file, loading screen)
art=[('LevelBasement','levelbasement.rgba','loading_andysbasement'),
     ('LevelTrain','leveltrain.rgba','loading_bullseyeride')]   # Train Rescue starts with the Bullseye ride
W,H,R=256,144,16

def DecodePng(data):
    assert data[:8]==b'\x89PNG\r\n\x1a\n'
    pos,idat=8,b''
    while pos<len(data):
        n,kind=struct.unpack('>I4s',data[pos:pos+8]);body=data[pos+8:pos+8+n];pos+=12+n
        if kind==b'IHDR':w,h,depth,color,_,_,interlace=struct.unpack('>IIBBBBB',body)
        elif kind==b'IDAT':idat+=body
        elif kind==b'IEND':break
    assert depth==8 and color in (2,6) and not interlace,(depth,color,interlace)
    bpp=4 if color==6 else 3;stride=w*bpp;raw=zlib.decompress(idat);rows=[];prev=bytearray(stride)
    for y in range(h):
        f=raw[y*(stride+1)];line=bytearray(raw[y*(stride+1)+1:(y+1)*(stride+1)])
        for i in range(stride):
            a=line[i-bpp] if i>=bpp else 0;b=prev[i];c=prev[i-bpp] if i>=bpp else 0
            if f==1:line[i]=(line[i]+a)&255
            elif f==2:line[i]=(line[i]+b)&255
            elif f==3:line[i]=(line[i]+(a+b)//2)&255
            elif f==4:
                p=a+b-c;pa,pb,pc=abs(p-a),abs(p-b),abs(p-c)
                line[i]=(line[i]+(a if pa<=pb and pa<=pc else b if pb<=pc else c))&255
        prev=line;rows.append([line[x*bpp:x*bpp+3] for x in range(w)])
    return w,h,rows

# Lanczos-3 weights for one output axis, as Pillow builds them when shrinking: support scaled by the ratio.
def Weights(src,dst):
    scale=src/dst;support=3*scale;out=[]
    def L(x):
        x=abs(x)
        if x<1e-9:return 1.0
        if x>=3:return 0.0
        return 3*math.sin(math.pi*x)*math.sin(math.pi*x/3)/(math.pi*math.pi*x*x)
    for i in range(dst):
        center=(i+.5)*scale;lo=max(0,int(center-support+.5));hi=min(src,int(center+support+.5))
        w=[L((j+.5-center)/scale) for j in range(lo,hi)];s=sum(w);out.append((lo,[v/s for v in w]))
    return out

# Rounded corners: whether a sample point is inside the 16 px rounded rectangle.
def Inside(px,py):
    cx=min(max(px,R),W-R);cy=min(max(py,R),H-R)
    return (px-cx)**2+(py-cy)**2<=R*R

for NAME,FILE,PICTURE in art:
    w,h,rows=DecodePng((SRC/(PICTURE+'.png')).read_bytes())
    wx,wy=Weights(w,W),Weights(h,H)
    # Horizontal pass, then vertical, in floats; round and clip at the end.
    half=[[tuple(sum(row[lo+k][ch]*v for k,v in enumerate(ws)) for ch in range(3)) for lo,ws in wx] for row in rows]
    pixels=[[tuple(sum(half[lo+k][x][ch]*v for k,v in enumerate(ws)) for ch in range(3)) for x in range(W)] for lo,ws in wy]
    # Alpha: coverage of a 4x4 grid of samples per pixel.
    out=bytearray()
    for y in range(H):
        for x in range(W):
            cover=sum(Inside(x+(sx+.5)/4,y+(sy+.5)/4) for sx in range(4) for sy in range(4))
            out+=bytes(max(0,min(255,int(round(v)))) for v in pixels[y][x])+bytes([round(cover*255/16)])
    (A/FILE).write_bytes(out);alpha=out[3::4]
    header=(A/'Assets.generated.h').read_text(encoding='utf-8')
    manifest=json.loads((A/'assets.json').read_text(encoding='utf-8-sig'));byname={i['name']:i for i in manifest['icons']}
    e=byname.get(NAME) or {'name':NAME}
    e.update(file=FILE,width=W,height=H,bytes=len(out),source=str((SRC/(PICTURE+'.png')).resolve()),sha256=hashlib.sha256(out).hexdigest(),alphaMin=min(alpha),alphaMax=max(alpha))
    if NAME not in byname:manifest['icons'].append(e)
    m=re.search(r'^ \{"%s","([\w.\-]+)",(\d+),(\d+)\},$'%NAME,header,re.M)
    if m:header=header.replace(m.group(0),' {"%s","%s",%d,%d},'%(NAME,FILE,W,H))
    else:
        header=header.replace('};\ninline constexpr int kIconCount',' {"%s","%s",%d,%d},\n};\ninline constexpr int kIconCount'%(NAME,FILE,W,H))
        header=re.sub(r'(enum IconIndex \{[^}]*?)( \};)',lambda x:x.group(1)+', '+NAME+x.group(2),header,count=1)
    order=re.findall(r'^ \{"(\w+)","[\w.\-]+",\d+,\d+\},$',header,re.M);manifest['icons']=[{**byname,NAME:e}[n] for n in order]
    (A/'Assets.generated.h').write_text(header,encoding='utf-8');(A/'assets.json').write_text(json.dumps(manifest,indent=2))
    print(NAME,W,H,'icons',len(order))
