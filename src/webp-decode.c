/* SPDX-License-Identifier: GPL-3.0-or-later
 * WebP still and animated decoder. C-only and separate from the gallery.
 * Animation uses libwebp's composited RGBA frames, including disposal/blend.
 * Output is RGB24 at fixed 10 Hz; only one resized frame is retained. */
#include <webp/decode.h>
#include <webp/demux.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int scale(const uint8_t *rgba,unsigned sw,unsigned sh,uint8_t *dst,int w,int h){
 if(!sw||!sh||(uint64_t)sw*sh>4000000)return 0;
 memset(dst,0,(size_t)w*h*3);int dw=w,dh=(int)((uint64_t)sh*w/sw);
 if(dh>h){dh=h;dw=(int)((uint64_t)sw*h/sh);}
 if(dw<1)dw=1;
 if(dh<1)dh=1;
 for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
  const uint8_t *p=rgba+4*((size_t)((uint64_t)y*sh/dh)*sw+(uint64_t)x*sw/dw);
  uint8_t *q=dst+3*((size_t)(y+(h-dh)/2)*w+x+(w-dw)/2);
  for(int k=0;k<3;k++)q[k]=(uint8_t)(p[k]*p[3]/255);
 }
 return 1;
}
int main(int argc,char **argv){
 if(argc!=5)return 2;
 int w=atoi(argv[3]),h=atoi(argv[4]),stream=!strcmp(argv[2],"--stream"),rc=1;
 if(w<1||w>1024||h<1||h>1024)return 2;
 FILE *in=fopen(argv[1],"rb"),*out=NULL;uint8_t *bytes=NULL,*pixels=NULL;
 WebPAnimDecoder *dec=NULL;
 if(!in)goto end;
 if(fseek(in,0,SEEK_END))goto end;
 long len=ftell(in);if(len<12||len>16*1024*1024||fseek(in,0,SEEK_SET))goto end;
 bytes=malloc((size_t)len);pixels=malloc((size_t)w*h*3);
 if(!bytes||!pixels||fread(bytes,1,len,in)!=(size_t)len)goto end;
 fclose(in);in=NULL;
 WebPData data={bytes,(size_t)len};WebPBitstreamFeatures features;
 if(WebPGetFeatures(bytes,(size_t)len,&features)!=VP8_STATUS_OK||
    features.width<1||features.height<1||(uint64_t)features.width*features.height>4000000)goto end;
 WebPAnimDecoderOptions opt;if(!WebPAnimDecoderOptionsInit(&opt))goto end;
 opt.color_mode=MODE_RGBA;opt.use_threads=0;
 dec=WebPAnimDecoderNew(&data,&opt);if(!dec)goto end;
 WebPAnimInfo info;if(!WebPAnimDecoderGetInfo(dec,&info)||!info.canvas_width||!info.canvas_height||
 (uint64_t)info.canvas_width*info.canvas_height>4000000)goto end;
 out=stream?stdout:fopen(argv[2],"wb");if(!out)goto end;
 int prev=0,total=0;
 while(WebPAnimDecoderHasMoreFrames(dec)){
  uint8_t *rgba=NULL;int timestamp=0;
  if(!WebPAnimDecoderGetNext(dec,&rgba,&timestamp)||!rgba||
     !scale(rgba,info.canvas_width,info.canvas_height,pixels,w,h))goto end;
  int duration=timestamp-prev;prev=timestamp;
  int frames=stream?(duration<100?1:duration>10000?100:(duration+50)/100):1;
  for(int n=0;n<frames;n++){
   if(fwrite(pixels,3,(size_t)w*h,out)!=(size_t)w*h||fflush(out))goto end;
   if(++total>=6000){rc=0;goto end;}
  }
  if(!stream)break;
 }
 rc=total?0:1;
end:
 if(in)fclose(in);if(out&&!stream&&fclose(out))rc=1;
 if(dec)WebPAnimDecoderDelete(dec);
 free(bytes);free(pixels);return rc;
}
