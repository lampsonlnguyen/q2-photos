/* SPDX-License-Identifier: GPL-3.0-or-later
 * Appearance mapping adapted from q2-toolbox/theme.go and firmware theme_engine.c. */
#ifndef QPHOTOS_LOOK_H
#define QPHOTOS_LOOK_H
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
enum { MINIMAL, CLASSIC, MODERN, CLASSIC_MODERN };
typedef struct {int theme,light,rounded,wheel_step,clock24;uint32_t page,ink,quiet,bar,line,pick,pick_ink,pick_top;} Look;
static int classic_look(const Look *l){return l->theme==CLASSIC||l->theme==CLASSIC_MODERN;}
static unsigned luma(uint32_t c){return (((c>>16)&255)*299+((c>>8)&255)*587+(c&255)*114)/1000;}
static int neutral(uint32_t c){int r=(c>>16)&255,g=(c>>8)&255,b=c&255;return abs(r-g)<=16&&abs(r-b)<=16&&abs(g-b)<=16;}
static uint32_t mix_color(uint32_t a,uint32_t b,unsigned n,unsigned d){
 uint32_t c=0;for(unsigned i=0;i<24;i+=8)c|=((((a>>i)&255)*(d-n)+((b>>i)&255)*n)/d)<<i;return c;
}
static uint32_t grey_on(const Look *l,uint32_t c){return neutral(c)?mix_color(l->page,l->ink,c&255,255):c;}
static uint32_t readable(uint32_t c,uint32_t to,unsigned lim){
 for(int i=0;i<256;i++){
  unsigned v[3]={c&255,(c>>8)&255,(c>>16)&255},weight[]={722,7152,2126};uint64_t sum=0;
  for(int j=0;j<3;j++)sum+=(uint64_t)weight[j]*(v[j]*v[j]*(1020+v[j])/1275);
  if((!to&&sum<=(uint64_t)lim*65025)||(to&&sum>=(uint64_t)lim*65025))break;
  uint32_t next=mix_color(c,to,1,16);if(next==c){c=to;break;}c=next;
 }return c;
}
static char *look_trim(char *s){while(isspace((unsigned char)*s))s++;size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))s[--n]=0;return s;}
static int look_number(const char *s,int max,int def){char *e;long v=strtol(s,&e,10);return *s&&!*e&&v>=0&&v<=max?(int)v:def;}
static int hex6(const char *s,uint32_t *out){if(strlen(s)!=6)return 0;for(int i=0;i<6;i++)if(!isxdigit((unsigned char)s[i]))return 0;*out=(uint32_t)strtoul(s,NULL,16);return 1;}
static Look read_look(const char *config,const char *card,const char *popup,int hour){
 static const uint32_t tones[]={0x424242,0xe8123f,0x13838d,0x8c732c,0x2a6ad8,0xc45400,0x903868,0xeeeeec,0x647f34,0x007dde,0xffbbdd};
 static const char *keys[]={"MINIMAL_ACCENT","CLASSIC_LIGHT_ACCENT","ACCENT","CLASSIC_LIGHT_ACCENT"};
 static const int defaults[]={0,9,0,9};static const unsigned offered[]={0x5ff,0x77f,0x57f,0x77f};
 int theme=0,mode=0,rounded=-1,wheel=50,clock24=1,values[4]={-1,-1,-1,-1},sec=0;
 FILE *f=config?fopen(config,"r"):NULL;char line[256];
 if(f){while(fgets(line,sizeof line,f)){
  char *p=look_trim(line);
  if(*p=='['){sec=!strcmp(p,"[IPOD]")?1:!strcmp(p,"[Q2POD]")?2:!strcmp(p,"[SYSSET]")?3:0;continue;}
  char *v=strchr(p,'=');if(!v)continue;*v++=0;p=look_trim(p);v=look_trim(v);
  if(sec==1){
   if(!strcmp(p,"THEME"))theme=look_number(v,3,0);
   else if(!strcmp(p,"LIGHT"))mode=look_number(v,2,0);
   else if(!strcmp(p,"ROUNDED"))rounded=look_number(v,1,-1);
   else for(int i=0;i<4;i++)if(!strcmp(p,keys[i]))values[i]=look_number(v,10,-1);
  }else if(sec==2&&!strcmp(p,"WHEELSENSITIVITY"))wheel=look_number(v,200,50);
  else if(sec==3&&!strcmp(p,"TIME24H"))clock24=look_number(v,1,1);
 }fclose(f);}
 if(wheel<10||wheel%10)wheel=50;
 Look l={.clock24=clock24,.theme=theme,.light=mode==1||(mode==2&&hour>=7&&hour<19),.wheel_step=(28*16*50+wheel/2)/wheel};
 int a=values[theme];if(a<0||!(offered[theme]&(1u<<a)))a=defaults[theme];
 uint32_t tone=tones[a],page=0,custom=0;int has_page=0,has_tone=0,valid=0;
 l.rounded=!classic_look(&l)&&(rounded<0?theme==MINIMAL:rounded);
 if(!classic_look(&l)&&card&&(f=fopen(card,"r"))){
  if(fgets(line,sizeof line,f)&&!strcmp(look_trim(line),"q2theme 1")){
   for(int k=0;k<256&&fgets(line,sizeof line,f);k++){
    char *p=look_trim(line);
    if(!strcmp(p,"end")){valid=1;break;}
    if(!strncmp(p,"accent #",8))has_tone=hex6(p+8,&custom)||has_tone;
    if(!strncmp(p,"color bg #",10))has_page=hex6(p+10,&page)||has_page;
   }
  }fclose(f);
 }
 if(!valid)has_page=has_tone=0;
 if(has_tone)tone=readable(custom,0,2900);
 if(has_page)l.light=luma(page)>=125;
 if(popup){
  char name[16],v[6][16];uint32_t col[6];int ok=sscanf(popup,"%15s %15s %15s %15s %15s %15s %15s",name,v[0],v[1],v[2],v[3],v[4],v[5])==7;
  if(ok&&(!strcmp(name,"minimal")||!strcmp(name,"classic")||!strcmp(name,"modern"))){
   for(int i=0;i<6;i++)if(!hex6(v[i],&col[i]))ok=0;
   if(ok)l.light=((col[2]>>8)&255)<128;
  }
 }
 l.page=l.light?(classic_look(&l)?0xffffff:0xf4f4f4):0;
 l.ink=l.light?(classic_look(&l)?0:0x161616):0xffffff;
 if(has_page)l.page=readable(page,l.light?0xffffff:0,l.light?5830:700);
 l.quiet=grey_on(&l,theme==MINIMAL?0x8c8c8c:classic_look(&l)?0x949294:0xaaaaaa);
 l.bar=l.line=l.page;
 if(classic_look(&l)){l.bar=l.light?0xcecbce:0x1c1c1c;l.line=l.light?0x5a595a:0x333333;}
 else if(theme==MODERN&&l.light&&!has_page)l.bar=l.line=0xdedede;
 l.pick=tone;l.pick_ink=luma(tone)>160?0x171717:0xffffff;
 if(neutral(tone)&&!classic_look(&l)){l.pick=grey_on(&l,tone);l.pick_ink=luma(l.pick)>160?0x171717:0xffffff;}
 static const uint32_t tops[]={0x555555,0xeb2f56,0x30929b,0x9a8446,0x447cdd,0xcb681e,0x9d4f7a,0xeeeeec,0x778e4c,0x007dde,0xffb6de};
 l.pick_top=theme==MODERN&&!has_tone?grey_on(&l,tops[a]):l.pick;
 return l;
}
#endif
