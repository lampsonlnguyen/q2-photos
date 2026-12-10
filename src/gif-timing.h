/* SPDX-License-Identifier: GPL-3.0-or-later
 * GIF graphic-control delay reader. The firmware FFmpeg still handles actual
 * compositing, transparency and disposal; one source image maps to one raw
 * frame with -vsync 0. Only the current delay is retained. */
#ifndef QPHOTOS_GIF_TIMING_H
#define QPHOTOS_GIF_TIMING_H
#include <stdio.h>
#include <string.h>
static int gif_skip(FILE *f,unsigned n){return !fseek(f,(long)n,SEEK_CUR);}
static int gif_blocks(FILE *f){
 for(unsigned k=0;k<1048576;k++){
  int n=fgetc(f);if(n<0)return 0;if(!n)return 1;
  if(!gif_skip(f,(unsigned)n))return 0;
 }return 0;
}
static int gif_header(FILE *f){
 unsigned char h[13];
 if(fread(h,1,sizeof h,f)!=sizeof h||
    (memcmp(h,"GIF87a",6)&&memcmp(h,"GIF89a",6))||
    !(h[6]||h[7])||!(h[8]||h[9]))return 0;
 return !(h[10]&128)||gif_skip(f,3u<<(1+(h[10]&7)));
}
/* 1 = image with delay, 0 = end, -1 = invalid/truncated. GIF durations
 * are centiseconds; absent or zero delay gets the same 100ms default
 * as the FFmpeg demuxer configured with -min_delay 1. */
static int gif_delay(FILE *f,unsigned *ms){
 unsigned delay=100;
 for(unsigned k=0;k<65536;k++){
  int tag=fgetc(f);
  if(tag==0x3b)return 0;
  if(tag==0x21){
   int ext=fgetc(f);
   if(ext==0xf9){
    unsigned char b[6];if(fread(b,1,6,f)!=6||b[0]!=4||b[5])return -1;
    unsigned cs=b[2]|(unsigned)b[3]<<8;delay=cs?cs*10:100;
   }else{
    if(ext<0||!gif_blocks(f))return -1;
    if(ext==0x01)delay=100; /* plain text consumes graphic control */
   }
  }else if(tag==0x2c){
   unsigned char d[9];if(fread(d,1,9,f)!=9)return -1;
   if((d[8]&128)&&!gif_skip(f,3u<<(1+(d[8]&7))))return -1;
   if(fgetc(f)<0||!gif_blocks(f))return -1;
   *ms=delay;return 1;
  }else return -1;
 }return -1;
}
#endif
