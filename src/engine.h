/* engine.h - search, evaluation, bot personalities */
#ifndef ENGINE_H
#define ENGINE_H

#include "chess.h"

#define MATE 30000
#define MATE_BOUND (MATE - 1000)
#define INF_SCORE 32000
#define MAX_PLY 64

typedef struct {
    Move best;
    int score;          /* side-to-move perspective, centipawns or mate score */
    Move pv[MAX_PLY];
    int pvlen;
    int depth;
    long nodes;
    Move second;        /* second-best root move (multipv), MOVE_NONE if none */
    int second_score;
    int nlegal;
} Analysis;

typedef struct {
    const char *name;
    const char *tagline;
    int elo;
} BotLevel;

#define NUM_LEVELS 10
extern const BotLevel BOT_LEVELS[NUM_LEVELS];

void engine_init(void);
void engine_new_game(void);
int  evaluate(const Pos *p);   /* side-to-move perspective */

/* hist: zobrist keys of the game so far, the last one must be p->key (may be NULL) */
void engine_analyze(const Pos *p, const uint64_t *hist, int nhist, int max_ms, int max_depth,
                    bool multipv, Analysis *out);
Move engine_bot_move(const Pos *p, const uint64_t *hist, int nhist, int level);

/* mate helpers */
static inline bool score_is_mate(int s) { return s > MATE_BOUND || s < -MATE_BOUND; }
static inline int  mate_in_moves(int s) { return s > 0 ? (MATE - s + 1) / 2 : -((MATE + s + 1) / 2); }

/* expected score (0..100) for the side whose score this is */
double win_percent(int score);

#endif
