// 共享可移植渲染器：固件与电脑测试执行同一份代码，不用电脑截图冒充实机。
#include "clock_render.h"
#include "clock_assets.h"
#include "clock_visual_assets.h"
#include <stdio.h>
#include <string.h>
#define RGB(r, g, b) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
int preview_style=0;
#define WHITE RGB(236, 245, 252)
#define CYAN RGB(84, 217, 244)
#define MUTED RGB(180, 200, 216)
#define SMALL RGB(140, 168, 185)
static uint32_t utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t cp = *p++;
    if (cp >= 0xf0) {
        cp &= 7;
        for (int i = 0; i < 3 && *p; i++)
            cp = (cp << 6) | (*p++ & 63);
    } else if (cp >= 0xe0) {
        cp &= 15;
        for (int i = 0; i < 2 && *p; i++)
            cp = (cp << 6) | (*p++ & 63);
    } else if (cp >= 0xc0) {
        cp &= 31;
        if (*p)
            cp = (cp << 6) | (*p++ & 63);
    }
    *s = (const char *)p;
    return cp;
}
static const clock_glyph_t *glyph(unsigned f, uint32_t cp) {
    // 资源按(font,codepoint)排序；二分检索中文，不逐字扫描整个字库。
    const clock_glyph_t *table=f>=8?clock_visual_glyphs:clock_glyphs;
    unsigned total=f>=8?clock_visual_glyph_count:clock_glyph_count;
    unsigned lo = 0, hi = total;
    uint64_t key = ((uint64_t)f << 32) | cp;
    while (lo < hi) {
        unsigned m = (lo + hi) / 2;
        const clock_glyph_t *g = &table[m];
        uint64_t k = ((uint64_t)g->font << 32) | g->cp;
        if (k < key)
            lo = m + 1;
        else
            hi = m;
    }
    return lo < total && table[lo].font == f && table[lo].cp == cp
               ? &table[lo]
               : NULL;
}
static void blend(uint16_t *fb, int x, int y, uint16_t fg, unsigned a) {
    if (x < 0 || x >= CLOCK_W || y < 0 || y >= CLOCK_H || !a)
        return;
    uint16_t bg = fb[y * CLOCK_W + x];
    unsigned r = (((fg >> 11) & 31) * a + ((bg >> 11) & 31) * (255 - a) + 127) / 255;
    unsigned g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (255 - a) + 127) / 255;
    unsigned b = ((fg & 31) * a + (bg & 31) * (255 - a) + 127) / 255;
    fb[y * CLOCK_W + x] = (r << 11) | (g << 5) | b;
}
static int label(uint16_t *fb, int x, int y, const char *s, unsigned f, uint16_t col, int maxx) {
    while (*s) {
        uint32_t cp = utf8(&s);
        const clock_glyph_t *g = glyph(f, cp);
        if (!g) {
            x += 7;
            continue;
        }
        if (x + g->advance > maxx)
            break;
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++)
                {
                 uint16_t tint=col;
                 if(f==8) {
                  const unsigned char palettes[3][4][3]={
                   {{203,244,249},{128,195,221},{129,238,214},{52,183,178}},
                   {{218,224,255},{153,169,235},{207,183,255},{146,123,218}},
                   {{205,242,234},{128,198,187},{255,225,177},{226,167,101}}
                  };
                  int side=x<130?0:2;
                  int k=j*255/80;if(k<0)k=0;if(k>255)k=255;
                  const unsigned char *a=palettes[preview_style][side],*b=palettes[preview_style][side+1];
                  unsigned rr=(a[0]*(255-k)+b[0]*k)/255,gg=(a[1]*(255-k)+b[1]*k)/255,bb=(a[2]*(255-k)+b[2]*k)/255;
                  tint=RGB(rr,gg,bb);
                 }
                 blend(fb,x+i,y+j+((f==10&&cp=='.')?11:0),tint,(f>=8?clock_visual_alpha:clock_alpha)[g->offset+j*g->w+i]);
                }
        x += g->advance;
    }
    return x;
}
static int measure(const char *s, unsigned f) {
    int w = 0;
    while (*s) {
        const clock_glyph_t *g = glyph(f, utf8(&s));
        w += g ? g->advance : 7;
    }
    return w;
}
static void icon(uint16_t *fb, int x, int y, unsigned id) {
    const clock_icon_t *ic = &clock_icons[id];
    const uint8_t *p = clock_icon_rgba + ic->offset;
    for (int j = 0; j < ic->h; j++)
        for (int i = 0; i < ic->w; i++, p += 4)
            blend(fb, x + i, y + j, RGB(p[0], p[1], p[2]), p[3]);
}
static unsigned weather_icon(int c) {
    if (c == 0)
        return 1;
    if (c == 1 || c == 2)
        return 0;
    if (c == 3)
        return 4;
    if (c == 45 || c == 48)
        return 5;
    if (c >= 95)
        return 6;
    if ((c >= 71 && c <= 77) || c == 85 || c == 86)
        return 3;
    if (c >= 51 && c <= 82)
        return 2;
    return 7;
}
static const char *weather_text(int c) {
    if (c == 0)
        return "晴";
    if (c == 1 || c == 2)
        return "晴间多云";
    if (c == 3)
        return "阴";
    if (c == 45 || c == 48)
        return "雾";
    if (c >= 95)
        return "雷阵雨";
    if ((c >= 71 && c <= 77) || c == 85 || c == 86)
        return "雪";
    if (c >= 51 && c <= 57)
        return "毛毛雨";
    if (c >= 61 && c <= 67)
        return "雨";
    if (c >= 80 && c <= 82)
        return "阵雨";
    return "未知天气";
}
void clock_view_demo(clock_view_t *v, bool online) {
    memset(v, 0, sizeof(*v));
    v->year = 2026;
    v->month = 10;
    v->day = 18;
    v->weekday = 0;
    v->hour = 20;
    v->minute = 48;
    v->second = 36;
    v->time_valid = true;
    v->wifi_online = online;
    v->weather_valid = true;
    v->temperature = 26;
    v->humidity = 62;
    v->low = 23;
    v->high = 28;
    v->weather_code = 2;
    strcpy(v->city, "广州");
}
// Scaled weather glyph uses original antialiased asset, safely bounded in its own column.
static void weather_small(uint16_t *fb,int x,int y,unsigned id) {
 const clock_icon_t*ic=&clock_icons[id];
 for(int yy=0;yy<35;yy++)for(int xx=0;xx<44;xx++) {
  unsigned sx=xx*ic->w/44,sy=yy*ic->h/35;
  const uint8_t*p=clock_icon_rgba+ic->offset+(sy*ic->w+sx)*4;
  blend(fb,x+xx,y+yy,RGB(p[0],p[1],p[2]),p[3]);
 }
}
void clock_render(uint16_t *fb, const clock_view_t *v) {
 memcpy(fb,clock_visual_base,CLOCK_W*CLOCK_H*2);
 const uint16_t white=RGB(239,245,250),mint=(preview_style==1?RGB(185,173,236):preview_style==2?RGB(164,210,192):RGB(125,225,208)),muted=RGB(167,189,205);
 char b[80];
 // 104px face (was84), full-width centered group with a narrow seconds column.
 if(v->time_valid)snprintf(b,sizeof b,"%02d:%02d",v->hour,v->minute);else strcpy(b,"--:--");
 int main_width=measure(b,8);int x=14+(246-main_width)/2;
 char pair[16];if(v->time_valid)snprintf(pair,sizeof pair,"%02d",v->hour);else strcpy(pair,"--");
 x=label(fb,x,48,pair,8,white,263);
 // Two compact centered dots, aligned to numeral optical center rather than colon's ink-top.
 for(int cy=75;cy<=102;cy+=27)for(int yy=-4;yy<=4;yy++)for(int xx=-4;xx<=4;xx++)
   if(xx*xx+yy*yy<=16)blend(fb,x+8+xx,cy+yy,mint,230);
 x+=measure(":",8);
 if(v->time_valid)snprintf(pair,sizeof pair,"%02d",v->minute);else strcpy(pair,"--");
 label(fb,x,48,pair,8,white,264);
 if(v->time_valid)snprintf(b,sizeof b,"%02d",v->second);else strcpy(b,"--");
 label(fb,303-measure(b,9),87,b,9,mint,306);
 // Compact seconds marker, not more English labels stealing space from useful data.
 for(int i=0;i<3;i++)for(int j=0;j<2;j++)blend(fb,273+i*10+j,124,mint,90);
 if(v->time_valid)snprintf(b,sizeof b,"%04d.%02d.%02d",v->year,v->month,v->day);else strcpy(b,"----.--.--");
 label(fb,18,133,b,10,muted,222);
 const char*days[]={"星期日","星期一","星期二","星期三","星期四","星期五","星期六"};
 const char*day=v->time_valid?days[(v->weekday%7+7)%7]:"未同步";
 label(fb,302-measure(day,11),134,day,11,muted,305);
 // Wi-Fi icon/hit target stays at original upper-right position.
 icon(fb,249,8,v->wifi_online?9:8);
 // Left side: weather symbol, city and condition; right: hero temperature and humidity.
 weather_small(fb,21,178,v->weather_valid?weather_icon(v->weather_code):7);
 label(fb,75,178,v->city[0]?v->city:"未知",4,white,143);
 const char*wt=v->weather_valid?(v->weather_stale?"缓存天气":weather_text(v->weather_code)):"更新中";
 label(fb,75,201,wt,14,muted,143);
 if(v->weather_valid)snprintf(b,sizeof b,"%d",v->temperature);else strcpy(b,"--");
 unsigned tf=measure(b,12)>77?9:12;
 int tw=measure(b,tf);int tx=156+(77-tw)/2;
 int end=label(fb,tx,175,b,tf,white,239);
 label(fb,end+2,178,"°",13,mint,255);
 if(v->weather_valid)snprintf(b,sizeof b,"湿度 %d%%",v->humidity);else strcpy(b,"湿度 --%");
 label(fb,159,215,b,14,muted,262);
 if(v->weather_valid)snprintf(b,sizeof b,"%d° / %d°",v->low,v->high);else strcpy(b,"--° / --°");
 label(fb,24,218,b,7,RGB(144,171,191),143);
}

int clock_draw_text(uint16_t *fb,int x,int y,const char *s,unsigned f,uint16_t col,int maxx){return label(fb,x,y,s,f,col,maxx);}
int clock_text_width(const char *s,unsigned f){return measure(s,f);}
