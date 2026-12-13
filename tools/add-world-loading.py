# World artwork for Teleport > Other worlds: each world's own loading screen from the game
# (assets/ui/loadingscreen/loadingscreen.zip, one DDS per .oct), scaled to 256x144 and shown at 128x72, so it
# stays sharp at every scale. Rounded corners are baked into the alpha. Other sizes and archives (e.g.
# ui/levelshots) can be added per entry.
# Run with a Python that has Pillow, from the workspace root. Read-only on the game files; re-runnable.
import io,json,re,hashlib,zipfile
from pathlib import Path
from PIL import Image,ImageDraw
A=Path('outputs/CompleteEdition/ModMenu/assets');SRC=Path('work/CompleteEdition/mod-menu/world-loading');SRC.mkdir(exist_ok=True)
UI=Path(r'C:\Program Files (x86)\Steam\steamapps\common\Toy Story 3 Complete Edition\assets\ui')
LOADING,SHOTS=UI/'loadingscreen'/'loadingscreen.zip',UI/'levelshots'/'levelshots.zip'
THUMB=(256,144,16)   # width, height, corner radius at this size (8 px as shown)
# (icon name, asset file, source archive, picture, size)
art=[('LevelTown','leveltown.rgba',LOADING,'loading_westerntown',THUMB),('LevelSpaceport','levelspaceport.rgba',LOADING,'loading_spaceport',THUMB),
     ('LevelGlen','levelglen.rgba',LOADING,'loading_enchantedglen',THUMB),('LevelHaunted','levelhaunted.rgba',LOADING,'loading_haunted',THUMB),
     # Story Mode: each level and part has its own screen (names from the game's loading-screen table).
     ('LevelTrain','leveltrain.rgba',LOADING,'loading_bullseyeride',THUMB),   # the level's first part (Bullseye ride)
     ('LevelBuzzGame','levelbuzzgame.rgba',LOADING,'loading_buzzonfoot',THUMB),('LevelBuzzInside','levelbuzzinside.rgba',LOADING,'loading_buzzzurg',THUMB),
     ('LevelAndys','levelandys.rgba',LOADING,'loading_andysroom',THUMB),('LevelDaycare','leveldaycare.rgba',LOADING,'loading_daycare',THUMB),
     ('LevelBonnie','levelbonnie.rgba',LOADING,'loading_bonniesroom',THUMB),('LevelBonnieRocket','levelbonnierocket.rgba',LOADING,'loading_bonnierocket',THUMB),
     ('LevelPrison','levelprison.rgba',LOADING,'loading_prisonbreak',THUMB),('LevelBakery','levelbakery.rgba',LOADING,'loading_hauntedb',THUMB),
     ('LevelJunkyard','leveljunkyard.rgba',LOADING,'loading_junkyard',THUMB)]
header=(A/'Assets.generated.h').read_text(encoding='utf-8')
manifest=json.loads((A/'assets.json').read_text(encoding='utf-8-sig'));byname={i['name']:i for i in manifest['icons']}
line=re.compile(r'^ \{"(\w+)","([\w.\-]+)",(\d+),(\d+)\},$',re.M)
masks={}
def Mask(W,H,R):
    if (W,H,R) not in masks:
        m=Image.new('L',(W*4,H*4),0);ImageDraw.Draw(m).rounded_rectangle((0,0,W*4-1,H*4-1),R*4,fill=255);masks[W,H,R]=m.resize((W,H),Image.Resampling.LANCZOS)
    return masks[W,H,R]
archives={}
for name,file,archive,picture,(W,H,R) in art:
    zf=archives.setdefault(archive,zipfile.ZipFile(archive))
    data=zf.read(picture+'.oct');shot=Image.open(io.BytesIO(data[data.find(b'DDS '):])).convert('RGB');shot.save(SRC/(picture+'.png'))
    im=shot.resize((W,H),Image.Resampling.LANCZOS).convert('RGBA');im.putalpha(Mask(W,H,R))
    raw=im.tobytes();(A/file).write_bytes(raw);a=im.getchannel('A').getextrema()
    e=byname.get(name) or {'name':name};e.update(file=file,width=W,height=H,bytes=len(raw),source=str(SRC/(picture+'.png')),sha256=hashlib.sha256(raw).hexdigest(),alphaMin=a[0],alphaMax=a[1])
    if name not in byname:manifest['icons'].append(e);byname[name]=e
    m=re.search(r'^ \{"%s","([\w.\-]+)",(\d+),(\d+)\},$'%name,header,re.M)
    if m:header=header.replace(m.group(0),' {"%s","%s",%d,%d},'%(name,file,W,H))
    else:
        header=header.replace('};\ninline constexpr int kIconCount',' {"%s","%s",%d,%d},\n};\ninline constexpr int kIconCount'%(name,file,W,H))
        header=re.sub(r'(enum IconIndex \{[^}]*?)( \};)',lambda x:x.group(1)+', '+name+x.group(2),header,count=1)
    print(name,picture,(W,H))
order=[m[0] for m in line.findall(header)];manifest['icons']=[byname[n] for n in order]
(A/'Assets.generated.h').write_text(header,encoding='utf-8');(A/'assets.json').write_text(json.dumps(manifest,indent=2))
print('icons',len(order))
