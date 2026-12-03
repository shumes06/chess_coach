/* chess.h - board representation, move generation, notation */
#ifndef CHESS_H
#define CHESS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

enum { EMPTY = 0, PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING };
enum { WHITE = 0, BLACK = 1 };

#define CASTLE_WK 1
#define CASTLE_WQ 2
#define CASTLE_BK 4
#define CASTLE_BQ 8

typedef uint32_t Move;
#define MOVE_NONE 0u
#define MV_FROM(m)  ((int)((m) & 63))
#define MV_TO(m)    ((int)(((m) >> 6) & 63))
#define MV_PROMO(m) ((int)(((m) >> 12) & 7))
#define MV_FLAGS(m) ((int)((m) >> 16))
#define F_CAP    1
#define F_EP     2
#define F_CASTLE 4
#define F_DOUBLE 8
#define F_PROMO  16
#define MAKE_MOVE(f, t, pr, fl) ((Move)((f) | ((t) << 6) | ((pr) << 12) | ((fl) << 16)))

/* Pieces are signed: positive = white, negative = black, magnitude = type.
 * Squares: a1 = 0, b1 = 1, ... h8 = 63. */
typedef struct {
    int8_t sq[64];
    int side;
    int castle;
    int ep;        /* en-passant target square or -1 */
    int halfmove;
    int fullmove;
    int king[2];
    uint64_t key;
} Pos;

#define MAX_MOVES 256
typedef struct { Move m[MAX_MOVES]; int n; } MoveList;

extern const int PIECE_VALUE[7];

void     chess_init(void);
void     pos_startpos(Pos *p);
bool     pos_from_fen(Pos *p, const char *fen);
void     pos_to_fen(const Pos *p, char *buf);
uint64_t pos_compute_key(const Pos *p);

bool sq_attacked(const Pos *p, int sq, int by);
bool in_check(const Pos *p, int side);
int  attackers_count(const Pos *p, int sq, int by);
int  attacks_from(const Pos *p, int sq, int *out); /* squares attacked by piece on sq */

void gen_pseudo(const Pos *p, MoveList *l, bool captures_only);
void gen_legal(const Pos *p, MoveList *l);
bool make_move(Pos *p, Move m);  /* returns false if mover left king in check */
void make_null(Pos *p);
bool move_is_legal(const Pos *p, Move m);
bool has_nonpawn_material(const Pos *p, int side);
bool insufficient_material(const Pos *p);

int  see_gain(const Pos *p, int sq, int capturing_side); /* static exchange on sq */
int  hanging_value(const Pos *p, int sq);                /* how much the owner loses if the enemy captures on sq */

void move_to_uci(Move m, char *out);
void move_to_san(const Pos *p, Move m, char *out);
Move parse_move(const Pos *p, const char *text);

static inline int piece_type(int8_t pc) { return pc < 0 ? -pc : pc; }
static inline int piece_color(int8_t pc) { return pc < 0 ? BLACK : WHITE; }
const char *piece_name(int type);
void sq_name(int sq, char *out);
int  material(const Pos *p, int side);

uint64_t perft(const Pos *p, int depth);

#endif
