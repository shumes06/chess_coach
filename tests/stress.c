#include "../src/game.h"
#include "../src/coach.h"
#include "../src/book.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static Game G, H;
int main(int argc,char**argv){
  chess_init(); engine_init(); book_init(); coach_init(); COACH.use_llm=false; COACH.analysis_ms=60;
  int games = argc>1?atoi(argv[1]):4; srand(7);
  int cls_total[CL_COUNT]={0};
  for(int gi=0; gi<games; gi++){
    Pos s; pos_startpos(&s); game_init(&G,&s); G.human=WHITE; G.level=1+gi%6; strcpy(G.white,"You"); strcpy(G.black,"Bot"); engine_new_game();
    CoachMsg m; coach_greeting(&G,&m);
    while(game_status(&G)==ST_ONGOING && G.nply<300){
      int lvl = G.pos[G.nply].side==WHITE? 1+(gi*3)%10 : G.level;
      Move mv = engine_bot_move(game_cur(&G), G.keys, G.nply+1, lvl);
      if(!mv){printf("no move!\n");return 1;}
      if(G.nply%7==3){int a,b; coach_hint(&G,1+G.nply%3,&m,&a,&b); coach_threat(&G,&m);} 
      if(G.nply%23==5) coach_ask(&G,"what now",&m);
      if(!game_push(&G,mv)){printf("push failed\n");return 1;}
      coach_review_ply(&G,G.nply-1,COACH.analysis_ms);
      coach_on_move(&G,G.nply-1,G.pos[G.nply-1].side==WHITE,&m);
      if(!m.quip[0]){printf("empty quip at ply %d\n",G.nply);return 1;}
      cls_total[G.rev[G.nply-1].cls]++;
    }
    game_set_result(&G); coach_game_over(&G,&m);
    double aw,ab; int cw[CL_COUNT],cb[CL_COUNT]; coach_game_stats(&G,WHITE,&aw,cw); coach_game_stats(&G,BLACK,&ab,cb);
    CoachMsg sm; coach_review_summary(&G,WHITE,&sm);
    char path[64]; sprintf(path,"/tmp/stress_%d.pgn",gi); game_save_pgn(&G,path,true);
    char err[256]; if(!game_load_pgn(&H,path,err,sizeof err)||H.nply!=G.nply||strcmp(H.result,G.result)){printf("PGN roundtrip FAIL %s (%d vs %d)\n",err,H.nply,G.nply);return 1;}
    for(int i=0;i<=G.nply;i++) if(H.pos[i].key!=G.pos[i].key){printf("PGN pos mismatch at %d\n",i);return 1;}
    printf("game %d: %3d plies %-8s %-34s acc W %.0f B %.0f | %s\n",gi,G.nply,G.result,G.opening,aw,ab,m.facts);
  }
  printf("class totals:"); extern const char*CLASS_NAMES[]; for(int c=1;c<CL_COUNT;c++) printf(" %s=%d",CLASS_NAMES[c],cls_total[c]); printf("\nOK\n");
  return 0;}
