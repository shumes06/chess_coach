#include "../src/chess.h"
#include <stdio.h>
#include <inttypes.h>
static int fails=0;
static void t(const char*fen,int d,uint64_t want){Pos p; if(!pos_from_fen(&p,fen)){printf("FEN FAIL %s\n",fen);fails++;return;}
 uint64_t n=perft(&p,d); printf("%s d%d: %" PRIu64 " %s\n",fen,d,n,n==want?"ok":"FAIL"); if(n!=want)fails++;}
static void keycheck(const Pos*p,int d){ if(pos_compute_key(p)!=p->key){printf("KEY MISMATCH\n");fails++;return;} if(!d)return;
 MoveList l; gen_legal(p,&l); for(int i=0;i<l.n;i++){Pos c=*p; make_move(&c,l.m[i]); keycheck(&c,d-1);} }
int main(void){chess_init();
 t("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",5,4865609);
 t("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",4,4085603);
 t("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",6,11030083);
 t("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",5,15833292);
 t("rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",4,2103487);
 Pos p; pos_from_fen(&p,"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"); keycheck(&p,3);
 const char*sans[]={"e5","Nf3","O-O","Qxe7?","exd5","0-0-0","Bxa6","d6",0};
 for(int i=0;sans[i];i++){Move m=parse_move(&p,sans[i]); char s[16]; if(m){move_to_san(&p,m,s);} printf("parse %s -> %s\n",sans[i],m?s:"(none)");}
 printf(fails?"FAILURES %d\n":"ALL OK\n",fails); return fails;}
