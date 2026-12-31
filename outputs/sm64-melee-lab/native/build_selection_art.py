#!/usr/bin/env python3
"""Private CSS artwork cache, using the locally installed Akaneia portraits.

No game art is distributed in outputs. Read the native DAT image/palette data
directly; do not import tools from the owner's independently edited project.
"""
from pathlib import Path
from build_paths import project_root
import hashlib,json,struct,re,math
from collections import Counter
from PIL import Image,ImageDraw,ImageFont,ImageOps,ImageChops,ImageFilter
from native_lineup import PLAYERS
HERE=Path(__file__).resolve().parent;ROOT=project_root(__file__)

def menu_font_path(body=False):
    candidates = (
        ('C:/Windows/Fonts/seguisb.ttf', 'C:/Windows/Fonts/segoeui.ttf',
         '/System/Library/Fonts/Supplemental/Arial.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf')
        if body else
        ('C:/Windows/Fonts/bahnschrift.ttf', '/System/Library/Fonts/Supplemental/Arial Bold.ttf',
         '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf')
    )
    return next((Path(path) for path in candidates if Path(path).is_file()), None)


def menu_face(size,body=False,scale=2):
    """Shared CSS/castle typography; retain the approved face and variation."""
    path=menu_font_path(body)
    if path:
        f=ImageFont.truetype(path,round(size*scale))
        if not body and hasattr(f,'get_variation_axes'):
            try:f.set_variation_by_axes([700,85])
            except (OSError,ValueError):pass
        return f
    return ImageFont.load_default(size=round(size*scale))

def readable_portrait(portrait,name,boxed=False):
    """Transparent flat figure with one centered, antialiased gray edge."""
    if name!='gamewatch':return portrait
    # The native roster icon includes its frame and nameplate. Edit only its
    # figure window; boxed portraits and costume cards contain no nameplate.
    region=(0,0,*portrait.size) if boxed else (2,2,portrait.width-2,round(portrait.height*35/56))
    figure=portrait.crop(region)
    pixels=list(figure.getdata())
    colors=Counter(pixel[:3] for pixel in pixels if pixel[3]==255)
    body=colors.most_common(1)[0][0]
    shadow=next((color for color,_ in colors.most_common() if max(abs(color[i]-body[i]) for i in range(3))>32),None)
    contrast=max(abs(shadow[i]-body[i]) for i in range(3)) if shadow else 106
    core=Image.new('L',figure.size)
    core.putdata([255 if pixel[:3]==body and pixel[3]==255 else 0 for pixel in pixels])
    adjacent=core.filter(ImageFilter.MaxFilter(3)).getdata()
    clean=[]
    for pixel,near in zip(pixels,adjacent):
        distance=max(abs(pixel[i]-body[i]) for i in range(3))
        # Retain only the main opaque paint and its native antialiased edge.
        # The displaced gray figure/translucent shadow has no retained region.
        alpha=round(pixel[3]*(1-distance/contrast)) if near and distance<=24 else 0
        clean.append((*body,alpha))
    clean_figure=Image.new('RGBA',figure.size);clean_figure.putdata(clean)
    # Work at four times the native resolution so a subpixel stroke and its
    # antialiasing do not become a hard square border at small menu sizes.
    size=(figure.width*4,figure.height*4)
    coverage=clean_figure.getchannel('A').resize(size,Image.Resampling.LANCZOS).filter(ImageFilter.GaussianBlur(.65))
    expanded=coverage.filter(ImageFilter.MaxFilter(7))
    edge=ImageChops.subtract(expanded,coverage).point(lambda value:value*180//255)
    outline=Image.new('RGBA',figure.size,(180,186,196,0))
    outline.putalpha(edge.resize(figure.size,Image.Resampling.LANCZOS))
    main=Image.new('RGBA',figure.size,(*body,0))
    main.putalpha(coverage.resize(figure.size,Image.Resampling.LANCZOS))
    outline.alpha_composite(main)
    if boxed:return outline
    result=portrait.copy();result.paste(outline,region[:2]);return result

class Archive:
    def __init__(self,path):
        b=path.read_bytes();_,size,rel,pub,ext=struct.unpack_from('>5I',b)
        self.data=b[32:32+size];at=32+size+rel*4;names=at+(pub+ext)*8
        self.public={b[names+n:b.index(0,names+n)].decode():p for p,n in
                     (struct.unpack_from('>II',b,at+i*8) for i in range(pub))}
    def u32(self,at):return struct.unpack_from('>I',self.data,at)[0]
    def image(self,tobj):
        return self.image_desc(self.u32(tobj+76),self.u32(tobj+80))
    def image_desc(self,im,tl):
        d=self.data;at,w,h,fmt=struct.unpack_from('>IHHI',d,im)
        if fmt in (2,3):
            # Original CSS glove: tiled IA8; player label: tiled IA4.
            pixels=[(0,0,0,0)]*(w*h);tile_w=8 if fmt==2 else 4
            for by in range(0,h,4):
                for bx in range(0,w,tile_w):
                    for y in range(4):
                        for x in range(tile_w):
                            if fmt==3:alpha,intensity=d[at:at+2];at+=2
                            else:
                                value=d[at];at+=1;alpha=(value>>4)*17;intensity=(value&15)*17
                            if bx+x<w and by+y<h:pixels[(by+y)*w+bx+x]=(intensity,intensity,intensity,alpha)
            result=Image.new('RGBA',(w,h));result.putdata(pixels);return result
        if fmt not in (8,9):raise ValueError('Expected indexed portrait')
        pal,kind=struct.unpack_from('>II',d,tl);n=struct.unpack_from('>H',d,tl+12)[0]
        colors=[]
        for k in range(n):
            v=struct.unpack_from('>H',d,pal+2*k)[0]
            if kind==2:c=(((v>>10)&31)*255//31,((v>>5)&31)*255//31,(v&31)*255//31,255) if v&32768 else (((v>>8)&15)*17,((v>>4)&15)*17,(v&15)*17,((v>>12)&7)*255//7)
            elif kind==1:c=((v>>11)*255//31,((v>>5)&63)*255//63,(v&31)*255//31,255)
            else:c=(v&255,)*3+(v>>8,)
            colors.append(c)
        pixels=[(0,0,0,0)]*(w*h)
        # GX CI4 packs two palette indices per byte in 8x8 tiles.
        height=8 if fmt==8 else 4
        for by in range(0,h,height):
            for bx in range(0,w,8):
                for y in range(height):
                    for x in range(8):
                        if bx+x>=w or by+y>=h:continue
                        index=(d[at+y*4+x//2]>>(0 if x&1 else 4))&15 if fmt==8 else d[at+y*8+x]
                        pixels[(by+y)*w+bx+x]=colors[index]
                at+=32
        result=Image.new('RGBA',(w,h));result.putdata(pixels);return result

def native_cursor_images(archive):
    """Melee's actual three CSS hand states and original player label."""
    root=archive.public['MnSelectChrDataTable']
    # MnSelectChrDataTable.models.hand: StaticModelDesc at +0x20.
    mat_joint=archive.u32(root+0x28)
    state_joint=archive.u32(archive.u32(mat_joint))
    tex=archive.u32(archive.u32(state_joint+8)+8)
    images=archive.u32(tex+12)
    assert struct.unpack_from('>H',archive.data,tex+20)[0]==3
    hands=[archive.image_desc(archive.u32(images+i*4),0) for i in range(3)]
    assert all(image.size==(72,96) for image in hands)
    joint=archive.u32(root+0x20)
    figure=archive.u32(archive.u32(joint+8)+8)
    label_joint=archive.u32(figure+12)
    dobj=archive.u32(label_joint+16)
    tobj=archive.u32(archive.u32(dobj+8)+8)
    label=archive.image(tobj);assert label.size==(32,24)
    return hands,label

def native_token_image(archive):
    """Rasterize Melee's original CSS coin mesh/material and original 1P label.

    The coin is a lit model, rather than a standalone colored bitmap. Decode its
    actual GX triangle strips and normals; do not substitute a drawn circle.
    """
    a=archive;root=a.public['MnSelectChrDataTable'];joint=a.u32(root+0x30)
    first=a.u32(a.u32(joint+8)+8);coin=a.u32(first+12);label_joint=a.u32(coin+12)
    dobj=a.u32(coin+16);shadow_dobj=dobj;body_dobj=a.u32(dobj+4)
    mat=a.u32(a.u32(body_dobj+8)+12);material=a.data[mat:mat+20]
    ambient=material[:3];diffuse=material[4:7];specular=material[8:11]
    alpha=struct.unpack_from('>f',material,12)[0];shininess=struct.unpack_from('>f',material,16)[0]
    light=a.u32(root+4);ambient_light=a.data[a.u32(root+8)+12:a.u32(root+8)+15]
    light_pos=struct.unpack_from('>3f',a.data,a.u32(light+16)+4)
    length=math.sqrt(sum(v*v for v in light_pos));direction=[v/length for v in light_pos]
    half=[direction[0],direction[1],direction[2]+1];length=math.sqrt(sum(v*v for v in half));half=[v/length for v in half]
    def descriptors(pobj):
        result={};v=a.u32(pobj+8)
        while a.u32(v)!=255:
            attr,ty,count,fmt=struct.unpack_from('>4I',a.data,v)
            result[attr]=(ty,count,fmt,a.data[v+16],struct.unpack_from('>H',a.data,v+18)[0],a.u32(v+20));v+=24
        return result
    def array(desc,index):
        ty,count,fmt,frac,stride,ptr=desc;ptr+=index*stride
        if fmt==3:return [v/2**frac for v in struct.unpack_from('>3h',a.data,ptr)]
        if fmt==1:return [v/2**frac for v in struct.unpack_from('>3b',a.data,ptr)]
        raise ValueError('Unsupported native token vertex format')
    pobj=a.u32(body_dobj+12);desc=descriptors(pobj);at=a.u32(pobj+16);limit=at+struct.unpack_from('>H',a.data,pobj+14)[0]*32
    vertices=[];triangles=[]
    while at<limit:
        primitive=a.data[at];at+=1
        if primitive==0:continue
        count=struct.unpack_from('>H',a.data,at)[0];at+=2;strip=[]
        for _ in range(count):
            indices={}
            for attr,d in desc.items():
                width=1 if d[0]==2 else 2
                indices[attr]=int.from_bytes(a.data[at:at+width],'big');at+=width
            pos=array(desc[9],indices[9]);normal=array(desc[10],indices[10]);ln=math.sqrt(sum(v*v for v in normal));normal=[v/ln for v in normal]
            lambert=max(0,sum(n*l for n,l in zip(normal,direction)));shine=max(0,sum(n*h for n,h in zip(normal,half)))**shininess
            rgb=tuple(min(255,ambient[k]*ambient_light[k]/255+diffuse[k]*lambert+specular[k]*shine) for k in range(3))
            strip.append(len(vertices));vertices.append((pos,rgb))
        if primitive&0xf8==0x98:
            triangles.extend((strip[i-2],strip[i-1],strip[i]) for i in range(2,len(strip)))
        elif primitive&0xf8==0x90:triangles.extend(tuple(strip[i:i+3]) for i in range(0,len(strip),3))
        else:raise ValueError('Unsupported native coin primitive')
    size=256;extent=3.1;factor=size/(2*extent)
    image=Image.new('RGBA',(size,size));pixels=image.load();zbuffer=[-1e9]*(size*size)
    for triangle in triangles:
        p=[vertices[i] for i in triangle];v=[((q[0][0]+extent)*factor,(extent-q[0][1])*factor,q[0][2]) for q in p]
        (x0,y0,z0),(x1,y1,z1),(x2,y2,z2)=v;den=(y1-y2)*(x0-x2)+(x2-x1)*(y0-y2)
        if abs(den)<1e-8:continue
        for y in range(max(0,math.floor(min(q[1] for q in v))),min(size,math.ceil(max(q[1] for q in v)))):
            for x in range(max(0,math.floor(min(q[0] for q in v))),min(size,math.ceil(max(q[0] for q in v)))):
                px,py=x+.5,y+.5
                w0=((y1-y2)*(px-x2)+(x2-x1)*(py-y2))/den;w1=((y2-y0)*(px-x2)+(x0-x2)*(py-y2))/den;w2=1-w0-w1
                if min(w0,w1,w2)<-1e-6:continue
                z=w0*z0+w1*z1+w2*z2;i=y*size+x
                if z<=zbuffer[i]:continue
                zbuffer[i]=z;pixels[x,y]=tuple(round(w0*p[0][1][k]+w1*p[1][1][k]+w2*p[2][1][k]) for k in range(3))+(round(alpha*255),)
    # Keep the actual puck and label on transparent pixels. The shadow DObj
    # uses a GX material/TEV alpha path; treating its I8 values as alpha made
    # the rectangular quad visible. It is not part of the opaque coin mesh.
    # Original label quad positions/translation keep Melee's placement and ratio.
    obj=a.u32(label_joint+16);tobj=a.u32(a.u32(obj+8)+8);label=a.image(tobj)
    pobj=a.u32(obj+12);d=descriptors(pobj)[9];dl=a.u32(pobj+16)
    ids=[a.data[dl+3+i*2] for i in range(4)];quad=[array(d,i) for i in ids]
    tx,ty,tz=struct.unpack_from('>3f',a.data,label_joint+44)
    left=(min(q[0] for q in quad)+tx+extent)*factor;top=(extent-max(q[1] for q in quad)-ty)*factor
    width=(max(q[0] for q in quad)-min(q[0] for q in quad))*factor;height=(max(q[1] for q in quad)-min(q[1] for q in quad))*factor
    image.alpha_composite(label.resize((round(width),round(height)),Image.Resampling.LANCZOS),(round(left),round(top)))
    return image.resize((128,128),Image.Resampling.LANCZOS)

def original_menu_audio(assets):
    """Decode only locally owned trophy music and four non-voice UI effects.

    HALPST/SSM layouts follow the original HSD synth headers. Nintendo DSP
    ADPCM uses the same signed history/coefficient equation as the native mixer.
    No announcer bank or fighter voice is read here.
    """
    import array,sys
    audio=assets/'audio'
    def u32(b,p):return struct.unpack_from('>I',b,p)[0]
    def nib_samples(n):return n//16*14+max(0,n%16-2)
    def decode(data,coefs,count,h1=0,h2=0,start=2):
        out=array.array('h');cur=start
        while len(out)<count:
            if cur//2>=len(data):raise ValueError('Truncated DSP audio')
            if cur%16<2:cur+=2-cur%16
            ps=data[cur//16*8];pred=ps>>4;shift=ps&15
            if pred>=8:raise ValueError('Invalid DSP predictor')
            byte=data[cur//2];v=(byte&15) if cur&1 else byte>>4;v=v-16 if v>=8 else v
            sample=(v*(1<<shift)*2048+coefs[pred*2]*h1+coefs[pred*2+1]*h2+1024)>>11
            sample=max(-32768,min(32767,sample));out.append(sample);h2,h1=h1,sample;cur+=1
        return out,h1,h2
    b=(audio/'menu02.hps').read_bytes()
    if b[:8]!=b' HALPST\0':raise ValueError('Trophy music header')
    rate,channels=struct.unpack_from('>2I',b,8)
    if rate!=32000 or channels!=2:raise ValueError('Unexpected trophy music layout')
    coefs=[struct.unpack_from('>16h',b,0x20+i*0x38) for i in range(channels)]
    total=nib_samples(u32(b,0x18))+1
    if total<=0 or total>rate*600:raise ValueError('Trophy music duration')
    decoded=[array.array('h') for _ in range(2)];hist=[(0,0),(0,0)];seen={};pos=0x80;frames=0
    while pos not in seen:
        if pos<0x80 or pos+32>len(b) or len(seen)>4096:raise ValueError('Trophy block chain')
        seen[pos]=frames;block_size,last_nibble,next_pos=struct.unpack_from('>3I',b,pos)
        if block_size%2 or block_size>0x10000 or pos+32+block_size>len(b):raise ValueError('Trophy block bounds')
        samples=min(nib_samples(last_nibble+1),total-frames)
        for channel in range(2):
            start=pos+32+channel*(block_size//2)
            pcm,h1,h2=decode(b[start:start+block_size//2],coefs[channel],samples,*hist[channel]);decoded[channel].extend(pcm);hist[channel]=(h1,h2)
        frames+=samples
        if next_pos==0xffffffff:pos=next_pos;break
        pos=next_pos
    loop=seen.get(pos,0)
    if frames!=total:raise ValueError('Trophy music sample count')
    music=array.array('h',[0])*(frames*2);music[0::2]=decoded[0];music[1::2]=decoded[1]
    sem=(audio/'smash2.sem').read_bytes();at=0;tables=[]
    for _ in range(5):
        count=u32(sem,at);at+=4
        if count>100000 or at+count*4>len(sem):raise ValueError('SEM table bounds')
        tables.append(struct.unpack_from('>'+str(count)+'I',sem,at));at+=count*4
    bank=(audio/'main.ssm').read_bytes();header_size,data_size,count,base=struct.unpack_from('>4I',bank)
    if base or count>4096 or data_size>len(bank):raise ValueError('Menu SSM header')
    data=bank[len(bank)-data_size:];entries=[];at=16
    for _ in range(count):
        chans,frequency=struct.unpack_from('>2I',bank,at)
        if chans not in (1,2) or not 8000<=frequency<=48000:raise ValueError('Menu SSM entry')
        entries.append((at,chans,frequency));at+=8+chans*64
    effects=[];evidence=[]
    # Original menu sfxMove(): lbAudioAx_80024030(2) -> SFX_CS_MV 0xAE.
    for sound in (0xae,0xb8,0xb8,0xac,0xad):
        off=tables[3][tables[2][0]+sound];words=[]
        for _ in range(64):
            word=u32(sem,off);off+=4;words.append(word)
            if word>>24==14:break
        sample=next((word&0xffffff for word in words if word>>24==1),None)
        if sample is None or sample>=len(entries):raise ValueError('Menu sound sample mapping')
        entry,chans,frequency=entries[sample];parts=[]
        for channel in range(chans):
            v=entry+8+channel*64;flags,fmt,loop_nib,end,start=struct.unpack_from('>HH3I',bank,v)
            if fmt!=0:raise ValueError('Menu sound DSP format')
            coeff=struct.unpack_from('>16h',bank,v+16);h1,h2=struct.unpack_from('>2h',bank,v+52)
            samples=nib_samples(end+1)-nib_samples(start)
            pcm,_,_=decode(data,coeff,samples,h1,h2,start);parts.append(pcm)
        length=len(parts[0]);target=round(length*rate/frequency);stereo=array.array('h',[0])*(target*2)
        for i in range(target):
            t=i*frequency/rate;j=min(length-1,int(t));k=min(length-1,j+1);blend=t-j
            for channel in range(2):
                src=parts[min(channel,chans-1)];stereo[i*2+channel]=round(src[j]*(1-blend)+src[k]*blend)
        effects.append(stereo);evidence.append(dict(semantic_id=sound,sample=sample,source_rate=frequency,frames=target))
    clips=[music]+effects
    for clip in clips:
        if sys.byteorder!='little':clip.byteswap()
    header=struct.pack('<4s9I',b'SMA2',rate,2,loop,*[len(clip)//2 for clip in clips])
    return header+b''.join(clip.tobytes() for clip in clips),dict(track='menu02.hps',rate=rate,music_frames=frames,loop_start=loop,sfx=evidence,announcer=False)


def original_menu_ui(names,stage_labels):
    """SUI2. Tile coordinates are logical pixels, sampled at twice menu density."""
    scale=2
    im=Image.new('RGBA',(2048,4096))
    d=ImageDraw.Draw(im)
    white='#f7faff'
    steel='#c6d5ec'
    gold='#ffdb76'
    ink='#1a1420'

    def box(x,y,w,h):
        return (2*x,2*y,2*(x+w)-1,2*(y+h)-1)
    def poly(points,color):
        d.polygon([(2*x,2*y) for x,y in points],fill=color)
    def line(points,color,width=1):
        d.line([(2*x,2*y) for x,y in points],fill=color,width=round(width*2))
    def panel(x,y,w,h,top,bottom,edge=None,cut=7,slant=False):
        # Cut opposing corners on panels, lean the smaller switches forward.
        pts=([(cut,0),(w-1,0),(w-cut-1,h-1),(0,h-1)] if slant else
             [(cut,0),(w-1,0),(w-1,h-cut-1),(w-cut-1,h-1),(0,h-1),(0,cut)])
        pts=[(2*a,2*b) for a,b in pts]
        mask=Image.new('L',(2*w,2*h))
        ImageDraw.Draw(mask).polygon(pts,fill=255)
        strip=Image.new('RGBA',(1,2))
        strip.putpixel((0,0),top);strip.putpixel((0,1),bottom)
        tile=strip.resize(mask.size,Image.Resampling.BILINEAR)
        tile.putalpha(mask)
        if edge:ImageDraw.Draw(tile).line(pts+[pts[0]],fill=edge,width=2)
        im.alpha_composite(tile,(2*x,2*y))
    def label(x,y,w,h,value,size,color=white,body=False,lean=False,align='center'):
        font=menu_face(size,body)
        while font.getlength(value)>(w-6)*2 and size>9:
            size-=.5
            font=menu_face(size,body)
        l,t,r,b=font.getbbox(value)
        u={'center':w-(l+r)//2,'left':4-l,'right':2*w-5-r}[align]
        tile=Image.new('RGBA',(2*w,2*h))
        ImageDraw.Draw(tile).text((u,h-(b+t)//2),value,font=font,fill=color)
        if lean:tile=tile.transform(tile.size,Image.Transform.AFFINE,(1,.14,-.14*h,0,1,0),resample=Image.Resampling.BICUBIC)
        if lean and size>=30 and color==white:
            # Silver face with a fine dark edge against the luminous banners.
            mask=tile.getchannel('A')
            for j in range(2*h):
                t=max(0,j/h-1)
                ImageDraw.Draw(tile).line((0,j,w*2,j),fill=(255-round(72*t),255-round(49*t),255-round(24*t)))
            tile.putalpha(mask)
            shadow=Image.new('RGBA',tile.size,(0,0,0,0))
            shadow.putalpha(mask.filter(ImageFilter.MaxFilter(3)).point(lambda v:v*160//255))
            im.alpha_composite(shadow,(2*x+1,2*y+2))
        im.alpha_composite(tile,(2*x,2*y))
    def key(x,y,w,value):
        d.rounded_rectangle(box(x,y+1,w,18),radius=8,fill='#0a1020')
        d.rounded_rectangle(box(x,y,w,18),radius=8,fill='#243450',outline='#879cb9',width=2)
        label(x,y,w,18,value,11,white,True)
    def dpad(x,y,axes):
        for direction,(dx,dy) in enumerate(((-7,0),(7,0),(0,-7),(0,7),(0,0))):
            d.rectangle(box(x+dx,y+dy,7,7),fill=gold if direction in axes else '#536888')
    def streaks(x,y,h,n=3):
        for i in range(n):
            u=x+i*9
            poly([(u+7,y),(u+13,y),(u+6,y+h),(u,y+h)],['#78213d','#bd203c','#ff4052'][i])

    # Header, with the same centered title on every display ratio.
    label(0,0,500,54,'SELECT YOUR FIGHTER',43,white,lean=True)
    streaks(12,14,27)
    streaks(457,14,27)
    for i,value in enumerate(('A D V E N T U R E   M O D E','C H A N G E   F I G H T E R','S P A W N   E N E M Y','F I G H T E R   L I N E U P')):
        y=56+i*17
        label(0,y,500,16,value,11,gold,True)
        for a,b in [(55,153),(347,445)]:line([(a,y+8),(b,y+8)],'#657fa2')
    panel(520,0,100,34,(46,54,79),(17,23,41),'#667893')
    line([(536,12),(546,22)],'#ff6378',2)
    line([(536,22),(546,12)],'#ff6378',2)
    label(548,0,62,34,'QUIT',17)
    for i,value in enumerate(('UNLOCKED','CONTINUE','NEW PLAYTHROUGH','STAGE PROGRESS')):
        for active in range(2):
            x=512+active*166;y=38+i*32
            if active:panel(x,y,164,30,(255,229,131),(237,156,40),'#ffeca1',7,True)
            else:panel(x,y,164,30,(42,57,86),(19,28,48),'#526585',7,True)
            label(x,y,164,30,value,16,ink if active else steel,lean=True)
    for i in range(2):
        y=38+i*32
        panel(848,y,168,30,(97,26,47) if i else (38,49,73),(42,16,35) if i else (17,24,42),'#e85769' if i else '#526585')
        d.ellipse(box(861,y+10,10,10),fill='#ff4256' if i else None,outline='#ff8690' if i else steel,width=3)
        label(873,y,90,30,'RECORD '+('ON' if i else 'OFF'),14)
    key(898,105,42,'VIEW');key(898,128,42,'R')
    key(630,5,58,'LB / RB');key(694,5,58,'P')
    label(756,0,50,28,'SAVE',14,steel)

    # The frame stops behind the portrait. The nameplate is drawn last.
    panel(0,128,216,268,(81,26,51),(18,21,42),'#a8b4cd',14)
    for j in range(13):
        x=2+j*15
        line([(x,365),(min(213,x+100),365-min(100,213-x))],(109,50,78),.5)
    panel(1,129,214,29,(228,42,65),(135,11,41),'#f25169',12)
    for i,value in enumerate(('P1   /   YOU','CPU  1','CPU  2','CPU  3','CPU')):
        label(0,403+30*i,200,28,value,18,white,lean=True,align='left')
    for i,value in enumerate(names):
        label(224,128+32*i,208,28,value,21,white,lean=True)
    for i,value in enumerate(stage_labels):
        label(440,172+i*32,326,30,value.upper(),21)
        label(882,172+i*32,80,30,f'{i+1:02} / {len(stage_labels):02}',13,steel,True)
    for i,value in enumerate(('DEFAULT','IMPOSSIBLE','NO MELEE ENEMIES')):
        label(440,1070+i*32,436,30,value,21)
    for i,value in enumerate(('OFF','1','2','3','4','5','6','7','8','9')):
        label(0,558+i*32,90,30,value,21,gold)
    for i,value in enumerate(('MODE','STAGE','CPU LIMIT','CPU LEVEL','COLOR')):
        y=558+i*32
        label(94,y,114,30,value,16,steel,align='left')
    for bank in range(2):
        y=888+bank*136
        for i,value in enumerate((('LT / RT','', '', '', 'X / Y'),('M','[   ]','N','L','V'))[bank]):
            if value:key(0,y+i*26,56,value)
            else:dpad(24,y+i*26+5,((0,1),(2,),(3,))[i-1])
        key(65,y,40,'Z' if bank else 'RS')
        label(110,y-4,100,26,'SWITCH FORM',14,steel)
    for i,value in enumerate(('READY TO ADVENTURE','READY TO FIGHT','SPAWN ENEMY','CHOOSE A FIGHTER')):
        label(0,1200+i*46,520,44,value,31,white if i!=3 else steel,lean=True)
    for i,value in enumerate(('START','ENTER')):
        key(540,1200+i*26,62,value)
    for i,value in enumerate(('A','B','CLICK','VIEW','ESC')):
        key(610,1200+i*26,48,value)
    for i,value in enumerate(('PICK UP','PLACE','RECALL','BACK','SWITCH FORM','MOVE','SCROLL')):
        label(662,1196+i*26,135,26,value,13,steel,True,align='left')
    label(800,1196,200,28,'OFF',24,steel)
    for i,value in enumerate(('STICK','MOUSE','WHEEL')):
        key(814,1230+i*26,60,value)

    # Match the angle of the save tabs and bottom banner throughout.
    panel(0,1400,650,50,(38,53,81),(18,27,48),'#506383',9)
    panel(0,1456,320,50,(38,53,81),(18,27,48),'#506383',9)
    panel(0,1512,650,76,(26,36,57),(12,18,34),'#425475',10)
    panel(0,1596,904,46,(249,53,71),(139,5,36),'#ff8493',12,True)
    panel(0,1648,904,46,(64,77,103),(21,30,50),'#76849f',12,True)
    for y in (1596,1648):
        line([(15,y+2),(899,y+2)],(255,255,255,100))
        for i in range(3):
            x=822+16*i
            poly([(x,y+11),(x+9,y+11),(x+18,y+23),(x+9,y+35),(x,y+35),(x+9,y+23)],(255,255,255,110+i*58))
    panel(0,1700,650,220,(31,43,69),(12,17,33),'#425475',10)
    for i in range(2):
        x=680+i*26
        line([(x+15-10*i,1403),(x+5+10*i,1413),(x+15-10*i,1423)],gold,3)
    return im



def sheik_textures(archive):
    # Use the in-game costume materials with the equivalent trophy UVs.
    u=archive.u32
    obj=u(next(v for k,v in archive.public.items() if k.endswith('_Share_joint'))+16)
    textures={}
    while obj:
        tex=u(u(obj+8)+8)
        desc=u(tex+76)
        if u(desc) not in textures:
            start,w,h,fmt=struct.unpack_from('>IHHI',archive.data,desc)
            if fmt==9:start=archive.image(tex).load()
            textures[u(desc)]=(start,w,h,fmt,u(tex+52),u(tex+56))
        obj=u(obj+4)
    return list(textures.values())


def sheik_mesh(archive):
    # The trophy is a single posed mesh under the first five transform joints.
    d=archive.data
    u=archive.u32
    joint=archive.public['ToySeakRModel_TopN_joint']
    for _ in range(5):joint=u(joint+8)
    obj=u(joint+16)
    # Trophy materials in encounter order mapped to PlSk costume materials.
    mapping=(0,1,2,23,3,4,5,6,7,8,9,10,11,12,13,15,16,17,18,19,20,21,22)
    materials={}
    while obj:
        tex=u(u(obj+8)+8)
        image=u(tex+76)
        texture=mapping[materials.setdefault(u(image),len(materials))]
        poly=u(obj+12)
        while poly:
            desc=u(poly+8)
            normal,uv=u(desc+44),u(desc+68)
            indices=struct.Struct('>4H' if u(desc+72)==14 else '>3H')
            cursor=u(poly+16)
            end=cursor+(u(poly+12)&65535)*32
            while cursor<end and d[cursor]:
                op,count=struct.unpack_from('>BH',d,cursor)
                cursor+=3
                verts=[]
                for _ in range(count):
                    pos,n,t=indices.unpack_from(d,cursor)[:3]
                    cursor+=indices.size
                    verts.append(struct.unpack_from('>3h',d,6*pos)+struct.unpack_from('>3h',d,normal+6*n)+struct.unpack_from('>2h',d,uv+4*t))
                if op==0x98:
                    for i in range(count-2):yield texture,verts[i:i+3]
                elif op==0x90:
                    for i in range(0,count,3):yield texture,verts[i:i+3]
                elif op==0x80:
                    for i in range(0,count,4):
                        yield texture,verts[i:i+3]
                        yield texture,[verts[i],verts[i+2],verts[i+3]]
                else:raise ValueError('Unexpected Sheik trophy primitive')
            poly=u(poly+4)
        obj=u(obj+4)


def sheik_view(archive,costume,angle,pitch,size,cx,top,scale):
    textures=sheik_textures(costume)
    cp,sp=math.cos(math.radians(pitch)),math.sin(math.radians(pitch))
    sine,cosine=math.sin(math.radians(angle)),math.cos(math.radians(angle))
    def project(v):
        x,y,z,nx,ny,nz,s,t=v
        # In the portrait view the near thigh hides the far one. Turn the
        # pelvis toward the viewer and bring the stance under the shoulders.
        # Blend through the waist in trophy coordinates, keeping the arms
        # and the roster head crop fixed. Rotate the lighting normals too.
        if y<17700:
            weight=min(1,(17700-y)/4400)
            weight=weight*weight*(3-2*weight)
            turn=math.radians(58)*weight
            c,sn=math.cos(turn),math.sin(turn)
            x,z=1200+(x-1200)*c-(z+1700)*sn,-1700+(x-1200)*sn+(z+1700)*c
            nx,nz=nx*c-nz*sn,nx*sn+nz*c
            lean=math.radians(17)*weight
            c,sn=math.cos(lean),math.sin(lean)
            x,y=1200+(x-1200)*c+(y-15500)*sn,15500-(x-1200)*sn+(y-15500)*c
            nx,ny=nx*c+ny*sn,ny*c-nx*sn
        # GX shorts have 11, 14 and 13 fractional bits respectively.
        forward=z*cosine+x*sine
        facing=nz*cosine+nx*sine
        ny,facing=ny*cp+facing*sp,facing*cp-ny*sp
        y,depth=(y-22000)*cp+forward*sp+22000,forward*cp-(y-22000)*sp
        light=(ny*.55+facing*.8-(nx*cosine-nz*sine)*.24)/16384
        return ((x*cosine-z*sine-cx)*scale,(top-y)*scale,depth,light,s/8192,t/8192)
    return raster_mesh(sheik_mesh(archive),project,size,costume.data,textures)


def shade_wire_pair(pix,depth,w,h,scale):
    # The trophy is unlit and has no vertex normals. Estimate the visible
    # surface slope from the depth buffer without crossing a silhouette.
    step=max(1,w//96)
    def slope(i,offset):
        a=(depth[i+offset]-depth[i])*scale/step
        b=(depth[i]-depth[i-offset])*scale/step
        if abs(a-b)<2:return (a+b)*.5
        return min(4,max(-4,a if abs(a)<abs(b) else b))
    for i,z in enumerate(depth):
        if z==-math.inf:continue
        y,x=divmod(i,w)
        dx=slope(i,step)
        dy=slope(i,step*w)
        length=math.hypot(dx,dy,1)
        key=max(0,(.54*dx+.68*dy+.48)/length)
        gloss=max(0,(.31*dx+.40*dy+.86)/length)**12
        rim=max(0,(-.91*dx-.33*dy+.15)/length)**4
        # Short-range occlusion separates the two bodies and darkens seams.
        occlusion=0
        for off in (-step,step,-step*w,step*w):
            if (depth[i+off]-z)*scale>step*3:occlusion+=.24
            if (depth[i+off*2]-z)*scale>step*5:occlusion+=.10
        light=max(.1,1-occlusion)
        r,g,b,alpha=pix[x,y]
        if alpha<128:
            rgb=(21+101*key,6+29*key,51+163*key)
        elif r==g==b==255:
            rgb=(96+146*key,40+151*key,167+88*key)
        else:
            rgb=(255,15+50*key,42+34*key)
        pix[x,y]=tuple(round(light*(c+gloss*154+rim*k)) for c,k in zip(rgb,(74,114,180)))+(255,)


def raster_mesh(mesh,project,size,data,textures,wire_scale=0,solid_cuff=False):
    w,h=size
    depth=[-float('inf')]*(w*h)
    result=Image.new('RGBA',size)
    pix=result.load()
    for tex,triangle in mesh:
        a,b,c=map(project,triangle)
        x0,y0=a[:2];x1,y1=b[:2];x2,y2=c[:2]
        det=(x1-x0)*(y2-y0)-(x2-x0)*(y1-y0)
        if abs(det)<1e-6:continue
        for y in range(max(0,math.ceil(min(y0,y1,y2))),min(h,1+int(max(y0,y1,y2)))):
            for x in range(max(0,math.ceil(min(x0,x1,x2))),min(w,1+int(max(x0,x1,x2)))):
                q=((x-x0)*(y2-y0)-(x2-x0)*(y-y0))/det
                r=((x1-x0)*(y-y0)-(x-x0)*(y1-y0))/det
                p=1-q-r
                if min(p,q,r)<-1e-7:continue
                z=p*a[2]+q*b[2]+r*c[2]
                if z<=depth[w*y+x]:continue
                light=p*a[3]+q*b[3]+r*c[3]
                u=p*a[4]+q*b[4]+r*c[4]
                v=p*a[5]+q*b[5]+r*c[5]
                red,green,blue,alpha=sheik_sample(data,textures[tex],u,v)
                if wire_scale:
                    pix[x,y]=(red,green,blue,alpha)
                else:
                    if not solid_cuff and alpha<128:continue
                    level=.67+.63*light
                    pix[x,y]=(round(red*level),round(green*level),round(blue*level),255)
                depth[w*y+x]=z
    if wire_scale:shade_wire_pair(pix,depth,w,h,wire_scale)
    return result


def sheik_sample(d,tex,s,t):
    start,w,h,fmt,wrap_s,wrap_t=tex
    x=math.floor(s*w)%w if wrap_s else max(0,min(w-1,int(s*w)))
    y=math.floor(t*h)%h if wrap_t else max(0,min(h-1,int(t*h)))
    if fmt in (8,9):return start[x,y]
    if fmt==6:  # GX RGBA8 tiles store AR and GB in separate 32-byte planes.
        at=start+64*((y//4)*((w+3)//4)+x//4)+2*((y%4)*4+x%4)
        return d[at+1],d[at+32],d[at+33],d[at]
    if fmt is None:return start
    # GX CMPR stores four DXT1 sub-blocks in each 8x8 tile.
    if fmt==14:
        at=start+32*((y//8)*((w+7)//8)+x//8)+8*(2*(y//4%2)+x//4%2)
        c0,c1=struct.unpack_from('>HH',d,at)
        k=d[at+4+y%4]>>(6-2*(x%4))&3
        if k==3 and c0<=c1:return 0,0,0,0
        if k<2:c=c0 if k==0 else c1
        else:
            r,g,b=sheik_rgb(c0);a,e,f=sheik_rgb(c1)
            z=.5 if c0<=c1 else (k-1)/3
            return round(r+(a-r)*z),round(g+(e-g)*z),round(b+(f-b)*z),255
    else:raise ValueError(fmt)
    return *sheik_rgb(c),255


def sheik_rgb(c):
    return (c>>11)*255//31,((c>>5)&63)*255//63,(c&31)*255//31

def sheik_art(files,portraits):
    # Both external IDs in the source CSS point at Zelda. Pose Sheik once
    # per registered costume from the local disc, at 3x for clean edges.
    model=Archive(files[0])
    looks=[]
    for path in files[1:]:
        pose=sheik_view(model,Archive(path),-14,17,(408,564),-5470,27800,408/12500)
        if not looks:
            head=pose.crop((90,53,350,225)).resize((60,40),Image.Resampling.LANCZOS)
        looks.append(pose.resize((136,188),Image.Resampling.LANCZOS))
    if len({im.tobytes() for im in looks})!=len(looks):
        raise ValueError('Duplicate Sheik costume previews')
    # Keep the native silver frame and use the matching roster glyphs.
    tile=portraits[19].copy()
    # Match the other roster tiles: the menu backdrop shows through the frame.
    tile.paste((0,0,0,0),(2,2,62,41))
    # Give the small headshot a soft shadow and deepen the lower folds.
    # Keep the highlights on the hair and the full costume renders intact.
    alpha=head.getchannel('A')
    shadow=alpha.filter(ImageFilter.GaussianBlur(.85)).point(lambda a:round(a*.46))
    tile.paste((0,0,0,255),(2,3,62,41),shadow.crop((0,0,60,38)))
    shade=Image.new('L',head.size)
    shade.putdata([round(34*(y/39)**1.6) for y in range(40) for x in range(60)])
    head.paste((4,7,18,255),(0,0,60,40),shade)
    head.putalpha(alpha)
    tile.alpha_composite(head,(2,2))
    tile.paste((27,3,4,255),(3,42,61,52))
    for src,left,width,x in [(8,5,9,7),(4,48,10,17),(4,16,10,28),(5,52,6,39),(16,7,10,47)]:
        tile.paste(portraits[src].crop((left,42,left+width,52)),(x,42))
    return looks,tile


# Melee's switch screen has a single container option. For separate switches,
# project the five static models from the player's own trophy archives.
CONTAINERS=(('Cupsul',-22,12,34),('Box',32,-23,0),('Baritm',-23,-21,-10),
            ('Egg',12,-12,13),('Kusuda',0,5,0))


def container_icon(archive,yaw,pitch,roll,size=64,hand=False,wire=False):
    u,d=archive.u32,archive.data
    textures=[]
    mesh=[]
    def objects(joint):
        while joint:
            obj=u(joint+16)
            while obj:
                yield obj
                obj=u(obj+4)
            yield from objects(u(joint+8))
            joint=u(joint+12)
    def rotate(x,y,z):
        x,z=x*cy-z*sy,x*sy+z*cy
        y,z=y*cp+z*sp,z*cp-y*sp
        return x*cr+y*sr,y*cr-x*sr,z
    cy,cp,cr=map(math.cos,map(math.radians,(yaw,pitch,roll)))
    sy,sp,sr=map(math.sin,map(math.radians,(yaw,pitch,roll)))
    for obj in objects(next(v for k,v in archive.public.items() if k.endswith('_joint'))):
        material=u(obj+8)
        tex=u(material+8)
        # Hands have overlapping inner/outer cuff meshes. The recessed
        # lining is back-facing in both portrait poses and would z-fight.
        if hand and tex and u(tex+64)==0x230010:continue
        # Some trophy materials lead with a reflection map. Use the diffuse UV layer.
        while size>64 and tex and u(tex+4) and (u(tex+64)&0x1000000):
            tex=u(tex+4)
        if tex:
            start,w,h,fmt=struct.unpack_from('>IHHI',d,u(tex+76))
            if fmt in (8,9):start=archive.image(tex).load()
            textures.append((start,w,h,fmt,u(tex+52),u(tex+56)))
        else:
            mat=u(material+12)
            textures.append((tuple(d[mat+4:mat+8]),1,1,None,0,0))
        poly=u(obj+12)
        while poly:
            desc=u(poly+8)
            indices='>'
            fields=[]
            while u(desc)!=255:
                field,index,_,kind,shift,stride,base=struct.unpack_from('>4IBxHI',d,desc)
                indices+='B' if index==2 else 'H'
                fields.append((field,kind,shift,stride,base))
                desc+=24
            vertex=struct.Struct(indices)
            def point(at):
                uv=(0,0)
                normal=(0,0,1)  # Unlit Wire Frame meshes omit normals.
                for (field,kind,shift,stride,base),index in zip(fields,vertex.unpack_from(d,at)):
                    off=base+stride*index
                    if field==9:pos=rotate(*struct.unpack_from('>3h',d,off))
                    if field in (10,25):
                        normal=rotate(*struct.unpack_from('>3f' if kind==4 else '>3h',d,off))
                    if field==13:
                        uv=tuple(v/(1<<shift) for v in struct.unpack_from('>2B' if kind==0 else '>2h',d,off))
                nx,ny,nz=normal
                light=(-.32*nx+.68*ny+.67*nz)/max(1e-7,math.hypot(nx,ny,nz))
                return (*pos,light,*uv)
            cursor=u(poly+16)
            end=cursor+(u(poly+12)&65535)*32
            while cursor<end and d[cursor]:
                op,count=struct.unpack_from('>BH',d,cursor)
                cursor+=3
                verts=[point(cursor+i*vertex.size) for i in range(count)]
                cursor+=count*vertex.size
                step={0x80:4,0x90:3,0x98:1}[op]
                for i in range(0,count-2,step):
                    mesh.append((len(textures)-1,verts[i:i+3]))
                    if step==4:mesh.append((len(textures)-1,[verts[i],verts[i+2],verts[i+3]]))
            poly=u(poly+4)
    xs,ys=zip(*[v[:2] for _,tri in mesh for v in tri])
    resolution=max(192,size*(3 if wire else 2))
    # Pad both sides for the two-step depth samples in shade_wire_pair.
    margin=2*max(1,resolution//96)+2 if wire else 5
    scale=(resolution-2*margin)/max(max(xs)-min(xs),max(ys)-min(ys))
    cx,cy=(max(xs)+min(xs))/2,(max(ys)+min(ys))/2
    def project(v):
        mid=(resolution-1)*.5
        return mid+(v[0]-cx)*scale,mid-(v[1]-cy)*scale,*v[2:]
    return raster_mesh(mesh,project,(resolution,resolution),d,textures,scale if wire else 0,hand).resize((size,size),Image.Resampling.LANCZOS)


SOUND_TROPHIES=('TyGKoopa.dat','TyZkPair.dat','TyMhandR.dat','TyMHandL.dat')

# ACE's stage-select texture animations have separate portrait and title
# indices. The first two portrait entries are blank and random.
def build_item_sleeves(actors,cache):
    """Render native display-list geometry in a fixed orthographic studio view."""
    import re
    import math
    def sprite(name):
        return Image.open(actors/name).convert('RGBA')
    def render(name,yaw,pitch):
        source=(actors/name/'model.inc.c').read_text()
        if name=='koopa_shell':source=source[source.index('static const Vtx koopa_shell_seg8_vertex_080284A0'):]
        groups={}
        for key,body in re.findall(r'Vtx (\w+)\[\]\s*=\s*\{(.*?)\};',source,re.S):
            vs=[]
            for line in body.splitlines():
                if '{{{' not in line:continue
                v=[int(x,0) for x in re.findall(r'0x[\da-fA-F]+|-?\d+',line)]
                vs.append(v[:3]+[x/32 for x in v[4:6]]+[((x+128)%256-128)/127 for x in v[6:9]])
            groups[key]=vs
        a,b=map(math.radians,(yaw,pitch));c,s=math.cos(a),math.sin(a);d,h=math.cos(b),math.sin(b)
        def rot(x,y,z):return (c*x+s*z,h*s*x-d*y-h*c*z,-d*s*x-h*y+d*c*z)
        axes=list(zip(*(rot(*v[:3]) for vs in groups.values() for v in vs)))
        mid=[(min(axis)+max(axis))/2 for axis in axes]
        N=512;scale=484/max(max(axis)-min(axis) for axis in axes[:2])
        out=Image.new('RGBA',(N,N));depth=[-math.inf]*(N*N)
        for cmd,args in re.findall(r'gsSP(Vertex|2Triangles|1Triangle)\((.*?)\)',source,re.S):
            if cmd=='Vertex':
                key=args.split(',')[0].strip();vs=groups[key].copy()
                vs=[[ (x-m)*scale+N/2 for x,m in zip(rot(*v[:3]),mid)]+v[3:5]+list(rot(*v[5:])) for v in vs]
                tex=None;color=[255,180,12]
                if name=='star':
                    color=[255,209,13]
                    if key.endswith('B920'):tex='star/star_eye.rgba16.png'
                if name=='koopa_shell':
                    color=[245,241,211]
                    if key.endswith('284A0'):tex='koopa_shell/koopa_shell_back.rgba16.png'
                    if key.endswith('28540'):tex='koopa_shell/koopa_shell_front.rgba16.png'
                if name=='capswitch':
                    color=[231,36,28]
                    if key.endswith('2CC8'):tex='capswitch/cap_switch_head.ia16.png'
                    if key.endswith(('2E60','2F60')):tex='capswitch/cap_switch_base.rgba16.png'
                if tex:tex=sprite(tex)
                continue
            ids=[int(x,0) for x in args.split(',') if x.strip()]
            for off in range(0,len(ids),4):
                p,q,r=[vs[i] for i in ids[off:off+3]]
                u,v=q[0]-p[0],q[1]-p[1];w,t=r[0]-p[0],r[1]-p[1];det=u*t-v*w
                if abs(det)<1e-7:continue
                for y in range(int(min(p[1],q[1],r[1])),int(max(p[1],q[1],r[1]))+1):
                    for x in range(int(min(p[0],q[0],r[0])),int(max(p[0],q[0],r[0]))+1):
                        dx,dy=x-p[0],y-p[1];a=(dx*t-dy*w)/det;b=(dy*u-dx*v)/det
                        if a<0 or b<0 or a+b>1:continue
                        z,i,j,l,m,n=[P0+(Q-P0)*a+(S-P0)*b for P0,Q,S in zip(p[2:],q[2:],r[2:])]
                        if key.endswith('2CC8'):z+=2
                        if z<=depth[y*N+x]:continue
                        rgb=color
                        if tex:
                            pixel=tex.getpixel((round(i)%tex.width,round(j)%tex.height))
                            if pixel[3]<=90:continue
                            rgb=pixel[:3]
                        light=max(0,-.39*l-.59*m+.71*n)
                        out.putpixel((x,y),tuple(min(255,int(channel*(.54+.61*light)+38*light**9)) for channel in rgb)+(255,))
                        depth[y*N+x]=z
        return out.resize((192,192),Image.Resampling.LANCZOS)
    atlas=Image.new('RGBA',(192,192*7))
    coin=sprite('coin/coin_front.ia16.png')
    icons=[Image.new('RGBA',coin.size,c) for c in ['#ffdc16','#ff3330']]
    from PIL import ImageChops
    icons=[ImageChops.multiply(icon,coin) for icon in icons]
    icons.append(sprite('mushroom_1up/1-up_mushroom.rgba16.png').resize((192,192),Image.Resampling.LANCZOS))
    for name,yaw,pitch in [('star',-16,5),('capswitch',-18,-22),('bowser_key',-17,-14),('koopa_shell',-35,-30)]:
        icons.append(render(name,yaw,pitch))
    for i,im in enumerate(icons):
        atlas.paste(ImageOps.pad(im,(192,192),method=Image.Resampling.LANCZOS),(0,192*i))
    (cache/'sound-items.bin').write_bytes(atlas.tobytes())

def build_sound_stages(assets,cache):
    path=assets/'MnSlMap.usd'
    if not path.exists():return
    a=Archive(path)
    if a.public.get('mexMapData')!=0x11a584:return
    u=a.u32
    sheet=Image.new('RGBA',(288,56*63))
    for j in list(range(29))+[30,32,34,36,38,40,42,48,*range(52,60),61]:
        i=j+(2 if j<29 else 1)
        icon=a.image_desc(u(0x11a9ac+4*i),u(0x11b090+4*i))
        desc=u(0x11e0ac+4*j)
        if icon.size==(48,48):icon=ImageOps.pad(icon,(64,56),color=(0,0,0,0))
        if icon.size!=(64,56) or struct.unpack_from('>HHI',a.data,desc+4)!=(224,56,0):continue
        sheet.paste(icon,(0,56*j))
        # GX I4 title masks, two pixels per byte in 8x8 tiles.
        start=u(desc)
        for y in range(56):
            for x in range(224):
                v=a.data[start+32*(y//8*28+x//8)+4*(y%8)+x%8//2]
                split=17 if j in (12,13,27) else 18
                color=(255,209,12) if y<split else (255,255,255)
                sheet.putpixel((64+x,j*56+y),(*color,17*(v&15 if x%2 else v>>4)))
    (cache/'sound-stages.bin').write_bytes(sheet.tobytes())

def build_sound_portraits(assets,cache):
    # The announcer also calls fighters without selectable character slots.
    if not all((assets/name).is_file() for name in SOUND_TROPHIES):return
    sheet=bytearray()
    for name in SOUND_TROPHIES:
        wire=name==SOUND_TROPHIES[1]
        angles=(73,14,43.5) if wire else (0,0,0)
        icon=container_icon(Archive(assets/name),*angles,size=384,hand=name in SOUND_TROPHIES[2:],wire=wire)
        sheet.extend(icon.tobytes())
    (cache/'sound-portraits.bin').write_bytes(sheet)

def build_royale_icons(assets,cache):
    """Read the native item switch artwork from the local menu archive."""
    path=assets/'MnMaAll.usd'
    if not path.is_file():return
    raw=path.read_bytes()
    archive=Archive(path)
    _,size,count=struct.unpack_from('>3I',raw)
    offsets=set()
    for field in struct.unpack_from('>'+str(count)+'I',raw,32+size):
        if field+12>size:continue
        start,w,h,fmt=struct.unpack_from('>IHHI',archive.data,field)
        if (w,h,fmt)==(64,64,14) and start%32==0 and start+2048<=size:
            offsets.add(start)
    if len(offsets)!=34:return
    sheet=bytearray(512*320*4)
    for i,start in enumerate(sorted(offsets)):
        tex=(start,64,64,14,0,0)
        for y in range(64):
            pos=((i//8*64+y)*512+i%8*64)*4
            sheet[pos:pos+256]=bytes(c for x in range(64) for c in sheik_sample(archive.data,tex,x/64,y/64))
    for i,(name,*angles) in enumerate(CONTAINERS,34):
        path=assets/('Ty'+name+'.dat')
        if path.is_file():
            rgba=container_icon(Archive(path),*angles).tobytes()
            for y in range(64):
                pos=((i//8*64+y)*512+i%8*64)*4
                sheet[pos:pos+256]=rgba[256*y:256*(y+1)]
    cache.mkdir(exist_ok=True,parents=True)
    (cache/'royale-icons.bin').write_bytes(sheet)


def build(course_enemies=False):
    assets=ROOT/'work/melee-embedded/assets';cache=ROOT/('work/melee-selection-course' if course_enemies else 'work/melee-selection');cache.mkdir(exist_ok=True)
    abi=ROOT/'work/melee-embedded/abi/src'
    # Read the frozen runtime's registered variant counts, rather than guessing
    # from the number of costume files (some share archives).
    table=(abi/'melee/ft/ftdata.c').read_text().split('CostumeListsForeachCharacter[Ft_Kind_Max] = {',1)[1].split('};',1)[0]
    arrays=re.findall(r'\{ (\w+_CostumeList),',table)
    declarations='\n'.join(f.read_text() for f in (abi/'melee/ft/kinds').rglob('*.h'))
    counts={k:int(re.search(r'\b'+name+r'\[(\d+)\]',declarations)[1]) for k,name in enumerate(arrays) if re.search(r'\b'+name+r'\[(\d+)\]',declarations)}
    added=(abi/'pc/m3d_roster_tables.inc').read_text()
    counts.update({int(k):int(n) for k,n in re.findall(r'CostumeListsForeachCharacter\[(\d+)\].numCostumes=(\d+)',added)})
    sources=[assets/'MnSlChr.usd',assets/'MxDt.dat',Path(__file__),HERE/'native_lineup.py',HERE/'campaign.json',HERE.parent/'branding/Super Melee 64.png',assets/'MnSlChr.dat',assets/'audio/menu02.hps',assets/'audio/main.ssm',assets/'audio/smash2.sem']
    sheik_files=[assets/'TySeakR.dat']+[assets/('PlSk'+code+'.dat') for code in ('Nr','Re','Bu','Gr','Wh')]
    sources.extend(sheik_files)
    if (assets/'MnMaAll.usd').is_file():sources.append(assets/'MnMaAll.usd')
    sources.extend(p for name,*_ in CONTAINERS if (p:=assets/('Ty'+name+'.dat')).is_file())
    sources.extend(assets/name for name in SOUND_TROPHIES if (assets/name).is_file())
    if (assets/'MnSlMap.usd').exists():sources.append(assets/'MnSlMap.usd')
    digest=hashlib.sha256(bytes([course_enemies])+json.dumps(counts,sort_keys=True).encode()+b''.join(p.read_bytes() for p in sources)).hexdigest()
    manifest=cache/'art.json';output=cache/'selection.bin'
    cached=manifest.exists() and output.exists() and json.loads(manifest.read_text()).get('sha256')==digest
    actors=ROOT/'work/sm64ex-source/actors'
    if (actors/"coin/coin_front.ia16.png").exists() and not (cache/'sound-items.bin').exists():build_item_sleeves(actors,cache)
    if not cached or not (cache/'sound-stages.bin').exists():build_sound_stages(assets,cache)
    if not cached or not (cache/'sound-portraits.bin').exists():build_sound_portraits(assets,cache)
    if course_enemies:
        from royale_previews import install_stage_photos
        install_stage_photos(HERE.parent/'branding',cache)
    if not cached or not (cache/'royale-icons.bin').exists():build_royale_icons(assets,cache)
    if cached:
        from build_castle_menu_art import build as build_castle
        build_castle(ROOT,cache,json.loads(manifest.read_text())['characters']);return output
    css=Archive(sources[0]);mex=Archive(sources[1]);root=css.u32(css.public['mexSelectChr']);j=css.u32(root+8)
    table=mex.public['mexData'];menu=mex.u32(table+4);fighter=mex.u32(table+8)
    icons=mex.u32(menu+4)+220;ids=mex.u32(fighter+12);portraits=[];characters=[]
    for i in range(32):
        o=css.u32(j+16);portrait=None
        while o:
            mat=css.u32(o+8);t=css.u32(mat+8) if mat else 0
            while t:
                image=css.u32(t+76)
                if image and css.u32(image+8)==9:portrait=css.image(t)
                t=css.u32(t+4)
            o=css.u32(o+4)
        external=mex.data[icons+i*28+1];kind=mex.data[ids+external*3];kind+=6 if kind>=27 else 0
        row=next(row for row in PLAYERS if row[2]==kind)
        portrait=readable_portrait(portrait,row[0])
        portraits.append(portrait);characters.append(row)
        j=css.u32(j+12)
    # The native m-ex MatAnim maps external + costume*stride frames to shared
    # CI8 image/palette entries. Read its constant U8 keyframes, as Melee does.
    mex_css=css.public['mexSelectChr'];stride=css.u32(mex_css+16)
    texanim=css.u32(css.u32(mex_css+12)+8);anim=css.u32(texanim+8)
    fobj=css.u32(anim+8);length=css.u32(fobj+4);data=css.data[css.u32(fobj+16):css.u32(fobj+16)+length]
    assert css.data[fobj+12:fobj+15]==bytes((1,128,128))
    at=0;frames=[]
    while at<len(data):
        byte=data[at];at+=1;assert byte&15==1
        packed=((byte>>4)&7)+1;shift=3
        while byte&128:
            byte=data[at];at+=1;packed+=(byte&127)<<shift;shift+=7
        for _ in range(packed):
            value=data[at];at+=1;wait=0;shift=0
            while True:
                byte=data[at];at+=1;wait|=(byte&127)<<shift;shift+=7
                if not byte&128:break
            frames.extend([value]*wait)
    images=css.u32(texanim+12);palettes=css.u32(texanim+16)
    if characters[19][0]!='zelda' or counts[19]!=counts[7] or counts[7]!=len(sheik_files)-1:
        raise ValueError('Unexpected Zelda / Sheik roster or costume order')
    sheik_looks,sheik_tile=sheik_art(sheik_files,portraits)
    large=Image.new('RGBA',(7*136,33*188));preview_ids=[]
    for row,character in enumerate(characters+[next(r for r in PLAYERS if r[0]=='sheik')]):
        name,external,kind=character
        native_external=external-8 if external>=34 else external
        for costume in range(counts[kind]):
            if name=='sheik':
                large.paste(sheik_looks[costume],(costume*136,row*188))
                preview_ids.append((name,costume,sheik_files[1+costume].stem))
                continue
            image=frames[native_external+costume*stride]
            portrait=css.image_desc(css.u32(images+image*4),css.u32(palettes+image*4))
            assert portrait.size==(136,188)
            portrait=readable_portrait(portrait,name,boxed=True)
            large.alpha_composite(portrait,(costume*136,row*188));preview_ids.append((name,costume,image))
    # The original CSS shares Zelda's cell with Sheik. Keep that native toggle.
    names={'dk':'DONKEY KONG','diddy':'DIDDY KONG','falcon':'CAPTAIN FALCON','gamewatch':'MR. GAME & WATCH','iceclimbers':'ICE CLIMBERS','drmario':'DR. MARIO','younglink':'YOUNG LINK','dedede':'KING DEDEDE'}
    def font(size):
        for path in ('/System/Library/Fonts/Supplemental/Arial Bold Italic.ttf','C:/Windows/Fonts/arialbi.ttf','/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf'):
            if Path(path).is_file():return ImageFont.truetype(path,size)
        return ImageFont.load_default(size=size)
    W,H=960,720;bg=Image.new('RGBA',(W,H));d=ImageDraw.Draw(bg)
    bg.alpha_composite(ImageOps.contain(Image.open(sources[5]),(275,95),Image.Resampling.LANCZOS),(28,4));d=ImageDraw.Draw(bg)
    regions=[]
    for i,portrait in enumerate(portraits):
        row=i//11;col=i%11;x=40+col*80+(40 if row==2 else 0);y=125+row*76
        bg.alpha_composite(portrait.resize((80,70),Image.Resampling.LANCZOS),(x,y));regions.append((x,y,80,70))
    # Sprite atlas: selected portraits/name cards and the four CPU settings.
    atlas=Image.new('RGBA',(512,4096));ad=ImageDraw.Draw(atlas)
    for i,(portrait,row) in enumerate(zip(portraits,characters)):
        name=names.get(row[0],row[0].upper());y=i*48
        atlas.alpha_composite(portrait.resize((46,40),Image.Resampling.LANCZOS),(0,y));ad.text((56,y+7),name,font=font(24 if len(name)<17 else 20),fill='white')
    ad.text((56,32*48+7),'SHEIK',font=font(24),fill='white');atlas.alpha_composite(sheik_tile.resize((46,40)),(0,32*48))
    atlas.paste(sheik_tile.resize((80,70),Image.Resampling.LANCZOS),(0,3900))
    ad.text((0,1590),'Story-style duels, weaker teams, and waves.',font=font(20),fill=(220,226,240))
    ad.text((0,1628),'Yoshi outside; Peach guards the castle interior.',font=font(19),fill=(220,226,240))
    ad.text((0,1710),'Opening: Yoshi + Peach + Bowser.',font=font(19),fill=(255,218,158))
    ad.text((0,1748),'Level 9; one Peach inside the castle.',font=font(20),fill=(255,218,158))
    ad.text((0,1880),'OFF',font=font(35),fill=(157,170,194))
    ad.text((0,1928),'Click to add CPU',font=font(19),fill=(177,190,212))
    for i,text in enumerate(('UNLOCKED','CONTINUE','NEW PLAYTHROUGH','RECORD: OFF','RECORD: ON')):
        ad.text((0,2000+i*32),text,font=font(21),fill=(255,236,184) if i<3 else (255,170,170))
    ad.text((0,3660),'CPU / LEVEL 9',font=font(18),fill='white')
    ad.text((0,3690),'SPAWN ENEMY',font=font(28),fill=(255,236,184))
    ad.text((0,3600),'STAGE PROGRESS',font=font(21),fill=(255,236,184))
    for i,label in enumerate(('READY TO FIGHT','',
        'START: confirm   A: place / pick up   B: recall   VIEW: back','',
        'COSTUME','<','>')):
        ad.text((0,2160+i*40),label,font=font(13 if i==2 else 19 if i else 28),fill=(255,236,184))
    for i in range(32):
        ad.text(((i%8)*60,2480+(i//8)*32),str(i+1),font=font(23),fill='white')
    plan=json.loads((HERE/'campaign.json').read_text())
    labels=['CASTLE START']+[stage['name'] for stage in plan['stages']]
    for i,label in enumerate(labels):
        size=23
        while ad.textbbox((0,0),label,font=font(size))[2]>506:size-=1
        ad.text((0,2688+i*32),label,font=font(size),fill=(255,236,184))
    hands,label=native_cursor_images(Archive(sources[6]))
    for i,hand in enumerate(hands):atlas.paste(hand,(i*80,3760))
    atlas.paste(label,(240,3760))
    atlas.paste(native_token_image(Archive(sources[6])),(300,3760))
    with output.open('wb') as f:
        f.write(struct.pack('<4s5I',b'SSC5',W,H,512,4096,32))
        for row,rect in zip(characters,regions):f.write(struct.pack('<7I24s',row[1],*rect,row[2],counts[row[2]],row[0].encode().ljust(24,b'\0')))
        f.write(bg.tobytes());f.write(atlas.tobytes());f.write(large.tobytes())
        ui=original_menu_ui([names.get(row[0],row[0].upper()) for row in characters]+['SHEIK'],labels)
        f.write(struct.pack('<4sII',b'SUI2',ui.width,ui.height));f.write(ui.tobytes())
        menu_audio,audio_info=original_menu_audio(assets);f.write(menu_audio)
    (cache/'menu-audio.json').write_text(json.dumps(audio_info,indent=2)+'\n')
    manifest.write_text(json.dumps(dict(sha256=digest,portraits=32,forms=33,source='Locally installed native Akaneia CSS CI8 art',cursor_source='Original Melee MnSlChr.dat hand states and player label',characters=characters,costume_counts=counts,native_costume_portraits=preview_ids),indent=2)+'\n')
    ui.save(cache/'original-menu-ui.png');bg.save(cache/'preview.png');large.save(cache/'costume-portraits.png')
    from build_castle_menu_art import build as build_castle
    build_castle(ROOT,cache,characters);return output
if __name__=='__main__':print(build())
