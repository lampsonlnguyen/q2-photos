/* SPDX-License-Identifier: GPL-3.0-or-later
 * Bounded image header and TIFF/EXIF reader; no decoder dependencies. */
#ifndef QPHOTOS_METADATA_H
#define QPHOTOS_METADATA_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {unsigned w,h,orientation,jpeg_dct;char camera[80],date[24];} Metadata;
static uint16_t meta16(const unsigned char *p,int le){return le?(uint16_t)(p[0]|p[1]<<8):(uint16_t)(p[1]|p[0]<<8);}
static uint32_t meta32(const unsigned char *p,int le){
 return le?(uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24:
 (uint32_t)p[3]|(uint32_t)p[2]<<8|(uint32_t)p[1]<<16|(uint32_t)p[0]<<24;
}
static uint32_t meta24(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16;}
static void meta_text(char *out,size_t cap,const unsigned char *p,size_t n){
 size_t j=0;for(size_t i=0;i<n&&j+1<cap&&p[i];i++){if(p[i]>=32&&p[i]!=127)out[j++]=(char)p[i];}out[j]=0;
}
static void meta_ifd(Metadata *m,const unsigned char *p,size_t n,uint32_t off,int le,int sub){
 if(off>n||n-off<2)return;
 unsigned k=meta16(p+off,le);if(k>512||k>(n-off-2)/12)return;
 for(unsigned i=0;i<k;i++){
  const unsigned char *e=p+off+2+12*i;unsigned tag=meta16(e,le),type=meta16(e+2,le);
  uint32_t len=meta32(e+4,le),v=type==3?meta16(e+8,le):meta32(e+8,le);
  if(!sub&&len==1&&(type==3||type==4)){
   if(tag==0x112&&v>=1&&v<=8)m->orientation=v;
   else if(tag==0x100&&!m->w)m->w=v;
   else if(tag==0x101&&!m->h)m->h=v;
   else if(tag==0x8769&&type==4&&v!=off)meta_ifd(m,p,n,v,le,1);
  }
  if(type==2&&len&&len<=4096){
   const unsigned char *t=e+8;
   if(len>4){uint32_t pos=meta32(e+8,le);if(pos>n||len>n-pos)continue;t=p+pos;}
   if(tag==0x110&&!sub)meta_text(m->camera,sizeof m->camera,t,len);
   else if(tag==0x10f&&!sub&&!m->camera[0])meta_text(m->camera,sizeof m->camera,t,len);
   else if(tag==0x9003||(!m->date[0]&&tag==0x132))meta_text(m->date,sizeof m->date,t,len);
  }
 }
}
static void meta_tiff(Metadata *m,const unsigned char *p,size_t n){
 if(n>=6&&!memcmp(p,"Exif\0\0",6)){p+=6;n-=6;}
 if(n<8||p[0]!=p[1]||(p[0]!='I'&&p[0]!='M'))return;
 int le=p[0]=='I';if(meta16(p+2,le)!=42)return;
 meta_ifd(m,p,n,meta32(p+4,le),le,0);
}
static void meta_chunk(FILE *f,Metadata *m,uint32_t n){
 if(n<8||n>65536){if(n<=0x7fffffffu)(void)fseek(f,(long)n,SEEK_CUR);return;}
 unsigned char *p=malloc(n);if(!p)return;
 if(fread(p,1,n,f)==n)meta_tiff(m,p,n);
 free(p);
}
static Metadata metadata(const char *path){
 Metadata m={.orientation=1};FILE *f=fopen(path,"rb");if(!f)return m;
 unsigned char b[32]={0};size_t n=fread(b,1,sizeof b,f);
 if(n>=24&&!memcmp(b,"\x89PNG\r\n\x1a\n",8)){m.w=meta32(b+16,0);m.h=meta32(b+20,0);}
 else if(n>=10&&(!memcmp(b,"GIF87a",6)||!memcmp(b,"GIF89a",6))){m.w=meta16(b+6,1);m.h=meta16(b+8,1);}
 else if(n>=26&&!memcmp(b,"BM",2)){
  uint32_t dib=meta32(b+14,1);
  if(dib==12){m.w=meta16(b+18,1);m.h=meta16(b+20,1);}
  else if(dib>=40){int32_t w=(int32_t)meta32(b+18,1),h=(int32_t)meta32(b+22,1);if(w>0)m.w=(unsigned)w;if(h!=INT32_MIN)m.h=(unsigned)(h<0?-h:h);}
 }
 else if(n>=14&&!memcmp(b,"qoif",4)){m.w=meta32(b+4,0);m.h=meta32(b+8,0);}
 else if(n>=12&&!memcmp(b,"RIFF",4)&&!memcmp(b+8,"WEBP",4)){
  uint32_t total=meta32(b+4,1);if(total<4||total>0x7ffffff7u)goto done;
  uint32_t off=12,end=total+8;
  for(int k=0;k<1024&&off<=end&&end-off>=8;k++){
   if(fseek(f,(long)off,SEEK_SET)||fread(b,1,8,f)!=8)break;
   uint32_t len=meta32(b+4,1);if(len>end-off-8)break;
   if(!memcmp(b,"VP8X",4)&&len>=10){if(fread(b+8,1,10,f)==10){m.w=meta24(b+12)+1;m.h=meta24(b+15)+1;}}
   else if(!memcmp(b,"VP8 ",4)&&len>=10&&!m.w){if(fread(b+8,1,10,f)==10&&!memcmp(b+11,"\x9d\x01\x2a",3)){m.w=meta16(b+14,1)&0x3fff;m.h=meta16(b+16,1)&0x3fff;}}
   else if(!memcmp(b,"VP8L",4)&&len>=5&&!m.w){if(fread(b+8,1,5,f)==5&&b[8]==0x2f){uint32_t v=meta32(b+9,1);m.w=(v&0x3fff)+1;m.h=((v>>14)&0x3fff)+1;}}
   else if(!memcmp(b,"EXIF",4))meta_chunk(f,&m,len);
   if(len==UINT32_MAX)break;
   uint32_t step=8+len+(len&1);if(step>end-off)break;off+=step;
  }
 }
 else if(n>=2&&b[0]==0xff&&b[1]==0xd8){
  if(fseek(f,2,SEEK_SET))goto done;
  for(int k=0;k<512;k++){
   int lead=fgetc(f),marker=fgetc(f);if(lead!=0xff||marker==EOF)break;
   while(marker==0xff)marker=fgetc(f);
   if(marker==0xda||marker==0xd9||marker==EOF)break;
   if(marker==0xd8||marker==1||(marker>=0xd0&&marker<=0xd7))continue;
   if(fread(b,1,2,f)!=2)break;
   unsigned len=meta16(b,0);if(len<2)break;len-=2;
   if(marker==0xe1){meta_chunk(f,&m,len);continue;}
   if(marker>=0xc0&&marker<=0xcf&&marker!=0xc4&&marker!=0xc8&&marker!=0xcc&&len>=5){
    if(fread(b,1,5,f)!=5)break;
    m.h=meta16(b+1,0);m.w=meta16(b+3,0);m.jpeg_dct=marker==0xc0||marker==0xc1||marker==0xc2;len-=5;
   }
   if(fseek(f,(long)len,SEEK_CUR))break;
  }
 }else if(n>=8&&((b[0]=='I'&&b[1]=='I')||(b[0]=='M'&&b[1]=='M'))){
  unsigned char *p=malloc(65536);if(p){rewind(f);size_t len=fread(p,1,65536,f);meta_tiff(&m,p,len);free(p);}
 }
done:
 fclose(f);if(m.w>65535||m.h>65535)m.w=m.h=0;return m;
}
#endif
