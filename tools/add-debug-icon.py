# Debug tab icon: the game's own skeleton key (UnlocksMenu/assets/game/icon_skeletonkey.png, extracted from the game's UI),
# added as icon "SkeletonKey" at its own size like the other game icons without a size override in prepare_assets.py.
# No Pillow needed: a small decoder for the 8-bit RGBA/RGB, non-interlaced PNGs the game icons are. Run from the
# workspace root; re-runnable (updates the entry in place).
import hashlib,json,re,struct,zlib
from pathlib import Path
A=Path('outputs/CompleteEdition/ModMenu/assets');SRC=Path('outputs/CompleteEdition/UnlocksMenu/assets/game/icon_skeletonkey.png')
NAME,FILE='SkeletonKey','skeletonkey.rgba'

def DecodePng(data):
    assert data[:8]==b'\x89PNG\r\n\x1a\n'
    pos,idat=8,b''
    while pos<len(data):
        n,kind=struct.unpack('>I4s',data[pos:pos+8]);body=data[pos+8:pos+8+n];pos+=12+n
        if kind==b'IHDR':w,h,depth,color,_,_,interlace=struct.unpack('>IIBBBBB',body)
        elif kind==b'IDAT':idat+=body
        elif kind==b'IEND':break
    assert depth==8 and color in (2,6) and not interlace,(depth,color,interlace)
    bpp=4 if color==6 else 3;stride=w*bpp;raw=zlib.decompress(idat);out=bytearray();prev=bytearray(stride)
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
        prev=line
        if bpp==4:out+=line
        else:
            for x in range(w):out+=line[x*3:x*3+3]+b'\xff'
    return w,h,bytes(out)

w,h,rgba=DecodePng(SRC.read_bytes())
(A/FILE).write_bytes(rgba);alpha=rgba[3::4]
header=(A/'Assets.generated.h').read_text(encoding='utf-8')
manifest=json.loads((A/'assets.json').read_text(encoding='utf-8-sig'));byname={i['name']:i for i in manifest['icons']}
e=byname.get(NAME) or {'name':NAME}
e.update(file=FILE,width=w,height=h,bytes=len(rgba),alphaMin=min(alpha),alphaMax=max(alpha),source=str(SRC.resolve()),sha256=hashlib.sha256(rgba).hexdigest())
if NAME not in byname:manifest['icons'].append(e)
m=re.search(r'^ \{"%s","([\w.\-]+)",(\d+),(\d+)\},$'%NAME,header,re.M)
if m:header=header.replace(m.group(0),' {"%s","%s",%d,%d},'%(NAME,FILE,w,h))
else:
    header=header.replace('};\ninline constexpr int kIconCount',' {"%s","%s",%d,%d},\n};\ninline constexpr int kIconCount'%(NAME,FILE,w,h))
    header=re.sub(r'(enum IconIndex \{[^}]*?)( \};)',lambda x:x.group(1)+', '+NAME+x.group(2),header,count=1)
order=re.findall(r'^ \{"(\w+)","[\w.\-]+",\d+,\d+\},$',header,re.M);manifest['icons']=[{**byname,NAME:e}[n] for n in order]
(A/'Assets.generated.h').write_text(header,encoding='utf-8');(A/'assets.json').write_text(json.dumps(manifest,indent=2))
print(NAME,w,h,'icons',len(order))
