/* Render the production C UI into an emulated Q2 framebuffer. */
#define HOST 1
#define main photos_main
#include "../src/photos.c"
#undef main
#include <assert.h>
static uint32_t frame[W*H];
static void write_frame(const char *dir,const char *name){
 char p[512];snprintf(p,sizeof p,"%s/%s.ppm",dir,name);
 FILE *f=fopen(p,"wb");assert(f);fprintf(f,"P6\n%d %d\n255\n",W,H);
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){
  uint32_t c=frame[x*H+H-1-y];
  unsigned char rgb[]={c>>16,c>>8,c};assert(fwrite(rgb,1,3,f)==3);
 }assert(!fclose(f));
}
static void sample_thumbs(void){
 for(int i=0;i<SLOTS;i++){
  tile_state[i]=1;
  for(int y=0;y<TH;y++)for(int x=0;x<TW;x++){
   unsigned char *p=thumbs[i]+3*(y*TW+x);
   int mountain=y>TH/2+abs(x-TW/2)/2;
   p[0]=(unsigned char)(mountain?20+i*9:80+i*11+y/2);
   p[1]=(unsigned char)(mountain?75+i*5:135+y);
   p[2]=(unsigned char)(mountain?50+i*8:210-y);
  }
 }
}
int main(int argc,char **argv){
 assert(argc==2);fbmem=frame;stride=H;
 struct stat st={0};
 for(int i=0;i<16;i++){char p[80];snprintf(p,sizeof p,"/Photos/Landscape %02d.jpg",i+1);assert(append(p,&st));}
 enter_grid(0,count,0,0);selected=5;sync_grid();sample_thumbs();
 static const char *names[]={"minimal","classic","modern","classic-modern"};
 for(int theme_id=0;theme_id<4;theme_id++)for(int day=0;day<2;day++){
  char cfg[]="/tmp/photos-look-XXXXXX";int fd=mkstemp(cfg);assert(fd>=0);
  FILE *f=fdopen(fd,"w");assert(f);fprintf(f,"[IPOD]\nTHEME=%d\nLIGHT=%d\n",theme_id,day);fclose(f);
  look=read_look(cfg,NULL,NULL,12);unlink(cfg);
  bg=look.page;fg=look.ink;accent=look.pick;bar_bg=look.bar;bar_fg=look.ink;
  char name[80];screen=MENU;menu_choice=0;render();
  snprintf(name,sizeof name,"%s-%s-menu",names[theme_id],day?"light":"dark");write_frame(argv[1],name);
  screen=GRID;saved.layout=0;render();
  snprintf(name,sizeof name,"%s-%s-grid",names[theme_id],day?"light":"dark");write_frame(argv[1],name);
  saved.layout=1;flow_snap();render();
  snprintf(name,sizeof name,"%s-%s-flow",names[theme_id],day?"light":"dark");write_frame(argv[1],name);
  move_selection(1);flow_tick(flow_start+FLOW_MS/2);render();
  snprintf(name,sizeof name,"%s-%s-motion",names[theme_id],day?"light":"dark");write_frame(argv[1],name);
  selected=5;flow_snap();saved.layout=0;sync_grid();sample_thumbs();
  open_view();view_state=1;for(size_t k=0;k<sizeof shot;k+=3){shot[k]=64;shot[k+1]=130;shot[k+2]=190;}
  screen=OPTIONS;option_choice=2;render();
  snprintf(name,sizeof name,"%s-%s-options",names[theme_id],day?"light":"dark");write_frame(argv[1],name);
  screen=VIEW;info=1;render();snprintf(name,sizeof name,"%s-%s-viewer",names[theme_id],day?"light":"dark");write_frame(argv[1],name);
  back();
 }
 /* Actual album shelf with deterministic 1–4 photo mosaics. */
 for(int k=0;k<6;k++)for(int j=0;j<k%4+1;j++){char p[80];snprintf(p,sizeof p,"/Albums/Trip %d/%d.jpg",k,j);assert(append(p,&st));}
 qsort(photos,count,sizeof *photos,compare);make_albums();enter_albums(3);
 for(int i=first;i<hi&&i<first+SLOTS;i++)for(int k=0;k<collage_parts(i);k++){for(int j=0;j<TW*TH*3;j+=3){shot[j]=40+i*20;shot[j+1]=70+k*45;shot[j+2]=180-k*25;}collage_put(i-first,k,collage_parts(i),shot);}
 render();write_frame(argv[1],"albums-coverflow");move_selection(1);flow_tick(flow_start+FLOW_MS/2);render();write_frame(argv[1],"albums-motion");free(albums);
 free(order);for(int i=0;i<count;i++)free(photos[i].path);free(photos);
 puts("50 real C renderer framebuffer captures created.");return 0;
}
