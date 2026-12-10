/* Native Q2SPOT/1 pages, following DiamondBond/q2-mixtape src/app.c.
 * Included after the gallery's shared scan/state helpers. No framebuffer,
 * font, or wheel emulation is used for these pages. */
#define BROWSE_SOCKET "/tmp/" PHOTO_APP ".browse.sock"
#define NATIVE_REQ 8192
#define NATIVE_REPLY 65536
typedef struct {char body[NATIVE_REPLY];size_t used;int rows;const char *status,*msg;char cursor[32];} NativeReply;
static int native_escape(char *out,size_t room,const char *s,size_t limit){
 size_t n=strlen(s),k=0;if(n>limit){n=limit;while(n&&((unsigned char)s[n]&0xc0)==0x80)n--;}
 for(size_t i=0;i<n;i++){
  unsigned char c=s[i];int esc=c=='%'||c=='\t'||c=='\n'||c=='\r';
  if(k+(esc?3:1)>=room)return -1;
  if(esc){static const char hex[]="0123456789ABCDEF";out[k++]='%';out[k++]=hex[c>>4];out[k++]=hex[c&15];}
  else out[k++]=(char)c;
 }out[k]=0;return (int)k;
}
static int native_hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
static int native_unescape(char *s){
 char *o=s;
 while(*s){if(*s!='%'){*o++=*s++;continue;}
  if(!s[1]||!s[2])return 0;int a=native_hex(s[1]),b=native_hex(s[2]);if(a<0||b<0||!(a||b))return 0;
  *o++=(char)(a*16+b);s+=3;
 }*o=0;return 1;
}
static void native_row(NativeReply *r,const char *kind,const char *uri,const char *title,const char *sub,const char *ctx){
 const char *fields[]={kind,uri,title,sub,ctx,""};char row[4096];size_t n=0;
 if(r->rows>=50)return;
 for(int i=0;i<6;i++){
  int k=native_escape(row+n,sizeof row-n-1,fields[i],i==2||i==3?255:1024);
  if(k<0)return;n+=(size_t)k;row[n++]=i==5?'\n':'\t';
 }
 if(r->used+n>=sizeof r->body-512)return;
 memcpy(r->body+r->used,row,n);r->used+=n;r->rows++;
}
static int native_cap(const char *word){
 char b[2048];
#ifdef HOST
 const char *test=getenv("QPHOTOS_NATIVE_TEST_CAPS");if(test)snprintf(b,sizeof b,"%s",test);else
#endif
 {FILE *f=fopen("/tmp/q2-addon.caps","r");if(!f)return 0;size_t n=fread(b,1,sizeof b-1,f);fclose(f);b[n]=0;}
 char *p=b,*t;while((t=strsep(&p," \r\n\t")))if(!strcmp(t,word))return 1;return 0;
}
static uint64_t album_id(int i){
 const char *p=photos[albums[i].start].path;return hash_bytes(UINT64_C(14695981039346656037),p,parent_len(p));
}
static int native_entry(const char *uri,const char *ctx){
 if(!uri)return 0;
 if(!strcmp(uri,"all"))native_mode=1;
 else if(!strcmp(uri,"favorites"))native_mode=2;
 else if(!strcmp(uri,"recent"))native_mode=3;
 else if(!strcmp(uri,"slideshow"))native_mode=4;
 else if(!strcmp(uri,"gifs"))native_mode=6;
 else if(!strcmp(uri,"albums"))native_mode=7;
 else if(!strcmp(uri,"resume"))native_mode=8;
 else if(!strcmp(uri,"album")&&ctx&&strlen(ctx)==16){
  for(int i=0;i<16;i++)if(native_hex(ctx[i])<0)return -1;
  memcpy(native_album,ctx,17);native_mode=5;
 }else return -1;
 return 1;
}
static void native_open_collection(void){
 if(!native_mode)return;
 if(native_mode==8){resume_view();return;}
 if(native_mode==7){enter_albums(0);return;}
 if(native_mode==5){
  for(int i=0;i<album_count;i++){
   char id[17];snprintf(id,sizeof id,"%016llx",(unsigned long long)album_id(i));
   if(!strcmp(id,native_album)){enter_grid(albums[i].start,albums[i].end,1,0);album_name(i,album_title,sizeof album_title);collection_title=album_title;return;}
  }
  enter_grid(0,0,0,0);return;
 }
 enter_grid(0,count,0,native_mode==2?1:native_mode==3?2:native_mode==6?3:0);
 if(native_mode==4&&hi){open_view();slideshow=1;}
}
static const char *native_root="/mnt/mmc";
static int native_indexed;
static void native_clear_index(void){
 scan_close();for(int i=0;i<count;i++)free(photos[i].path);
 free(photos);free(albums);photos=NULL;albums=NULL;count=capacity=album_count=truncated=0;path_bytes=0;native_indexed=0;
}
static void native_scan(void){native_clear_index();native_indexed=1;scan_begin(native_root);}
static void native_scan_done(void){if(count)qsort(photos,count,sizeof *photos,compare);make_albums();}
static int native_int(const char *s,int max){if(!s||!*s)return -1;char *end;long n=strtol(s,&end,10);return !*end&&n>=0&&n<=max?(int)n:-1;}
static void native_settings(NativeReply *r){
 char v[40];snprintf(v,sizeof v,"%u sec",saved.delay);
 native_row(r,"list","sort","Sort",sort_names[saved.sort],"");
 native_row(r,"list","delay","Slideshow interval",v,"");
 native_row(r,native_cap("switch")?"switch":"action","shuffle","Shuffle",saved.shuffle?(native_cap("switch")?"on":"On"):(native_cap("switch")?"off":"Off"),"");
 native_row(r,"list","layout","Gallery",saved.layout?"Cover Flow":"Grid","");
 native_row(r,"list","speed","Animation",saved.animation_speed?"Battery Saver":"Original","");
 native_row(r,"action","rescan","Rescan Photos","","");
}
static const unsigned native_delays[]={3,5,10,15,30,60};
static void native_choices(NativeReply *r,const char *op){
 int n=!strcmp(op,"sort")?4:!strcmp(op,"delay")?6:2;
 for(int i=0;i<n;i++){
  char ctx[16],label[32];snprintf(ctx,sizeof ctx,"%s:%d",op,i);
  unsigned current=!strcmp(op,"sort")?saved.sort:!strcmp(op,"layout")?saved.layout:!strcmp(op,"speed")?saved.animation_speed:0;
  const char *title=!strcmp(op,"sort")?sort_names[i]:!strcmp(op,"layout")?(i?"Cover Flow":"Grid"):(i?"Battery Saver":"Original");
  if(!strcmp(op,"delay")){snprintf(label,sizeof label,"%u sec",native_delays[i]);title=label;current=saved.delay==native_delays[i]?(unsigned)i:99;}
  native_row(r,"action","set",title,current==(unsigned)i?"Selected":"",ctx);
 }
}
static void native_handle(NativeReply *r,char **a,int n){
 const char *op=a[1],*arg=n>2?a[2]:"";r->status="ok";r->msg="";
 /* Viewer has exited before the firmware requests its list again. Re-read
  * the shared state so settings never overwrite its favorites or history. */
 state_load();
 /* Native service needs no library index except for legacy album list requests. */
 if(strcmp(op,"albums")&&native_indexed)native_clear_index();
 if(!strcmp(op,"menu")){
  if(!native_cap("screen")){native_row(r,"info","","Update Q2 Pod","Screen support is required","");return;}
  if(saved.nrecent)native_row(r,"screen","resume","Continue Viewing","","");
  native_row(r,"screen","all","All Photos","","");
  native_row(r,"screen","albums","Albums","","");
  native_row(r,"screen","gifs","GIFs","","");
  native_row(r,"screen","favorites","Favorites","","");
  native_row(r,"screen","recent","Recently Viewed","","");
  native_row(r,"screen","slideshow","Slideshow","","");
  native_row(r,"list","settings","Settings","","");
 }else if(!strcmp(op,"albums")){
  if(!native_indexed){native_scan();if(!scanning)native_scan_done();}
  if(scanning){r->msg="refresh";native_row(r,"info","","Scanning Photos","Please wait","");return;}
  int start=*arg?native_int(arg,album_count):0;
  if(start<0){r->status="bad";return;}
  if(!album_count){native_row(r,"info","","No albums","","");return;}
  int i=start;
  for(;i<album_count&&r->rows<50;i++){
   char id[17],name[256],sub[256];const char *p=photos[albums[i].start].path;
   snprintf(id,sizeof id,"%016llx",(unsigned long long)album_id(i));album_name(i,name,sizeof name);
   size_t len=parent_len(p),rootlen=strlen(native_root);const char *relative=len>rootlen?p+rootlen+1:"";
   size_t relative_len=len>rootlen?len-rootlen-1:0;
   snprintf(sub,sizeof sub,"%d photos%s%.*s",albums[i].end-albums[i].start,relative_len?" · ":"",(int)(relative_len>200?200:relative_len),relative);
   native_row(r,"screen","album",name,sub,id);
  }
  if(i<album_count)snprintf(r->cursor,sizeof r->cursor,"%d",i);
 }else if(!strcmp(op,"settings"))native_settings(r);
 else if(!strcmp(op,"sort")||!strcmp(op,"delay")||!strcmp(op,"layout")||!strcmp(op,"speed"))native_choices(r,op);
 else if(!strcmp(op,"shuffle")){saved.shuffle=!saved.shuffle;if(!state_save()){r->status="error";r->msg="Could not save";}}
 else if(!strcmp(op,"rescan")){native_clear_index();r->msg="Library refreshed";}
 else if(!strcmp(op,"set")){
  char key[16];int value;char tail;
  if(sscanf(arg,"%15[^:]:%d%c",key,&value,&tail)!=2||value<0){r->status="bad";return;}
  if(!strcmp(key,"sort")&&value<4)saved.sort=(unsigned)value;
  else if(!strcmp(key,"delay")&&value<6)saved.delay=native_delays[value];
  else if(!strcmp(key,"layout")&&value<2)saved.layout=(unsigned)value;
  else if(!strcmp(key,"speed")&&value<2)saved.animation_speed=(unsigned)value;
  else {r->status="bad";return;}
  if(!state_save()){r->status="error";r->msg="Could not save";}
 }else if(!strcmp(op,"stop"))stopping=1;
 else r->status="bad";
}
static int native_write(int fd,const void *p,size_t n){
 const char *b=p;while(n){ssize_t k=write(fd,b,n);if(k<0&&errno==EINTR)continue;if(k<=0)return 0;b+=k;n-=(size_t)k;}return 1;
}
static void native_one(int fd){
 static char req[NATIVE_REQ+1];static NativeReply r;
 struct timeval tv={2,0};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
 size_t n=0;while(n<NATIVE_REQ){ssize_t k=read(fd,req+n,NATIVE_REQ-n);if(k<=0)break;n+=(size_t)k;if(n>=9&&memchr(req+9,'\n',n-9))break;}
 req[n]=0;memset(&r,0,sizeof r);r.status="bad";r.msg="";
 char *a[8],*p=NULL;int k=0;
 if(n>=9&&memchr(req+9,'\n',n-9)&&!memcmp(req,"Q2SPOT/1\n",9)){p=req+9;p[strcspn(p,"\n")]=0;while(p&&k<8)a[k++]=strsep(&p,"\t");if(p)k=0;}
 const char *id="0";
 if(k>=2&&strlen(a[0])<=10&&*a[0]&&strspn(a[0],"0123456789")==strlen(a[0])){
  id=a[0];for(int i=1;i<k;i++)if(!native_unescape(a[i])){k=0;break;}
  if(k>=2)native_handle(&r,a,k);
 }
 char head[512],msg[364];if(native_escape(msg,sizeof msg,r.msg,120)<0)msg[0]=0;
 int h=snprintf(head,sizeof head,"Q2SPOT/1\n%s\t%s\t%s\t%s\n",id,r.status,msg,r.cursor);
 if(h>0&&native_write(fd,head,(size_t)h))native_write(fd,r.body,r.used);
}
static int native_serve(void){
 const char *sock=BROWSE_SOCKET;int idle=120;
#ifdef HOST
 const char *v=getenv("QPHOTOS_NATIVE_ROOT");if(v)native_root=v;
 v=getenv("QPHOTOS_NATIVE_SOCKET");if(v)sock=v;
 v=getenv("QPHOTOS_NATIVE_STATE");if(v)state_path=v;
#endif
 signal(SIGPIPE,SIG_IGN);struct sockaddr_un addr={.sun_family=AF_UNIX};
 if(strlen(sock)>=sizeof addr.sun_path)return 1;strcpy(addr.sun_path,sock);
 int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0)return 1;
 struct stat st;if(!lstat(sock,&st)){
  if(!S_ISSOCK(st.st_mode)||!connect(fd,(struct sockaddr*)&addr,sizeof addr)||errno!=ECONNREFUSED){close(fd);return 1;}
  close(fd);if(unlink(sock))return 1;fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);if(fd<0)return 1;
 }
 if(bind(fd,(struct sockaddr*)&addr,sizeof addr)||listen(fd,4)){close(fd);return 1;}
 long long last=now_ms();
 while(!stopping){
  if(scanning){scan_slice();if(!scanning)native_scan_done();}
  struct pollfd p={fd,POLLIN,0};int r=poll(&p,1,scanning?1:1000);
  if(r>0&&(p.revents&POLLIN)){int c=accept(fd,NULL,NULL);if(c>=0){native_one(c);close(c);last=now_ms();}}
  if(!scanning&&now_ms()-last>(long long)idle*1000)break;
 }
 scan_close();for(int i=0;i<count;i++)free(photos[i].path);free(photos);free(albums);
 close(fd);unlink(sock);return 0;
}
