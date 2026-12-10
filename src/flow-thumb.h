/* SPDX-License-Identifier: GPL-3.0-or-later
 * Continuous follower from DiamondBond/q2-pod patch/coverflow_thumb.c
 * and arch_pose in coverflow_letters.c, bb5bd8a7b89f049911020f9299c83794d6451b35.
 * Adapted to card-app raw travel messages (no wheel-held notification).
 * Local anchor keeps subpixel precision even for large libraries. */
#ifndef QPHOTOS_FLOW_THUMB_H
#define QPHOTOS_FLOW_THUMB_H
typedef struct {
 float pos,goal,vel,rate,arch;
 int base,dir,on;
 long long at,tick_at;
} FlowThumb;
static float ft_abs(float a){return a<0?-a:a;}
static float ft_clamp(float x,float a,float b){return x<a?a:x>b?b:x;}
static float ft_smooth(float x){x=ft_clamp(x,0,1);return x*x*(3-2*x);}
static int ft_round(float x){int n=(int)(x+.5f);return n-((float)n>x+.5f);}
/* exp(-x), range reduction plus a fourth-order Taylor polynomial.
 * No libm dependency; maximum polynomial argument is 0.125. */
static float ft_decay(float x){
 if(x>=16)return 0;
 int n=0;while(x>.125f){x*=.5f;n++;}
 float e=1-x+x*x*(.5f-x*(1.f/6-x/24));
 while(n--)e*=e;
 return e;
}
static void ft_follow(float *x,float *v,float to,float tau,float ms){
 float w=1/tau,y=*x-to,b=*v+w*y,q=y+b*ms,e=ft_decay(w*ms);
 *x=to+q*e;*v=(b-w*q)*e;
}
static int ft_index(const FlowThumb *f,int n){
 int i=f->base+ft_round(f->goal);return i<0?0:i>=n?n-1:i;
}
static void ft_begin(FlowThumb *f,int selected,int position,long long now){
 *f=(FlowThumb){.base=selected,.pos=(float)(position-selected*256)/256,.at=now,.tick_at=now,.on=1};
}
static void ft_turn(FlowThumb *f,int travel,int pct,int n,long long now){
 int dir=travel>0?1:-1;
 if(dir!=f->dir){
  f->goal=f->pos+ft_clamp(f->goal-f->pos,-.5f,.5f);
  f->rate=0;f->dir=dir;
 }
 float ms=(float)(now-f->tick_at);ms=ft_clamp(ms,16,250);
 float ticks=ft_abs((float)travel)*36*pct/10000;
 float inst=ticks*1000/ms,r=f->rate<1?1:f->rate,slow=1.f/7,top=20;
 float sr=slow*r,fast=ft_smooth((f->rate-23)/67);
 float step=(sr+(top>sr?top-sr:0)*fast)/r;
 if(step<slow)step=slow;
 float cap=top/(inst>r?inst:r);
 f->goal+=dir*ticks*(step<cap?step:cap);
 f->goal=ft_clamp(f->goal,(float)-f->base,(float)(n-1-f->base));
 f->rate+=(inst-f->rate)*(1-ft_decay(ms/(inst>f->rate?120:50)));
 f->tick_at=now;
}
static int ft_tick(FlowThumb *f,int n,long long now){
 if(!f->on)return 0;
 float ms=ft_clamp((float)(now-f->at),0,250);f->at=now;
 long long since=now-f->tick_at;
 if(since>60)f->goal=(float)(ft_index(f,n)-f->base);
 f->rate*=ft_decay(ms/50);
 float target=f->goal;
 if(since<=60){
  int whole=(int)target;if(whole>target)whole--;
  float r=target-whole,k=(1-ft_smooth((f->rate-23)/67))*.8f;
  target=whole+(1-k)*r+k*ft_smooth(r);
 }
 /* Stock arch_tau=56; keep speed continuous, including a reversal. */
 ft_follow(&f->pos,&f->vel,target,56,ms);
 f->pos=ft_clamp(f->pos,(float)-f->base,(float)(n-1-f->base));
 float want=ft_clamp((ft_abs(f->vel)*1000-8)/8,0,1)*ft_clamp(ft_abs(f->goal-f->pos)-1,0,1);
 f->arch+=(want-f->arch)*(1-ft_decay(ms/(want>f->arch?100:62)));
 if(f->arch<.001f&&!want)f->arch=0;
 int q=ft_round(f->pos);
 if(q>=64||q<=-64){f->base+=q;f->pos-=q;f->goal-=q;}
 if(since>60&&ft_abs(f->goal-f->pos)<.001f&&ft_abs(f->vel)<.0001f&&!f->arch){
  f->pos=f->goal;f->vel=0;f->on=0;
 }
 return 1;
}
#endif
