#include "clock_render.h"
#include "music_render.h"
#include <stdio.h>
#include <string.h>
static unsigned short storage[320*240+64];
int main(void){
 int cases=0;const char*cities[]={"广州","乌鲁木齐","呼和浩特市","北京市朝阳区",""};
 int temperatures[]={-99,-15,0,9,28,50};
 int codes[]={0,2,3,45,61,71,95};
 for(int c=0;c<5;c++)for(int t=0;t<6;t++)for(int q=0;q<7;q++) {
  for(int i=0;i<320*240+64;i++)storage[i]=0xabcd;
  clock_view_t v;clock_view_demo(&v,true);snprintf(v.city,sizeof v.city,"%s",cities[c]);
  v.hour=(c*7+t)%24;v.minute=(q*9+t)%60;v.second=(q*7+t)%60;v.temperature=temperatures[t];v.weather_code=codes[q];v.humidity=t==0?0:t==5?100:66;v.weather_stale=c==2;v.time_valid=c!=4;v.weather_valid=c!=3;
  clock_render(storage+32,&v);clock_render_settings_button(storage+32);
  for(int i=0;i<32;i++)if(storage[i]!=0xabcd||storage[320*240+32+i]!=0xabcd){puts("FAIL framebuffer bounds");return 2;}
  cases++;
 }
 printf("PASS %d real shared-C framebuffer guard cases: negative temperature/long city/unknown/stale/rain/snow/thunder/humidity0-100.\n",cases);return 0;
}
