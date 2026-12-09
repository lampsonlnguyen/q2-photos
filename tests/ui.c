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
 open_view();assert(screen==VIEW);screen=OPTIONS;option_choice=2;choose();
 assert(saved.nfav==1);remember(at(selected)->id);assert(saved.nrecent==1);
 back();back();assert(screen==MENU);menu_choice=2;choose();assert(hi==1);
 assert(!strcmp(at(0)->path,"/photos/a.jpg"));
 back();menu_choice=3;choose();assert(hi==1);
 back();menu_choice=5;choose();assert(screen==SETTINGS);choose();assert(saved.sort==1);
 setting_choice=4;choose();menu_choice=0;choose();assert(at(0)->mtime==200);
 open_view();screen=OPTIONS;option_choice=3;choose();assert(zoom&&zoomshot);
 screen=OPTIONS;option_choice=4;choose();assert(rotation==1);
 static uint32_t buffer[W*H];fbmem=buffer;stride=H;view_state=1;render();
 move_selection(1);assert(!zoom&&!zoomshot&&!rotation);
 back();back();menu_choice=1;choose();assert(screen==ALBUMS);choose();assert(hi==2);
 back();back();menu_choice=0;choose();assert(screen==GRID);
 assert(PH_TILE_W==93&&PH_TILE_H==80&&PH_THUMB_W==85&&PH_THUMB_H==72);
 for(int t=0;t<4;t++){look.theme=t;look.rounded=t==0;render();}
 FILE *cfg=fopen(state,"w");assert(cfg);fputs("[IPOD]\nTHEME=2\nACCENT=4\nLIGHT=1\nROUNDED=1\n[Q2POD]\nWHEELSENSITIVITY=100\n",cfg);fclose(cfg);
 Look l=read_look(state,NULL,NULL,12);assert(l.theme==MODERN&&l.light&&l.rounded&&l.pick==0x2a6ad8&&l.wheel_step==6);
 selected=1;memset(tile_state,1,sizeof tile_state);switch_layout();assert(saved.layout==1);
 render();move_selection(1);render();input("t d 187 150");input("t u 187 150");assert(screen==VIEW);
 back();assert(screen==GRID&&saved.layout==1);back();assert(state_save());saved.layout=0;saved.nfav=0;saved.nrecent=0;state_load();assert(saved.nfav==1&&saved.nrecent==1&&saved.layout==1);
 free(order);free(albums);for(int i=0;i<count;i++)free(photos[i].path);free(photos);
 unlink(state);rmdir(dir);
 puts("Gallery navigation, favorites persistence, recent history, sorting, zoom and rotation passed.");
 return 0;
}
