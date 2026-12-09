/* SPDX-License-Identifier: GPL-3.0-or-later
 * Streaming QOI decoder based on the published QOI format specification.
 * Only a single resized output row is held while traversing the source. */
#ifndef QPHOTOS_QOI_H
#define QPHOTOS_QOI_H
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef struct {uint8_t r,g,b,a;} QoiPixel;
typedef struct {FILE *f;QoiPixel px,index[64];unsigned run;} Qoi;
static int qoi_byte(Qoi *q){return fgetc(q->f);}
static unsigned qoi_hash(QoiPixel p){return (p.r*3u+p.g*5u+p.b*7u+p.a*11u)%64;}
static int qoi_next(Qoi *q){
 if(q->run){q->run--;return 1;}
 int op=qoi_byte(q);if(op==EOF)return 0;
 QoiPixel *p=&q->px;
 if(op==0xfe||op==0xff){
  int r=qoi_byte(q),g=qoi_byte(q),b=qoi_byte(q),a=op==0xff?qoi_byte(q):p->a;
  if(r<0||g<0||b<0||a<0)return 0;
  *p=(QoiPixel){(uint8_t)r,(uint8_t)g,(uint8_t)b,(uint8_t)a};
 }else switch(op&0xc0){
  case 0:*p=q->index[op&63];break;
  case 0x40:p->r=(uint8_t)(p->r+((op>>4)&3)-2);p->g=(uint8_t)(p->g+((op>>2)&3)-2);p->b=(uint8_t)(p->b+(op&3)-2);break;
  case 0x80:{int b=qoi_byte(q);if(b<0)return 0;int dg=(op&63)-32;
   p->r=(uint8_t)(p->r+dg+((b>>4)&15)-8);p->g=(uint8_t)(p->g+dg);p->b=(uint8_t)(p->b+dg+(b&15)-8);break;}
  default:q->run=(unsigned)(op&63);break;
 }
 q->index[qoi_hash(*p)]=*p;return 1;
}
static uint32_t qoi_be(const unsigned char *p){return (uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static int qoi_decode(const char *path,const char *output,int w,int h){
 Qoi q={.px={0,0,0,255}};q.f=fopen(path,"rb");FILE *out=NULL;unsigned char *row=NULL,*blank=NULL;int rc=1;
 if(!q.f)goto end;
 unsigned char head[14];if(fread(head,1,14,q.f)!=14||memcmp(head,"qoif",4))goto end;
 unsigned sw=qoi_be(head+4),sh=qoi_be(head+8);
 if(!sw||!sh||sw>8192||sh>8192||(uint64_t)sw*sh>16000000||(head[12]!=3&&head[12]!=4)||head[13]>1)goto end;
 int dw=w,dh=(int)((uint64_t)sh*w/sw);
 if(dh>h){dh=h;dw=(int)((uint64_t)sw*h/sh);}
 if(dw<1)dw=1;if(dh<1)dh=1;
 int x0=(w-dw)/2,y0=(h-dh)/2,dy=0;
 row=calloc((size_t)w,3);blank=calloc((size_t)w,3);
 if(!row||!blank||(out=fopen(output,"wb"))==NULL)goto end;
 for(int y=0;y<y0;y++)if(fwrite(blank,3,w,out)!=(size_t)w)goto end;
 for(unsigned sy=0;sy<sh;sy++){
  int sample=dy<dh&&(uint64_t)dy*sh/dh==sy,dx=0;
  for(unsigned sx=0;sx<sw;sx++){
   if(!qoi_next(&q))goto end;
   if(sample)while(dx<dw&&(uint64_t)dx*sw/dw==sx){
    unsigned char *p=row+3*(x0+dx++);
    p[0]=(uint8_t)(q.px.r*q.px.a/255);p[1]=(uint8_t)(q.px.g*q.px.a/255);p[2]=(uint8_t)(q.px.b*q.px.a/255);
   }
  }
  if(sample){if(dx!=dw)goto end;
   while(dy<dh&&(uint64_t)dy*sh/dh==sy){if(fwrite(row,3,w,out)!=(size_t)w)goto end;dy++;}
  }
 }
 unsigned char endmark[8];if(q.run||dy!=dh||fread(endmark,1,8,q.f)!=8||memcmp(endmark,"\0\0\0\0\0\0\0\1",8)||fgetc(q.f)!=EOF)goto end;
 for(int y=y0+dh;y<h;y++)if(fwrite(blank,3,w,out)!=(size_t)w)goto end;
 rc=0;
end:
 if(out&&fclose(out))rc=1;
 if(q.f)fclose(q.f);free(row);free(blank);return rc;
}
#endif
