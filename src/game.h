/* game.h - game record, per-move review data, PGN */
#ifndef GAME_H
#define GAME_H

#include "chess.h"
#include "engine.h"

#define MAX_GAME_PLY 600

typedef enum {
    CL_NONE = 0, CL_BOOK, CL_FORCED, CL_BRILLIANT, CL_GREAT, CL_BEST, CL_EXCELLENT,
    CL_GOOD, CL_INACCURACY, CL_MISTAKE, CL_MISS, CL_BLUNDER, CL_COUNT
} MoveClass;

typedef struct {
    bool done;
    MoveClass cls;
    int score_before;      /* mover's POV, best play */
    int score_after;       /* mover's POV after the move played */
    double wp_before, wp_after, loss, accuracy;
    bool in_book;
    /* facts used by the coach */
    char best_san[16], reply_san[16], second_san[16], pv_text[128];
    int moved_type, captured_type, promo_type;
    bool is_check, is_mate, is_castle, is_best;
    int hang_value, hang_type, hang_sq;       /* piece we just moved is en prise */
    int sac_value;                            /* net material offered */
    int best_capture_type; bool best_is_check; int best_fork;
    int reply_capture_type; bool reply_is_check;
    int fork_count, fork_types[4];            /* pieces our move attacks (forks) */
    int missed_mate_in, allows_mate_in, gives_mate_in;
} MoveReview;

typedef enum { ST_ONGOING = 0, ST_CHECKMATE, ST_STALEMATE, ST_DRAW_50, ST_DRAW_REP, ST_DRAW_MATERIAL } GameStatus;

typedef struct {
    Pos pos[MAX_GAME_PLY + 1];
    uint64_t keys[MAX_GAME_PLY + 1];
    Move moves[MAX_GAME_PLY];
    char san[MAX_GAME_PLY][16];
    int nply;
    Analysis an[MAX_GAME_PLY + 1];
    int an_ms[MAX_GAME_PLY + 1];    /* time budget used; 0 = not analysed */
    MoveReview rev[MAX_GAME_PLY];
    char white[48], black[48], result[8], opening[64];
    int human;                      /* WHITE, BLACK, or -1 for both (analysis board) */
    int level;
    bool resigned;
} Game;

void       game_init(Game *g, const Pos *start);
bool       game_push(Game *g, Move m);
void       game_pop(Game *g);
GameStatus game_status(const Game *g);
const char *game_status_text(GameStatus st, int side_to_move);
void       game_set_result(Game *g);
const Pos *game_cur(const Game *g);
bool       game_save_pgn(const Game *g, const char *path, bool with_comments);
bool       game_load_pgn(Game *g, const char *path, char *err, size_t errsz);
void       game_analyze_pos(Game *g, int idx, int ms);   /* fills an[idx] (cached) */
void       game_pv_text(const Pos *p, const Move *pv, int n, int maxn, char *out, size_t cap);

#endif
