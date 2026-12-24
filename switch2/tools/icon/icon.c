#include <stdio.h>
#include <stdlib.h>
#include "ui_kit.h"
int main(int n, char **v){ UiCanvas c={malloc(1920*1080*4),1920,1080,1920}; ui_backdrop(&c);
 UiCanvas q={c.px+ (1354-330) +232*1920,660,660,1920};
 for(int y=0;y<660;y++)for(int x=0;x<660;x++){uint32_t*d=&q.px[y*1920+x];uint32_t o=0;for(int k=0;k<24;k+=8){float v=((*d>>k)&255)*1.3f;o|=(uint32_t)(v>255?255:v)<<k;}*d=o|0xff000000u;}
 for(int i=0;i<230;i++)ui_rect(&q,0,430+i,660,1,0,i<90?i*150/90:150);
 const char*t="GowIIINx2"; int px=98; int w=ui_text_width(UI_TITLE,px,t);
 ui_text_metal(&q,UI_TITLE,px,(660-w)/2,562,UI_RGB(255,232,180),UI_RGB(176,118,54),t);
 ui_key_band(&q,42,600,576,3,UI_GOLD,170);
 ui_frame(&q,0,0,660,660,UI_BRONZE,255,9);
 FILE*f=fopen(n > 1 ? v[1] : "icon.ppm", "wb");fprintf(f,"P6 660 660 255\n");for(int y=0;y<660;y++)for(int x=0;x<660;x++)fwrite(&q.px[y*1920+x],1,3,f);fclose(f);}
