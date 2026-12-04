"""Only new clock-specific fonts/background; original music/portal atlases remain byte-identical."""
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
import math,json
R=Path(__file__).resolve().parents[1];(R/'assets').mkdir(exist_ok=True)
S=4
fonts=[(8,'bahnschrift.ttf',104,'0123456789:-'),(9,'bahnschrift.ttf',30,'0123456789-'),(10,'bahnschrift.ttf',20,'0123456789.-'),(11,'msyh.ttc',15,'星期日一二三四五六未同步'),(12,'bahnschrift.ttf',46,'0123456789-'),(13,'bahnschrift.ttf',17,'°C'),(14,'msyh.ttc',13,'湿度%°0123456789-/ 晴间多云阴雾毛细小中大暴雷阵雨雪冰粒冻沙尘未知更新失败缓存天气离线')]
def arr(name,values,typ):
 return f'const {typ} {name}[]={{\n'+'\n'.join(','.join(str(x) for x in values[i:i+40])+',' for i in range(0,len(values),40))+'\n};\n'
a=bytearray();g=[]
for fid,name,size,chars in fonts:
 ft=ImageFont.truetype('C:/Windows/Fonts/'+name,size*S)
 for ch in sorted(set(chars)):
  advance=round(ft.getlength(ch)/S);w=advance+4;h=size+6
  hi=Image.new('L',(w*S,h*S));ImageDraw.Draw(hi).text((0,0),ch,font=ft,fill=255,anchor='lt')
  low=hi.resize((w,h),Image.Resampling.LANCZOS);g.append((ord(ch),len(a),w,h,advance,fid));a.extend(low.tobytes())
# Subtle indigo midnight gradient; clean no ornamental clutter behind numerals.
im=Image.new('RGB',(320*S,240*S));px=im.load()
for y in range(240*S):
 for x in range(320*S):
  xx=x/S;yy=y/S;halo=math.exp(-((xx-95)**2/35000+(yy-40)**2/17000))
  px[x,y]=(round(9+7*halo),round(17+9*halo),round(29+14*halo))
d=ImageDraw.Draw(im)
def rounded(box,r,fill,outline=None):d.rounded_rectangle(tuple(round(v*S) for v in box),radius=r*S,fill=fill,outline=outline,width=S)
rounded((12,166,308,234),14,'#142738','#284255')
# Soft edge, left condition/temp area divider; leave inset music control its own right column.
d.line((147*S,181*S,147*S,219*S),fill='#2A4354',width=S)
d.line((16*S,157*S,304*S,157*S),fill='#263D50',width=S)
# Top product signature (small, does not compete with time).
d.rounded_rectangle((16*S,14*S,21*S,24*S),radius=2*S,fill='#7CE2CF')
f=ImageFont.truetype('C:/Windows/Fonts/msyh.ttc',13*S)
d.text((28*S,12*S),'桌面时钟',font=f,fill='#C5D4DF',anchor='lt')
small=ImageFont.truetype('C:/Windows/Fonts/bahnschrift.ttf',9*S)
d.text((17*S,35*S),'LOCAL TIME',font=small,fill='#8197AD',anchor='lt')
d.text((301*S,37*S),'24 H',font=small,fill='#8197AD',anchor='rt')
base=im.resize((320,240),Image.Resampling.LANCZOS);vals=[((r>>3)<<11)|((gg>>2)<<5)|(b>>3) for r,gg,b in base.getdata()]
h='''#pragma once
#include "clock_assets.h"
extern const uint16_t clock_visual_base[];
extern const uint8_t clock_visual_alpha[];
extern const clock_glyph_t clock_visual_glyphs[];
extern const unsigned clock_visual_glyph_count;
'''
(R/'main/clock_visual_assets.h').write_text(h,encoding='utf-8')
c='#include "clock_visual_assets.h"\n'+arr('clock_visual_base',vals,'uint16_t')+arr('clock_visual_alpha',a,'uint8_t')
c+='const clock_glyph_t clock_visual_glyphs[]={\n'+''.join('{'+','.join(map(str,row))+'},\n' for row in g)+'};\n'
c+=f'const unsigned clock_visual_glyph_count={len(g)};\n'
(R/'main/clock_visual_assets.c').write_text(c,encoding='utf-8')
base.save(R/'assets/clock-background.png')
(R/'assets/visual-manifest.json').write_text(json.dumps({'fonts':fonts,'glyph_count':len(g),'new_alpha_bytes':len(a),'screen':[320,240],'music_portal_font_ids_unchanged':True,'font_license':'Windows font raster personal device prototype; review font rights before commercial redistribution.'},ensure_ascii=False,indent=2),encoding='utf-8')
print('New visual assets',len(g),'glyphs',len(a),'alpha bytes')
