"""Generate reproducible native 320x240 UI assets, with no credentials."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import math, json
ROOT=Path(__file__).resolve().parents[1]
W,H,S=320,240,4
FONT=Path('C:/Windows/Fonts')
FONTS=[('bahnschrift.ttf',84),('bahnschrift.ttf',35),('bahnschrift.ttf',15),('msyh.ttc',12),('msyhbd.ttc',13),('msyh.ttc',11),('bahnschrift.ttf',42),('msyh.ttc',10)]
CHARSETS=['0123456789:-','0123456789-','0123456789.-','星期日一二三四五六未同步',''.join(chr(i) for i in range(32,127))+''.join(chr(i) for i in range(0x4e00,0x9fa6)),'晴间多云阴雾毛细小中大暴雷阵雨雪冰粒冻沙尘未知更新失败缓存天气离线','0123456789-','湿度%°0123456789-/ ']
def rgb565(r,g,b):return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)
def build():
 im=Image.new('RGB',(W*S,H*S));px=im.load()
 for y in range(H*S):
  for x in range(W*S):
   g=math.exp(-(((x/S-80)/210)**2+((y/S-64)/107)**2)*2)
   px[x,y]=(round(7+3*g),round(12+8*g),round(20+13*g))
 d=ImageDraw.Draw(im)
 def line(points,col,width=1):d.line([(round(x*S),round(y*S)) for x,y in points],fill=col,width=round(width*S))
 def txt(x,y,t,size,col,cn=False,anchor='lt'):
  d.text((x*S,y*S),t,font=ImageFont.truetype(str(FONT/('msyh.ttc' if cn else 'bahnschrift.ttf')),round(size*S)),fill=col,anchor=anchor)
 line([(12,7),(26,7)],'#2C6A82');line([(294,234),(308,234)],'#2C6A82')
 d.rectangle((15*S,19*S,21*S,25*S),outline='#54D9F4',width=S);d.rectangle((18*S,16*S,24*S,22*S),fill='#54D9F4')
 txt(32,15,'桌面时钟',13,'#ECF5FC',True)
 line([(15,38),(305,38)],'#1C2D3D',.75);line([(15,38),(43,38)],'#54D9F4')
 txt(17,45,'LOCAL TIME',9,'#728C9E');txt(303,45,'24 H',9,'#728C9E',anchor='rt')
 line([(249,74),(249,116)],'#244557',.75);txt(276,115,'SEC',8,'#7397A7',anchor='mt')
 d.rounded_rectangle((13*S,163*S,307*S,229*S),12*S,fill='#101D2A',outline='#22384A',width=3)
 line([(27,176),(27,185)],'#54D9F4',2)
 txt(203,171,'°',25,'#54D9F4')
 base=im.resize((W,H),Image.Resampling.LANCZOS)
 values=[rgb565(*v) for v in base.getdata()]
 (ROOT/'assets/base.rgb565').write_bytes(b''.join(v.to_bytes(2,'little') for v in values))
 defs=[];alpha=bytearray()
 for fid,((fn,sz),chars) in enumerate(zip(FONTS,CHARSETS)):
  ft=ImageFont.truetype(str(FONT/fn),sz*S)
  for ch in sorted(set(chars)):
   adv=max(1,round(ft.getlength(ch)/S));hi=Image.new('L',((adv+4)*S,(sz+6)*S));dd=ImageDraw.Draw(hi)
   dd.text((0,0),ch,font=ft,fill=255,anchor='lt')
   lo=hi.resize((adv+4,sz+6),Image.Resampling.LANCZOS)
   off=len(alpha);alpha.extend(lo.tobytes());defs.append((ord(ch),off,adv+4,sz+6,adv,fid))
 icons=[]
 for kind in range(8):
  ico=Image.new('RGBA',(64*S,54*S));dr=ImageDraw.Draw(ico)
  def ell(box,c):dr.ellipse(tuple(int(a*S) for a in box),fill=c)
  if kind in [0,1]:
   for i in range(8):
    a=i*math.pi/4;dr.line([(int((39+math.cos(a)*11)*S),int((16+math.sin(a)*11)*S)),(int((39+math.cos(a)*14)*S),int((16+math.sin(a)*14)*S))],fill='#F1C973',width=5)
   ell((32,9,46,23),'#F1C973')
  if kind!=1:
   ell((8,24,29,45),'#BDDAEC');ell((18,13,45,43),'#BDDAEC');ell((36,24,56,45),'#BDDAEC');dr.rectangle((18*S,31*S,46*S,45*S),fill='#BDDAEC')
  if kind in [2,6]:
   for x in [23,34,45]:dr.line((x*S,47*S,(x-3)*S,52*S),fill='#54D9F4',width=5)
  if kind==3:
   for x in [22,34,46]:ell((x,48,x+2,50),'#ECF5FC')
  if kind==5:
   for y in [47,51]:dr.line((13*S,y*S,53*S,y*S),fill='#8196AA',width=4)
  if kind==7:dr.text((28*S,16*S),'?',font=ImageFont.truetype(str(FONT/'bahnschrift.ttf'),24*S),fill='#8196AA')
  icons.append(ico.resize((64,54),Image.Resampling.LANCZOS))
 for online in [False,True]:
  ico=Image.new('RGBA',(61*S,24*S));dr=ImageDraw.Draw(ico);col='#43E3A0' if online else '#FF6375'
  dr.arc((0,0,20*S,20*S),220,320,fill=col,width=7);dr.arc((int(3.5*S),int(3.5*S),int(16.5*S),int(16.5*S)),220,320,fill=col,width=7)
  dr.ellipse((int(8.7*S),11*S,int(11.3*S),int(13.6*S)),fill=col)
  if not online:dr.line((0,16*S,19*S,0),fill=col,width=7)
  dr.text((26*S,6*S),'在线' if online else '离线',font=ImageFont.truetype(str(FONT/'msyh.ttc'),11*S),fill=col,anchor='lt')
  icons.append(ico.resize((61,24),Image.Resampling.LANCZOS))
 icondefs=[];rgba=bytearray()
 for ico in icons:
  icondefs.append((len(rgba),ico.width,ico.height));rgba.extend(ico.tobytes())
 def arr(name,data,typ,per=32):
  return f'const {typ} {name}[] = {{\n'+'\n'.join(','.join(str(v) for v in data[i:i+per])+',' for i in range(0,len(data),per))+'\n};\n'
 h='''#pragma once
#include <stdint.h>
typedef struct { uint32_t cp, offset; uint16_t w,h,advance; uint8_t font; } clock_glyph_t;
typedef struct { uint32_t offset; uint16_t w,h; } clock_icon_t;
extern const uint16_t clock_base[];
extern const uint8_t clock_alpha[], clock_icon_rgba[];
extern const clock_glyph_t clock_glyphs[];
extern const clock_icon_t clock_icons[];
extern const unsigned clock_glyph_count;
'''
 (ROOT/'main/clock_assets.h').write_text(h)
 c='#include "clock_assets.h"\n'+arr('clock_base',values,'uint16_t')+arr('clock_alpha',alpha,'uint8_t')+arr('clock_icon_rgba',rgba,'uint8_t')
 c+='const clock_glyph_t clock_glyphs[]={\n'+''.join('{'+','.join(map(str,row))+'},\n' for row in defs)+'};\n'
 c+='const clock_icon_t clock_icons[]={'+','.join('{'+','.join(map(str,row))+'}' for row in icondefs)+'};\n'
 c+=f'const unsigned clock_glyph_count={len(defs)};\n'
 (ROOT/'main/clock_assets.c').write_text(c)
 base.save(ROOT/'assets/background_320x240.png')
 (ROOT/'assets/manifest.json').write_text(json.dumps({'screen':[W,H],'original':[320,280],'method':'native recomposition, not whole-image scaling','glyph_count':len(defs),'fonts':FONTS,'license_note':'Windows font rasters for personal prototype; review redistribution rights before commercial distribution.'},ensure_ascii=False,indent=2),encoding='utf-8')
 print('assets',len(defs),'alpha bytes',len(alpha))
if __name__=='__main__':build()

