/* Include the real gallery state machine; no duplicate mock implementation. */
#define HOST 1
#define main gallery_main
#include "../src/photos.c"
#undef main
#include <assert.h>
int main(void){
 char dir[]="/tmp/qphotos-test-XXXXXX";assert(mkdtemp(dir));
 char state[4096];snprintf(state,sizeof state,"%s/state",dir);state_path=state;
 struct stat st={0};st.st_size=100;st.st_mtime=100;
 assert(append("/photos/a.jpg",&st));st.st_size=200;st.st_mtime=200;
 assert(append("/photos/b.jpg",&st));assert(append("/photos/sub/c.png",&st));
 qsort(photos,count,sizeof *photos,compare);make_albums();
 assert(album_count==2);
 choose();assert(screen==GRID&&hi==3);
 open_view();assert(screen==VIEW&&info&&caption_until>now_ms());screen=OPTIONS;option_choice=2;choose();
 assert(saved.nfav==1);remember(at(selected)->id);assert(saved.nrecent==1);
 back();back();assert(screen==MENU);menu_choice=2;choose();assert(hi==1);
 assert(!strcmp(at(0)->path,"/photos/a.jpg"));
 back();menu_choice=3;choose();assert(hi==1);
 back();menu_choice=5;choose();assert(screen==SETTINGS);choose();assert(saved.sort==1);
 setting_choice=4;choose();assert(saved.animation_speed==1);setting_choice=5;choose();menu_choice=0;choose();assert(at(0)->mtime==200);
 open_view();screen=OPTIONS;option_choice=3;choose();assert(zoom&&zoomshot);
 screen=OPTIONS;option_choice=4;choose();assert(rotation==1);
 static uint32_t buffer[W*H];fbmem=buffer;stride=H;view_state=1;render();
 move_selection(1);assert(!zoom&&!zoomshot&&!rotation);
 back();back();menu_choice=1;choose();assert(screen==ALBUMS&&hi==2);choose();assert(hi==2);
 back();back();menu_choice=0;choose();assert(screen==GRID);
 assert(PH_TILE_W==93&&PH_TILE_H==80&&PH_THUMB_W==85&&PH_THUMB_H==72);
 assert(corner_inset(0)==80&&corner_inset(80)==0&&corner_inset(320)==80);
 assert(!glass_hit(0,0)&&glass_hit(187,0)&&glass_hit(0,160));
 Popup p=popup_read(&look,"modern 112233 445566 ffffff eeeeee 123456 abcdef");
 assert(p.style==POP_MODERN&&p.box==0x112233&&p.pick_text==0xabcdef);
 PopupBox box=popup_box(p,6);assert(popup_hit(box,box.x+1,box.first)==0&&popup_hit(box,box.x-1,box.first)==-1);
 open_view();view_state=1;screen=OPTIONS;option_choice=0;render();assert(options_count()==6);move_selection(-1);assert(option_choice==5);back();back();
 for(int t=0;t<4;t++){look.theme=t;look.rounded=t==0;render();}
 FILE *cfg=fopen(state,"w");assert(cfg);fputs("[IPOD]\nTHEME=2\nACCENT=4\nLIGHT=1\nROUNDED=1\n[Q2POD]\nWHEELSENSITIVITY=100\n",cfg);fclose(cfg);
 Look l=read_look(state,NULL,NULL,12);assert(l.theme==MODERN&&l.light&&l.rounded&&l.pick==0x2a6ad8&&l.wheel_step==224);
 selected=1;memset(tile_state,1,sizeof tile_state);switch_layout();assert(saved.layout==1);
 render();move_selection(1);assert(flow_active);flow_tick(flow_start+FLOW_MS);assert(!flow_active&&flow_pos==flow_target());render();input("t d 187 150");input("t u 187 150");assert(screen==VIEW);
 back();assert(screen==GRID&&saved.layout==1);back();assert(state_save());saved.layout=0;saved.animation_speed=0;saved.nfav=0;saved.nrecent=0;state_load();assert(saved.nfav==1&&saved.nrecent==1&&saved.layout==1&&saved.animation_speed==1);
 /* A gallery spanning more than a single viewport retains the overlapping row. */
 saved.layout=0;screen=MENU;menu_choice=0;
 for(int i=0;i<21;i++){char p[80];snprintf(p,sizeof p,"/photos/test-%02d.jpg",i);assert(append(p,&st));}
 choose();assert(screen==GRID&&hi==24);selected=11;first=0;memset(tile_state,0,sizeof tile_state);
 tile_state[4]=1;thumbs[4][0]=123;move_selection(1);
 assert(selected==12&&first==4&&tile_state[0]==1&&thumbs[0][0]==123);
 switch_layout();assert(saved.layout==1&&selected==12&&first==9);
 render();move_selection(1);assert(flow_active);int old=flow_pos;flow_tick(flow_start+FLOW_MS/2);assert(flow_pos>old&&flow_pos<flow_target());render();int pose=flow_pos;move_selection(1);assert(flow_active&&flow_from==pose);flow_tick(flow_start+FLOW_MS);assert(flow_hit(187,145)==selected);assert(flow_hit(187,265)==-1);render();switch_layout();assert(saved.layout==0&&first%4==0);
 /* A cached thumbnail is immediately shown using the existing shot buffer. */
 tile_state[0]=1;thumbs[0][0]=211;
 input("t d 46 45");input("t u 46 45");assert(screen==VIEW&&preview_ready&&shot[0]==211);
 view_state=1;input("t d 187 150");input("t u 187 150");
 input("t d 188 151");input("t u 188 151");assert(zoom);
 input("t d 187 150");input("t u 187 150");input("t d 188 151");input("t u 188 151");assert(!zoom);
 input("t d 187 100");input("t u 187 220");assert(screen==GRID);
 input("t d 46 45");input("t u 46 45");assert(screen==VIEW);
 input("t d 187 150");touch_at=now_ms()-650;input("t u 187 150");assert(screen==OPTIONS);
 PopupBox opt=popup_box(current_popup(),options_count());
 input("t d 187 150");char ev[64];snprintf(ev,sizeof ev,"t u 187 %d",opt.first+16);
 /* Tap Resume via the shared popup geometry. */
 snprintf(ev,sizeof ev,"t d 187 %d",opt.first+16);input(ev);
 snprintf(ev,sizeof ev,"t u 187 %d",opt.first+16);input(ev);assert(screen==VIEW);
 back();assert(screen==GRID);
 /* Legacy library state files load without losing favorites or recent history. */
 FILE *legacy=fopen(state,"wb");assert(legacy);assert(fwrite(&saved,1,offsetof(State,layout),legacy)==offsetof(State,layout));fclose(legacy);
 saved.layout=1;saved.nfav=0;state_load();assert(saved.layout==0&&saved.nfav==1&&saved.animation_speed==0);
 saved.layout=1;legacy=fopen(state,"wb");assert(legacy);assert(fwrite(&saved,1,offsetof(State,animation_speed),legacy)==offsetof(State,animation_speed));fclose(legacy);
 saved.layout=0;saved.animation_speed=1;state_load();assert(saved.layout==1&&saved.animation_speed==0&&saved.nfav==1);
 /* GIF collection uses the actual scanned order, independent of sort/layout. */
 assert(append("/photos/anim.gif",&st));assert(append("/photos/UPPER.GIF",&st));
 assert(append("/photos/notgif.jpg",&st));
 assert(native_entry("gifs","")==1);native_open_collection();
 assert(screen==GRID&&hi==2&&!strcmp(collection_title,"GIFs"));
 assert(is_gif(at(0)->path)&&is_gif(at(1)->path));render();
 open_view();assert(screen==VIEW&&options_count()==7);
 back();back();assert(stopping);stopping=0;native_mode=0;
 /* Full-screen raw wheel movement uses the same next/previous path as swipes. */
 native_mode=0;enter_grid(0,count,0,0);saved.layout=0;selected=1;open_view();
 view_state=1;memset(shot,0x4a,sizeof shot);
 int before_wheel=selected;wheel=0;input("w -28");
 assert(selected==before_wheel+1&&screen==VIEW&&slide_from&&slide_from[0]==0x4a);
 preview_ready=1;memset(shot,0x79,TW*TH*3);assert(slide_tick(now_ms()));render();
 assert(slide_tick(slide_start+PHOTO_SLIDE_MS)&&!slide_from);
 view_state=1;wheel=0;input("w 28");assert(selected==before_wheel&&screen==VIEW&&slide_from);
 back();assert(!slide_from&&screen==GRID);
 /* Raw shelf travel has fractional motion, acceleration, reversal and settling. */
 FlowThumb f;ft_begin(&f,100,100*256,1000);
 ft_turn(&f,28,50,200,1016);assert(f.goal>0&&f.goal<1);
 ft_tick(&f,200,1032);assert(f.pos>0&&f.pos<f.goal);
 for(int i=0;i<40;i++){ft_turn(&f,40,50,200,1050+i*20);ft_tick(&f,200,1050+i*20);}
 assert(ft_index(&f,200)>102&&f.arch>0);
 ft_turn(&f,-40,50,200,1900);assert(f.dir==-1&&f.goal-f.pos<=.5f);
 for(int i=0;i<100&&f.on;i++)ft_tick(&f,200,1920+i*20);
 assert(!f.on&&f.vel==0&&f.pos==f.goal);
 /* Build a shelf with 1, 2, 3, 4+ photos and check real collage pixels. */
 for(int k=0;k<4;k++)for(int j=0;j<k+1;j++){char path[80];snprintf(path,sizeof path,"/shelf/%d/%d.jpg",k,j);assert(append(path,&st));}
 qsort(photos,count,sizeof *photos,compare);make_albums();
 assert(native_entry("albums","")==-1);native_mode=0;enter_albums(0);assert(screen==ALBUMS&&hi==album_count);
 int four=-1;for(int i=0;i<album_count;i++)if(collage_parts(i)==4){four=i;}
 assert(four>=0);move_selection(four-selected);flow_snap();int slot=selected-first;
 for(int k=0;k<4;k++){memset(shot,40+k*50,TW*TH*3);collage_put(slot,k,4,shot);}
 assert(collage_done[slot]==15&&thumbs[slot][3*(5*TW+5)]==40&&thumbs[slot][3*(5*TW+TW-5)]==90);
 assert(thumbs[slot][3*((TH-5)*TW+5)]==140&&thumbs[slot][3*((TH-5)*TW+TW-5)]==190);
 render();int before=selected;choose();assert(screen==GRID&&hi>=4);back();assert(screen==ALBUMS&&selected==before);
 back();assert(screen==MENU);stopping=0;native_mode=0;
 /* Resume the last successfully viewed image in its original folder. */
 saved.nrecent=0;remember(photos[albums[0].start].id);
 assert(native_entry("resume","")==1);native_open_collection();
 assert(screen==VIEW&&at(selected)->id==saved.recent[0]&&hi==albums[0].end-albums[0].start);
 back();back();assert(stopping);stopping=0;native_mode=0;
 saved.nrecent=1;saved.recent[0]=0;native_entry("resume","");native_open_collection();assert(screen==GRID&&!hi);native_mode=0;
 /* Preserve the already-decoded HEIC thumbnail if the full image fails. */
 assert(append("/photos/fallback.heic",&st));qsort(photos,count,sizeof *photos,compare);make_albums();
 enter_grid(0,count,0,0);
 for(int i=0;i<hi;i++)if(is_heif(at(i)->path))selected=i;
 sync_grid();slot=selected-first;assert(slot>=0&&slot<SLOTS);tile_state[slot]=1;
 for(int j=0;j<CACHE_PIXELS;j++)thumbs[slot][j]=(unsigned char)(j%251);
 open_view();assert(preview_ready&&!preview_only);
 memset(shot,0,sizeof shot);assert(retain_heic_preview()&&preview_only&&!preview_ready);
 for(int y=0;y<H;y+=31)for(int x=0;x<W;x+=37)
  assert(!memcmp(shot+3*((size_t)y*W+x),thumbs[slot]+3*((size_t)(y*TH/H)*TW+x*TW/W),3));
 back();
 /* Real file metadata invalidates the completed mosaic in the same cache. */
 char cpath[4096],p1[4096],p2[4096];snprintf(cpath,sizeof cpath,"%s/cache",dir);
 snprintf(p1,sizeof p1,"%s/a.jpg",dir);snprintf(p2,sizeof p2,"%s/b.jpg",dir);
 FILE *fp=fopen(p1,"wb");assert(fp);fputs("a",fp);fclose(fp);fp=fopen(p2,"wb");assert(fp);fputs("b",fp);fclose(fp);
 assert(!stat(p1,&st)&&append(p1,&st));assert(!stat(p2,&st)&&append(p2,&st));
 qsort(photos,count,sizeof *photos,compare);make_albums();
 int ci=-1;for(int i=0;i<album_count;i++)if(!strcmp(photos[albums[i].start].path,p1))ci=i;
 assert(ci>=0);cache_open(cpath);assert(cache);enter_albums(ci);slot=ci-first;
 assert(!collage_cached(ci));uint64_t key=collage_cache[slot].key;assert(key);
 memset(shot,37,CACHE_PIXELS);collage_put(slot,0,2,shot);
 memset(shot,73,CACHE_PIXELS);collage_put(slot,1,2,shot);
 assert(collage_done[slot]==3);enter_albums(ci);slot=ci-first;assert(collage_cached(ci));
 assert(thumbs[slot][3*(4*TW+4)]==37&&thumbs[slot][3*(4*TW+TW-4)]==73);
 fp=fopen(p2,"ab");assert(fp);fputs("changed",fp);fclose(fp);
 enter_albums(ci);slot=ci-first;assert(!collage_cached(ci)&&collage_cache[slot].key!=key);
 memset(shot,99,CACHE_PIXELS);collage_put(slot,0,2,shot);collage_put(slot,1,2,NULL);
 enter_albums(ci);assert(!collage_cached(ci));fclose(cache);cache=NULL;unlink(cpath);unlink(p1);unlink(p2);
 free(order);free(albums);for(int i=0;i<count;i++)free(photos[i].path);free(photos);
 unlink(state);rmdir(dir);
 puts("Gallery navigation, favorites persistence, recent history, sorting, zoom and rotation passed.");
 return 0;
}
