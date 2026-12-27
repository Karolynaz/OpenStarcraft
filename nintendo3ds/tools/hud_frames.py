#!/usr/bin/env python3
"""Race frames of the bottom screen: art/hud/source/*.webp -> art/hud/*-320x240.png.

The five-icon command card needs a wider opening than the drawn frames have, so
the post between the minimap and the card moves left. Only plain rails between
the corners are squeezed or stretched; posts, corners and knobs keep their shape.
"""
from pathlib import Path
from PIL import Image

ART=Path(__file__).resolve().parent.parent/'art/hud'
SHIFT=140                       # Source pixels; 22 on the screen.
SEAM=978                        # Below it only the outer edges and the lower post cross.
RAIL=(250,680),(905,1420)       # Squeezed, stretched.

def frame(race):
    im=Image.open(ART/'source'/(race+'.webp')).convert('RGB')
    w,h=im.size
    if (w,h)!=(2000,1500):im=im.resize((2000,1500),Image.LANCZOS)
    (a,b),(c,d)=RAIL
    upper=im.crop((0,0,2000,SEAM));out=im.copy()
    out.paste(upper.crop((a,0,b,SEAM)).resize((b-a-SHIFT,SEAM),Image.LANCZOS),(a,0))
    out.paste(upper.crop((b,0,c,SEAM)),(b-SHIFT,0))
    out.paste(upper.crop((c,0,d,SEAM)).resize((d-c+SHIFT,SEAM),Image.LANCZOS),(c-SHIFT,0))
    return out.resize((320,240),Image.LANCZOS)

if __name__=='__main__':
    for race in ('terran','protoss','zerg'):frame(race).save(ART/(race+'-320x240.png'))
