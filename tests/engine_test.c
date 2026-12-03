#include "../src/engine.h"
#include "../src/book.h"
#include <stdio.h>
#include <string.h>
static void t(const char*fen,int ms,const char*expect){Pos p; pos_from_fen(&p,fen); Analysis a; engine_analyze(&p,NULL,0,ms,0,true,&a);
 char s[16],s2[16]; move_to_san(&p,a.best,s); if(a.second) move_to_san(&p,a.second,s2); else strcpy(s2,"-");
 printf("%-60s best %-7s (%6d) d%d n%ld  2nd %-7s (%6d) %s\n",fen,s,a.score,a.depth,a.nodes,s2,a.second_score, expect&&strcmp(expect,s)?"<-- expected ":"",expect?expect:"");}
int main(void){chess_init();engine_init();book_init();
 t("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",1000,NULL);
 t("6k1/5ppp/8/8/8/8/5PPP/R5K1 w - - 0 1",500,"Ra8#");
 t("r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4",500,"Qxf7#");
 t("2r3k1/p4p2/3Rp2p/1p2P1pK/8/1P4P1/P3Q2P/1q6 b - - 0 1",1500,"Qg6+"); /* mate-in? */
 t("r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4",800,NULL);
 t("4k3/8/8/8/8/8/8/4K2Q w - - 0 1",800,NULL);
 t("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3",300,NULL);
 Pos p; pos_startpos(&p); uint64_t h[1]={p.key};
 for(int lv=1;lv<=10;lv++){ Move m=engine_bot_move(&p,h,1,lv); char s[16]; move_to_san(&p,m,s); printf("lvl %d: %s\n",lv,s);} 
 return 0;}
