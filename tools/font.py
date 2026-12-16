"""Compila tablas de glifos VLW para la pantalla RGB565."""
import sys,struct
from pathlib import Path
from PIL import ImageFont
font_file=sys.argv[2]
chars=sorted(set(range(33,127))|set(range(161,256))|set(map(ord,'ŒœŠšŸŽžƒ–—‘’“”•…€™')))
with (Path(sys.argv[1])/'tipografia.cpp').open('w',encoding='ascii') as f:
    for size in (20,26,32,40):
        font=ImageFont.truetype(font_file,size)
        a,b=font.getmetrics()
        h=bytearray(struct.pack('>6I',len(chars),11,a+b,0,a,b))
        pixels=bytearray()
        for n in chars:
            mask,(x,y)=font.getmask2(chr(n),mode='L',anchor='ls')
            w,t=mask.size
            h.extend(struct.pack('>7i',n,t,w,round(font.getlength(chr(n))),-y,x,0))
            pixels.extend(bytes(mask))
        f.write('extern const unsigned char tipo%d[]={\n'%size)
        buf=h+pixels
        for j in range(0,len(buf),48):
            f.write(','.join(map(str,buf[j:j+48]))+',\n')
        f.write('};\n')
