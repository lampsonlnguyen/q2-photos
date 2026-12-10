/* SPDX-License-Identifier: GPL-3.0-or-later
 * Q2 rounded glass and popup geometry, based on CrossPod's MIT-licensed
 * MenuLayout.hpp and Q2Theme.hpp and the Q2_POPUP card contract. */
#ifndef QPHOTOS_CHROME_H
#define QPHOTOS_CHROME_H
enum { POP_MINIMAL, POP_CLASSIC, POP_MODERN };
typedef struct {int style;uint32_t box,frame,title,text,pick,pick_text;} Popup;
static Popup popup_read(const Look *l,const char *spec){
 Popup p={.style=classic_look(l)?POP_CLASSIC:l->theme==MODERN?POP_MODERN:POP_MINIMAL,
  .box=l->light?0xf4f4f4:0x252525,.frame=l->light?0x888888:0x606060,
  .title=l->ink,.text=l->ink,.pick=l->pick,.pick_text=l->pick_ink};
 if(spec){
  char style[16],v[6][16];uint32_t col[6];
  if(sscanf(spec,"%15s %15s %15s %15s %15s %15s %15s",style,v[0],v[1],v[2],v[3],v[4],v[5])==7){
   int kind=!strcmp(style,"classic")?POP_CLASSIC:!strcmp(style,"modern")?POP_MODERN:!strcmp(style,"minimal")?POP_MINIMAL:-1;
   for(int i=0;i<6;i++)if(!hex6(v[i],&col[i]))kind=-1;
   if(kind>=0)p=(Popup){kind,col[0],col[1],col[2],col[3],col[4],col[5]};
  }
 }return p;
}
/* Rounded panel radius 80px, 4px text slack; integer form of Books'
 * 80 - sqrt(80^2-d^2), rounded up. */
static int corner_inset(int y){
 int d=y<80?80-y:y>H-80?y-(H-80):0;if(d>80)d=80;
 int x=0;while(x<80&&(80-x)*(80-x)+d*d>6400)x++;
 return x;
}
static int corner_x(int y,int h){int a=corner_inset(y),b=corner_inset(y+h-1);return (a>b?a:b)+4;}
static int glass_hit(int x,int y){int m=corner_inset(y);return x>=m&&x<W-m;}
typedef struct {int x,y,w,h,first,rows;} PopupBox;
static PopupBox popup_box(Popup p,int rows){
 int top=32+(p.style==POP_CLASSIC?1:6),h=top+rows*32+(p.style==POP_CLASSIC?0:8);
 return (PopupBox){(W-281)/2,(H-h)/2,281,h,(H-h)/2+top,rows};
}
static int popup_hit(PopupBox b,int x,int y){
 return x<b.x||x>=b.x+b.w||y<b.first||y>=b.first+b.rows*32?-1:(y-b.first)/32;
}
#endif
