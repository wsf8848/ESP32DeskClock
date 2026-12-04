// 深空冰蓝音乐页：与主屏共用字库，PC与真机执行同一C渲染。
#include "music_render.h"
#include "clock_render.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define RGB(r,g,b) ((((r)>>3)<<11)|(((g)>>2)<<5)|((b)>>3))
#define WHITE RGB(236,245,252)
#define CYAN RGB(84,217,244)
#define MUTED RGB(128,153,172)
static void pixel(uint16_t*f,int x,int y,uint16_t c){if(x>=0&&x<320&&y>=0&&y<240)f[y*320+x]=c;}
static void rect(uint16_t*f,int a,int b,int c,int d,uint16_t col){for(int y=b;y<=d;y++)for(int x=a;x<=c;x++)pixel(f,x,y,col);}
static void line(uint16_t*f,int x,int y,int xx,int yy,uint16_t c){int dx=abs(xx-x),sx=x<xx?1:-1,dy=-abs(yy-y),sy=y<yy?1:-1,e=dx+dy;for(;;){pixel(f,x,y,c);if(x==xx&&y==yy)break;int n=2*e;if(n>=dy){e+=dy;x+=sx;}if(n<=dx){e+=dx;y+=sy;}}}
static void circle(uint16_t*f,int cx,int cy,int r,uint16_t c,bool fill){for(int y=-r;y<=r;y++)for(int x=-r;x<=r;x++){int d=x*x+y*y;if(d<=r*r&&(fill||d>=(r-1)*(r-1)))pixel(f,cx+x,cy+y,c);}}
static void roundbox(uint16_t*f,int a,int b,int c,int d,int r,uint16_t col){for(int y=b;y<=d;y++)for(int x=a;x<=c;x++){int cx=x<a+r?a+r:x>c-r?c-r:x,cy=y<b+r?b+r:y>d-r?d-r:y;if((x-cx)*(x-cx)+(y-cy)*(y-cy)<=r*r)pixel(f,x,y,col);}}
static void text(uint16_t*f,int x,int y,const char*s,uint16_t c,int right){clock_draw_text(f,x,y,s,4,c,right);}
// Standard transport triangle: vertical base at x, pointed tip at x+dir*width.
static void triangle(uint16_t*f,int x,int y,int dir,int w,int h,uint16_t c){for(int i=0;i<=w;i++){int hh=h*(w-i)/w;line(f,x+dir*i,y-hh,x+dir*i,y+hh,c);}}
void clock_render_settings_button(uint16_t*f){
 // Inset 34px from right / 29px from bottom; hitbox44px handled in app_main.
 circle(f,286,211,18,RGB(9,21,32),true);circle(f,286,211,17,RGB(34,80,99),false);
 circle(f,286,211,15,RGB(15,36,49),true);
 line(f,285,201,285,216,CYAN);line(f,285,201,294,199,CYAN);line(f,294,199,294,213,CYAN);
 circle(f,282,216,3,CYAN,true);circle(f,291,213,3,CYAN,true);
}
void music_render(uint16_t*f,const music_view_t*m){
 for(int y=0;y<240;y++)for(int x=0;x<320;x++)f[y*320+x]=RGB(7,13+(240-y)/70,22+(240-y)/50);
 roundbox(f,10,7,49,39,10,RGB(17,35,48));line(f,29,16,22,23,CYAN);line(f,22,23,29,30,CYAN);
 text(f,60,15,"音乐播放器",WHITE,212);
 roundbox(f,216,7,309,39,12,RGB(17,43,57));
 const char*mode=m->mode==MUSIC_MODE_SEQUENCE?"顺序播放":m->mode==MUSIC_MODE_REPEAT_ONE?"单曲循环":"随机播放";
 text(f,228,16,mode,CYAN,302);
 roundbox(f,12,50,308,116,13,RGB(27,49,64));roundbox(f,13,51,307,115,12,RGB(16,29,43));
 // Small equalizer tile stays separate from long song-name text.
 roundbox(f,23,63,55,101,8,RGB(20,49,64));
 for(int i=0;i<4;i++){int h=m->playing?7+(int)((m->elapsed_ms/180+i*3)%13):7+i*3;rect(f,30+i*5,91-h,32+i*5,91,i%2?CYAN:RGB(59,153,180));}
 const char*title=m->title[0]?m->title:m->scanning?"正在读取内存卡":!m->sd_ready?"请插入音乐内存卡":!m->count?"内存卡没有MP3":"点击播放开始聆听";
 if(m->title[0]&&clock_text_width(title,4)>204&&m->elapsed_ms>1600){unsigned n=0;for(const unsigned char*p=(const unsigned char*)title;*p;p++)if((*p&0xc0)!=0x80)n++;unsigned skip=((m->elapsed_ms-1600)/650)%(n+3);while(*title&&skip){title++;while(((unsigned char)*title&0xc0)==0x80)title++;skip--;}}
 text(f,65,63,title,WHITE,276);
 char b[96];snprintf(b,sizeof b,"%s  %d / %d",m->playing?"正在播放":m->paused?"已暂停":m->scanning?"正在扫描":m->sd_ready?"已就绪":"SD卡未就绪",m->index<0?0:m->index+1,m->count);
 text(f,65,90,b,MUTED,265);
 circle(f,289,98,6,MUTED,false);line(f,292,91,296,95,MUTED);line(f,296,95,291,95,MUTED);
 unsigned sec=m->elapsed_ms/1000;snprintf(b,sizeof b,"%02u:%02u",sec/60,sec%60);clock_draw_text(f,140,119,b,2,MUTED,208);
 roundbox(f,41,139,106,183,14,RGB(32,58,76));roundbox(f,42,140,105,182,13,RGB(17,34,49));
 roundbox(f,214,139,279,183,14,RGB(32,58,76));roundbox(f,215,140,278,182,13,RGB(17,34,49));
 triangle(f,83,161,-1,13,10,WHITE);rect(f,65,151,67,171,WHITE);
 triangle(f,237,161,1,13,10,WHITE);rect(f,253,151,255,171,WHITE);
 circle(f,160,159,31,RGB(23,68,85),true);circle(f,160,159,27,CYAN,true);circle(f,160,159,25,RGB(69,200,229),false);
 if(m->playing){roundbox(f,151,149,156,169,1,RGB(8,27,40));roundbox(f,164,149,169,169,1,RGB(8,27,40));}
 else triangle(f,153,159,1,17,12,RGB(8,27,40));
 // Short labels and rounded +/- controls have generous independent tap regions.

 roundbox(f,26,204,63,233,9,RGB(17,35,49));roundbox(f,257,204,294,233,9,RGB(17,35,49));
 line(f,39,219,50,219,WHITE);line(f,270,219,281,219,WHITE);line(f,275,214,275,224,WHITE);
 rect(f,87,217,239,221,RGB(35,58,74));int v=m->volume<0?0:m->volume>100?100:m->volume;int knob=88+v*150/100;
 rect(f,88,217,knob,221,CYAN);circle(f,knob,219,6,WHITE,true);circle(f,knob,219,3,CYAN,true);
 snprintf(b,sizeof b,"%d%%",v);clock_draw_text(f,147,194,b,7,MUTED,220);
 if(m->error&&m->sd_ready&&!m->playing)text(f,119,185,"播放异常",RGB(255,99,117),207);
}
