/* SPDX-License-Identifier: GPL-3.0-or-later
 * Optional isolated HEIF/AVIF primary-image decoder. No animation or Live Photo video. */
#include <libheif/heif.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv){
 if(argc!=5)return 2;
 int w=atoi(argv[3]),h=atoi(argv[4]),rc=1,stride=0;
 if(w<1||h<1||w>1024||h>1024)return 2;
 struct heif_context *ctx=heif_context_alloc();
 struct heif_image_handle *handle=NULL;struct heif_image *im=NULL;
 unsigned char *out=NULL;FILE *f=NULL;
 if(!ctx)goto end;
 if(heif_context_read_from_file(ctx,argv[1],NULL).code)goto end;
 if(heif_context_get_primary_image_handle(ctx,&handle).code)goto end;
 int iw=heif_image_handle_get_width(handle),ih=heif_image_handle_get_height(handle);
 if(iw<1||ih<1||(uint64_t)iw*ih>16000000)goto end;
 if(heif_decode_image(handle,&im,heif_colorspace_RGB,heif_chroma_interleaved_RGB,NULL).code)goto end;
 iw=heif_image_get_width(im,heif_channel_interleaved);ih=heif_image_get_height(im,heif_channel_interleaved);
 const uint8_t *p=heif_image_get_plane_readonly(im,heif_channel_interleaved,&stride);
 if(!p||iw<1||ih<1||(uint64_t)iw*ih>16000000||stride<iw*3)goto end;
 int dw=w,dh=(int)((int64_t)ih*w/iw);
 if(dh>h){dh=h;dw=(int)((int64_t)iw*h/ih);}if(dw<1)dw=1;if(dh<1)dh=1;
 out=calloc((size_t)w*h,3);if(!out)goto end;
 for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
  size_t src=(size_t)(y*ih/dh)*stride+3*(size_t)(x*iw/dw);
  size_t dst=3*((size_t)(y+(h-dh)/2)*w+x+(w-dw)/2);
  memcpy(out+dst,p+src,3);
 }
 f=fopen(argv[2],"wb");if(!f)goto end;
 rc=fwrite(out,1,(size_t)w*h*3,f)==(size_t)w*h*3?0:1;
 if(fclose(f))rc=1;
end:
 free(out);if(im)heif_image_release(im);if(handle)heif_image_handle_release(handle);if(ctx)heif_context_free(ctx);return rc;
}
