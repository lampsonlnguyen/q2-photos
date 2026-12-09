/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { W=375,H=320,TW=88,TH=76,COLS=4,ROWS=3,SLOTS=12,MAX_FILES=20000,MAX_PATH_BYTES=4*1024*1024 };
#define SOCKET_PATH "/tmp/q2-qphotos.input.sock"
#define HEIF_HELPER "/mnt/mmc/.qphotos/heif-first"
typedef struct {char *path;} Photo;
static Photo *photos;
static int count, capacity, truncated;
static size_t path_bytes;
static volatile sig_atomic_t stopping;
static void stop_signal(int sig){(void)sig;stopping=1;}
static long long now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (long long)t.tv_sec*1000+t.tv_nsec/1000000;}
static const char *ext(const char *p){const char *b=strrchr(p,'/');const char *d=strrchr(b?b+1:p,'.');return d?d+1:"";}
static const char *basename_of(const char *p){const char *b=strrchr(p,'/');return b?b+1:p;}
static int eq(const char *a,const char *b){return !strcasecmp(a,b);}
static int is_heif(const char *p){const char *e=ext(p);return eq(e,"heic")||eq(e,"heif")||eq(e,"hif")||eq(e,"avif");}
static const char *raw_format(const char *p){
 const char *e=ext(p);
 if(eq(e,"rgb565")||eq(e,"rg565")||eq(e,"rgb565le"))return "rgb565le";
 if(eq(e,"rgb565be"))return "rgb565be";
 if(eq(e,"rgba8888")||eq(e,"rg8888")||eq(e,"rgba"))return "rgba";
 if(eq(e,"rgb8888")||eq(e,"rgbx8888"))return "rgb0";
 if(eq(e,"bgra8888")||eq(e,"bgra"))return "bgra";
 if(eq(e,"rgb888")||eq(e,"rgb24"))return "rgb24";
 return NULL;
}
static int supported(const char *p){
 static const char *formats[]={"jpg","jpeg","jpe","jfif","png","gif","webp","bmp","tif","tiff","ico","ppm","pgm","pbm","pnm","tga","qoi"};
 if(is_heif(p)||raw_format(p))return 1;
 for(size_t i=0;i<sizeof formats/sizeof *formats;i++)if(eq(ext(p),formats[i]))return 1;
 return 0;
}
static int append(const char *p){
 size_t n=strlen(p)+1;
 if(count>=MAX_FILES||path_bytes+n>MAX_PATH_BYTES){truncated=1;return 0;}
 if(count==capacity){int next=capacity?capacity*2:128;Photo *q=realloc(photos,(size_t)next*sizeof *q);if(!q){truncated=1;return 0;}photos=q;capacity=next;}
 char *copy=strdup(p);if(!copy){truncated=1;return 0;}
 photos[count++].path=copy;path_bytes+=n;return 1;
}
static void scan(const char *root,int depth){
 if(depth>32||truncated||stopping)return;
 DIR *d=opendir(root);if(!d)return;
 struct dirent *e;
 while(!truncated&&!stopping&&(e=readdir(d))){
  if(e->d_name[0]=='.'||eq(e->d_name,"System Volume Information")||eq(e->d_name,"$RECYCLE.BIN"))continue;
  char p[4096];int n=snprintf(p,sizeof p,"%s/%s",root,e->d_name);if(n<0||(size_t)n>=sizeof p)continue;
  struct stat st;if(lstat(p,&st))continue;
  if(S_ISDIR(st.st_mode))scan(p,depth+1);
  else if(S_ISREG(st.st_mode)&&supported(p))append(p);
 }
 closedir(d);
}
static int compare(const void *a,const void *b){const Photo *x=a,*y=b;int n=strcasecmp(x->path,y->path);return n?n:strcmp(x->path,y->path);}
static int raw_size(const char *p,const char *fmt,unsigned *w,unsigned *h){
 char side[4096], extra;unsigned a=0,b=0;
 const char *s=strrchr(basename_of(p),'_');
 if(!s||sscanf(s+1,"%ux%u%c",&a,&b,&extra)!=3||extra!='.'){
  int n=snprintf(side,sizeof side,"%s.size",p);if(n<0||(size_t)n>=sizeof side)return 0;
  FILE *f=fopen(side,"r");if(!f)return 0;
  int ok=fscanf(f,"%u %u",&a,&b)==2;fclose(f);if(!ok)return 0;
 }
 unsigned bytes=strstr(fmt,"565")?2:eq(fmt,"rgb24")?3:4;
 struct stat st;
 if(!a||!b||a>8192||b>8192||(uint64_t)a*b>16000000||stat(p,&st)||st.st_size<0||
    (uint64_t)st.st_size!=(uint64_t)a*b*bytes)return 0;
 *w=a;*h=b;return 1;
}
typedef struct {pid_t pid;int index,w,h;long long deadline;char temp[80];} Job;
static Job job;
static void cancel_job(void){
 if(job.pid>0){kill(job.pid,SIGKILL);while(waitpid(job.pid,NULL,0)<0&&errno==EINTR){}}
 if(job.temp[0])unlink(job.temp);
 memset(&job,0,sizeof job);
}
static int start_job(const char *path,int index,int w,int h){
 const char *fmt=raw_format(path);unsigned rw=0,rh=0;
 if(fmt&&!raw_size(path,fmt,&rw,&rh))return 0;
 char temp[]="/tmp/qphotos-XXXXXX";int fd=mkstemp(temp);if(fd<0)return 0;close(fd);
 pid_t pid=fork();
 if(pid<0){unlink(temp);return 0;}
 if(pid==0){
  int priority=nice(10);(void)priority;
#ifndef HOST
  struct rlimit lim={96*1024*1024,96*1024*1024};(void)setrlimit(RLIMIT_AS,&lim);
#endif
  char size[40],filter[180],ww[16],hh[16];
  snprintf(size,sizeof size,"%ux%u",rw,rh);snprintf(ww,sizeof ww,"%d",w);snprintf(hh,sizeof hh,"%d",h);
  snprintf(filter,sizeof filter,"scale=%d:%d:force_original_aspect_ratio=decrease,pad=%d:%d:(ow-iw)/2:(oh-ih)/2:black,setsar=1",w,h,w,h);
  if(is_heif(path)){
#ifdef HOST
   const char *helper=getenv("QPHOTOS_HEIF_HELPER");if(!helper)helper=HEIF_HELPER;
#else
   const char *helper=HEIF_HELPER;
#endif
   if(access(helper,X_OK)==0)execl(helper,helper,path,temp,ww,hh,(char*)NULL);
  }
#ifdef HOST
  const char *ff=getenv("QPHOTOS_FFMPEG");if(!ff)ff="/usr/bin/ffmpeg";
#else
  const char *ff="/usr/bin/ffmpeg";
#endif
  if(fmt)execl(ff,ff,"-nostdin","-v","error","-y","-protocol_whitelist","file,pipe","-threads","1","-filter_threads","1","-f","rawvideo","-pixel_format",fmt,"-video_size",size,"-i",path,"-an","-sn","-dn","-frames:v","1","-vf",filter,"-f","rawvideo","-pix_fmt","rgb24","-threads","1",temp,(char*)NULL);
  else execl(ff,ff,"-nostdin","-v","error","-y","-protocol_whitelist","file,pipe","-threads","1","-filter_threads","1","-i",path,"-an","-sn","-dn","-frames:v","1","-vf",filter,"-f","rawvideo","-pix_fmt","rgb24","-threads","1",temp,(char*)NULL);
  _exit(127);
 }
 job.pid=pid;job.index=index;job.w=w;job.h=h;job.deadline=now_ms()+20000;strcpy(job.temp,temp);return 1;
}
static int finish_job(uint8_t *dst){
 int status=0;pid_t p=waitpid(job.pid,&status,WNOHANG);
 if(!p&&now_ms()<job.deadline)return 0;
 if(p<0&&errno==EINTR)return 0;
 if(!p){cancel_job();return -1;}
 int ok=p>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0;
 if(ok){FILE *f=fopen(job.temp,"rb");size_t n=(size_t)job.w*job.h*3;
  ok=f&&fread(dst,1,n,f)==n&&fgetc(f)==EOF;if(f)fclose(f);}
 unlink(job.temp);memset(&job,0,sizeof job);return ok?1:-1;
}

static uint8_t thumbs[SLOTS][TW*TH*3],shot[W*H*3];
static signed char tile_state[SLOTS],view_state;
static int selected,first,view,info=1,zoom,slideshow,wheel,light;
static long long next_slide,centre_down=-1;
static int touch_x=-1,touch_y;
static uint32_t *fbmem;static unsigned stride;
static uint32_t fg=0xffffff,bg=0x17191d,accent=0x3276da;
static void pixel(int x,int y,uint32_t rgb){if((unsigned)x<W&&(unsigned)y<H)fbmem[(size_t)x*stride+H-1-y]=0xff000000u|rgb;}
static void rect(int x,int y,int w,int h,uint32_t rgb){for(int i=x;i<x+w;i++)for(int j=y;j<y+h;j++)pixel(i,j,rgb);}
static const uint8_t letters[36][5]={
 {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},{127,73,73,73,65},{127,9,9,9,1},
 {62,65,73,73,122},{127,8,8,8,127},{0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
 {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},{62,65,81,33,94},{127,9,25,41,70},
 {70,73,73,73,49},{1,1,127,1,1},{63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},
 {7,8,112,8,7},{97,81,73,69,67},{62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
 {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30}};
static void label(int x,int y,const char *s,uint32_t c,int scale){
 for(;*s&&x+6*scale<W;s++){
  unsigned ch=(unsigned char)*s;if(ch>=128){if((ch&0xc0)==0x80)continue;ch='?';}
  ch=(unsigned)toupper((int)ch);const uint8_t *g=NULL;
  if(ch>='A'&&ch<='Z')g=letters[ch-'A'];else if(ch>='0'&&ch<='9')g=letters[26+ch-'0'];
  uint8_t other[5]={0,0,0,0,0};
  if(!g){if(ch=='.')other[2]=64;else if(ch=='-')other[1]=other[2]=other[3]=8;
   else if(ch==':' )other[2]=36;else if(ch=='/' ){other[0]=64;other[1]=32;other[2]=16;other[3]=8;other[4]=4;}
   else if(ch!=' '){other[0]=2;other[1]=1;other[2]=81;other[3]=9;other[4]=6;}
   g=other;
  }
  for(int a=0;a<5;a++)for(int b=0;b<7;b++)if(g[a]&(1<<b))rect(x+a*scale,y+b*scale,scale,scale,c);
  x+=6*scale;
 }
}
static void image(const uint8_t *p,int sw,int sh,int x,int y,int w,int h,int factor){
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){
  int sx=(i*sw/w-sw/2)/factor+sw/2,sy=(j*sh/h-sh/2)/factor+sh/2;
  if(sx<0)sx=0;
  if(sx>=sw)sx=sw-1;
  if(sy<0)sy=0;
  if(sy>=sh)sy=sh-1;
  const uint8_t *q=p+3*((size_t)sy*sw+sx);pixel(x+i,y+j,(uint32_t)q[0]<<16|(uint32_t)q[1]<<8|q[2]);
 }
}
static void render(void){
 char text[128];rect(0,0,W,H,view?0:bg);
 if(!count){label(12,12,"PHOTOS",fg,2);label(20,125,"NO PHOTOS FOUND",fg,2);label(20,170,"RETURN TO EXIT",fg,1);return;}
 if(view){
  if(view_state==1)image(shot,W,H,0,0,W,H,zoom?2:1);
  else label(15,140,view_state<0?"CANNOT OPEN PHOTO":"LOADING PHOTO",0xffffff,2);
  if(info||view_state!=1){
   rect(0,276,W,44,0x101216);snprintf(text,sizeof text,"%d / %d%s%s",selected+1,count,slideshow?"  SLIDESHOW":"",zoom?"  2X":"");
   label(8,280,text,0xffffff,1);label(8,295,basename_of(photos[selected].path),0xffffff,1);
  }
  return;
 }
 label(8,9,"PHOTOS",fg,2);snprintf(text,sizeof text,"%d / %d%s",selected+1,count,truncated?"+":"");label(230,12,text,fg,1);
 for(int i=0;i<SLOTS&&first+i<count;i++){
  int x=5+(i%COLS)*93,y=36+(i/COLS)*81;
  rect(x-2,y-2,TW+4,TH+4,first+i==selected?accent:bg);rect(x,y,TW,TH,0x333740);
  if(tile_state[i]==1)image(thumbs[i],TW,TH,x,y,TW,TH,1);
  else label(x+6,y+32,tile_state[i]<0?"ERROR":"...",0xffffff,1);
 }
 rect(0,282,W,38,bg);label(8,285,basename_of(photos[selected].path),fg,1);label(8,303,"CENTRE OPEN / RETURN EXIT",fg,1);
}
static void reset_view(void){cancel_job();view_state=0;zoom=0;next_slide=now_ms()+5000;}
static void move_selection(int delta){
 if(!count||!delta)return;
 int next=(selected+delta)%count;if(next<0)next+=count;
 if(next==selected)return;
 selected=next;
 if(view){reset_view();return;}
 int page=(selected/SLOTS)*SLOTS;
 if(first!=page){cancel_job();first=page;memset(tile_state,0,sizeof tile_state);}
}
static void open_view(void){if(!count)return;view=1;info=1;reset_view();}
static void back(void){
 if(view){cancel_job();view=slideshow=zoom=0;int page=(selected/SLOTS)*SLOTS;if(first!=page){first=page;memset(tile_state,0,sizeof tile_state);}}
 else stopping=1;
}
static void input(const char *m){
 int v,x,y;char kind;
 if(sscanf(m,"w %d",&v)==1&&v>=-2000&&v<=2000){wheel-=v;int n=wheel/13;wheel%=13;move_selection(n);return;}
 if(sscanf(m,"k %c %d",&kind,&v)==2){
  if(v==218&&kind=='d'&&centre_down<0)centre_down=now_ms();
  if(v==218&&kind=='u'){long long held=centre_down<0?0:now_ms()-centre_down;centre_down=-1;
   if(!view)open_view();else if(held>=600){slideshow=!slideshow;next_slide=now_ms()+5000;}else info=!info;}
  if(v==170&&kind=='u')back();
  return;
 }
 if(sscanf(m,"t %c %d %d",&kind,&x,&y)!=3||x<0||x>=W||y<0||y>=H)return;
 if(kind=='d'){touch_x=x;touch_y=y;}
 else if(kind=='u'&&touch_x>=0){
  int dx=x-touch_x,dy=y-touch_y;
  if(view){
   if(abs(dx)>40&&abs(dx)>abs(dy))move_selection(dx<0?1:-1);
   else if(abs(dy)<20&&abs(dx)<20){if(y<65)zoom=!zoom;else info=!info;}
  }else if(abs(dy)>45)move_selection(dy<0?SLOTS:-SLOTS);
  else if(abs(dx)<20&&abs(dy)<20&&y>=36&&y<279){
   int i=first+((y-36)/81)*COLS+(x/93);if(i<count){selected=i;open_view();}
  }
  touch_x=-1;
 }
}
static int update_decode(void){
 if(job.pid){
  int i=job.index,w=job.w;uint8_t *dst=w==W?shot:thumbs[i-first];
  int done=finish_job(dst);if(!done)return 0;
  if(w==W)view_state=(signed char)done;else tile_state[i-first]=(signed char)done;
  return 1;
 }
 if(view){if(!view_state&&!start_job(photos[selected].path,selected,W,H)){view_state=-1;return 1;}}
 else for(int k=0;k<SLOTS;k++){
  int i=(selected-first+k)%SLOTS;if(first+i>=count||tile_state[i])continue;
  if(!start_job(photos[first+i].path,first+i,TW,TH)){tile_state[i]=-1;return 1;}break;
 }
 return 0;
}
static int bind_socket(void){
 int fd=socket(AF_UNIX,SOCK_DGRAM,0);if(fd<0)return -1;
 struct sockaddr_un addr;memset(&addr,0,sizeof addr);addr.sun_family=AF_UNIX;strcpy(addr.sun_path,SOCKET_PATH);
 struct stat s;if(!lstat(SOCKET_PATH,&s)){
  if(!S_ISSOCK(s.st_mode)){close(fd);return -1;}
  if(connect(fd,(struct sockaddr*)&addr,sizeof addr)==0||errno!=ECONNREFUSED){close(fd);return -1;}
  close(fd);if(unlink(SOCKET_PATH))return -1;fd=socket(AF_UNIX,SOCK_DGRAM,0);if(fd<0)return -1;
 }
 if(bind(fd,(struct sockaddr*)&addr,sizeof addr)){close(fd);return -1;}return fd;
}
static void theme(void){
 FILE *f=fopen("/mnt/data/config.ini","r");char line[128];int ipod=0;
 if(f){while(fgets(line,sizeof line,f)){if(line[0]=='[')ipod=!strncmp(line,"[IPOD]",6);else if(ipod&&!strncmp(line,"LIGHT=1",7))light=1;}fclose(f);}
 if(light){bg=0xeef0f3;fg=0x15171a;accent=0x236ac4;}
}
static int preview(const char *path,const char *output){
 static uint8_t pixels[W*H*3];if(!start_job(path,0,W,H))return 1;int result;
 do{usleep(30000);result=finish_job(pixels);}while(!result&&!stopping);
 if(result!=1){cancel_job();return 1;}
 FILE *f=fopen(output,"wb");if(!f)return 1;
 int ok=fwrite(pixels,1,sizeof pixels,f)==sizeof pixels;if(fclose(f))ok=0;return !ok;
}
int main(int argc,char **argv){
 signal(SIGINT,stop_signal);signal(SIGTERM,stop_signal);
 if(argc==4&&!strcmp(argv[1],"--preview"))return preview(argv[2],argv[3]);
 const char *root="/mnt/mmc";
 if(argc==3&&!strcmp(argv[1],"--list"))root=argv[2];
 if(argc==3&&!strcmp(argv[1],"--list")){scan(root,0);if(count)qsort(photos,count,sizeof *photos,compare);for(int i=0;i<count;i++)puts(photos[i].path);for(int i=0;i<count;i++)free(photos[i].path);free(photos);return truncated?2:0;}
 int input_fd=bind_socket();if(input_fd<0)return 1;
 int fb=open("/dev/fb0",O_RDWR);struct fb_var_screeninfo v;struct fb_fix_screeninfo f;
 if(fb<0||ioctl(fb,FBIOGET_VSCREENINFO,&v)||ioctl(fb,FBIOGET_FSCREENINFO,&f)||v.xres!=H||v.yres!=W||v.bits_per_pixel!=32||v.red.offset!=16||v.green.offset!=8||v.blue.offset!=0||v.xoffset||f.line_length%4||f.line_length<H*4||
 (uint64_t)(v.yoffset+W)*f.line_length>f.smem_len){if(fb>=0)close(fb);close(input_fd);unlink(SOCKET_PATH);return 1;}
 void *map=mmap(NULL,f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fb,0);
 if(map==MAP_FAILED){close(fb);close(input_fd);unlink(SOCKET_PATH);return 1;}
 stride=f.line_length/4;fbmem=(uint32_t*)map+(size_t)v.yoffset*stride;theme();
 rect(0,0,W,H,bg);label(12,12,"PHOTOS",fg,2);label(12,130,"SCANNING CARD...",fg,2);
 scan(root,0);if(count)qsort(photos,count,sizeof *photos,compare);
 int dirty=1;
 while(!stopping){
  if(count&&update_decode())dirty=1;
  if(view&&slideshow&&view_state&&now_ms()>=next_slide){move_selection(1);next_slide=now_ms()+5000;dirty=1;}
  if(dirty){render();dirty=0;}
  int pending=job.pid>0;
  if(count&&!view&&!pending)for(int i=0;i<SLOTS&&first+i<count;i++)if(!tile_state[i])pending=1;
  if(view&&!view_state)pending=1;
  struct pollfd p={input_fd,POLLIN,0};
  int r=poll(&p,1,pending?60:slideshow?100:-1);
  if(r>0&&(p.revents&POLLIN)){
   char msg[80];ssize_t n=recv(input_fd,msg,sizeof msg-1,0);if(n>0){msg[n]=0;input(msg);dirty=1;}
  }else if(r<0&&errno!=EINTR)break;
 }
 cancel_job();for(int i=0;i<count;i++)free(photos[i].path);free(photos);
 munmap(map,f.smem_len);close(fb);close(input_fd);unlink(SOCKET_PATH);return 0;
}
