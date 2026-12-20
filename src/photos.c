/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#define _FILE_OFFSET_BITS 64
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
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <stddef.h>
#include "metadata.h"
#include "qoi.h"
#include "look.h"
#include "gif-timing.h"

enum { W=375,H=320,TW=88,TH=76,COLS=4,ROWS=3,SLOTS=12,MAX_FILES=20000,MAX_PATH_BYTES=4*1024*1024 };
#include "chrome.h"
#include "present.h"
#include "flow-thumb.h"
/* Canonical first-party Photos card ID and runtime paths. */
#define PHOTO_APP "q2-photos"
#define Q2_APP_ID "photos"
#include "q2_app_dir.h"   /* .photos, or .q2/apps/photos on Q2 Pod 2.x */
#define SOCKET_PATH "/tmp/" PHOTO_APP ".input.sock"
#define HEIF_HELPER q2_app_path("heif-first")
#define WEBP_HELPER q2_app_path("webp-decode")
static const char *webp_helper(void){
#ifdef HOST
 const char *p=getenv("QPHOTOS_WEBP_HELPER");if(p)return p;
#endif
 return WEBP_HELPER;
}
typedef struct {char *path;uint64_t id;int64_t size,mtime;} Photo;
static uint64_t hash_bytes(uint64_t h,const void *p,size_t n);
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
/* Some export tools preserve a .heic filename while converting the bytes
 * to JPEG/PNG. Identify only known still-image signatures, not arbitrary
 * input. Keep the ordinary extension-based scanner cheap. */
enum { SIG_UNKNOWN,SIG_HEIF,SIG_JPEG,SIG_PNG,SIG_GIF,SIG_WEBP,SIG_BMP,SIG_TIFF,SIG_QOI };
static int photo_signature(const char *path){
 unsigned char b[16];FILE *f=fopen(path,"rb");if(!f)return SIG_UNKNOWN;
 size_t n=fread(b,1,sizeof b,f);fclose(f);
 if(n>=8&&!memcmp(b+4,"ftyp",4))return SIG_HEIF;
 if(n>=3&&b[0]==255&&b[1]==216&&b[2]==255)return SIG_JPEG;
 if(n>=8&&!memcmp(b,"\x89PNG\r\n\x1a\n",8))return SIG_PNG;
 if(n>=6&&(!memcmp(b,"GIF87a",6)||!memcmp(b,"GIF89a",6)))return SIG_GIF;
 if(n>=12&&!memcmp(b,"RIFF",4)&&!memcmp(b+8,"WEBP",4))return SIG_WEBP;
 if(n>=2&&!memcmp(b,"BM",2))return SIG_BMP;
 if(n>=4&&(!memcmp(b,"II*\0",4)||!memcmp(b,"MM\0*",4)))return SIG_TIFF;
 if(n>=4&&!memcmp(b,"qoif",4))return SIG_QOI;
 return SIG_UNKNOWN;
}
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
static int is_gif(const char *p){return eq(ext(p),"gif");}
static int supported(const char *p){
 static const char *formats[]={"jpg","jpeg","jpe","jfif","png","gif","webp","bmp","tif","tiff","ico","ppm","pgm","pbm","pnm","tga","qoi"};
 if(is_heif(p)||raw_format(p))return 1;
 for(size_t i=0;i<sizeof formats/sizeof *formats;i++)if(eq(ext(p),formats[i]))return 1;
 return 0;
}
static int append(const char *p,const struct stat *st){
 size_t n=strlen(p)+1;
 if(count>=MAX_FILES||path_bytes+n>MAX_PATH_BYTES){truncated=1;return 0;}
 if(count==capacity){int next=capacity?capacity*2:128;if(next>MAX_FILES)next=MAX_FILES;Photo *q=realloc(photos,(size_t)next*sizeof *q);if(!q){truncated=1;return 0;}photos=q;capacity=next;}
 char *copy=strdup(p);if(!copy){truncated=1;return 0;}
 photos[count++]=(Photo){copy,hash_bytes(UINT64_C(14695981039346656037),p,n-1),st->st_size,st->st_mtime};path_bytes+=n;return 1;
}
/* Cooperative scanner: bound each UI slice and never follow symlinks. */
typedef struct {DIR *dir;char *path;} ScanDir;
static ScanDir stack[33];static int depth,scanning;
static void scan_close(void){while(depth){--depth;closedir(stack[depth].dir);free(stack[depth].path);}scanning=0;}
static int push_dir(const char *path){
 if(depth>=33)return 0;
 DIR *dir=opendir(path);if(!dir)return 0;
 char *p=strdup(path);if(!p){closedir(dir);truncated=1;return 0;}
 stack[depth++]=(ScanDir){dir,p};return 1;
}
static void scan_begin(const char *root){scan_close();scanning=push_dir(root);}
static void scan_slice(void){
 long long until=now_ms()+8;
 for(int k=0;depth&&!truncated&&!stopping&&k<64&&now_ms()<=until;k++){
  ScanDir *d=&stack[depth-1];struct dirent *e=readdir(d->dir);
  if(!e){closedir(d->dir);free(d->path);depth--;continue;}
  if(e->d_name[0]=='.'||eq(e->d_name,"System Volume Information")||eq(e->d_name,"$RECYCLE.BIN"))continue;
  char p[4096];int n=snprintf(p,sizeof p,"%s/%s",d->path,e->d_name);if(n<0||(size_t)n>=sizeof p)continue;
  /* Avoid stat calls for the music and other non-image regular files.
   * FAT/exFAT may return DT_UNKNOWN: retain the original no-follow check. */
  if(e->d_type==DT_REG&&!supported(p))continue;
  if(e->d_type!=DT_UNKNOWN&&e->d_type!=DT_REG&&e->d_type!=DT_DIR)continue;
  struct stat st;if(fstatat(dirfd(d->dir),e->d_name,&st,AT_SYMLINK_NOFOLLOW))continue;
  if(S_ISDIR(st.st_mode))push_dir(p);
  else if(S_ISREG(st.st_mode)&&supported(p))append(p,&st);
 }
 if(!depth||truncated||stopping)scan_close();
}
static void scan(const char *root,int ignored){(void)ignored;scan_begin(root);while(scanning)scan_slice();}
static size_t parent_len(const char *p){const char *slash=strrchr(p,'/');return slash?(size_t)(slash-p):0;}
static int compare(const void *a,const void *b){
 const char *x=((const Photo*)a)->path,*y=((const Photo*)b)->path;
 size_t nx=parent_len(x),ny=parent_len(y),n=nx<ny?nx:ny;
 int cmp=strncasecmp(x,y,n);if(cmp)return cmp;
 if(nx!=ny)return nx<ny?-1:1;
 cmp=strncmp(x,y,n);if(cmp)return cmp; /* distinct case-sensitive folder names */
 cmp=strcasecmp(x+nx,y+ny);return cmp?cmp:strcmp(x,y);
}
typedef struct {int start,end;} Album;
static Album *albums;static int album_count;
static int same_parent(const char *a,const char *b){size_t n=parent_len(a);return n==parent_len(b)&&!memcmp(a,b,n);}
static void make_albums(void){
 free(albums);albums=NULL;album_count=0;if(!count)return;
 int groups=1;
 for(int i=1;i<count;i++)if(!same_parent(photos[i-1].path,photos[i].path))groups++;
 albums=malloc((size_t)groups*sizeof *albums);if(!albums)return;
 for(int i=0;i<count;){int j=i+1;while(j<count&&same_parent(photos[i].path,photos[j].path))j++;
  albums[album_count++]=(Album){i,j};i=j;}
}
static void album_name(int i,char *out,size_t size){
 const char *p=photos[albums[i].start].path;size_t n=parent_len(p),start=n;
 while(start&&p[start-1]!='/')start--;
 if(n==start){snprintf(out,size,"Root");return;}
 snprintf(out,size,"%.*s",(int)(n-start),p+start);
}
static int raw_size(const char *p,const char *fmt,unsigned *w,unsigned *h){
 char side[4096], extra;unsigned a=0,b=0;
 const char *s=strrchr(basename_of(p),'_');
 unsigned bytes=strstr(fmt,"565")?2:eq(fmt,"rgb24")?3:4;
 struct stat st;
 if(!s||sscanf(s+1,"%ux%u%c",&a,&b,&extra)!=3||extra!='.'){
  int n=snprintf(side,sizeof side,"%s.size",p);if(n<0||(size_t)n>=sizeof side)return 0;
  FILE *f=fopen(side,"r");
  if(f){int ok=fscanf(f,"%u %u",&a,&b)==2;fclose(f);if(!ok)return 0;}
  else if(errno==ENOENT&&!stat(p,&st)&&st.st_size==(off_t)(375*320*bytes)){a=375;b=320;}
  else return 0;
 }
 if(!a||!b||a>8192||b>8192||(uint64_t)a*b>16000000||stat(p,&st)||st.st_size<0||
    (uint64_t)st.st_size!=(uint64_t)a*b*bytes)return 0;
 *w=a;*h=b;return 1;
}
/* A direct, row-bounded raw decoder. Nearest-neighbour sampling is deliberate:
 * no source-sized framebuffer, no codec or subprocess startup cost for raw files.
 * It runs in the same isolated worker as compressed images. */
static int raw_decode(const char *path,const char *fmt,unsigned sw,unsigned sh,int w,int h,const char *out){
 unsigned bpp=strstr(fmt,"565")?2:eq(fmt,"rgb24")?3:4;
 FILE *in=fopen(path,"rb"),*f=NULL;uint8_t *row=NULL,*dst=NULL;int rc=1;
 if(!in)goto end;
 row=malloc((size_t)sw*bpp);dst=calloc((size_t)w,3);if(!row||!dst)goto end;
 f=fopen(out,"wb");if(!f)goto end;
 int dw=w,dh=(int)((uint64_t)sh*w/sw);
 if(dh>h){dh=h;dw=(int)((uint64_t)sw*h/sh);}
 if(dw<1)dw=1;if(dh<1)dh=1;
 int x0=(w-dw)/2,y0=(h-dh)/2,last=-1;
 for(int y=0;y<h;y++){
  memset(dst,0,(size_t)w*3);
  if(y>=y0&&y<y0+dh){
   int sy=(int)((uint64_t)(y-y0)*sh/dh);
   if(sy!=last){if(fseek(in,(long)((uint64_t)sy*sw*bpp),SEEK_SET)||fread(row,bpp,sw,in)!=sw)goto end;last=sy;}
   for(int x=0;x<dw;x++){
    const uint8_t *p=row+bpp*(size_t)((uint64_t)x*sw/dw);uint8_t *d=dst+3*(x+x0);
    if(bpp==2){unsigned v=eq(fmt,"rgb565be")?((unsigned)p[0]<<8)|p[1]:((unsigned)p[1]<<8)|p[0];
     d[0]=(uint8_t)(((v>>11)&31)*255/31);d[1]=(uint8_t)(((v>>5)&63)*255/63);d[2]=(uint8_t)((v&31)*255/31);}
    else {int bgra=eq(fmt,"bgra");unsigned alpha=(eq(fmt,"rgba")||bgra)?p[3]:255;
     d[0]=(uint8_t)(p[bgra?2:0]*alpha/255);d[1]=(uint8_t)(p[1]*alpha/255);d[2]=(uint8_t)(p[bgra?0:2]*alpha/255);}
   }
  }
  if(fwrite(dst,3,w,f)!=(size_t)w)goto end;
 }
 rc=0;
end:
 if(f&&fclose(f))rc=1;
 if(in)fclose(in);free(row);free(dst);return rc;
}
/* Fixed-capacity direct-mapped disk cache: 512 slots, ~9.8 MiB maximum.
 * Path + size + modification timestamp form the key. Full key comparison
 * prevents an occupied hash slot from returning a different photo.
 * A partial write cannot publish a valid record; pixel CRC is checked. */
enum { CACHE_SLOTS=512, CACHE_PIXELS=TW*TH*3, CACHE_HEADER=32 };
static FILE *cache;
static const char *state_path;   /* tests set it; else the app folder's library-v1.bin */
static const char *state_file(void){
 static char path[512];
 if(!state_path){snprintf(path,sizeof path,"%s/library-v1.bin",q2_app_dir());state_path=path;}
 return state_path;
}
static uint64_t hash_bytes(uint64_t h,const void *p,size_t n){
 const unsigned char *b=p;while(n--){h^=*b++;h*=UINT64_C(1099511628211);}return h;
}
static uint64_t photo_key(const char *p){
 struct stat st;if(stat(p,&st))return 0;
 uint64_t h=hash_bytes(UINT64_C(14695981039346656037),p,strlen(p));
 int64_t stamp[3]={st.st_size,st.st_mtim.tv_sec,st.st_mtim.tv_nsec};
 h=hash_bytes(h,stamp,sizeof stamp);
 if(raw_format(p)){
  unsigned w,hgt;if(!raw_size(p,raw_format(p),&w,&hgt))return 0;
  unsigned dims[2]={w,hgt};h=hash_bytes(h,dims,sizeof dims);
 }
 return h?h:1;
}
static long cache_offset(uint64_t key){return (long)(key%CACHE_SLOTS)*(CACHE_HEADER+CACHE_PIXELS);}
static void cache_open(const char *path){
 if(!path)return;
 cache=fopen(path,"r+b");if(!cache)cache=fopen(path,"w+b");
}
static int cache_read(uint64_t key,uint8_t *pixels){
 if(!cache||!key)return 0;
 uint64_t head[4];if(fseek(cache,cache_offset(key),SEEK_SET)||fread(head,1,sizeof head,cache)!=sizeof head||
 head[0]!=UINT64_C(0x5150484f544f0003)||head[1]!=key||head[3]!=(uint64_t)CACHE_PIXELS||
 fread(pixels,1,CACHE_PIXELS,cache)!=CACHE_PIXELS){clearerr(cache);return 0;}
 return head[2]==hash_bytes(UINT64_C(14695981039346656037),pixels,CACHE_PIXELS);
}
static void cache_write(uint64_t key,const uint8_t *pixels){
 if(!cache||!key)return;
 uint64_t head[4]={UINT64_C(0x5150484f544f0003),key,hash_bytes(UINT64_C(14695981039346656037),pixels,CACHE_PIXELS),CACHE_PIXELS};
 uint64_t invalid=0;long off=cache_offset(key);
 if(fseek(cache,off,SEEK_SET)||fwrite(&invalid,1,sizeof invalid,cache)!=sizeof invalid||fflush(cache)||
 fseek(cache,off+CACHE_HEADER,SEEK_SET)||fwrite(pixels,1,CACHE_PIXELS,cache)!=CACHE_PIXELS||fflush(cache)||
 fseek(cache,off,SEEK_SET)||fwrite(head,1,sizeof head,cache)!=sizeof head||fflush(cache))clearerr(cache);
}
/* Path identities are independent of modification time. Bounded favorites and
 * MRU are persisted atomically without touching the original images. */
enum { MAX_FAV=1024, MAX_RECENT=128 };
typedef struct {uint32_t magic,nfav,nrecent,sort,delay,shuffle;uint64_t fav[MAX_FAV],recent[MAX_RECENT];uint32_t layout,reserved,animation_speed;} State;
static State saved={.magic=0x51505331,.delay=5};
static long long save_due;
static int id_find(const uint64_t *ids,unsigned n,uint64_t id){for(unsigned i=0;i<n;i++)if(ids[i]==id)return (int)i;return -1;}
static void state_load(void){
 FILE *f=fopen(state_file(),"rb");State *tmp=malloc(sizeof *tmp);
 size_t n=f&&tmp?fread(tmp,1,sizeof *tmp,f):0;
 if(n==offsetof(State,layout))tmp->layout=0;
 if(n==offsetof(State,layout)||n==offsetof(State,animation_speed)){tmp->reserved=0;tmp->animation_speed=0;}
 if(tmp&&(n==sizeof *tmp||n==offsetof(State,layout)||n==offsetof(State,animation_speed))&&tmp->layout<=1&&tmp->animation_speed<=1&&tmp->magic==saved.magic&&tmp->nfav<=MAX_FAV&&tmp->nrecent<=MAX_RECENT&&tmp->sort<4&&tmp->delay>=3&&tmp->delay<=60&&tmp->shuffle<=1)saved=*tmp;
 if(f)fclose(f);free(tmp);
}
static int state_save(void){
 char tmp[4096];int n=snprintf(tmp,sizeof tmp,"%s.XXXXXX",state_file());if(n<0||n>=(int)sizeof tmp)return 0;
 int fd=mkstemp(tmp);if(fd<0)return 0;FILE *f=fdopen(fd,"wb");
 if(!f){close(fd);unlink(tmp);return 0;}
 int ok=fwrite(&saved,1,sizeof saved,f)==sizeof saved&&!fflush(f)&&!fsync(fd);
 if(fclose(f))ok=0;
 if(ok)ok=!rename(tmp,state_file());
 if(!ok)unlink(tmp);else save_due=0;return ok;
}
static int toggle_fav(uint64_t id){
 int i=id_find(saved.fav,saved.nfav,id);
 if(i>=0){memmove(saved.fav+i,saved.fav+i+1,(saved.nfav-(unsigned)i-1)*sizeof(uint64_t));saved.nfav--;}
 else {if(saved.nfav>=MAX_FAV)return 0;saved.fav[saved.nfav++]=id;}
 return state_save();
}
static void remember(uint64_t id){
 int i=id_find(saved.recent,saved.nrecent,id);if(i==0)return;
 unsigned n=i>=0?(unsigned)i:saved.nrecent<MAX_RECENT?saved.nrecent:MAX_RECENT-1;
 memmove(saved.recent+1,saved.recent,n*sizeof(uint64_t));saved.recent[0]=id;
 if(i<0&&saved.nrecent<MAX_RECENT)saved.nrecent++;
 save_due=now_ms()+1500;
}
static int *order;
static int compare_order(const void *a,const void *b){
 const Photo *x=photos+*(const int*)a,*y=photos+*(const int*)b;int d=0;
 if(saved.sort==1)d=x->mtime>y->mtime?-1:x->mtime<y->mtime?1:0;
 else if(saved.sort==2)d=x->size>y->size?-1:x->size<y->size?1:0;
 else if(saved.sort==3)d=strcasecmp(basename_of(y->path),basename_of(x->path));
 else d=strcasecmp(basename_of(x->path),basename_of(y->path));
 return d?d:strcmp(x->path,y->path);
}
static Photo *at(int i){return photos+order[i];}
static int build_order(int a,int b,int mode){
 free(order);order=NULL;
 if(b<=a)return 0;
 order=malloc((size_t)(b-a)*sizeof *order);if(!order)return 0;
 int n=0;
 if(mode==2){for(unsigned j=0;j<saved.nrecent;j++)for(int i=a;i<b;i++)if(photos[i].id==saved.recent[j]){order[n++]=i;break;}}
 else {for(int i=a;i<b;i++)if((mode!=1||id_find(saved.fav,saved.nfav,photos[i].id)>=0)&&(mode!=3||is_gif(photos[i].path)))order[n++]=i;
 if(n)qsort(order,n,sizeof *order,compare_order);}
 return n;
}
typedef struct {pid_t pid;int index,w,h;long long deadline;uint64_t key;char temp[80];} Job;
static Job job;
static char decode_error[96];
/* The card may be mounted noexec. Try the installed executable first;
 * if exec fails, copy just this helper to a private temporary executable.
 * The parent removes it even when cancelling or timing out the worker. */
static void job_cleanup(const char *temp){
 if(!temp[0])return;
 char p[112];unlink(temp);
 snprintf(p,sizeof p,"%s.decoder",temp);unlink(p);
 snprintf(p,sizeof p,"%s.err",temp);unlink(p);
}
static void helper_exec(const char *helper,const char *path,const char *temp,const char *w,const char *h){
 execl(helper,helper,path,temp,w,h,(char*)NULL);
 int fd=open(helper,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
 if(fd<0){fprintf(stderr,"Decoder missing or unreadable\n");_exit(126);}
 struct stat st;
 if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<1||st.st_size>8*1024*1024){close(fd);fprintf(stderr,"Invalid decoder file\n");_exit(126);}
 char p[112];snprintf(p,sizeof p,"%s.decoder",temp);
 int out=open(p,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0700);
 if(out<0){close(fd);fprintf(stderr,"Cannot stage decoder\n");_exit(126);}
 unsigned char buf[8192];int ok=1;
 for(;;){
  ssize_t n=read(fd,buf,sizeof buf);if(n<0&&errno==EINTR)continue;
  if(n<0){ok=0;break;}if(!n)break;
  ssize_t pos=0;while(pos<n){ssize_t k=write(out,buf+pos,(size_t)(n-pos));if(k<0&&errno==EINTR)continue;if(k<=0){ok=0;break;}pos+=k;}if(!ok)break;
 }
 close(fd);if(close(out))ok=0;
 if(ok)execl(p,p,path,temp,w,h,(char*)NULL);
 fprintf(stderr,"Cannot execute decoder\n");_exit(126);
}
static void cancel_job(void){
 if(job.pid>0){kill(job.pid,SIGKILL);while(waitpid(job.pid,NULL,0)<0&&errno==EINTR){}}
 job_cleanup(job.temp);
 memset(&job,0,sizeof job);
}
static int start_job(const char *path,int index,int w,int h){
 const char *fmt=raw_format(path);unsigned rw=0,rh=0;
 decode_error[0]=0;
 if(fmt&&!raw_size(path,fmt,&rw,&rh))return 0;
 char temp[]="/tmp/qphotos-XXXXXX";int fd=mkstemp(temp);if(fd<0)return 0;close(fd);
 pid_t pid=fork();
 if(pid<0){unlink(temp);return 0;}
 if(pid==0){
  (void)prctl(PR_SET_PDEATHSIG,SIGKILL);if(getppid()==1)_exit(1);
  int priority=nice(10);(void)priority;
#ifndef HOST
  struct rlimit lim={96*1024*1024,96*1024*1024};(void)setrlimit(RLIMIT_AS,&lim);
#endif
  if(fmt)_exit(raw_decode(path,fmt,rw,rh,w,h,temp));
  int sig=is_heif(path)?photo_signature(path):SIG_UNKNOWN;
  if(eq(ext(path),"qoi")||sig==SIG_QOI)_exit(qoi_decode(path,temp,w,h));
  char filter[240],ww[16],hh[16],low[8];
  Metadata md=metadata(path);int jpeg=sig==SIG_JPEG||eq(ext(path),"jpg")||eq(ext(path),"jpeg")||eq(ext(path),"jpe")||eq(ext(path),"jfif");
  int reduce=0;if(jpeg&&md.jpeg_dct&&md.w&&md.h){unsigned largest=md.w>md.h?md.w:md.h;unsigned target=w>h?(unsigned)w:(unsigned)h;
   while(reduce<3&&largest/2>=target*2){largest/=2;reduce++;}}
  snprintf(low,sizeof low,"%d",reduce);
  static const char *orient[]={"","","hflip,","hflip,vflip,","vflip,","transpose=clock,hflip,","transpose=clock,","transpose=clock,vflip,","transpose=cclock,"};
  snprintf(ww,sizeof ww,"%d",w);snprintf(hh,sizeof hh,"%d",h);
  snprintf(filter,sizeof filter,"%sscale=%d:%d:force_original_aspect_ratio=decrease,pad=%d:%d:(ow-iw)/2:(oh-ih)/2:black,setsar=1",jpeg?orient[md.orientation]:"",w,h,w,h);
  /* Keep FFmpeg still-image fallback on hosts or older incomplete installs. */
  if((eq(ext(path),"webp")||sig==SIG_WEBP)&&access(webp_helper(),R_OK)==0)helper_exec(webp_helper(),path,temp,ww,hh);
  if(is_heif(path)&&!eq(ext(path),"avif")&&(sig==SIG_UNKNOWN||sig==SIG_HEIF)){
#ifdef HOST
   const char *helper=getenv("QPHOTOS_HEIF_HELPER");if(!helper)helper=HEIF_HELPER;
#else
   const char *helper=HEIF_HELPER;
#endif
   char err[112];snprintf(err,sizeof err,"%s.err",temp);
   int ef=open(err,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
   if(ef>=0){dup2(ef,STDERR_FILENO);close(ef);}
   helper_exec(helper,path,temp,ww,hh);
  }
#ifdef HOST
  const char *ff=getenv("QPHOTOS_FFMPEG");if(!ff)ff="/usr/bin/ffmpeg";
#else
  const char *ff="/usr/bin/ffmpeg";
#endif
  if(jpeg)execl(ff,ff,"-nostdin","-v","error","-y","-protocol_whitelist","file,pipe","-threads","1","-filter_threads","1","-noautorotate","-lowres",low,"-i",path,"-an","-sn","-dn","-frames:v","1","-vf",filter,"-f","rawvideo","-pix_fmt","rgb24","-threads","1",temp,(char*)NULL);
  execl(ff,ff,"-nostdin","-v","error","-y","-protocol_whitelist","file,pipe","-threads","1","-filter_threads","1","-i",path,"-an","-sn","-dn","-frames:v","1","-vf",filter,"-f","rawvideo","-pix_fmt","rgb24","-threads","1",temp,(char*)NULL);
  _exit(127);
 }
 job.pid=pid;job.index=index;job.w=w;job.h=h;job.deadline=now_ms()+(is_heif(path)?60000:20000);job.key=w==TW?photo_key(path):0;strcpy(job.temp,temp);return 1;
}
static int finish_job(uint8_t *dst){
 int status=0;pid_t p=waitpid(job.pid,&status,WNOHANG);
 if(!p&&now_ms()<job.deadline)return 0;
 if(p<0&&errno==EINTR)return 0;
 if(!p){snprintf(decode_error,sizeof decode_error,"Decoder timed out");cancel_job();return -1;}
 int ok=p>0&&WIFEXITED(status)&&WEXITSTATUS(status)==0;
 if(ok){FILE *f=fopen(job.temp,"rb");size_t n=(size_t)job.w*job.h*3;
  ok=f&&fread(dst,1,n,f)==n&&fgetc(f)==EOF;if(f)fclose(f);}
 if(!ok){
  char err[112];snprintf(err,sizeof err,"%s.err",job.temp);FILE *f=fopen(err,"r");
  if(f){if(fgets(decode_error,sizeof decode_error,f))decode_error[strcspn(decode_error,"\r\n")]=0;fclose(f);}
  if(!decode_error[0]){
   if(p>0&&WIFSIGNALED(status))snprintf(decode_error,sizeof decode_error,"Decoder stopped (signal %d)",WTERMSIG(status));
   else snprintf(decode_error,sizeof decode_error,"Image decode failed");
  }
 }
 job_cleanup(job.temp);memset(&job,0,sizeof job);return ok?1:-1;
}

static uint8_t thumbs[SLOTS][TW*TH*3],shot[W*H*3];
static uint8_t *zoomshot;static int zoom_ready,pan_x,pan_y,rotation;
/* Decode at most one 375x320 frame ahead. The pipe provides backpressure;
 * no decoded-animation file, unbounded frame queue, or resident codec. */
static struct {pid_t pid;int fd,frames,changed,timed_webp,eof;size_t used,header_used;unsigned delay;unsigned char header[4];long long due,last;uint8_t *pixels;FILE *gif;} anim={.fd=-1};
static int anim_disabled,anim_finished,anim_retries;
static int is_animated(const char *path){
 if(eq(ext(path),"gif"))return 1;
 if(!eq(ext(path),"webp"))return 0;
 unsigned char b[21];FILE *f=fopen(path,"rb");if(!f)return 0;
 int ok=fread(b,1,sizeof b,f)==sizeof b&&!memcmp(b,"RIFF",4)&&!memcmp(b+8,"WEBPVP8X",8)&&(b[20]&2);
 fclose(f);return ok;
}
static void animation_stop(void){
 if(anim.fd>=0)close(anim.fd);
 if(anim.gif)fclose(anim.gif);
 if(anim.pid>0){kill(anim.pid,SIGKILL);while(waitpid(anim.pid,NULL,0)<0&&errno==EINTR){}}
 free(anim.pixels);memset(&anim,0,sizeof anim);anim.fd=-1;
}
static int animation_start(const char *path){
 int webp=eq(ext(path),"webp"),original=!saved.animation_speed;
 FILE *timing=NULL;
 if(original&&!webp){
  timing=fopen(path,"rb");
  if(!timing||!gif_header(timing)){if(timing)fclose(timing);return 0;}
  if(fcntl(fileno(timing),F_SETFD,FD_CLOEXEC)<0){fclose(timing);return 0;}
 }
 int p[2];if(pipe2(p,O_CLOEXEC)){if(timing)fclose(timing);return 0;}
 uint8_t *pixels=malloc(sizeof shot);if(!pixels){close(p[0]);close(p[1]);if(timing)fclose(timing);return 0;}
 pid_t child=fork();
 if(child<0){free(pixels);close(p[0]);close(p[1]);if(timing)fclose(timing);return 0;}
 if(child==0){
  (void)prctl(PR_SET_PDEATHSIG,SIGKILL);if(getppid()==1)_exit(1);
  close(p[0]);if(dup2(p[1],STDOUT_FILENO)<0)_exit(1);close(p[1]);
  int priority=nice(10);(void)priority;
#ifndef HOST
  struct rlimit lim={96*1024*1024,96*1024*1024};(void)setrlimit(RLIMIT_AS,&lim);
#endif
  if(webp)execl(webp_helper(),webp_helper(),path,original?"--timed":"--stream","375","320",(char*)NULL);
#ifdef HOST
  const char *ff=getenv("QPHOTOS_FFMPEG");if(!ff)ff="/usr/bin/ffmpeg";
#else
  const char *ff="/usr/bin/ffmpeg";
#endif
  execl(ff,ff,"-nostdin","-v","error","-protocol_whitelist","file,pipe","-threads","1","-filter_threads","1","-ignore_loop","1","-min_delay","1","-default_delay","10","-i",path,"-an","-sn","-dn","-vsync","0","-vf",original?"scale=375:320:force_original_aspect_ratio=decrease,pad=375:320:(ow-iw)/2:(oh-ih)/2:black,setsar=1":"fps=10,scale=375:320:force_original_aspect_ratio=decrease,pad=375:320:(ow-iw)/2:(oh-ih)/2:black,setsar=1","-f","rawvideo","-pix_fmt","rgb24","-threads","1","pipe:1",(char*)NULL);
  _exit(127);
 }
 close(p[1]);if(fcntl(p[0],F_SETFL,O_NONBLOCK)<0){close(p[0]);kill(child,SIGKILL);while(waitpid(child,NULL,0)<0&&errno==EINTR){}free(pixels);if(timing)fclose(timing);return 0;}
 anim.pid=child;anim.fd=p[0];anim.pixels=pixels;anim.gif=timing;anim.timed_webp=webp&&original;anim.used=0;anim.frames=0;anim.last=anim.due=now_ms();return 1;
}
/* Nonblocking prefetch of one frame while the preceding frame is held.
 * 1 = complete buffer, 0 = wait for pipe, -1 = EOF/error. */
static int anim_read(uint8_t *p,size_t size,size_t *used){
 while(*used<size){
  ssize_t n=read(anim.fd,p+*used,size-*used);
  if(n>0){*used+=(size_t)n;anim.last=now_ms();continue;}
  if(n<0&&errno==EINTR)continue;
  if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return 0;
  return -1;
 }return 1;
}
/* 1 = new displayed frame; 0 = pending/identical; -1 = complete/failure. */
static int animation_pump(void){
 if(anim.fd<0)return -1;
 long long now=now_ms();
 if(!anim.eof){
  int r=1;
  if(anim.timed_webp)r=anim_read(anim.header,4,&anim.header_used);
  if(r==1)r=anim_read(anim.pixels,sizeof shot,&anim.used);
  if(r<0)anim.eof=1;
 }
 now=now_ms();
 if(now<anim.due)return 0;
 if(anim.eof)return -1; /* hold the final frame for its entire delay */
 if(anim.used<sizeof shot){
  long long deadline=anim.last>anim.due?anim.last:anim.due;
  return now-deadline>20000?-1:0;
 }
 unsigned delay=100;
 if(anim.gif){if(gif_delay(anim.gif,&delay)!=1)return -1;}
 else if(anim.timed_webp){
  delay=(unsigned)anim.header[0]|(unsigned)anim.header[1]<<8|
        (unsigned)anim.header[2]<<16|(unsigned)anim.header[3]<<24;
  if(!delay||delay>0xffffff)return -1;
 }
 int diff=memcmp(shot,anim.pixels,sizeof shot)!=0;
 if(anim.frames&&diff)anim.changed=1;
 if(diff)memcpy(shot,anim.pixels,sizeof shot);
 anim.used=anim.header_used=0;anim.frames++;anim.delay=delay;
 /* Retain the source timeline when decoding keeps up. If already a full
  * frame late, rebase rather than spin in a burst of overdue frames. */
 long long next=anim.due+delay;
 anim.due=anim.frames==1||next<=now?now+delay:next;
 return diff||anim.frames==1;
}
static int animation_wait(long long now){
 if(anim.fd<0)return 100;
 if(anim.used<sizeof shot&&!anim.eof)return 200;
 long long left=anim.due-now;
 return left<=0?0:left>1000?1000:(int)left;
}
static signed char tile_state[SLOTS],view_state;
static unsigned char collage_done[SLOTS];
typedef struct {uint64_t key;unsigned char checked,failed;} CollageCache;
static CollageCache collage_cache[SLOTS];
static int collage_part;
/* Screens: main menu, album picker, grid, viewer. A grid is an index range
 * into the same sorted library, not a second copy of its paths. */
enum { MENU, ALBUMS, GRID, VIEW, OPTIONS, SETTINGS, DETAILS };
static int screen=MENU,menu_choice,menu_top,album_choice,from_album,lo,hi,option_choice,option_top,setting_choice;
static int selected,first,view,info=1,zoom,slideshow,wheel,light;
static int native_mode;
static char native_album[17];
static long long next_slide,centre_down=-1,caption_until;
static const char *collection_title="All Photos";
static int slide_delay(void){return (int)saved.delay*1000;}
static int touch_x=-1,touch_y,tap_x,tap_y;
static long long touch_at,last_tap;
static int preview_ready,preview_only;
static uint8_t *slide_from;
static int slide_dir;
static long long slide_start;
static char album_title[256];
static uint32_t *fbmem;static unsigned stride;
static uint32_t fg=0xffffff,bg=0,accent=0x424242;
static Look look={.theme=MINIMAL,.rounded=1,.clock24=1,.page=0,.ink=0xffffff,.quiet=0x8c8c8c,.pick=0x424242,.pick_ink=0xffffff,.wheel_step=28*16};
static void pixel(int x,int y,uint32_t rgb){if((unsigned)x<W&&(unsigned)y<H)fbmem[(size_t)x*stride+H-1-y]=0xff000000u|rgb;}
static void rect(int x,int y,int w,int h,uint32_t rgb){
 int right=x+w,bottom=y+h;if(x<0)x=0;if(y<0)y=0;if(right>W)right=W;if(bottom>H)bottom=H;
 if(x>=right||y>=bottom)return;
 uint32_t color=0xff000000u|rgb;
 for(int i=x;i<right;i++){
  uint32_t *p=fbmem+(size_t)i*stride+H-bottom;
  for(int j=y;j<bottom;j++)*p++=color;
 }
}
#include "font-generated.h"
#include "q2-faces.h"
static unsigned next_cp(const char **p){
 const unsigned char *s=(const unsigned char*)*p;unsigned c=*s++;
 if(c>=0xc2&&c<=0xf4){
  unsigned k=c<0xe0?1:c<0xf0?2:3;c&=k==1?31:k==2?15:7;
  while(k--){if((*s&0xc0)!=0x80){*p=(const char*)s;return '?';}c=c<<6|(*s++&63);}
 }else if(c>=128)c='?';
 *p=(const char*)s;return c;
}
static int glyph(unsigned cp){
 int lo=0,hi=(int)(sizeof glyphs/sizeof *glyphs);
 while(lo<hi){int m=(lo+hi)/2;if(glyphs[m].cp<cp)lo=m+1;else hi=m;}
 return lo<(int)(sizeof glyphs/sizeof *glyphs)&&glyphs[lo].cp==cp?lo:'?'-32;
}
static int font_size(int scale){return scale==2?FONT_HEIGHT:15;}
static int title_text;
static const QFace *face_for(int scale){
 if(classic_look(&look))return title_text||scale==1?&classic15:&classic19;
 if(title_text&&look.theme==MODERN)return &bold18;
 return scale==1?&sans14:&sans17;
}
static int face_index(unsigned cp){return cp>=32&&cp<127?(int)cp-32:cp>=160&&cp<256?(int)cp-160+95:cp==0x2026?191:-1;}

static void blend_pixel(int x,int y,uint32_t c,unsigned a){
 if((unsigned)x>=W||(unsigned)y>=H||!a)return;
 if(a>=255){pixel(x,y,c);return;}
 uint32_t old=fbmem[(size_t)x*stride+H-1-y];pixel(x,y,mix_color(old,c,a,255));
}
static void translucent_caption(int x,int y,int w,int h){
 const int r=8;
 for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){
  int dx=xx<r?r-1-xx:xx>=w-r?xx-(w-r):0;
  int dy=yy<r?r-1-yy:yy>=h-r?yy-(h-r):0;
  if(dx*dx+dy*dy<r*r)blend_pixel(x+xx,y+yy,0,179);
 }
}
static void rounded_rect(int x,int y,int w,int h,int r,uint32_t c){
 if(r<=0){rect(x,y,w,h,c);return;}
 if(r>w/2)r=w/2;if(r>h/2)r=h/2;
 rect(x+r,y,w-2*r,h,c);rect(x,y+r,r,h-2*r,c);rect(x+w-r,y+r,r,h-2*r,c);
 for(int j=0;j<r;j++)for(int i=0;i<r;i++){
  unsigned a=0;for(int sy=0;sy<4;sy++)for(int sx=0;sx<4;sx++){
   int dx=8*(r-i)-2*sx-1,dy=8*(r-j)-2*sy-1;
   if(dx*dx+dy*dy<=64*r*r)a++;
  }
  a=a*255/16;blend_pixel(x+i,y+j,c,a);blend_pixel(x+w-1-i,y+j,c,a);
  blend_pixel(x+i,y+h-1-j,c,a);blend_pixel(x+w-1-i,y+h-1-j,c,a);
 }
}
/* Retain the theme face even in a filename containing fallback glyphs. */
static int char_width(unsigned cp,int scale){
 int i=face_index(cp);if(i>=0)return face_for(scale)->adv[i];
 int h=font_size(scale);return (glyphs[glyph(cp)].adv*h+FONT_HEIGHT-1)/FONT_HEIGHT;
}
static int text_width(const char *s,int scale){int total=0;while(*s)total+=char_width(next_cp(&s),scale);return total;}
static void draw_char(int x,int y,unsigned cp,uint32_t c,int scale){
 int i=face_index(cp),h=font_size(scale);
 if(i>=0){
  const QFace *f=face_for(scale);int top=y+(h-f->h)/2,w=f->adv[i]+2;
  for(int yy=0;yy<f->h;yy++)for(int xx=0;xx<w;xx++){
   unsigned n=f->off[i]+yy*w+xx,alpha=(f->alpha[n/2]>>((n&1)*4))&15;blend_pixel(x+xx-1,top+yy,c,alpha*17);
  }
 }else{
  i=glyph(cp);int sw=glyphs[i].w,w=(sw*h+FONT_HEIGHT-1)/FONT_HEIGHT;
  if(!w)return;
  for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){
   unsigned bit=(unsigned)(yy*FONT_HEIGHT/h)*sw+(unsigned)(xx*sw/w);
   if(glyph_pixels[glyphs[i].off+bit/8]&(1u<<(bit%8)))pixel(x+xx,y+yy,c);
  }
 }
}
static void label_clip(int x,int y,const char *s,uint32_t c,int scale,int right){
 int width=text_width(s,scale),ellipsis=char_width(0x2026,scale),truncated=width>right-x;
 while(*s){unsigned cp=next_cp(&s);int adv=char_width(cp,scale);
  if(x+adv+(truncated?ellipsis:0)>right)break;
  draw_char(x,y,cp,c,scale);x+=adv;
 }
 if(truncated&&x+ellipsis<=right)draw_char(x,y,0x2026,c,scale);
}
static void label(int x,int y,const char *s,uint32_t c,int scale){label_clip(x,y,s,c,scale,W-5);}
static void centered(int y,const char *s,uint32_t c,int scale,int left,int right){
 int w=text_width(s,scale),x=left+(right-left-w)/2;if(x<left)x=left;
 label_clip(x,y,s,c,scale,right);
}
static uint32_t bar_bg=0,bar_fg=0xffffff;
static int bar_height(void){return classic_look(&look)?26:30;}
typedef struct {int cap,charging;char clock[16];long long refresh;} DeviceBar;
static DeviceBar device_bar={.cap=-1};
static void update_bar(void){
 long long now=now_ms();if(device_bar.refresh&&now<device_bar.refresh)return;
 device_bar.refresh=now+30000;device_bar.cap=-1;device_bar.charging=0;
 time_t stamp=time(NULL);struct tm *t=localtime(&stamp);
 strcpy(device_bar.clock,"--:--");
 if(t){if(look.clock24)strftime(device_bar.clock,sizeof device_bar.clock,"%H:%M",t);
  else snprintf(device_bar.clock,sizeof device_bar.clock,"%d:%02d %s",(t->tm_hour+11)%12+1,t->tm_min,t->tm_hour>=12?"PM":"AM");}
 const char *paths[]={"/sys/class/power_supply/battery/capacity","/sys/devices/i2c-0/0-0062/cw2015_capacity"};
 for(int i=0;i<2;i++){FILE *f=fopen(paths[i],"r");if(f){int v;if(fscanf(f,"%d",&v)==1&&v>=0&&v<=100)device_bar.cap=v;fclose(f);}if(device_bar.cap>=0)break;}
 FILE *f=fopen("/sys/class/power_supply/battery/status","r");if(f){char st[24];if(fgets(st,sizeof st,f))device_bar.charging=!strncmp(st,"Charging",8)||!strncmp(st,"Full",4);fclose(f);}
}
static void status_header(const char *title){
 int h=bar_height();rect(0,0,W,h-1,bar_bg);rect(0,h-1,W,1,look.line);
 update_bar();
 int sy=(h-15)/2+4,in=corner_x(sy,15),left=in,right=W-in;
 int cw=text_width(device_bar.clock,1);
 label_clip(left,sy,device_bar.clock,bar_fg,1,left+cw+1);left+=cw+8;
 if(device_bar.cap>=0){
  char b[8];snprintf(b,sizeof b,"%d%%",device_bar.cap);
  int x=right-16,y=sy+3,fill=(device_bar.cap*10+50)/100;if(device_bar.cap>0&&!fill)fill=1;
  rect(x,y,14,9,bar_fg);rect(x+1,y+1,12,7,bar_bg);rect(x+2,y+2,fill,5,bar_fg);rect(x+14,y+2,2,5,bar_fg);
  if(device_bar.charging){static const unsigned char bolt[][2]={{8,1},{7,2},{6,3},{5,4},{6,4},{7,4},{8,4},{9,4},{8,5},{7,6},{6,7}};
   for(unsigned i=0;i<sizeof bolt/sizeof bolt[0];i++)pixel(x+bolt[i][0],y+bolt[i][1],bolt[i][0]<2+fill?bar_bg:bar_fg);}
  int bw=text_width(b,1);label_clip(x-bw-4,sy,b,bar_fg,1,x-2);right=x-bw-12;
 }
 title_text=1;int top=(h-font_size(2))/2+2,m=corner_x(top,font_size(2));
 if(left<m)left=m;if(right>W-m)right=W-m;
 if(right-left<60){left=m;right=W-m;rect(left,0,right-left,h-1,bar_bg);}
 centered(top,title,bar_fg,2,left,right);title_text=0;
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
/* The built-in firmware Photos geometry (patch/offsets.inc) and scroll rule
 * (patch/photos.c to_tiles). Keep the existing bounded RGB preview cache. */
enum { PH_GRID_X=1, PH_TILE_W=93, PH_TILE_H=80, PH_THUMB_W=85, PH_THUMB_H=72 };
static int grid_top(void){return bar_height();}
static const char *menu_items[]={"All Photos","Albums","Favorites","Recently Viewed","Slideshow","Settings","GIFs","Exit"};
enum { MENU_COUNT=sizeof menu_items/sizeof menu_items[0] };
static const char *option_items[]={"Resume","Slideshow","Add to Favorites","Zoom","Rotate","Photo Info","Pause Animation"};
static int options_count(void){return hi>lo&&is_animated(at(selected)->path)?7:6;}
static const char *option_name(int i){
 if(i==1&&slideshow)return "Stop Slideshow";
 if(i==2&&id_find(saved.fav,saved.nfav,at(selected)->id)>=0)return "Remove Favorite";
 if(i==3&&zoom)return "Fit to Screen";
 if(i==6&&anim_disabled)return "Play Animation";
 return option_items[i];
}
static const char *sort_names[]={"Name A-Z","Newest First","Largest First","Name Z-A"};
#define PHOTO_SLIDE_MS 180
static void slide_clear(void){free(slide_from);slide_from=NULL;slide_start=0;}
static void slide_capture(int dir){
 if(view_state==1&&!zoom&&!rotation){
  if(!slide_from)slide_from=malloc(sizeof shot);
  if(slide_from)memcpy(slide_from,shot,sizeof shot);
 }else if(zoom||rotation)slide_clear();
 slide_dir=dir<0?-1:1;slide_start=0;
}
static int slide_tick(long long now){
 if(!slide_from)return 0;
 if(!slide_start&&(view_state!=0||preview_ready))slide_start=now;
 if(slide_start&&now-slide_start>=PHOTO_SLIDE_MS){slide_clear();return 1;}
 return slide_start!=0;
}
static void draw_slide(void){
 int d=0;
 if(slide_start){long long ms=now_ms()-slide_start;if(ms<0)ms=0;if(ms>PHOTO_SLIDE_MS)ms=PHOTO_SLIDE_MS;
  d=(int)(W*ft_smooth((float)ms/PHOTO_SLIDE_MS));}
 for(int x=0;x<W;x++){
  int oldx=x+slide_dir*d,newx=oldx-slide_dir*W,old=oldx>=0&&oldx<W;
  uint32_t *dst=fbmem+(size_t)x*stride;
  for(int y=0;y<H;y++){
   int sy=H-1-y;
   const uint8_t *p=NULL;
   if(old)p=slide_from+3*((size_t)sy*W+oldx);
   else if(view_state==1)p=shot+3*((size_t)sy*W+newx);
   else if(view_state==0&&preview_ready)p=shot+3*((size_t)(sy*TH/H)*TW+newx*TW/W);
   dst[y]=p?0xff000000u|((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2]:0xff000000u;
  }
 }
}
static void draw_view_image(void){
 /* Common full-screen path: no per-pixel division or second screen clear.
  * Walk physical framebuffer rows in display order. */
 if(!zoom&&!rotation){
  for(int x=0;x<W;x++){
   uint32_t *dst=fbmem+(size_t)x*stride;
   const uint8_t *src=shot+3*((size_t)(H-1)*W+x);
   for(int y=0;y<H;y++){
    dst[y]=0xff000000u|((uint32_t)src[0]<<16)|((uint32_t)src[1]<<8)|src[2];
    if(y+1<H)src-=3*W;
   }
  }return;
 }
 const uint8_t *p=zoom&&zoom_ready==1?zoomshot:shot;
 int sw=zoom&&zoom_ready==1?W*2:W,sh=zoom&&zoom_ready==1?H*2:H;
 int rw=rotation%2?sh:sw,rh=rotation%2?sw:sh;
 int dw=W,dh=rh*W/rw;if(dh>H){dh=H;dw=rw*H/rh;}
 int factor=zoom?2:1;dw*=factor;dh*=factor;
 int mx=dw>W?(dw-W)/2:0,my=dh>H?(dh-H)/2:0;
 if(pan_x>mx)pan_x=mx;if(pan_x< -mx)pan_x=-mx;
 if(pan_y>my)pan_y=my;if(pan_y< -my)pan_y=-my;
 int ox=(W-dw)/2+pan_x,oy=(H-dh)/2+pan_y;
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){
  int u=x-ox,v=y-oy;if(u<0||v<0||u>=dw||v>=dh)continue;
  u=u*rw/dw;v=v*rh/dh;
  int sx=u,sy=v;
  if(rotation==1){sx=v;sy=sh-1-u;}
  else if(rotation==2){sx=sw-1-u;sy=sh-1-v;}
  else if(rotation==3){sx=sw-1-v;sy=u;}
  const uint8_t *q=p+3*((size_t)sy*sw+sx);pixel(x,y,(uint32_t)q[0]<<16|(uint32_t)q[1]<<8|q[2]);
 }
}
static int row_x(void){return classic_look(&look)?20:36;}
static void selected_row(int y,int h){if(look.rounded)rounded_rect(6,y,W-12,h,h/2,accent);else rect(0,y,W,h,accent);}
static void chevron(int y,int chosen,uint32_t c){
 if(classic_look(&look)&&!chosen)return;
 int half=classic_look(&look)?6:9;
 for(int d=-half;d<=half;d++)rect(322+half-abs(d),y+d,classic_look(&look)?4:3,1,c);
}
static void list_row(int y,const char *text,int chosen){
 if(chosen)selected_row(y,40);
 uint32_t ink=chosen?look.pick_ink:fg;label_clip(row_x(),y+7,text,ink,2,320);
 chevron(y+20,chosen,ink);
}
static void heart_badge(int x,int y){
 rounded_rect(x-8,y-8,16,16,8,0x171717);
 for(int j=0;j<10;j++)for(int i=0;i<12;i++){
  int a=i-3,b=i-8,k=j-3;
  if(a*a+k*k<=10||b*b+k*k<=10||(j>=3&&abs(2*i-11)<=2*(9-j)))pixel(x-6+i,y-5+j,0xffffff);
 }
}
/* Distinguish GIF thumbnails even when the first frame is static. */
static void gif_badge(int x,int y){
 rounded_rect(x,y,30,18,4,0x171717);centered(y+2,"GIF",0xffffff,1,x+2,x+28);
}
static void grid_tile(int i,int x,int y){
 int slot=i-first;
 if(i==selected){
  int in=look.theme==MINIMAL?2:0;
  rounded_rect(x+in,y+in,PH_TILE_W-2*in,PH_TILE_H-2*in,in&&look.rounded?6:0,accent);
  if(look.theme==MODERN&&look.pick_top!=accent)rect(x,y,PH_TILE_W,1,look.pick_top);
 }
 rect(x+4,y+4,PH_THUMB_W,PH_THUMB_H,0x333333);
 if(tile_state[slot]==1)image(thumbs[slot],TW,TH,x+4,y+4,PH_THUMB_W,PH_THUMB_H,1);
 if(id_find(saved.fav,saved.nfav,at(i)->id)>=0)heart_badge(x+77,y+15);
 if(tile_state[slot]<0)centered(y+30,"!",look.ink,2,x+4,x+PH_TILE_W-4);
 if(is_gif(at(i)->path))gif_badge(x+6,y+PH_THUMB_H-16);
}
/* Perspective projection adapted from the built-in Cover Flow's pose/project
 * and column rendering conventions (patch/coverflow_render.c). Q8 travel;
 * no float, texture copies, extra decoder, or per-frame heap allocations. */
#define FLOW_ONE 256
#define FLOW_MS 240
static int flow_from,flow_pos;
static long long flow_start;
static int flow_active;
static FlowThumb thumb;
static void sync_grid(void);
static int flow_target(void){return selected*FLOW_ONE;}
static void flow_snap(void){flow_from=flow_pos=flow_target();flow_active=0;thumb.on=0;thumb.arch=0;}
static int flow_tick(long long now){
 if(!flow_active)return 0;
 if(thumb.on){
  ft_tick(&thumb,hi,now);selected=ft_index(&thumb,hi);
  flow_pos=thumb.base*FLOW_ONE+ft_round(thumb.pos*FLOW_ONE);
  if(!thumb.on)flow_snap();
  sync_grid();return 1;
 }
 long long elapsed=now-flow_start;
 if(elapsed>=FLOW_MS){flow_snap();return 1;}
 if(elapsed<0)elapsed=0;
 int t=(int)(elapsed*FLOW_ONE/FLOW_MS);
 int eased=t*t*(3*FLOW_ONE-2*t)/(FLOW_ONE*FLOW_ONE);
 flow_pos=flow_from+(flow_target()-flow_from)*eased/FLOW_ONE;
 return 1;
}
static void flow_move(int previous){
 thumb.on=0;thumb.arch=0;
 int diff=selected-previous;
 if((screen!=ALBUMS&&!saved.layout)||abs(diff)!=1){flow_snap();return;}
 if(!flow_active)flow_pos=previous*FLOW_ONE; /* retain the last rendered pose on retarget */
 if(abs(flow_target()-flow_pos)>2*FLOW_ONE){flow_snap();return;}
 flow_from=flow_pos;flow_start=now_ms();flow_active=1;
}
/* Port of Q2 Pod patch/coverflow_render.c turn(), pose() (swing=2)
 * and unproject(); Minimal iPod shelf preset in assets/themes/minimal/theme.xml.
 * DiamondBond/q2-pod bb5bd8a7b89f049911020f9299c83794d6451b35, GPL-3.0.
 * 16.16 rotation, 1/16 px geometry; small RGB textures instead of AWTK. */
#define CF_ONE 65536
#define CF_ART 160
#define CF_HALF16 (16*CF_ART/2)
typedef struct {int xc,zc,c,s,bright,side,eye;} FlowPose;
static const int cf_cos90[17]={65536,65220,64277,62714,60547,57798,54491,50660,46341,41576,36410,30893,25080,19024,12785,6424,0};
static const int cf_sin90[17]={0,6424,12785,19024,25080,30893,36410,41576,46341,50660,54491,57798,60547,62714,64277,65220,65536};
static FlowPose flow_pose(int distance){
 int t=abs(distance)*256,a=t<CF_ONE?t:CF_ONE,i=a>>12,f=a&4095;
 FlowPose p={.eye=16*256,.side=distance<0?-1:1};
 p.c=cf_cos90[i]+(i<16?((cf_cos90[i+1]-cf_cos90[i])*f>>12):0);
 p.s=cf_sin90[i]+(i<16?((cf_sin90[i+1]-cf_sin90[i])*f>>12):0);
 int b1=classic_look(&look)?256:224,b2=classic_look(&look)?256:172;
 if(t<CF_ONE){
  p.xc=16*128*t>>16;p.zc=16*77*t>>16;
  p.bright=256-((256-b1)*t>>16);
 }else{
  int e=t-CF_ONE;p.xc=16*128+(35*e>>12);p.zc=16*77;
  p.bright=e<CF_ONE?b1-((b1-b2)*e>>16):b2;
  if(e>2*CF_ONE)p.bright=p.bright*(5*CF_ONE/2-e)/(CF_ONE/2);
 }
 /* Upstream arch_pose: at speed bend the shelf over five albums and
  * move the facing cover back to the side depth. */
 if(thumb.on&&thumb.arch>0){
  float dist=(float)t/CF_ONE;
  if(dist<5){
   float u=dist<1?dist:1;
   int a=(int)((u+(ft_smooth(dist/5)-u)*thumb.arch)*CF_ONE);
   int j=a>>12,k=a&4095;
   p.c=cf_cos90[j]+(j<16?((cf_cos90[j+1]-cf_cos90[j])*k>>12):0);
   p.s=cf_sin90[j]+(j<16?((cf_sin90[j+1]-cf_sin90[j])*k>>12):0);
   p.zc+=(int)((16*77-p.zc)*thumb.arch);
  }
 }
 return p;
}
static int flow_sample(const FlowPose *p,int x,int *sx,int *h){
 int dx=(2*(x-W/2)+1)*8*p->side;
 int den=(p->eye*p->c+dx*p->s)>>16;if(den<=0)return 0;
 int u=(dx*(p->eye+p->zc)-p->eye*p->xc)/den;
 if(u< -CF_HALF16||u>=CF_HALF16)return 0;
 *h=CF_ART*p->eye/(p->eye+p->zc-(u*p->s>>16));
 int k=(u+CF_HALF16)*TW/(2*CF_HALF16);
 *sx=p->side>0?k:TW-1-k;return *h>0;
}
static int flow_top(int h){return 167-h*64/100;}
static uint32_t flow_pixel(int slot,int x,int y){
 if(tile_state[slot]!=1)return 0x333333;
 const uint8_t *q=thumbs[slot]+3*((size_t)y*TW+x);return (uint32_t)q[0]<<16|(uint32_t)q[1]<<8|q[2];
}
static void flow_cover(int i,int distance){
 if(i<first||i>=hi||i>=first+SLOTS)return;
 FlowPose p=flow_pose(distance);int slot=i-first;
 if(p.bright<=0)return;
 for(int x=0;x<W;x++){
  int sx,h;if(!flow_sample(&p,x,&sx,&h))continue;
  int top=flow_top(h),bottom=top+h,reflect=h*46/CF_ART;
  for(int y=0;y<h;y++){
   uint32_t c=flow_pixel(slot,sx,y*TH/h);
   pixel(x,top+y,p.bright==256?c:mix_color(bg,c,p.bright,256));
  }
  for(int y=0;y<reflect&&bottom+y<270;y++){
   uint32_t c=flow_pixel(slot,sx,TH-1-y*TH/h);
   unsigned alpha=(unsigned)p.bright*90*(reflect-y)/(reflect*256);
   pixel(x,bottom+y,mix_color(bg,c,alpha,256));
  }
 }
 if(screen!=ALBUMS&&!distance&&id_find(saved.fav,saved.nfav,at(i)->id)>=0)heart_badge(W/2+73,82);
 if(screen!=ALBUMS&&!distance&&is_gif(at(i)->path))gif_badge(W/2-78,196);
}
static int flow_indices(int *indices,int pos){
 int n=0;
 for(int i=first;i<hi&&i<first+SLOTS;i++){
  if(abs(i*FLOW_ONE-pos)>3*FLOW_ONE+128)continue;
  int k=n;while(k&&abs(indices[k-1]*FLOW_ONE-pos)<abs(i*FLOW_ONE-pos)){indices[k]=indices[k-1];k--;}
  indices[k]=i;n++;
 }return n;
}
static void flow_gallery(void){
 int idx[SLOTS];int pos=flow_active?flow_pos:flow_target(),n=flow_indices(idx,pos);
 for(int j=0;j<n;j++)flow_cover(idx[j],idx[j]*FLOW_ONE-pos);
}
static int flow_hit(int x,int y){
 int idx[SLOTS],pos=flow_active?flow_pos:flow_target(),n=flow_indices(idx,pos);
 for(int j=n-1;j>=0;j--){
  FlowPose p=flow_pose(idx[j]*FLOW_ONE-pos);int sx,h;
  if(p.bright>0&&flow_sample(&p,x,&sx,&h)&&y>=flow_top(h)&&y<flow_top(h)+h)return idx[j];
 }return -1;
}
static Popup current_popup(void){return popup_read(&look,getenv("Q2_POPUP"));}
static void popup_text(Popup p,int y,const char *s,uint32_t ink,int left,int right,int center){
 char cap[160];if(p.style==POP_MINIMAL){
  size_t n=0;while(s[n]&&n<sizeof cap-1){cap[n]=(char)toupper((unsigned char)s[n]);n++;}cap[n]=0;s=cap;
 }
 int top=y+(32-font_size(2))/2;
 if(center)centered(top,s,ink,2,left,right);else label_clip(left,top,s,ink,2,right);
}
static void render_options(void){
 if(view_state==1){rect(0,0,W,H,0);draw_view_image();}
 else rect(0,0,W,H,0);
 /* Dim only the underlying image; use Q2_POPUP's actual supplied palette. */
 for(int x=0;x<W;x++)for(int y=0;y<H;y++)blend_pixel(x,y,0,128);
 Popup p=current_popup();PopupBox b=popup_box(p,options_count());int r=p.style==POP_MINIMAL?6:12;
 rounded_rect(b.x,b.y,b.w,b.h,r,p.frame);
 rounded_rect(b.x+1,b.y+1,b.w-2,b.h-2,r-1,p.box);
 if(p.style==POP_CLASSIC){
  rounded_rect(b.x+1,b.y+1,b.w-2,32,r-1,look.bar);
  rect(b.x+1,b.y+16,b.w-2,16,look.bar);rect(b.x+1,b.y+32,b.w-2,1,p.frame);
 }
 popup_text(p,b.y,"Photo Options",p.title,b.x+12,b.x+b.w-12,1);
 for(int i=0;i<b.rows;i++){
  int y=b.first+i*32,chosen=i==option_choice;uint32_t ink=p.text;
  if(chosen){
   if(p.style==POP_MINIMAL){rounded_rect(b.x+15,y+13,6,6,3,p.pick);ink=p.title;}
   else if(p.style==POP_MODERN){rounded_rect(b.x+10,y+1,b.w-20,30,6,p.pick);ink=p.pick_text;}
   else {rect(b.x+2,y,b.w-4,32,p.pick);ink=p.pick_text;}
  }
  popup_text(p,y,option_name(i),ink,b.x+30,b.x+b.w-14,0);
 }
}
static void reveal_caption(void){info=1;caption_until=now_ms()+2500;}
static void render(void){
 char text[160];if(screen!=VIEW||view_state!=1||zoom||rotation)rect(0,0,W,H,screen==VIEW?0:bg);
 if(scanning){status_header("Photos");snprintf(text,sizeof text,"%d photos found",count);centered(135,"Scanning Photos…",fg,2,20,W-20);centered(170,text,look.quiet,1,20,W-20);return;}
 if(screen==OPTIONS){render_options();return;}
 if(screen==SETTINGS||screen==DETAILS){
  status_header(screen==OPTIONS?"Photo Options":screen==SETTINGS?"Settings":"Photo Info");
  if(screen==DETAILS){
   Photo *p=at(selected);label(10,48,basename_of(p->path),fg,1);
   snprintf(text,sizeof text,"FORMAT: %s",ext(p->path));label(10,82,text,fg,2);
   snprintf(text,sizeof text,"SIZE: %lld KB",(long long)(p->size/1024));label(10,115,text,fg,2);
   time_t stamp=(time_t)p->mtime;struct tm *tm=localtime(&stamp);
   if(tm){strftime(text,sizeof text,"%Y-%m-%d %H:%M",tm);label(10,148,text,fg,2);}
   Metadata md=metadata(p->path);const char *fmt=raw_format(p->path);
   if(fmt)(void)raw_size(p->path,fmt,&md.w,&md.h);
   if(md.w&&md.h){snprintf(text,sizeof text,"%u X %u",md.w,md.h);label(10,181,text,fg,2);}
   if(md.camera[0])label(10,216,md.camera,fg,1);
   if(md.date[0])label(10,238,md.date,fg,1);
   label(10,275,"RETURN TO PHOTO",fg,1);return;
  }
  {
   snprintf(text,sizeof text,"Sort: %s",sort_names[saved.sort]);list_row(42,text,setting_choice==0);
   snprintf(text,sizeof text,"Slideshow: %u sec",saved.delay);list_row(84,text,setting_choice==1);
   snprintf(text,sizeof text,"Shuffle: %s",saved.shuffle?"On":"Off");list_row(126,text,setting_choice==2);
   snprintf(text,sizeof text,"Gallery: %s",saved.layout?"Cover Flow":"Grid");list_row(168,text,setting_choice==3);
   snprintf(text,sizeof text,"Animation: %s",saved.animation_speed?"Battery Saver":"Original");list_row(210,text,setting_choice==4);
   list_row(252,"Back",setting_choice==5);
  }
  return;
 }
 if(screen==ALBUMS){
  status_header("Albums");
  if(!album_count){centered(125,"No albums",fg,2,20,W-20);centered(162,"Return to go back",look.quiet,1,20,W-20);return;}
  flow_gallery();rect(0,274,W,46,bg);
  album_name(selected,text,sizeof text);int inset=corner_x(276,font_size(2));centered(276,text,fg,2,inset,W-inset);
  int n=albums[selected].end-albums[selected].start;
  snprintf(text,sizeof text,"%d photo%s  ·  %d of %d",n,n==1?"":"s",selected+1,album_count);
  inset=corner_x(300,font_size(1));centered(300,text,look.quiet,1,inset,W-inset);return;
 }
 if(screen==MENU){
  status_header("Photos");
  int total=MENU_COUNT,top=menu_top,choice=menu_choice;
  for(int i=0;i<6&&top+i<total;i++){
   int j=top+i,y=42+i*42;int chosen=j==choice;
   if(chosen)selected_row(y,40);
   uint32_t ink=chosen?look.pick_ink:fg;
   label_clip(row_x(),y+7,menu_items[j],ink,2,320);chevron(y+20,chosen,ink);
  }
  if(!total)label(20,130,"NO ALBUMS",fg,2);
  return;
 }
 if(hi<=lo){status_header(collection_title);centered(125,!strcmp(collection_title,"GIFs")?"No GIF files found":"No photos",fg,2,20,W-20);centered(162,"Return to go back",look.quiet,1,20,W-20);return;}
 if(view){
  if(slide_from){draw_slide();}
  else if(view_state==1)draw_view_image();
  else if(view_state==0&&preview_ready){
   /* The same RGB buffer is reused: no additional full-frame allocation.
    * A cached thumbnail appears immediately, then the full decode replaces it. */
   image(shot,TW,TH,0,0,W,H,1);
   translucent_caption(120,228,135,28);centered(234,"Loading…",0xffffff,1,126,249);
  }else {
   centered(140,view_state<0?"Cannot open photo":"Loading photo…",0xffffff,2,20,W-20);
   if(view_state<0&&decode_error[0])centered(174,decode_error,0xffffff,1,20,W-20);
  }
  if(!slide_from&&(info||view_state!=1)){
   translucent_caption(36,264,W-72,36);
   snprintf(text,sizeof text,"%d of %d  %s",selected-lo+1,hi-lo,basename_of(at(selected)->path));
   label_clip(48,274,text,0xffffff,2,324);
   if(preview_only&&zoom_ready!=1)centered(244,"Preview quality",0xffffff,1,20,W-20);
   else if(zoom&&zoom_ready==0)label(260,243,"Loading 2x",0xffffff,1);
  }
  return;
 }
 status_header(collection_title);
 if(saved.layout)flow_gallery();
 else for(int i=0;i<SLOTS&&first+i<hi;i++)grid_tile(first+i,PH_GRID_X+(i%COLS)*PH_TILE_W,grid_top()+(i/COLS)*PH_TILE_H);
 rect(0,274,W,46,bg);
 int inset=corner_x(276,font_size(2));centered(276,basename_of(at(selected)->path),fg,2,inset,W-inset);
 snprintf(text,sizeof text,"%d of %d%s  ·  %s",selected-lo+1,hi-lo,truncated?"+":"",saved.layout?"Cover Flow":"Grid");
 inset=corner_x(300,font_size(1));centered(300,text,look.quiet,1,inset,W-inset);
}
static void reset_view(void){
 cancel_job();animation_stop();anim_disabled=anim_finished=anim_retries=0;view_state=0;
 zoom=zoom_ready=pan_x=pan_y=rotation=0;free(zoomshot);zoomshot=NULL;next_slide=now_ms()+slide_delay();
 last_tap=0;preview_ready=preview_only=0;
 if(selected>=lo&&selected<hi){
  int slot=selected-first;
  if(slot>=0&&slot<SLOTS&&tile_state[slot]==1){
   memcpy(shot,thumbs[slot],sizeof thumbs[slot]);preview_ready=1;
  }else preview_ready=cache_read(photo_key(at(selected)->path),shot);
 }
}
static int wrap(int x,int n){if(n<=0)return 0;x%=n;return x<0?x+n:x;}
static int grid_page(void){
 if(screen==ALBUMS||saved.layout){int center=thumb.on?(flow_pos+FLOW_ONE/2)/FLOW_ONE:selected;int p=center-3;if(p<lo)p=lo;if(p>hi-SLOTS)p=hi-SLOTS;return p<lo?lo:p;}
 int p=lo+((first-lo)/COLS)*COLS;
 if(selected<p)p=lo+((selected-lo)/COLS)*COLS;
 else if(selected>=p+SLOTS)p=lo+((selected-lo)/COLS)*COLS-(ROWS-1)*COLS;
 return p<lo?lo:p;
}
static void sync_grid(void){
 int p=grid_page(),old=first;if(p==old)return;cancel_job();
 signed char states[SLOTS];unsigned char masks[SLOTS];CollageCache keys[SLOTS];memcpy(states,tile_state,sizeof states);memcpy(masks,collage_done,sizeof masks);memcpy(keys,collage_cache,sizeof keys);memset(tile_state,0,sizeof tile_state);memset(collage_done,0,sizeof collage_done);memset(collage_cache,0,sizeof collage_cache);
 if(p>old){for(int i=0;i<SLOTS;i++){int j=p+i-old;if(j>=0&&j<SLOTS){memmove(thumbs[i],thumbs[j],sizeof thumbs[i]);tile_state[i]=states[j];collage_done[i]=masks[j];collage_cache[i]=keys[j];}}}
 else {for(int i=SLOTS-1;i>=0;i--){int j=p+i-old;if(j>=0&&j<SLOTS){memmove(thumbs[i],thumbs[j],sizeof thumbs[i]);tile_state[i]=states[j];collage_done[i]=masks[j];collage_cache[i]=keys[j];}}}
 first=p;
}
static void flow_wheel(int travel,long long now){
 if(hi<=lo)return;
 if(!thumb.on)ft_begin(&thumb,selected,flow_pos,now);
 int pct=look.wheel_step>0?(28*16*50+look.wheel_step/2)/look.wheel_step:50;
 ft_turn(&thumb,travel,pct,hi,now);selected=ft_index(&thumb,hi);flow_active=1;
}
static void switch_layout(void){saved.layout=!saved.layout;flow_snap();sync_grid();save_due=now_ms()+1500;}
static void enter_grid(int a,int b,int album,int mode){
 cancel_job();collection_title=album?"Album":mode==1?"Favorites":mode==2?"Recently Viewed":mode==3?"GIFs":"All Photos";lo=0;hi=build_order(a,b,mode);selected=first=0;from_album=album;screen=GRID;view=0;flow_snap();
 memset(tile_state,0,sizeof tile_state);
}
static void enter_albums(int index){
 cancel_job();animation_stop();free(order);order=NULL;screen=ALBUMS;view=0;from_album=0;
 lo=0;hi=album_count;selected=hi?wrap(index,hi):0;first=grid_page();
 memset(tile_state,0,sizeof tile_state);memset(collage_done,0,sizeof collage_done);memset(collage_cache,0,sizeof collage_cache);flow_snap();
}
static void open_view(void);
static void change_zoom(void){
 slide_clear();cancel_job();animation_stop();zoom=!zoom;pan_x=pan_y=0;
 free(zoomshot);zoomshot=NULL;zoom_ready=0;
 if(zoom){zoomshot=malloc((size_t)W*H*12);if(!zoomshot)zoom_ready=-1;}
}
static void choose(void){
 if(scanning)return;
 if(screen==MENU){
  if(menu_choice==0)enter_grid(0,count,0,0);
  else if(menu_choice==1)enter_albums(0);
  else if(menu_choice==2)enter_grid(0,count,0,1);
  else if(menu_choice==3)enter_grid(0,count,0,2);
  else if(menu_choice==4){enter_grid(0,count,0,0);if(hi){open_view();slideshow=1;}}
  else if(menu_choice==5){screen=SETTINGS;setting_choice=0;}
  else if(menu_choice==6)enter_grid(0,count,0,3);
  else stopping=1;
 }else if(screen==ALBUMS&&album_count){
  album_choice=selected;enter_grid(albums[album_choice].start,albums[album_choice].end,1,0);album_name(album_choice,album_title,sizeof album_title);collection_title=album_title;
 }else if(screen==OPTIONS){
  screen=VIEW;
  if(option_choice==1){slideshow=!slideshow;next_slide=now_ms()+slide_delay();}
  if(option_choice==2)(void)toggle_fav(at(selected)->id);
  if(option_choice==3)change_zoom();
  if(option_choice==4){rotation=(rotation+1)%4;pan_x=pan_y=0;}
  if(option_choice==5)screen=DETAILS;
  if(option_choice==6){anim_disabled=!anim_disabled;anim_finished=0;animation_stop();}
 }else if(screen==SETTINGS){
  if(setting_choice==0)saved.sort=(saved.sort+1)%4;
  else if(setting_choice==1){const unsigned secs[]={3,5,10,15,30,60};unsigned i=0;while(i<5&&secs[i]!=saved.delay)i++;saved.delay=secs[(i+1)%6];}
  else if(setting_choice==2)saved.shuffle=!saved.shuffle;
  else if(setting_choice==3)saved.layout=!saved.layout;
  else if(setting_choice==4)saved.animation_speed=!saved.animation_speed;
  else {screen=MENU;return;}
  (void)state_save();
 }
}
static void move_selection(int delta){
 if(!delta)return;
 if(screen==MENU){menu_choice=wrap(menu_choice+delta,MENU_COUNT);if(menu_choice<menu_top)menu_top=menu_choice;if(menu_choice>=menu_top+6)menu_top=menu_choice-5;return;}
 if(screen==OPTIONS){option_choice=wrap(option_choice+delta,options_count());return;}
 if(screen==SETTINGS){setting_choice=wrap(setting_choice+delta,6);return;}
 if(screen==DETAILS)return;
 if(hi<=lo)return;
 int next=lo+wrap(selected-lo+delta,hi-lo);
 if(next==selected)return;
 int previous=selected;selected=next;
 if(view){slide_capture(delta);reset_view();reveal_caption();return;}
 flow_move(previous);sync_grid();
}
static void open_view(void){if(hi<=lo)return;slide_clear();screen=VIEW;view=1;reveal_caption();flow_snap();reset_view();}
static void resume_view(void){
 /* Recent history already holds stable path IDs, so no second database. */
 int index=-1;
 for(unsigned j=0;j<saved.nrecent&&index<0;j++)for(int i=0;i<count;i++)
  if(photos[i].id==saved.recent[j]){index=i;break;}
 if(index<0){enter_grid(0,0,0,0);collection_title="Continue Viewing";return;}
 int a=0,b=count,album=-1;
 for(int i=0;i<album_count;i++)if(index>=albums[i].start&&index<albums[i].end){album=i;a=albums[i].start;b=albums[i].end;break;}
 enter_grid(a,b,album>=0,0);
 if(album>=0){album_choice=album;album_name(album,album_title,sizeof album_title);collection_title=album_title;}
 for(int i=0;i<hi;i++)if(order[i]==index){selected=i;break;}
 sync_grid();open_view();
}
static void back(void){
 last_tap=0;
 if(scanning){stopping=1;return;}
 if(screen==DETAILS||screen==OPTIONS){screen=VIEW;next_slide=now_ms()+slide_delay();return;}
 if(screen==SETTINGS){screen=MENU;return;}
 if(view){slide_clear();cancel_job();animation_stop();screen=GRID;view=slideshow=zoom=zoom_ready=0;free(zoomshot);zoomshot=NULL;flow_snap();sync_grid();}
 else if(screen==GRID){cancel_job();flow_snap();if(from_album&&(native_mode==7||!native_mode))enter_albums(album_choice);else if(native_mode)stopping=1;else screen=MENU;}
 else if(screen==ALBUMS){cancel_job();if(native_mode)stopping=1;else screen=MENU;}
 else stopping=1;
}
static void input(const char *m){
 int v,x,y;char kind;
 if(sscanf(m,"w %d",&v)==1&&v>=-2000&&v<=2000){
  static long long last_wheel;
  if(!v)return;
  long long now=now_ms();int travel=-v;
  if(travel>200)travel=200;if(travel< -200)travel=-200;
  if(!scanning&&(screen==ALBUMS||(screen==GRID&&saved.layout))){flow_wheel(travel,now);wheel=0;return;}
  if(!last_wheel||now-last_wheel>140||(wheel&&((travel<0)!=(wheel<0))))wheel=0;
  last_wheel=now;wheel+=travel*16;
  int step=look.wheel_step>0?look.wheel_step:28*16;
  int n=wheel/step;wheel%=step;move_selection(n);return;
 }
 if(sscanf(m,"k %c %d",&kind,&v)==2){
  if(v==218&&kind=='d'&&centre_down<0)centre_down=now_ms();
  if(v==218&&kind=='u'){long long held=centre_down<0?0:now_ms()-centre_down;centre_down=-1;
   if(scanning){}else if(screen==MENU||screen==ALBUMS||screen==OPTIONS||screen==SETTINGS)choose();
   else if(screen==DETAILS)back();
   else if(!view){if(held>=600&&screen==GRID&&hi>lo)switch_layout();else open_view();}else if(held>=600){slide_clear();screen=OPTIONS;option_choice=option_top=0;cancel_job();animation_stop();}else {if(info){info=0;caption_until=0;}else reveal_caption();}}
  if(v==170&&kind=='u')back();
  return;
 }
 if(sscanf(m,"t %c %d %d",&kind,&x,&y)!=3||x<0||x>=W||y<0||y>=H)return;
 if(kind=='d'){touch_x=glass_hit(x,y)?x:-1;touch_y=y;touch_at=now_ms();}
 else if(kind=='u'&&touch_x>=0){
  int dx=x-touch_x,dy=y-touch_y;
  if(scanning){touch_x=-1;return;}
  if(screen==OPTIONS){
   if(abs(dx)<20&&abs(dy)<20){int i=popup_hit(popup_box(current_popup(),options_count()),x,y);if(i>=0){option_choice=i;choose();}else back();}
  }else if(screen==SETTINGS){if(abs(dx)<20&&abs(dy)<20&&y>=42&&y<294){int i=(y-42)/42;if(i<6){setting_choice=i;choose();}}}
  else if(screen==DETAILS)back();
  else if(screen==ALBUMS){
   if(abs(dx)>35&&abs(dx)>abs(dy))move_selection(dx<0?1:-1);
   else if(abs(dx)<20&&abs(dy)<20){int hit=flow_hit(x,y);if(hit>=lo&&hit<hi){if(hit==selected)choose();else {selected=hit;flow_snap();sync_grid();}}}
  }else if(screen==MENU){
   if(abs(dy)>45)move_selection(dy<0?3:-3);
   else if(abs(dx)<20&&abs(dy)<20&&y>=42){int i=(y-42)/42;if(i<6&&menu_top+i<MENU_COUNT){menu_choice=menu_top+i;choose();}}
  }else if(view){
   if(zoom&&(abs(dx)>15||abs(dy)>15)){pan_x+=dx;pan_y+=dy;last_tap=0;}
   else if(abs(dx)>40&&abs(dx)>abs(dy))move_selection(dx<0?1:-1);
   else if(dy>65&&dy>abs(dx)){back();}
   else if(abs(dy)<20&&abs(dx)<20){
    long long now=now_ms();
    if(now-touch_at>=600){slide_clear();screen=OPTIONS;option_choice=option_top=0;cancel_job();animation_stop();last_tap=0;}
    else if(last_tap&&now-last_tap<=350&&abs(x-tap_x)<32&&abs(y-tap_y)<32){
     change_zoom();last_tap=0;reveal_caption();
    }else {last_tap=now;tap_x=x;tap_y=y;if(info){info=0;caption_until=0;}else reveal_caption();}
   }else last_tap=0;
  }else if(abs(dx)<20&&abs(dy)<20&&y>=274&&hi>lo){switch_layout();}
  else if(saved.layout){
   if(abs(dx)>35&&abs(dx)>abs(dy))move_selection(dx<0?1:-1);
   else if(abs(dx)<20&&abs(dy)<20&&y>=grid_top()&&y<274&&hi>lo){
    int hit=flow_hit(x,y);if(hit>=lo&&hit<hi){if(hit==selected)open_view();else {selected=hit;flow_snap();sync_grid();}}
   }
  }else if(abs(dy)>45)move_selection(dy<0?COLS:-COLS);
  else if(abs(dx)<20&&abs(dy)<20&&y>=grid_top()&&y<grid_top()+ROWS*PH_TILE_H&&x>=PH_GRID_X&&x<PH_GRID_X+COLS*PH_TILE_W){
   int i=first+((y-grid_top())/PH_TILE_H)*COLS+((x-PH_GRID_X)/PH_TILE_W);if(i<hi){selected=i;open_view();}
  }
  touch_x=-1;
 }
}
/* Collage components reuse the existing thumbnail cache and shot scratch.
 * 1 photo fills the cover; 2 use halves; 3 use a large left panel;
 * 4 use a 2x2 mosaic. No extra decoded image pool or worker. */
static int collage_parts(int album){int n=albums[album].end-albums[album].start;return n<4?n:4;}
/* Version the composition, and include every source thumbnail's key.
 * Store in the existing bounded cache: no extra image allocations or files. */
static uint64_t collage_key(int i){
 int n=collage_parts(i);if(n<2)return 0;
 uint64_t h=UINT64_C(0x434f4c4c41474501);
 h=hash_bytes(h,&n,sizeof n);
 for(int j=0;j<n;j++){
  uint64_t k=photo_key(photos[albums[i].start+j].path);if(!k)return 0;
  h=hash_bytes(h,&k,sizeof k);
 }
 return h?h:1;
}
static int collage_cached(int i){
 int slot=i-first;CollageCache *c=&collage_cache[slot];
 if(c->checked)return 0;
 c->checked=1;
 if(!cache)return 0;
 c->key=collage_key(i);
 if(!c->key||!cache_read(c->key,thumbs[slot]))return 0;
 collage_done[slot]=(1u<<collage_parts(i))-1;tile_state[slot]=1;return 1;
}
static void collage_cache_complete(int slot){
 CollageCache *c=&collage_cache[slot];
 if(c->checked&&!c->failed&&c->key&&collage_done[slot]==(1u<<collage_parts(first+slot))-1&&c->key==collage_key(first+slot))
  cache_write(c->key,thumbs[slot]);
}
static void collage_put(int slot,int part,int n,const uint8_t *src){
 if(!collage_done[slot])memset(thumbs[slot],0x33,sizeof thumbs[slot]);
 int x=0,y=0,w=TW,h=TH;
 if(n==2){w=TW/2;x=part*w;}
 else if(n==3){w=TW/2;if(part){x=w;h=TH/2;y=(part-1)*h;}}
 else if(n==4){w=TW/2;h=TH/2;x=(part%2)*w;y=(part/2)*h;}
 if(n>1){if(x)x++;if(y)y++;if(x+w>TW)w=TW-x;if(y+h>TH)h=TH-y;if(x+w<TW)w--;if(y+h<TH)h--;}
 if(src){
  int sw=TW,sh=TH;
  if(sw*h>sh*w)sw=sh*w/h;else sh=sw*h/w;
  for(int yy=0;yy<h;yy++)for(int xx=0;xx<w;xx++){
   const uint8_t *p=src+3*((size_t)((TH-sh)/2+yy*sh/h)*TW+(TW-sw)/2+xx*sw/w);
   memcpy(thumbs[slot]+3*((size_t)(y+yy)*TW+x+xx),p,3);
  }
 }
 if(!src)collage_cache[slot].failed=1;
 collage_done[slot]|=1u<<part;tile_state[slot]=1;collage_cache_complete(slot);
}
static int collage_pending(void){
 for(int i=first;i<hi&&i<first+SLOTS;i++)
  if(abs(i-(thumb.on?(flow_pos+FLOW_ONE/2)/FLOW_ONE:selected))<=4&&collage_done[i-first]!=(1u<<collage_parts(i))-1)return 1;
 return 0;
}
static int update_collages(void){
 if(job.pid){
  int i=job.index,part=collage_part;uint64_t key=job.key;int done=finish_job(shot);
  if(!done)return 0;
  if(i>=first&&i<hi&&i<first+SLOTS){
   if(done==1&&key==photo_key(photos[albums[i].start+part].path))cache_write(key,shot);
   else done=-1;
   collage_put(i-first,part,collage_parts(i),done==1?shot:NULL);
  }
  return 1;
 }
 /* First populate the visible covers, then fill the rest of each mosaic. */
 int changed=0,missing=-1,part_missing=0;
 int visible=thumb.on?(flow_pos+FLOW_ONE/2)/FLOW_ONE:selected;
 for(int i=first;i<hi&&i<first+SLOTS;i++)if(abs(i-visible)<=4&&collage_cached(i))changed=1;
 for(int part=0;part<4;part++)for(int k=0;k<9;k++){
  int center=thumb.on?(flow_pos+FLOW_ONE/2)/FLOW_ONE:selected;
  int i=center+(k==0?0:(k%2?(k+1)/2:-k/2));
  if(i<first||i>=hi||i>=first+SLOTS)continue;
  int n=collage_parts(i),slot=i-first;
  if(part>=n||(collage_done[slot]&(1u<<part)))continue;
  const char *path=photos[albums[i].start+part].path;
  if(cache_read(photo_key(path),shot)){collage_put(slot,part,n,shot);changed=1;}
  else if(missing<0){missing=i;part_missing=part;}
 }
 if(missing>=0){
  collage_part=part_missing;
  if(!start_job(photos[albums[missing].start+part_missing].path,missing,TW,TH)){
   collage_put(missing-first,part_missing,collage_parts(missing),NULL);changed=1;
  }
 }
 return changed;
}
/* If a full-screen HEIC decode fails, retain an already validated gallery
 * preview instead of replacing it with a black screen. Expand in place
 * backwards: every source pixel is consumed before it can be overwritten. */
static int retain_heic_preview(void){
 if(!preview_ready||!is_heif(at(selected)->path))return 0;
 int slot=selected-first;
 if(slot>=0&&slot<SLOTS&&tile_state[slot]==1)memcpy(shot,thumbs[slot],CACHE_PIXELS);
 else if(!cache_read(photo_key(at(selected)->path),shot))return 0;
 for(int y=H-1;y>=0;y--)for(int x=W-1;x>=0;x--){
  size_t src=3*((size_t)(y*TH/H)*TW+x*TW/W),dst=3*((size_t)y*W+x);
  memmove(shot+dst,shot+src,3);
 }
 preview_only=1;preview_ready=0;return 1;
}
static int update_decode(void){
 if(screen==ALBUMS)return update_collages();
 if(job.pid){
  int i=job.index,w=job.w;uint64_t key=job.key;uint8_t *dst=w==W?shot:w==W*2?zoomshot:thumbs[i-first];
  int done=finish_job(dst);if(!done)return 0;
  if(w==W){if(done!=1&&retain_heic_preview())done=1;preview_ready=0;view_state=(signed char)done;next_slide=now_ms()+slide_delay();if(done==1){remember(at(i)->id);reveal_caption();}}
  else if(w==W*2)zoom_ready=done;
  else {tile_state[i-first]=(signed char)done;if(done==1&&key==photo_key(at(i)->path))cache_write(key,dst);}
  return 1;
 }
 if(screen!=GRID&&screen!=VIEW)return 0;
 if(hi<=lo)return 0;
 if(view){
  if(!view_state){if(!start_job(at(selected)->path,selected,W,H)){view_state=retain_heic_preview()?1:-1;if(view_state==1)reveal_caption();return 1;}}
  else if(zoom&&zoomshot&&!zoom_ready&&view_state==1){if(!start_job(at(selected)->path,selected,W*2,H*2)){zoom_ready=-1;return 1;}}
 }
 else {
  /* Fill all cached slots before presenting a new grid, not one redraw
   * per cached image. Keep one worker for genuinely uncached images. */
  int changed=0,missing=-1;
  for(int k=0;k<SLOTS;k++){
   int center=thumb.on?(flow_pos+FLOW_ONE/2)/FLOW_ONE:selected;
   int i=(center-first+k)%SLOTS;if(first+i>=hi||tile_state[i])continue;
   if(cache_read(photo_key(at(first+i)->path),thumbs[i])){tile_state[i]=1;changed=1;}
   else if(missing<0)missing=i;
  }
  if(missing>=0&&!start_job(at(first+missing)->path,first+missing,TW,TH)){tile_state[missing]=-1;changed=1;}
  return changed;
 }
 return 0;
}
static int update_animation(void){
 if(screen!=VIEW||view_state!=1||zoom||slide_from||anim_disabled||anim_finished)return 0;
 if(anim.fd<0){
  if(!is_animated(at(selected)->path)){anim_finished=1;return 0;}
  if(!animation_start(at(selected)->path)){anim_finished=1;return 0;}
 }
 int r=animation_pump();
 if(r<0){int changed=anim.changed,frames=anim.frames;animation_stop();if(frames<=1||!changed)anim_finished=1;else if(++anim_retries>10000)anim_finished=1;}
 return r==1;
}
static int bind_socket(void){
 int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);if(fd<0)return -1;
 struct sockaddr_un addr;memset(&addr,0,sizeof addr);addr.sun_family=AF_UNIX;strcpy(addr.sun_path,SOCKET_PATH);
 struct stat s;if(!lstat(SOCKET_PATH,&s)){
  if(!S_ISSOCK(s.st_mode)){close(fd);return -1;}
  if(connect(fd,(struct sockaddr*)&addr,sizeof addr)==0||errno!=ECONNREFUSED){close(fd);return -1;}
  close(fd);if(unlink(SOCKET_PATH))return -1;fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);if(fd<0)return -1;
 }
 if(bind(fd,(struct sockaddr*)&addr,sizeof addr)){close(fd);return -1;}return fd;
}
/* Match firmware's persisted light/auto and accent settings. Card theme
 * colors are read from the validated copy (not an arbitrary SD text file).
 * The framebuffer app renders its own bar; no private firmware ABI calls. */
typedef struct {int fd;struct fb_var_screeninfo var;} PanDevice;
static int device_pan(void *ctx,unsigned offset){
 PanDevice *p=ctx;p->var.yoffset=offset;return ioctl(p->fd,FBIOPAN_DISPLAY,&p->var);
}
static void theme(void){
 time_t now=time(NULL);struct tm *t=localtime(&now);
 look=read_look("/mnt/data/config.ini","/mnt/data/q2pod-theme",getenv("Q2_POPUP"),t?t->tm_hour:12);device_bar.refresh=0;
 light=look.light;bg=look.page;fg=look.ink;accent=look.pick;bar_bg=look.bar;bar_fg=look.ink;
}
#include "native-pages.h"
static int preview(const char *path,const char *output,int thumb){
 uint8_t *pixels=shot;int w=thumb?TW:W,h=thumb?TH:H;
 uint64_t key=thumb?photo_key(path):0;
 if(thumb&&cache_read(key,pixels))goto write;
 if(!start_job(path,0,w,h))return 1;
 int result;
 do{usleep(30000);result=finish_job(pixels);}while(!result&&!stopping);
 if(result!=1){if(decode_error[0])fprintf(stderr,"%s\n",decode_error);cancel_job();return 1;}
 if(thumb&&key==photo_key(path))cache_write(key,pixels);
write:;
 FILE *f=fopen(output,"wb");if(!f)return 1;
 size_t size=(size_t)w*h*3;
 int ok=fwrite(pixels,1,size,f)==size;if(fclose(f))ok=0;return !ok;
}
int main(int argc,char **argv){
 signal(SIGINT,stop_signal);signal(SIGTERM,stop_signal);
 if(argc==2&&!strcmp(argv[1],"--browse"))return native_serve();
 if(argc==3&&!strcmp(argv[1],"--identify")){
  static const char *names[]={"Unknown","HEIF container","JPEG","PNG","GIF","WebP","BMP","TIFF","QOI"};
  puts(names[photo_signature(argv[2])]);return 0;
 }
 /* Small diagnostic for source-timing validation on the actual MIPS build. */
 if(argc==3&&!strcmp(argv[1],"--gif-delays")){
  FILE *f=fopen(argv[2],"rb");if(!f)return 1;
  if(!gif_header(f)){fclose(f);return 1;}
  unsigned ms;int r,n=0;
  while((r=gif_delay(f,&ms))==1){printf("%u\n",ms);if(++n>=100000){fclose(f);return 1;}}
  fclose(f);return r==0&&n?0:1;
 }
#ifdef HOST
 if(argc==3&&!strcmp(argv[1],"--metadata")){Metadata md=metadata(argv[2]);printf("%u %u %u\n%s\n%s\n",md.w,md.h,md.orientation,md.camera,md.date);return 0;}
 if(argc==4&&!strcmp(argv[1],"--animation-timing")){
  saved.animation_speed=!strcmp(argv[3],"saver");
  if(!animation_start(argv[2]))return 1;
  long long start=now_ms(),deadline=start+15000;int seen=0;
  while(now_ms()<deadline&&seen<1000){
   int r=animation_pump();
   if(anim.frames!=seen){seen=anim.frames;printf("%u %lld\n",anim.delay,now_ms()-start);}
   if(r<0){animation_stop();return seen?0:1;}
   struct pollfd p={anim.used<sizeof shot&&!anim.eof?anim.fd:-1,POLLIN,0};
   poll(&p,1,animation_wait(now_ms()));
  }
  animation_stop();return 1;
 }
 if(argc==4&&!strcmp(argv[1],"--animation-check")){
  if(!animation_start(argv[2]))return 1;
  FILE *f=fopen(argv[3],"wb");if(!f){animation_stop();return 1;}
  uint8_t *initial=malloc(sizeof shot);int result=1;long long deadline=now_ms()+8000;
  if(initial)while(now_ms()<deadline){int r=animation_pump();if(r<0)break;if(r==1){if(anim.frames==1){memcpy(initial,shot,sizeof shot);fwrite(shot,1,sizeof shot,f);}else if(memcmp(initial,shot,sizeof shot)){fwrite(shot,1,sizeof shot,f);result=0;break;}}usleep(10000);}
  free(initial);fclose(f);animation_stop();return result;
 }
#endif
 if(argc==4&&(!strcmp(argv[1],"--preview")||!strcmp(argv[1],"--thumbnail"))){
#ifdef HOST
  cache_open(getenv("QPHOTOS_CACHE"));
#endif
  int rc=preview(argv[2],argv[3],!strcmp(argv[1],"--thumbnail"));if(cache)fclose(cache);return rc;
 }
 const char *root="/mnt/mmc";
 if(argc==3&&(!strcmp(argv[1],"--list")||!strcmp(argv[1],"--albums")||!strcmp(argv[1],"--list-gifs")))root=argv[2];
 if(argc==3&&(!strcmp(argv[1],"--list")||!strcmp(argv[1],"--albums")||!strcmp(argv[1],"--list-gifs"))){
  scan(root,0);if(count)qsort(photos,count,sizeof *photos,compare);
  if(!strcmp(argv[1],"--albums")){make_albums();for(int i=0;i<album_count;i++){const char *p=photos[albums[i].start].path;printf("%d %.*s\n",albums[i].end-albums[i].start,(int)parent_len(p),p);}}
  else for(int i=0;i<count;i++)if(strcmp(argv[1],"--list-gifs")||is_gif(photos[i].path))puts(photos[i].path);
  for(int i=0;i<count;i++)free(photos[i].path);
  free(photos);free(albums);return truncated?2:0;
 }
 if(native_entry(getenv("Q2_URI"),getenv("Q2_CONTEXT"))<0)return 2;
 int input_fd=bind_socket();if(input_fd<0)return 1;
 int fb=open("/dev/fb0",O_RDWR|O_CLOEXEC);struct fb_var_screeninfo v;struct fb_fix_screeninfo f;
 if(fb<0||ioctl(fb,FBIOGET_VSCREENINFO,&v)||ioctl(fb,FBIOGET_FSCREENINFO,&f)||v.xres!=H||v.yres!=W||v.bits_per_pixel!=32||v.red.offset!=16||v.green.offset!=8||v.blue.offset!=0||v.xoffset||f.line_length%4||f.line_length<H*4||
 (uint64_t)(v.yoffset+W)*f.line_length>f.smem_len){if(fb>=0)close(fb);close(input_fd);unlink(SOCKET_PATH);return 1;}
 void *map=mmap(NULL,f.smem_len,PROT_READ|PROT_WRITE,MAP_SHARED,fb,0);
 if(map==MAP_FAILED){close(fb);close(input_fd);unlink(SOCKET_PATH);return 1;}
 unsigned rows=f.smem_len/f.line_length;if(rows>v.yres_virtual)rows=v.yres_virtual;
 PanDevice device={fb,v};Presenter display;
 if(!presenter_init(&display,map,f.line_length/4,rows,v.yoffset,device_pan,&device)){
  munmap(map,f.smem_len);close(fb);close(input_fd);unlink(SOCKET_PATH);return 1;
 }
 theme();
 fbmem=presenter_begin(&display,&stride);
 rect(0,0,W,H,bg);status_header("Photos");label(12,130,"Scanning card...",fg,2);presenter_show(&display);
 state_load();scan_begin(root);if(!scanning)native_open_collection();
 cache_open(q2_app_path("thumbs-v2.bin"));
 if(cache)fcntl(fileno(cache),F_SETFD,FD_CLOEXEC);
 int dirty=1;long long status_at=now_ms()+30000;
 while(!stopping){
  if(screen!=VIEW&&now_ms()>=status_at){theme();dirty=1;status_at=now_ms()+30000;}
  if(save_due&&now_ms()>=save_due){if(!state_save())save_due=0;}
  if(scanning){scan_slice();dirty=1;if(!scanning){if(count)qsort(photos,count,sizeof *photos,compare);make_albums();native_open_collection();}}
  else if(count){if(update_decode())dirty=1;if(update_animation())dirty=1;}
  if(screen==VIEW&&info&&caption_until&&now_ms()>=caption_until){info=0;caption_until=0;dirty=1;}
  if(screen==VIEW&&slideshow&&view_state&&now_ms()>=next_slide){
   int delta=saved.shuffle&&hi-lo>1?1+rand()%(hi-lo-1):1;move_selection(delta);next_slide=now_ms()+slide_delay();dirty=1;
  }
  if((screen==ALBUMS||(screen==GRID&&saved.layout))&&flow_active&&flow_tick(now_ms()))dirty=1;
  if(screen==VIEW&&slide_tick(now_ms()))dirty=1;
  if(dirty){fbmem=presenter_begin(&display,&stride);render();presenter_show(&display);dirty=0;}
  int pending=job.pid>0||scanning||anim.fd>=0||(screen==ALBUMS&&collage_pending());
  if(screen==GRID&&!pending)for(int i=0;i<SLOTS&&first+i<hi;i++)if(!tile_state[i])pending=1;
  if(screen==VIEW&&(!view_state||(zoom&&zoomshot&&!zoom_ready&&view_state==1)))pending=1;
  struct pollfd p[2]={{input_fd,POLLIN,0},{-1,POLLIN,0}};
  int timeout=scanning?1:screen==VIEW&&slide_start?16:(screen==ALBUMS||(screen==GRID&&saved.layout))&&flow_active?33:anim.fd>=0?animation_wait(now_ms()):pending?60:screen==VIEW&&(slideshow||(view_state==1&&!zoom&&!anim_disabled&&!anim_finished))?100:save_due?200:screen==VIEW?-1:30000;
  if(anim.fd>=0&&anim.used<sizeof shot&&!anim.eof)p[1].fd=anim.fd;
  if(screen==VIEW&&slideshow&&view_state){long long left=next_slide-now_ms();if(left<0)left=0;if(timeout<0||left<timeout)timeout=(int)left;}
  if(screen==VIEW&&info&&caption_until){long long left=caption_until-now_ms();if(left<0)left=0;if(timeout<0||left<timeout)timeout=(int)left;}
  if(save_due&&(timeout<0||timeout>200))timeout=200;
  int r=poll(p,2,timeout);
  if(r>0&&(p[0].revents&POLLIN)){
   for(int k=0;k<32&&!stopping;k++){char msg[80];ssize_t n=recv(input_fd,msg,sizeof msg-1,MSG_DONTWAIT);if(n<=0)break;msg[n]=0;input(msg);dirty=1;}
  }else if(r<0&&errno!=EINTR)break;
 }
 slide_clear();cancel_job();animation_stop();if(save_due)(void)state_save();scan_close();free(order);free(zoomshot);if(cache)fclose(cache);for(int i=0;i<count;i++)free(photos[i].path);free(photos);free(albums);
 presenter_close(&display);munmap(map,f.smem_len);close(fb);close(input_fd);unlink(SOCKET_PATH);return 0;
}
