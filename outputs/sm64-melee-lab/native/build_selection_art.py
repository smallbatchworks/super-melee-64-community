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
        if fmt!=9:raise ValueError('Expected native CI8 CSS portrait')
        pal,kind=struct.unpack_from('>II',d,tl);n=struct.unpack_from('>H',d,tl+12)[0]
        colors=[]
        for k in range(n):
            v=struct.unpack_from('>H',d,pal+2*k)[0]
            if kind==2:c=(((v>>10)&31)*255//31,((v>>5)&31)*255//31,(v&31)*255//31,255) if v&32768 else (((v>>8)&15)*17,((v>>4)&15)*17,(v&15)*17,((v>>12)&7)*255//7)
            elif kind==1:c=((v>>11)*255//31,((v>>5)&63)*255//63,(v&31)*255//31,255)
            else:c=(v&255,)*3+(v>>8,)
            colors.append(c)
        pixels=[(0,0,0,0)]*(w*h)
        for by in range(0,h,4):
            for bx in range(0,w,8):
                for y in range(4):
                    for x in range(8):
                        if bx+x<w and by+y<h:pixels[(by+y)*w+bx+x]=colors[d[at+y*8+x]]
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
    """Original Super Melee 64 interface artwork; no borrowed menu sprites.

    Two pixels per logical UI unit keeps type crisp at 4K. Character portraits,
    the approved glove and puck remain in their separate original textures.
    """
    scale=2;im=Image.new('RGBA',(2048,4096));d=ImageDraw.Draw(im)
    gold=(174,187,201);white=(226,234,243);muted=(158,171,187);cyan=(151,174,191)
    def face(size,body=False):
        return menu_face(size,body,scale)
    def text(x,y,label,size=22,color=white,width=None,body=False):
        body=body or size<=13
        f=face(size,body)
        if width:
            while d.textbbox((0,0),label,font=f)[2]>width*scale and size>9:size-=.5;f=face(size,body)
        x=round(x*scale);y=round(y*scale)
        # Tight optical top alignment; dark edge stays outside the glyph fill.
        box=d.textbbox((0,0),label,font=f);y-=box[1]
        d.text((x+scale,y+scale),label,font=f,fill=(0,0,0,180),stroke_width=0 if body else scale,stroke_fill=(0,0,0,150))
        d.text((x,y),label,font=f,fill=color,stroke_width=0 if body else max(1,round(scale*.5)),stroke_fill=(0,0,0,240))
    def line(points,fill,width=1):d.line([(round(x*scale),round(y*scale)) for x,y in points],fill=fill,width=round(width*scale),joint='curve')
    def chip(x,y,label,width=36):
        box=(round(x*scale),round(y*scale),round((x+width)*scale),round((y+17)*scale))
        d.rounded_rectangle(box,radius=4*scale,fill=(24,37,55),outline=(100,115,132),width=scale)
        f=face(11);bb=d.textbbox((0,0),label,font=f);text(x+(width-(bb[2]-bb[0])/scale)/2,y+3,label,11,white)
    def icon(x,y,kind):
        if kind=='save':
            line([(x,y+2),(x+13,y+2),(x+16,y+5),(x+16,y+17),(x,y+17),(x,y+2)],cyan,1.4);line([(x+4,y+2),(x+4,y+8),(x+11,y+8),(x+11,y+2)],cyan,1.2);line([(x+4,y+13),(x+12,y+13)],white)
        elif kind=='star':
            points=[(x+9,y),(x+12,y+6),(x+19,y+7),(x+14,y+12),(x+15,y+19),(x+9,y+16),(x+3,y+19),(x+4,y+12),(x-1,y+7),(x+6,y+6),(x+9,y)];line(points,gold,1.4)
        elif kind=='record':d.ellipse((x*scale,(y+2)*scale,(x+14)*scale,(y+16)*scale),outline=gold,width=2*scale)
    def wordmark(x,y,w,h,label,size,accent=gold):
        # Original slanted, metallic lettering with an ink extrusion and keyline.
        f=face(size)
        while d.textbbox((0,0),label,font=f)[2]>(w-24)*scale:size-=.5;f=face(size)
        mask=Image.new('L',(round(w*scale),round(h*scale)));md=ImageDraw.Draw(mask)
        box=md.textbbox((0,0),label,font=f);tx=(w*scale-box[2])//2;ty=(h*scale-(box[3]-box[1]))//2-box[1]-scale
        md.text((tx,ty),label,font=f,fill=255)
        mask=mask.transform(mask.size,Image.Transform.AFFINE,(1,.12,-h*scale*.06,0,1,0),resample=Image.Resampling.BICUBIC)
        edge=mask.filter(ImageFilter.MaxFilter(3));outline=mask.filter(ImageFilter.MaxFilter(9))
        tile=Image.new('RGBA',mask.size)
        shadow=Image.new('RGBA',mask.size,(0,0,0,0));shadow.putalpha(outline.point(lambda v:v*210//255));tile.alpha_composite(shadow,(scale,2*scale))
        black=Image.new('RGBA',mask.size,(0,0,0,0));black.putalpha(outline);tile.alpha_composite(black)
        rim=Image.new('RGBA',mask.size,(*accent,0));rim.putalpha(edge);tile.alpha_composite(rim)
        ink=Image.new('RGBA',mask.size,(0,0,0,0));idraw=ImageDraw.Draw(ink)
        for yy in range(mask.height):
            t=yy/max(1,mask.height-1);rgb=tuple(round((226 if k<2 else 236)*(1-t)+accent[k]*t) for k in range(3));idraw.line((0,yy,mask.width,yy),fill=rgb+(255,))
        ink.putalpha(mask);tile.alpha_composite(ink);im.alpha_composite(tile,(round(x*scale),round(y*scale)))
    def header_graphic():
        x,y=512,640
        line([(x+2,y+7),(x+12,y+1),(x+21,y+7),(x+12,y+13),(x+2,y+7)],gold,1.5)
        line([(x+12,y+1),(x+12,y+13)],gold,1)
        line([(x+32,y+12),(x+105,y+12),(x+112,y+15),(x+417,y+15)],(135,69,57),1)
        text(x+32,y,'SUPER MELEE 64  /  CHARACTER SELECT',12,muted,body=True)
        for k in range(3):
            q=x+26+k*9;d.polygon([(int(q*scale),int((y+23)*scale)),(int((q+4)*scale),int((y+23)*scale)),(int((q-3)*scale),int((y+46)*scale)),(int((q-7)*scale),int((y+46)*scale))],fill=(122,30,46,190))
        wordmark(x+22,y+15,398,40,'SELECT YOUR FIGHTER',30)
        caption='BUILD YOUR OWN ADVENTURE';cw=d.textbbox((0,0),caption,font=face(14,True))[2]/scale
        text(512+(430-cw)/2,706,caption,14,gold,body=True)
        line([(x+6,714),(x+70,714)],(101,126,150),1);line([(x+358,714),(x+406,714),(x+418,704)],(101,126,150),1)
    # Source rectangles use logical coordinates in a 1024x2048 atlas.
    for i,label in enumerate(('UNLOCKED','CONTINUE','NEW PLAYTHROUGH','RECORD: OFF','RECORD: ON','STAGE PROGRESS')):text(0,i*32,label,16,gold if i<3 or i==5 else white,width=148 if i<3 or i==5 else 180)
    text(0,220,'ADVENTURE MODE',26,gold)
    for i,label in enumerate(('DEFAULT','IMPOSSIBLE','NO MELEE ENEMIES')):text(0,256+i*32,label,18,white,width=196)
    for i,label in enumerate(stage_labels):
        # A glyph's outline can extend above its nominal text origin. Render
        # each stage label separately so it never contaminates the prior row.
        tile=Image.new('RGBA',(512*scale,24*scale));td=ImageDraw.Draw(tile);size=20;f=face(size)
        while td.textbbox((0,0),label,font=f)[2]>506*scale:size-=.5;f=face(size)
        bb=td.textbbox((0,0),label,font=f);ty=2*scale-bb[1]
        td.text((scale,ty+scale),label,font=f,fill=(0,0,0,180),stroke_width=scale,stroke_fill=(0,0,0,150))
        td.text((0,ty),label,font=f,fill=white,stroke_width=scale//2,stroke_fill=(0,0,0,240))
        tile.paste((0,0,0,0),(0,22*scale,512*scale,24*scale))
        im.alpha_composite(tile,(0,(400+i*24)*scale))
    text(700,500,'P1 / YOU',18,white)
    for i in range(1,4):text(700,500+i*26,f'CPU {i} / LEVEL 9',18,white)
    text(0,1190,'OFF',29,muted);text(90,1190,'ADD FIGHTER',18,muted)
    # Separate padded name tiles: linear filtering cannot sample the next
    # fighter's glyphs at the bottom of this label.
    for i,label in enumerate(names):
        text(802,1026+i*30,label,19,white,width=196)
        im.paste((0,0,0,0),(800*scale,(1026+i*30+22)*scale,1000*scale,(1026+i*30+28)*scale))
    # Wide, original action-bar typography and a separate small caption.
    action='READY TO ADVENTURE';action_font=face(32);action_width=d.textbbox((0,0),action,font=action_font)[2]/scale
    text((580-action_width)/2,184,action,32,white,width=575)
    text(610,184,'ADVENTURE',10,gold);text(610,201,'SUPER MELEE 64',11,white)
    text(0,352,'SELECT YOUR FIGHTER',27,white,width=390)
    text(0,385,'BUILD YOUR OWN ADVENTURE',11,muted)
    # Controller cues are drawn from geometric key caps, not console art.
    for x,label,caption in [(0,'LB / RB','SAVE'),(200,'LT / RT','MODE'),(400,'X / Y','COLOR')]:
        chip(x,1168,label,64);text(x+76,1170,caption,12,muted)
    for x,label,caption in [(0,'D-PAD','STAGE'),(200,'VIEW','RECORD'),(400,'RS','ZELDA / SHEIK')]:
        chip(x,1220,label,64);text(x+76,1222,caption,12,muted)
    for column,(label,width,caption) in enumerate([('START',64,'BEGIN'),('A',28,'PLACE / PICK UP'),('B',28,'RECALL')]):
        cap_width=d.textbbox((0,0),caption,font=face(12,True))[2]/scale
        x=column*200+(200-width-9-cap_width)/2
        chip(x,1124,label,width);text(x+width+9,1126,caption,12,muted)
    # Header utility titles and original icon geometry.
    text(700,0,'SAVE',12,muted);icon(700,30,'save');icon(733,30,'star');icon(768,30,'record')
    icon(800,30,'record')
    d.ellipse((803.5*scale,35.5*scale,810.5*scale,42.5*scale),fill=(210,46,61))
    text(700,70,'READY TO FIGHT',25,white,width=300)
    text(700,110,'SPAWN ENEMY',25,white,width=300)
    label='START: CONFIRM    VIEW: BACK';lw=d.textbbox((0,0),label,font=face(12,True))[2]/scale;text(512+(480-lw)/2,352,label,12,muted,width=480)
    label='X / Y: COLOR     RS: ZELDA / SHEIK';lw=d.textbbox((0,0),label,font=face(12,True))[2]/scale;text(512+(480-lw)/2,377,label,12,muted,width=480)
    # Original display treatments share a cut-line/compass language.
    im.paste((0,0,0,0),(0,184*scale,580*scale,219*scale))
    wordmark(0,184,580,35,'READY TO ADVENTURE',30)
    im.paste((0,0,0,0),(700*scale,70*scale,1000*scale,140*scale))
    wordmark(700,70,300,30,'READY TO FIGHT',24)
    wordmark(700,110,300,30,'SPAWN ENEMY',24)
    header_graphic()
    wordmark(512,736,430,32,'ADVENTURE MODE',25)
    text(700,850,'CHARACTER / COSTUME',23,gold,width=300)
    qb=d.textbbox((0,0),'QUIT',font=face(20))
    text(800+(60-(qb[2]-qb[0])/scale)/2,920+(24-(qb[3]-qb[1])/scale)/2,'QUIT',20,white,width=60)
    # Combined save badge: the icon and optical text center share one baseline.
    icon(512,801,'save');text(535,806,'SAVE',12,muted)
    # Original 64 route badge replaces the small plain action-bar caption.
    im.paste((0,0,0,0),(610*scale,184*scale,740*scale,216*scale))
    line([(612,190),(626,184),(641,190),(641,208),(626,215),(612,208),(612,190)],gold,1.4)
    text(618,192,'64',16,white)
    badge_label='ADVENTURE';badge_width=d.textbbox((0,0),badge_label,font=face(11,True))[2]/scale
    text(650+(72-badge_width)/2,196,badge_label,11,gold);line([(650,209),(722,209),(731,200)],gold,1)
    # CPU controls occupy their own right-column atlas tiles.
    for i in range(4):
        label='CPUs: OFF' if i==0 else f'CPUs: {i} MAX'
        text(522,1322+i*28,label,17,white,width=160);chip(699,1323+i*28,'D-UP',44)
    for i in range(9):
        text(522,1452+i*28,f'CPU LEVEL: {i+1}',17,white,width=160);chip(699,1453+i*28,'D-DN',44)
    # Neighbouring icon strokes may cross their nominal atlas origin by a
    # fraction of a pixel. Keep the stage-column sampling gutters empty.
    for i in range(len(stage_labels)):
        y=400+i*24
        im.paste((0,0,0,0),(0,(y+22)*scale,512*scale,(y+24)*scale))
    im.paste((0,0,0,0),(510*scale,400*scale,512*scale,(400+len(stage_labels)*24)*scale))
    return im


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
    digest=hashlib.sha256(bytes([course_enemies])+json.dumps(counts,sort_keys=True).encode()+b''.join(p.read_bytes() for p in sources)).hexdigest()
    manifest=cache/'art.json';output=cache/'selection.bin'
    if manifest.exists() and output.exists() and json.loads(manifest.read_text()).get('sha256')==digest:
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
    large=Image.new('RGBA',(7*136,33*188));preview_ids=[]
    for row,character in enumerate(characters+[next(r for r in PLAYERS if r[0]=='sheik')]):
        name,external,kind=character
        native_external=external-8 if external>=34 else external
        for costume in range(counts[kind]):
            image=frames[native_external+costume*stride]
            portrait=css.image_desc(css.u32(images+image*4),css.u32(palettes+image*4))
            assert portrait.size==(136,188)
            portrait=readable_portrait(portrait,name,boxed=True)
            large.alpha_composite(portrait,(costume*136,row*188));preview_ids.append((name,costume,image))
    # The original CSS shares Zelda's cell with Sheik. Keep that native toggle.
    names={'dk':'DONKEY KONG','falcon':'CAPTAIN FALCON','gamewatch':'MR. GAME & WATCH','iceclimbers':'ICE CLIMBERS','drmario':'DR. MARIO','younglink':'YOUNG LINK','dedede':'KING DEDEDE'}
    def font(size):
        for path in ('/System/Library/Fonts/Supplemental/Arial Bold Italic.ttf','C:/Windows/Fonts/arialbi.ttf','/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf'):
            if Path(path).is_file():return ImageFont.truetype(path,size)
        return ImageFont.load_default(size=size)
    W,H=960,720;bg=Image.new('RGBA',(W,H));d=ImageDraw.Draw(bg)
    # Foreground only. The runtime draws this same background continuously
    # over the whole display, so wide/tall screens have no seams or stretch.
    # Header bottom meets the emblem crossbar at y=15+275*(.34-.09)=83.75.
    # Ending at y=100 split that stripe and left a visible step at the slant.
    # Supersampled outer silhouette; preserve all inner artwork positions.
    header=Image.new('RGBA',(W*4,100*4));hd=ImageDraw.Draw(header)
    hd.rounded_rectangle((0,8*4,712*4,84*4),radius=14*4,fill=(4,5,10))
    bg.alpha_composite(header.resize((W,100),Image.Resampling.LANCZOS))
    bg.alpha_composite(ImageOps.contain(Image.open(sources[5]),(275,95),Image.Resampling.LANCZOS),(28,4));d=ImageDraw.Draw(bg)
    d.text((40,105),'SAVE',font=font(12),fill=(201,207,219))
    regions=[]
    for i,portrait in enumerate(portraits):
        row=i//11;col=i%11;x=40+col*80+(40 if row==2 else 0);y=125+row*76
        bg.alpha_composite(portrait.resize((80,70),Image.Resampling.LANCZOS),(x,y));regions.append((x,y,80,70))
    d=ImageDraw.Draw(bg);d.line((35,367,925,367),fill=(156,163,181),width=2)
    d.text((40,382),'CHOOSE YOUR FIGHTERS',font=font(23),fill='white')
    d.text((40,415),'Tab / player card: slot    Stick: hand    A: place / pick up    B: recall',font=font(14),fill=(183,191,211))
    colors=[(206,43,49),(61,113,191),(194,151,42),(52,145,100)]
    for slot,color in enumerate(colors):
        x=40+slot*226
        d.rectangle((x,450,x+212,604),fill=tuple(v//4 for v in color),outline=color,width=2)
        d.polygon([(x,450),(x+212,450),(x+195,475),(x,475)],fill=color)
        d.text((x+10,452),'P1 / YOU' if slot==0 else f'CPU {slot} / LEVEL 9',font=font(16),fill='white')
    d.text((40,612),'Enemy count: C or click',font=font(13),fill=(187,198,220))
    for count in range(4):
        x=284+count*44;d.rectangle((x,609,x+36,633),outline=(112,128,154),width=1)
        d.text((x+12,610),str(count),font=font(17),fill='white')
    d.text((495,614),'Click a player card to choose their fighter',font=font(13),fill=(187,198,220))
    d.polygon([(28,646),(931,646),(915,690),(44,690)],fill=(173,24,34),outline=(249,206,92),width=3)
    d.text((264,649),'READY TO ADVENTURE',font=font(31),fill=(255,236,184))
    d.text((160,696),'ENTER / START: BEGIN    A: PLACE / PICK UP    B: RECALL',font=font(13),fill=(201,207,219))
    if course_enemies:
        d.rectangle((30,375,935,440),fill=(16,20,30))
        d.text((40,382),'CHOOSE YOUR FIGHTER',font=font(23),fill='white')
        d.text((40,415),'Stick: hand    X/Y: color    RS: Zelda / Sheik',font=font(14),fill=(183,191,211))
        d.rectangle((270,448,930,640),fill=(16,20,30))
        d.text((290,457),'ADVENTURE MODE',font=font(25),fill=(246,216,147))
        for x,label,width in ((290,'DEFAULT',160),(466,'IMPOSSIBLE',180),(662,'NO MELEE ENEMIES',224)):
            d.rounded_rectangle((x,492,x+width,524),radius=3,fill=(38,46,64),outline=(139,150,173),width=1)
            d.text((x+12,495),label,font=font(18),fill='white')
        d.rectangle((32,609,935,639),fill=(16,20,30))
        d.text((290,609),'LB/RB: SAVE    LT/RT: MODE    X/Y: COLOR',font=font(13),fill=(187,198,220))
        d.text((290,627),'D-PAD L/R: STAGE    VIEW: RECORD    RS: ZELDA/SHEIK',font=font(12),fill=(187,198,220))
        
    # Sprite atlas: selected portraits/name cards and the four CPU settings.
    atlas=Image.new('RGBA',(512,4096));ad=ImageDraw.Draw(atlas)
    for i,(portrait,row) in enumerate(zip(portraits,characters)):
        name=names.get(row[0],row[0].upper());y=i*48
        atlas.alpha_composite(portrait.resize((46,40),Image.Resampling.LANCZOS),(0,y));ad.text((56,y+7),name,font=font(24 if len(name)<17 else 20),fill='white')
    ad.text((56,32*48+7),'SHEIK',font=font(24),fill='white');atlas.alpha_composite(portraits[19].resize((46,40)),(0,32*48))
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
    # Both startup and in-game selectors expose costumes using the same control.
    d=ImageDraw.Draw(bg)
    d.rectangle((34,436,925,447),fill=(16,20,30))
    d.rectangle((30,375,935,447),fill=(16,20,30))
    with output.open('wb') as f:
        f.write(struct.pack('<4s5I',b'SSC5',W,H,512,4096,32))
        for row,rect in zip(characters,regions):f.write(struct.pack('<7I24s',row[1],*rect,row[2],counts[row[2]],row[0].encode().ljust(24,b'\0')))
        f.write(bg.tobytes());f.write(atlas.tobytes());f.write(large.tobytes())
        ui=original_menu_ui([names.get(row[0],row[0].upper()) for row in characters]+['SHEIK'],labels)
        f.write(struct.pack('<4sII',b'SUI1',ui.width,ui.height));f.write(ui.tobytes())
        menu_audio,audio_info=original_menu_audio(assets);f.write(menu_audio)
    (cache/'menu-audio.json').write_text(json.dumps(audio_info,indent=2)+'\n')
    manifest.write_text(json.dumps(dict(sha256=digest,portraits=32,forms=33,source='Locally installed native Akaneia CSS CI8 art',cursor_source='Original Melee MnSlChr.dat hand states and player label',characters=characters,costume_counts=counts,native_costume_portraits=preview_ids),indent=2)+'\n')
    ui.save(cache/'original-menu-ui.png');bg.save(cache/'preview.png');large.save(cache/'costume-portraits.png')
    from build_castle_menu_art import build as build_castle
    build_castle(ROOT,cache,characters);return output
if __name__=='__main__':print(build())
