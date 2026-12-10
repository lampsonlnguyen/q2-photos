/* SPDX-License-Identifier: GPL-3.0-or-later
 * Q2 framebuffer page flipping, following q2-arcade platform_q2.c and
 * q2-books Q2Framebuffer.cpp. Render only into a non-visible page; never
 * clear the visible page before completing its replacement. */
#ifndef QPHOTOS_PRESENT_H
#define QPHOTOS_PRESENT_H
#include <linux/fb.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef int (*FramePan)(void *,unsigned);
typedef struct {
 uint32_t *map,*scratch;unsigned stride,original,visible,target,rows;
 int can_pan;FramePan pan;void *ctx;
} Presenter;
static int presenter_init(Presenter *p,uint32_t *map,unsigned stride,unsigned rows,unsigned front,FramePan pan,void *ctx){
 memset(p,0,sizeof *p);
 if(!map||stride<H||rows<W||front>rows-W)return 0;
 p->map=map;p->stride=stride;p->rows=rows;p->visible=p->original=front;p->pan=pan;p->ctx=ctx;
 p->can_pan=pan&&rows>=2*W&&(front==0||front==W);
 if(!p->can_pan){
  p->scratch=malloc((size_t)W*H*sizeof(uint32_t));
  if(!p->scratch)return 0;
 }return 1;
}
static uint32_t *presenter_begin(Presenter *p,unsigned *pitch){
 if(p->scratch){*pitch=H;return p->scratch;}
 p->target=p->visible?0:W;*pitch=p->stride;
 return p->map+(size_t)p->target*p->stride;
}
static void presenter_copy(Presenter *p,const uint32_t *src,unsigned pitch){
 uint32_t *dst=p->map+(size_t)p->visible*p->stride;
 for(int x=0;x<W;x++)memcpy(dst+(size_t)x*p->stride,src+(size_t)x*pitch,H*sizeof(uint32_t));
}
static void presenter_show(Presenter *p){
 if(p->scratch){presenter_copy(p,p->scratch,H);return;}
 if(p->can_pan&&p->pan(p->ctx,p->target)==0){p->visible=p->target;return;}
 /* A rejected pan must not trigger another live clear/render. The hidden
  * page already contains the complete frame and remains our staging area. */
 p->can_pan=0;
 presenter_copy(p,p->map+(size_t)p->target*p->stride,p->stride);
}
static void presenter_close(Presenter *p){
 if(p->visible!=p->original&&p->pan)p->pan(p->ctx,p->original);
 free(p->scratch);p->scratch=NULL;
}
#endif
