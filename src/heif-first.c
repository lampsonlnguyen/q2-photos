/* SPDX-License-Identifier: GPL-3.0-or-later
 * Primary still only. Prefer a primary-associated thumbnail of adequate size;
 * with modern libheif, sample independent tiles without assembling a huge image. */
#include <libheif/heif.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MODERN (LIBHEIF_NUMERIC_VERSION >= ((1<<24)|(23<<16)))
static void fit(int iw,int ih,int w,int h,int *dw,int *dh){
 *dw=w;*dh=(int)((int64_t)ih*w/iw);
 if(*dh>h){*dh=h;*dw=(int)((int64_t)iw*h/ih);}
 if(*dw<1)*dw=1;
 if(*dh<1)*dh=1;
}
static int sample(struct heif_image *im,unsigned char *out,int w,int h){
 int iw=heif_image_get_width(im,heif_channel_interleaved),ih=heif_image_get_height(im,heif_channel_interleaved),stride=0;
 const uint8_t *p=heif_image_get_plane_readonly(im,heif_channel_interleaved,&stride);
 if(!p||iw<1||ih<1||(uint64_t)iw*ih>16000000||stride<iw*3)return 0;
 int dw,dh;fit(iw,ih,w,h,&dw,&dh);
 for(int y=0;y<dh;y++)for(int x=0;x<dw;x++){
  size_t src=(size_t)(y*ih/dh)*stride+3*(size_t)(x*iw/dw);
  size_t dst=3*((size_t)(y+(h-dh)/2)*w+x+(w-dw)/2);
  memcpy(out+dst,p+src,3);
 }
 return 1;
}
#if MODERN
static int tiles(const struct heif_image_handle *handle,struct heif_decoding_options *opt,unsigned char *out,int w,int h){
 struct heif_image_tiling t={0};t.version=1;
 if(heif_image_handle_get_image_tiling(handle,1,&t).code)return 0;
 if(!t.num_columns||!t.num_rows||(uint64_t)t.num_columns*t.num_rows<2||
    (uint64_t)t.num_columns*t.num_rows>256||!t.tile_width||!t.tile_height||
    !t.image_width||!t.image_height||t.image_width>16384||t.image_height>16384||(uint64_t)t.image_width*t.image_height>UINT64_C(67108864)||
    t.tile_width>8192||t.tile_height>8192||(uint64_t)t.tile_width*t.tile_height>8000000||t.left_offset>=t.tile_width||t.top_offset>=t.tile_height||
    (uint64_t)t.tile_width*t.num_columns<t.image_width+t.left_offset||
    (uint64_t)t.tile_height*t.num_rows<t.image_height+t.top_offset||t.number_of_extra_dimensions)return 0;
 int dw,dh;fit((int)t.image_width,(int)t.image_height,w,h,&dw,&dh);
 unsigned filled=0;
 for(uint32_t ty=0;ty<t.num_rows;ty++)for(uint32_t tx=0;tx<t.num_columns;tx++){
  int x0=dw,x1=0,y0=dh,y1=0;
  for(int x=0;x<dw;x++){uint32_t sx=(uint32_t)x*t.image_width/(uint32_t)dw+t.left_offset;if(sx/t.tile_width==tx){if(x<x0)x0=x;x1=x+1;}}
  for(int y=0;y<dh;y++){uint32_t sy=(uint32_t)y*t.image_height/(uint32_t)dh+t.top_offset;if(sy/t.tile_height==ty){if(y<y0)y0=y;y1=y+1;}}
  if(x0>=x1||y0>=y1)continue;
  struct heif_image *im=NULL;
  if(heif_image_handle_decode_image_tile(handle,&im,heif_colorspace_RGB,heif_chroma_interleaved_RGB,opt,tx,ty).code||!im){if(im)heif_image_release(im);return 0;}
  int stride=0,iw=heif_image_get_width(im,heif_channel_interleaved),ih=heif_image_get_height(im,heif_channel_interleaved);
  const uint8_t *p=heif_image_get_plane_readonly(im,heif_channel_interleaved,&stride);
  if(!p||iw<1||ih<1||iw>8192||ih>8192||stride<iw*3){heif_image_release(im);return 0;}
  for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
   uint32_t sx=((uint32_t)x*t.image_width/(uint32_t)dw+t.left_offset)%t.tile_width;
   uint32_t sy=((uint32_t)y*t.image_height/(uint32_t)dh+t.top_offset)%t.tile_height;
   if(sx>=(uint32_t)iw||sy>=(uint32_t)ih){heif_image_release(im);return 0;}
   memcpy(out+3*((size_t)(y+(h-dh)/2)*w+x+(w-dw)/2),p+(size_t)sy*stride+3*sx,3);filled++;
  }
  heif_image_release(im);
 }
 return filled==(unsigned)(dw*dh);
}
#endif
int main(int argc,char **argv){
 if(argc!=5)return 2;
 int w=atoi(argv[3]),h=atoi(argv[4]),rc=1;
 const char *failure="HEIC decode failed";
 if(w<1||h<1||w>1024||h>1024)return 2;
 struct heif_context *ctx=heif_context_alloc();
 struct heif_image_handle *handle=NULL,*thumb=NULL;
 struct heif_image *im=NULL;
 struct heif_decoding_options *opt=NULL;
 unsigned char *out=NULL;FILE *f=NULL;
 if(!ctx)goto end;
 if(!heif_have_decoder_for_format(heif_compression_HEVC)){failure="HEVC decoder unavailable";goto end;}
 heif_context_set_maximum_image_size_limit(ctx,8192);
 heif_context_set_max_decoding_threads(ctx,0);
#if MODERN
 struct heif_security_limits *limits=heif_context_get_security_limits(ctx);
 if(limits){limits->max_image_size_pixels=UINT64_C(67108864);limits->max_number_of_tiles=256;
 limits->max_items=2048;limits->max_memory_block_size=48*1024*1024;limits->max_total_memory=64*1024*1024;}
#endif
 struct heif_error error=heif_context_read_from_file(ctx,argv[1],NULL);
 if(error.code){failure=error.message;goto end;}
 error=heif_context_get_primary_image_handle(ctx,&handle);
 if(error.code){failure=error.message;goto end;}
 int iw=heif_image_handle_get_width(handle),ih=heif_image_handle_get_height(handle);
 if(iw<1||ih<1||iw>16384||ih>16384||(uint64_t)iw*ih>UINT64_C(67108864)){failure="HEIC dimensions exceed limit";goto end;}
 int dw,dh;fit(iw,ih,w,h,&dw,&dh);
 opt=heif_decoding_options_alloc();if(!opt)goto end;
 opt->convert_hdr_to_8bit=1;
#if MODERN
 opt->num_codec_threads=1;
 opt->autocorrect_broken_input=1;
#endif
 out=calloc((size_t)w*h,3);if(!out)goto end;
 heif_item_id ids[16];int nt=heif_image_handle_get_list_of_thumbnail_IDs(handle,ids,16);
 if(nt>16)nt=16;
 int fallback=-1;int64_t best=0;
 /* Use only thumbnails associated with the primary image, never another still. */
 for(int k=0;k<nt;k++){
  if(heif_image_handle_get_thumbnail(handle,ids[k],&thumb).code||!thumb)continue;
  int tw=heif_image_handle_get_width(thumb),th=heif_image_handle_get_height(thumb);
  int aspect=tw>0&&th>0&&tw<=2048&&th<=2048&&llabs((int64_t)tw*ih-(int64_t)th*iw)*20<=(int64_t)th*iw;
  if(aspect&&(int64_t)tw*th>best){best=(int64_t)tw*th;fallback=k;}
  /* A primary thumbnail within 75% of the target is usually adequate
   * on the Q2 panel and avoids decoding a multi-megapixel image. */
  if(aspect&&tw*4>=dw*3&&th*4>=dh*3&&
     !heif_decode_image(thumb,&im,heif_colorspace_RGB,heif_chroma_interleaved_RGB,opt).code&&
     im&&sample(im,out,w,h))goto write;
  if(im){heif_image_release(im);im=NULL;}
  heif_image_handle_release(thumb);thumb=NULL;
 }
#if MODERN
 if(tiles(handle,opt,out,w,h))goto write;
 memset(out,0,(size_t)w*h*3);
#endif
 /* Large non-grid images can exceed the worker's RAM budget. Prefer a
  * usable primary-associated preview rather than increasing that budget. */
 if((uint64_t)iw*ih>8000000&&fallback>=0)goto embedded;
 if((uint64_t)iw*ih>16000000){failure="HEIC too large without preview";goto embedded;}
 error=heif_decode_image(handle,&im,heif_colorspace_RGB,heif_chroma_interleaved_RGB,opt);
 if(!error.code&&im&&sample(im,out,w,h))goto write;
 if(error.code)failure=error.message;
 if(im){heif_image_release(im);im=NULL;}
embedded:
 if(fallback<0)goto end;
 memset(out,0,(size_t)w*h*3);
 error=heif_image_handle_get_thumbnail(handle,ids[fallback],&thumb);
 if(error.code||!thumb){failure="HEIC preview unavailable";goto end;}
 error=heif_decode_image(thumb,&im,heif_colorspace_RGB,heif_chroma_interleaved_RGB,opt);
 if(error.code||!im||!sample(im,out,w,h)){failure="HEIC preview decode failed";goto end;}
write:
 f=fopen(argv[2],"wb");if(!f)goto end;
 rc=fwrite(out,1,(size_t)w*h*3,f)==(size_t)w*h*3?0:1;
 if(fclose(f))rc=1;
end:
 if(rc)fprintf(stderr,"%.90s\n",failure?failure:"HEIC decode failed");
 free(out);if(im)heif_image_release(im);if(thumb)heif_image_handle_release(thumb);
 if(opt)heif_decoding_options_free(opt);if(handle)heif_image_handle_release(handle);if(ctx)heif_context_free(ctx);return rc;
}
