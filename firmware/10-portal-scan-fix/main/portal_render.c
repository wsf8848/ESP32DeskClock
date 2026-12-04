#include "portal_render.h"
#include "clock_render.h"
#include "clock_network.h"
#include <stdio.h>
#include <string.h>
#define RGB(r,g,b) ((((r)>>3)<<11)|(((g)>>2)<<5)|((b)>>3))
static void box(uint16_t *f,int x,int y,int w,int h,uint16_t c) {
 for(int j=y;j<y+h&&j<240;j++)for(int i=x;i<x+w&&i<320;i++)if(i>=0&&j>=0)f[j*320+i]=c;
}
static void text(uint16_t*f,int x,int y,const char*s,uint16_t c) {clock_draw_text(f,x,y,s,4,c,310);}
void portal_render(uint16_t*f,const clock_portal_view_t*v) {
 const uint16_t white=RGB(236,245,252),cyan=RGB(84,217,244),muted=RGB(128,153,172);
 for(int i=0;i<320*240;i++)f[i]=RGB(7,12,20);
 text(f,12,14,"< 返回",cyan);text(f,90,14,"Wi-Fi 网页配网",white);
 box(f,12,40,296,1,RGB(34,56,74));
 text(f,16,52,"手机连接下方热点",white);
 text(f,16,77,v->active?v->ssid:"点击开启配网",cyan);
 char b[80];snprintf(b,sizeof b,"密码  %s",v->active?v->key:"--");text(f,16,101,b,white);
 text(f,16,125,"浏览器  192.168.4.1",white);
 clock_network_diag_t d;clock_network_diag(&d);
 text(f,16,151,d.provision_pending?"正在连接 验证后永久保存":clock_network_online()?"已连接 自动校时和更新天气":"支持2.4GHz 保存成功后自动连接",muted);
 box(f,12,180,141,42,RGB(16,45,61));box(f,166,180,142,42,RGB(16,29,42));
 text(f,25,193,v->active?"重新开启热点":"开启配网热点",cyan);
 text(f,190,193,"关闭热点",muted);
}
