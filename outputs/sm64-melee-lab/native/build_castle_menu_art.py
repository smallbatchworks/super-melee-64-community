"""Small private castle menu atlas from the owner's prepared game assets."""
from pathlib import Path
import hashlib,json,re,struct
from PIL import Image,ImageDraw,ImageFilter

def portal_star(path):
    """Scale the original HUD shading separately from the 1-bit silhouette."""
    with Image.open(path) as icon:
        gold=icon.convert('RGBA')
    assert gold.size==(16,16)
    # Extend the edge colors out one texel to avoid dark fringes at the tips.
    fill=gold.filter(ImageFilter.MaxFilter(3))
    fill.paste(gold,mask=gold.getchannel('A'))
    # Keep the original eye highlights and shadows in the same pass as the gold.
    star=fill.resize((128,128),Image.Resampling.BICUBIC).filter(ImageFilter.GaussianBlur(1.5))
    # Follow the sprite's five unequal points and soften the staircase at
    # each corner. The outer tips still reach the full bounds of the tile.
    mask=Image.new('L',star.size)
    ImageDraw.Draw(mask).polygon([(61,-2),(67,-2),(84,36),(129,42),(129,48),
        (101,76),(109,126),(104,129),(64,108),(24,129),(19,126),(27,76),
        (-1,48),(-1,42),(44,36)],fill=255)
    star.putalpha(mask.filter(ImageFilter.GaussianBlur(2.5)))
    return star

def build(root,cache,characters):
    from build_selection_art import Archive,menu_face,menu_font_path
    hud=root/'work/melee-embedded/assets/M3dHud.dat'
    font_sources=[path for path in (menu_font_path(),menu_font_path(body=True)) if path]
    # Both hosts share the same menu. Classic extracts the original HUD star
    # from the player's ROM before the menu build runs.
    star=root/'work/sm64ex-source/textures/segment2/segment2.05C00.rgba16.png'
    digest=hashlib.sha256(Path(__file__).read_bytes()+Path(__file__).with_name('build_selection_art.py').read_bytes()+hud.read_bytes()+star.read_bytes()+b''.join(p.read_bytes() for p in font_sources)).hexdigest()
    output=cache/'castle-menu.bin';stamp=cache/'castle-menu.sha256'
    if output.exists() and stamp.exists() and stamp.read_text()==digest:return output
    atlas=Image.new('RGBA',(2048,1024));widths=[]
    for bank in range(2):
        font=menu_face(64,body=bool(bank),scale=1);top=font.getbbox('H')[1]
        for code in range(128):
            ch=chr(code);widths.append(round(font.getlength(ch)*64) if code>=32 else 0)
            if code<33:continue
            tile=Image.new('RGBA',(64,64));d=ImageDraw.Draw(tile)
            d.text((3,6-top+2),ch,font=font,fill=(0,0,0,180),stroke_width=0 if bank else 2,stroke_fill=(0,0,0,150))
            d.text((1,6-top),ch,font=font,fill=(226,234,243,255),stroke_width=0 if bank else 1,stroke_fill=(0,0,0,240))
            # Linear filtering must never pick up the neighboring glyph cell.
            d.rectangle((0,0,63,63),outline=(0,0,0,0),width=1)
            atlas.alpha_composite(tile,((code%16)*64,bank*512+(code//16)*64))
    # About uses mixed case. Keep the original 64px font and advances,
    # with room below the baseline and on the left for overhangs.
    body=menu_face(64,body=True,scale=1)
    top=body.getbbox('H')[1]
    for index in range(95):
        tile=Image.new('RGBA',(80,80))
        draw=ImageDraw.Draw(tile)
        draw.text((11,8-top),chr(index+32),font=body,fill=(0,0,0,180))
        draw.text((9,6-top),chr(index+32),font=body,fill=(226,234,243,255))
        atlas.alpha_composite(tile,(1024+(index%12)*80,320+(index//12)*80))
    atlas.paste(portal_star(star),(1664,16))
    a=Archive(hud);joint=a.public['Eblm_matanim_joint'];mat=a.u32(joint+8);tex=a.u32(mat+8);table=a.u32(tex+12)
    count=struct.unpack_from('>H',a.data,tex+20)[0]
    assert count==18
    for frame in range(count):
        image=a.u32(table+4*frame);data=a.u32(image);ww,hh,fmt=struct.unpack_from('>HHI',a.data,image+4);assert fmt==0
        pixels=Image.new('RGBA',(ww,hh));p=pixels.load();offset=data
        for by in range(0,hh,8):
            for bx in range(0,ww,8):
                for y in range(8):
                    for x in range(0,8,2):
                        byte=a.data[offset];offset+=1
                        for dx,v in [(0,byte>>4),(1,byte&15)]:
                            if bx+x+dx<ww and by+y<hh:p[bx+x+dx,by+y]=(255,255,255,v*17)
        atlas.alpha_composite(pixels,(1024+(frame%6)*96+(96-ww)//2,(frame//6)*80+(80-hh)//2))
    emblems=[6,2,0,1,5,6,13,13,8,6,4,4,9,10,12,9,9,6,7,13,13,6,2,9,3,13,7,0,0,0,0,0,0,2,1,9,8,17,5,17]
    names={'drmario':'DR. MARIO','gamewatch':'MR. GAME AND WATCH','iceclimbers':'ICE CLIMBERS','younglink':'YOUNG LINK','falcon':'CAPTAIN FALCON','jigglypuff':'JIGGLYPUFF','dk':'DONKEY KONG','diddy':'DIDDY KONG'}
    rows=characters+[['sheik',19,7]]
    temporary=output.with_suffix('.tmp')
    with temporary.open('wb') as f:
        f.write(struct.pack('<4s3I',b'SCM2',2048,1024,33));f.write(struct.pack('<256H',*widths))
        for name,external,kind in rows:f.write(struct.pack('<32sI',names.get(name,name.upper()).encode(),emblems[kind]))
        f.write(atlas.tobytes())
    temporary.replace(output);stamp.write_text(digest);return output
