/* Tests the same presenter used on the MIPS device. */
#include <assert.h>
#include <stdio.h>
enum { W=375,H=320,PITCH=328 };
#include "../src/present.h"
static uint32_t pixels[2*W*PITCH];
typedef struct {unsigned visible,calls;int fail;} Fake;
static int pan(void *ctx,unsigned offset){
 Fake *f=ctx;f->calls++;
 if(f->fail)return -1;
 f->visible=offset;return 0;
}
static void paint(uint32_t *p,unsigned pitch,uint32_t c){
 for(int x=0;x<W;x++)for(int y=0;y<H;y++)p[(size_t)x*pitch+y]=c;
}
static void check(unsigned off,uint32_t c){
 for(int x=0;x<W;x++)for(int y=0;y<H;y++)assert(pixels[(size_t)(off+x)*PITCH+y]==c);
}
int main(void){
 Presenter p;unsigned pitch;Fake f={0};uint32_t *back;
 memset(pixels,0,sizeof pixels);
 assert(presenter_init(&p,pixels,PITCH,2*W,0,pan,&f));
 back=presenter_begin(&p,&pitch);assert(back==pixels+W*PITCH&&pitch==PITCH);
 paint(back,pitch,0x11111111);check(0,0);presenter_show(&p);
 assert(f.visible==W&&p.visible==W);check(W,0x11111111);
 back=presenter_begin(&p,&pitch);paint(back,pitch,0x22222222);check(W,0x11111111);
 presenter_show(&p);assert(f.visible==0);check(0,0x22222222);
 back=presenter_begin(&p,&pitch);paint(back,pitch,0x33333333);presenter_show(&p);
 presenter_close(&p);assert(f.visible==0);
 /* Failed pan: completed hidden frame is copied, subsequent frames still
  * render offscreen, with no repeated pan attempts. */
 f=(Fake){.fail=1};assert(presenter_init(&p,pixels,PITCH,2*W,0,pan,&f));
 back=presenter_begin(&p,&pitch);paint(back,pitch,0x44444444);check(0,0x22222222);
 presenter_show(&p);assert(f.calls==1&&!p.can_pan);check(0,0x44444444);
 back=presenter_begin(&p,&pitch);paint(back,pitch,0x55555555);check(0,0x44444444);
 presenter_show(&p);assert(f.calls==1);check(0,0x55555555);presenter_close(&p);
 /* One page with padded pitch: scratch image not live drawing. */
 f=(Fake){0};assert(presenter_init(&p,pixels,PITCH,W,0,pan,&f));
 back=presenter_begin(&p,&pitch);assert(pitch==H&&back!=pixels);
 paint(back,pitch,0x66666666);check(0,0x55555555);presenter_show(&p);
 assert(!f.calls);check(0,0x66666666);assert(pixels[H]==0);presenter_close(&p);
 assert(!presenter_init(&p,pixels,PITCH,W,1,pan,&f));
 assert(presenter_init(&p,pixels,PITCH,2*W,W,pan,&f));
 f.visible=W;back=presenter_begin(&p,&pitch);paint(back,pitch,0x77777777);presenter_show(&p);
 assert(f.visible==0);presenter_close(&p);assert(f.visible==W);
 puts("Framebuffer hidden-page render, page flip, exit restoration and single-page fallback passed.");
 return 0;
}
