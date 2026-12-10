/* SPDX-License-Identifier: GPL-3.0-or-later
 * WebP still and animated decoder. C-only and separate from the gallery.
 * Animation uses libwebp's composited RGBA frames, including disposal/blend.
 * Output is RGB24 at 10 Hz or a little-endian duration followed by RGB24.
 * Only one resized frame is retained. */
#include <webp/decode.h>
#include <webp/demux.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "metadata.h"
static int scale(const uint8_t *rgba,unsigned sw,unsigned sh,uint8_t *dst,int w,int h,unsigned o){
 if(!sw||!sh||(uint64_t)sw*sh>4000000)return 0;
 memset(dst,0,(size_t)w*h*3);unsigned rw=o>=5?sh:sw,rh=o>=5?sw:sh;int dw=w,dh=(int)((uint64_t)rh*w/rw);
 if(dh>h){dh=h;dw=(int)((uint64_t)rw*h/rh);}
 if(dw<1)dw=1;
 if(dh<1)dh=1;
 for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
  unsigned u=(unsigned)((uint64_t)x*rw/dw),v=(unsigned)((uint64_t)y*rh/dh),sx=o>=5?v:u,sy=o>=5?u:v;
  if(o==2||o==3||o==7||o==8)sx=sw-1-sx;
  if(o==3||o==4||o==6||o==7)sy=sh-1-sy;
  const uint8_t *p=rgba+4*((size_t)sy*sw+sx);
  uint8_t *q=dst+3*((size_t)(y+(h-dh)/2)*w+x+(w-dw)/2);
  for(int k=0;k<3;k++)q[k]=(uint8_t)(p[k]*p[3]/255);
 }
 return 1;
}
int main(int argc,char **argv){
 if(argc!=5)return 2;
 int w=atoi(argv[3]),h=atoi(argv[4]),timed=!strcmp(argv[2],"--timed"),stream=timed||!strcmp(argv[2],"--stream"),rc=1;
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
 unsigned orientation=metadata(argv[1]).orientation;
 int prev=0,total=0;int64_t timeline=0,next_sample=0;
 while(WebPAnimDecoderHasMoreFrames(dec)){
  uint8_t *rgba=NULL;int timestamp=0;
  if(!WebPAnimDecoderGetNext(dec,&rgba,&timestamp)||!rgba)goto end;
  int64_t delta=(int64_t)timestamp-prev;prev=timestamp;
  unsigned duration=delta>0&&delta<=0xffffff?(unsigned)delta:100;
  int frames=1;
  if(stream&&!timed){
   /* Sample the original timeline every 100ms instead of rounding each
    * frame up (which would turn a fast GIF/WebP into slow motion). */
   timeline+=duration;
   frames=next_sample<timeline?(int)((timeline-next_sample+99)/100):0;
   next_sample+=(int64_t)frames*100;
  }
  /* Decoding still composites every source frame, but discarded samples
   * do not need rescaling. Pipe backpressure bounds even very long holds. */
  if(frames&&!scale(rgba,info.canvas_width,info.canvas_height,pixels,w,h,orientation))goto end;
  for(int n=0;n<frames;n++){
   if(timed){unsigned char b[4]={duration,duration>>8,duration>>16,duration>>24};if(fwrite(b,1,4,out)!=4)goto end;}
   if(fwrite(pixels,3,(size_t)w*h,out)!=(size_t)w*h||fflush(out))goto end;
   total=1;
  }
  if(!stream)break;
 }
 rc=total?0:1;
end:
 if(in)fclose(in);if(out&&!stream&&fclose(out))rc=1;
 if(dec)WebPAnimDecoderDelete(dec);
 free(bytes);free(pixels);return rc;
}
