#include "music_render.h"
#include "clock_render.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uint16_t memory[320*240+64];
int main(void){
 const char*names[]={"","长文件名 - 学习桌面音乐播放边界检查.mp3","ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789","G.E.M. 邓紫棋 - 唯一"};
 unsigned frames=0;
 for(int mode=0;mode<3;mode++)for(int variant=0;variant<5;variant++)for(int title=0;title<4;title++)for(int volume=0;volume<3;volume++){
  for(unsigned i=0;i<sizeof(memory)/sizeof(memory[0]);i++)memory[i]=0xa55a;
  music_view_t m={.mode=mode,.volume=volume*50,.index=variant?4:-1,.count=variant?5:0,.sd_ready=variant!=0,.audio_ready=true,.playing=variant==1,.paused=variant==2,.scanning=variant==3,.error=variant==4,.elapsed_ms=187234};
  snprintf(m.title,sizeof m.title,"%s",names[title]);
  music_render(memory+32,&m);
  for(int i=0;i<32;i++)if(memory[i]!=0xa55a||memory[320*240+32+i]!=0xa55a){fprintf(stderr,"Framebuffer guard damaged\n");return 2;}
  frames++;
 }
 printf("PASS: %u renderer mode/state/long-title/volume combinations, 64 framebuffer guard words intact.\n",frames);
 return 0;
}
