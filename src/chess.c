/* chess.c - board representation, move generation, notation */
#include "chess.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>

const int PIECE_VALUE[7] = { 0, 100, 320, 330, 500, 900, 20000 };

static uint64_t Z_PIECE[13][64], Z_CASTLE[16], Z_EP[8], Z_SIDE;
static int KN_T[64][9], KG_T[64][9];
static int RAYS[64][8][8];
static int CASTLE_MASK[64];
static const int DIR_DF[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
static const int DIR_DR[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
/* directions 0-3 orthogonal, 4-7 diagonal */

static uint64_t rng_state = 0x1234567887654321ULL;
static uint64_t rnd64(void)
{
    uint64_t z = (rng_state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void chess_init(void)
{
    for (int i = 0; i < 13; i++)
        for (int s = 0; s < 64; s++) Z_PIECE[i][s] = rnd64();
    for (int i = 0; i < 16; i++) Z_CASTLE[i] = rnd64();
    for (int i = 0; i < 8; i++) Z_EP[i] = rnd64();
    Z_SIDE = rnd64();

    static const int kdf[8] = { 1, 2, 2, 1, -1, -2, -2, -1 };
    static const int kdr[8] = { 2, 1, -1, -2, -2, -1, 1, 2 };
    for (int s = 0; s < 64; s++) {
        int f = s & 7, r = s >> 3, n = 0;
        for (int i = 0; i < 8; i++) {
            int nf = f + kdf[i], nr = r + kdr[i];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) KN_T[s][n++] = nr * 8 + nf;
        }
        KN_T[s][n] = -1;
        n = 0;
        for (int i = 0; i < 8; i++) {
            int nf = f + DIR_DF[i], nr = r + DIR_DR[i];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) KG_T[s][n++] = nr * 8 + nf;
        }
        KG_T[s][n] = -1;
        for (int d = 0; d < 8; d++) {
            n = 0;
            int nf = f + DIR_DF[d], nr = r + DIR_DR[d];
            while (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
                RAYS[s][d][n++] = nr * 8 + nf;
                nf += DIR_DF[d];
                nr += DIR_DR[d];
            }
            RAYS[s][d][n] = -1;
        }
        CASTLE_MASK[s] = 15;
    }
    CASTLE_MASK[0] &= ~CASTLE_WQ;
    CASTLE_MASK[7] &= ~CASTLE_WK;
    CASTLE_MASK[4] &= ~(CASTLE_WK | CASTLE_WQ);
    CASTLE_MASK[56] &= ~CASTLE_BQ;
    CASTLE_MASK[63] &= ~CASTLE_BK;
    CASTLE_MASK[60] &= ~(CASTLE_BK | CASTLE_BQ);
}

uint64_t pos_compute_key(const Pos *p)
{
    uint64_t k = 0;
    for (int s = 0; s < 64; s++)
        if (p->sq[s]) k ^= Z_PIECE[p->sq[s] + 6][s];
    k ^= Z_CASTLE[p->castle];
    if (p->ep >= 0) k ^= Z_EP[p->ep & 7];
    if (p->side == BLACK) k ^= Z_SIDE;
    return k;
}

void pos_startpos(Pos *p)
{
    pos_from_fen(p, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

bool pos_from_fen(Pos *p, const char *fen)
{
    Pos t;
    memset(&t, 0, sizeof t);
    t.ep = -1;
    t.fullmove = 1;
    while (*fen == ' ') fen++;
    int r = 7, f = 0;
    const char *c = fen;
    for (; *c && *c != ' '; c++) {
        if (*c == '/') { r--; f = 0; continue; }
        if (isdigit((unsigned char)*c)) { f += *c - '0'; continue; }
        int ty;
        switch (tolower((unsigned char)*c)) {
        case 'p': ty = PAWN; break;
        case 'n': ty = KNIGHT; break;
        case 'b': ty = BISHOP; break;
        case 'r': ty = ROOK; break;
        case 'q': ty = QUEEN; break;
        case 'k': ty = KING; break;
        default: return false;
        }
        if (r < 0 || f > 7) return false;
        t.sq[r * 8 + f] = (int8_t)(isupper((unsigned char)*c) ? ty : -ty);
        f++;
    }
    while (*c == ' ') c++;
    t.side = (*c == 'b') ? BLACK : WHITE;
    if (*c) c++;
    while (*c == ' ') c++;
    for (; *c && *c != ' '; c++) {
        switch (*c) {
        case 'K': t.castle |= CASTLE_WK; break;
        case 'Q': t.castle |= CASTLE_WQ; break;
        case 'k': t.castle |= CASTLE_BK; break;
        case 'q': t.castle |= CASTLE_BQ; break;
        default: break;
        }
    }
    while (*c == ' ') c++;
    if (*c && *c != '-' && c[1]) {
        int ef = c[0] - 'a', er = c[1] - '1';
        if (ef >= 0 && ef < 8 && er >= 0 && er < 8) t.ep = er * 8 + ef;
    }
    while (*c && *c != ' ') c++;
    int hm = 0, fm = 1;
    if (sscanf(c, "%d %d", &hm, &fm) >= 1) {
        t.halfmove = hm;
        t.fullmove = fm > 0 ? fm : 1;
    }
    int nk[2] = { 0, 0 };
    for (int s = 0; s < 64; s++) {
        if (t.sq[s] == KING) { t.king[WHITE] = s; nk[0]++; }
        if (t.sq[s] == -KING) { t.king[BLACK] = s; nk[1]++; }
    }
    if (nk[0] != 1 || nk[1] != 1) return false;
    /* sanitize castling rights */
    if (t.sq[4] != KING) t.castle &= ~(CASTLE_WK | CASTLE_WQ);
    if (t.sq[7] != ROOK) t.castle &= ~CASTLE_WK;
    if (t.sq[0] != ROOK) t.castle &= ~CASTLE_WQ;
    if (t.sq[60] != -KING) t.castle &= ~(CASTLE_BK | CASTLE_BQ);
    if (t.sq[63] != -ROOK) t.castle &= ~CASTLE_BK;
    if (t.sq[56] != -ROOK) t.castle &= ~CASTLE_BQ;
    /* side not to move must not be in check */
    if (sq_attacked(&t, t.king[t.side ^ 1], t.side)) return false;
    t.key = pos_compute_key(&t);
    *p = t;
    return true;
}

void pos_to_fen(const Pos *p, char *buf)
{
    static const char *pc = " PNBRQK";
    char *o = buf;
    for (int r = 7; r >= 0; r--) {
        int empty = 0;
        for (int f = 0; f < 8; f++) {
            int8_t x = p->sq[r * 8 + f];
            if (!x) { empty++; continue; }
            if (empty) { *o++ = (char)('0' + empty); empty = 0; }
            char ch = pc[piece_type(x)];
            *o++ = x > 0 ? ch : (char)tolower(ch);
        }
        if (empty) *o++ = (char)('0' + empty);
        if (r) *o++ = '/';
    }
    *o++ = ' ';
    *o++ = p->side == WHITE ? 'w' : 'b';
    *o++ = ' ';
    if (!p->castle) *o++ = '-';
    if (p->castle & CASTLE_WK) *o++ = 'K';
    if (p->castle & CASTLE_WQ) *o++ = 'Q';
    if (p->castle & CASTLE_BK) *o++ = 'k';
    if (p->castle & CASTLE_BQ) *o++ = 'q';
    *o++ = ' ';
    if (p->ep >= 0) { *o++ = (char)('a' + (p->ep & 7)); *o++ = (char)('1' + (p->ep >> 3)); }
    else *o++ = '-';
    sprintf(o, " %d %d", p->halfmove, p->fullmove);
}

bool sq_attacked(const Pos *p, int sq, int by)
{
    int f = sq & 7, r = sq >> 3;
    int sgn = by == WHITE ? 1 : -1;
    if (by == WHITE) {
        if (r > 0) {
            if (f > 0 && p->sq[sq - 9] == PAWN) return true;
            if (f < 7 && p->sq[sq - 7] == PAWN) return true;
        }
    } else {
        if (r < 7) {
            if (f > 0 && p->sq[sq + 7] == -PAWN) return true;
            if (f < 7 && p->sq[sq + 9] == -PAWN) return true;
        }
    }
    for (int i = 0; KN_T[sq][i] >= 0; i++)
        if (p->sq[KN_T[sq][i]] == sgn * KNIGHT) return true;
    for (int i = 0; KG_T[sq][i] >= 0; i++)
        if (p->sq[KG_T[sq][i]] == sgn * KING) return true;
    for (int d = 0; d < 8; d++) {
        for (int i = 0; RAYS[sq][d][i] >= 0; i++) {
            int8_t x = p->sq[RAYS[sq][d][i]];
            if (!x) continue;
            if (x == sgn * QUEEN || x == sgn * (d < 4 ? ROOK : BISHOP)) return true;
            break;
        }
    }
    return false;
}

int attackers_count(const Pos *p, int sq, int by)
{
    int n = 0, f = sq & 7, r = sq >> 3;
    int sgn = by == WHITE ? 1 : -1;
    if (by == WHITE && r > 0) {
        if (f > 0 && p->sq[sq - 9] == PAWN) n++;
        if (f < 7 && p->sq[sq - 7] == PAWN) n++;
    } else if (by == BLACK && r < 7) {
        if (f > 0 && p->sq[sq + 7] == -PAWN) n++;
        if (f < 7 && p->sq[sq + 9] == -PAWN) n++;
    }
    for (int i = 0; KN_T[sq][i] >= 0; i++)
        if (p->sq[KN_T[sq][i]] == sgn * KNIGHT) n++;
    for (int i = 0; KG_T[sq][i] >= 0; i++)
        if (p->sq[KG_T[sq][i]] == sgn * KING) n++;
    for (int d = 0; d < 8; d++) {
        for (int i = 0; RAYS[sq][d][i] >= 0; i++) {
            int8_t x = p->sq[RAYS[sq][d][i]];
            if (!x) continue;
            if (x == sgn * QUEEN || x == sgn * (d < 4 ? ROOK : BISHOP)) n++;
            break;
        }
    }
    return n;
}

int attacks_from(const Pos *p, int sq, int *out)
{
    int8_t pc = p->sq[sq];
    int n = 0, t = piece_type(pc);
    if (!pc) return 0;
    if (t == PAWN) {
        int f = sq & 7, r = sq >> 3;
        int nr = pc > 0 ? r + 1 : r - 1;
        if (nr < 0 || nr > 7) return 0;
        if (f > 0) out[n++] = nr * 8 + f - 1;
        if (f < 7) out[n++] = nr * 8 + f + 1;
    } else if (t == KNIGHT) {
        for (int i = 0; KN_T[sq][i] >= 0; i++) out[n++] = KN_T[sq][i];
    } else if (t == KING) {
        for (int i = 0; KG_T[sq][i] >= 0; i++) out[n++] = KG_T[sq][i];
    } else {
        int d0 = t == BISHOP ? 4 : 0, d1 = t == ROOK ? 4 : 8;
        for (int d = d0; d < d1; d++)
            for (int i = 0; RAYS[sq][d][i] >= 0; i++) {
                out[n++] = RAYS[sq][d][i];
                if (p->sq[RAYS[sq][d][i]]) break;
            }
    }
    return n;
}

bool in_check(const Pos *p, int side)
{
    return sq_attacked(p, p->king[side], side ^ 1);
}

static inline void add_move(MoveList *l, int f, int t, int pr, int fl)
{
    l->m[l->n++] = MAKE_MOVE(f, t, pr, fl);
}

void gen_pseudo(const Pos *p, MoveList *l, bool caponly)
{
    l->n = 0;
    int us = p->side;
    bool white = us == WHITE;
    for (int s = 0; s < 64; s++) {
        int8_t pc = p->sq[s];
        if (!pc || (pc > 0) != white) continue;
        int t = piece_type(pc);
        if (t == PAWN) {
            int fwd = white ? 8 : -8, r = s >> 3, f = s & 7;
            int promo_rank = white ? 6 : 1, start_rank = white ? 1 : 6;
            int to = s + fwd;
            int lowest = caponly ? QUEEN : KNIGHT;
            if (p->sq[to] == 0) {
                if (r == promo_rank) {
                    for (int pr = QUEEN; pr >= lowest; pr--) add_move(l, s, to, pr, F_PROMO);
                } else if (!caponly) {
                    add_move(l, s, to, 0, 0);
                    if (r == start_rank && p->sq[to + fwd] == 0) add_move(l, s, to + fwd, 0, F_DOUBLE);
                }
            }
            for (int df = -1; df <= 1; df += 2) {
                int nf = f + df;
                if (nf < 0 || nf > 7) continue;
                int cs = to + df;
                int8_t c = p->sq[cs];
                if (c && (c > 0) != white) {
                    if (r == promo_rank) {
                        for (int pr = QUEEN; pr >= lowest; pr--) add_move(l, s, cs, pr, F_PROMO | F_CAP);
                    } else add_move(l, s, cs, 0, F_CAP);
                } else if (cs == p->ep) {
                    add_move(l, s, cs, 0, F_CAP | F_EP);
                }
            }
        } else if (t == KNIGHT || t == KING) {
            const int *T = t == KNIGHT ? KN_T[s] : KG_T[s];
            for (int i = 0; T[i] >= 0; i++) {
                int to = T[i];
                int8_t c = p->sq[to];
                if (!c) { if (!caponly) add_move(l, s, to, 0, 0); }
                else if ((c > 0) != white) add_move(l, s, to, 0, F_CAP);
            }
            if (t == KING && !caponly) {
                int them = us ^ 1;
                if (white && s == 4) {
                    if ((p->castle & CASTLE_WK) && !p->sq[5] && !p->sq[6] && p->sq[7] == ROOK &&
                        !sq_attacked(p, 4, them) && !sq_attacked(p, 5, them) && !sq_attacked(p, 6, them))
                        add_move(l, 4, 6, 0, F_CASTLE);
                    if ((p->castle & CASTLE_WQ) && !p->sq[3] && !p->sq[2] && !p->sq[1] && p->sq[0] == ROOK &&
                        !sq_attacked(p, 4, them) && !sq_attacked(p, 3, them) && !sq_attacked(p, 2, them))
                        add_move(l, 4, 2, 0, F_CASTLE);
                } else if (!white && s == 60) {
                    if ((p->castle & CASTLE_BK) && !p->sq[61] && !p->sq[62] && p->sq[63] == -ROOK &&
                        !sq_attacked(p, 60, them) && !sq_attacked(p, 61, them) && !sq_attacked(p, 62, them))
                        add_move(l, 60, 62, 0, F_CASTLE);
                    if ((p->castle & CASTLE_BQ) && !p->sq[59] && !p->sq[58] && !p->sq[57] && p->sq[56] == -ROOK &&
                        !sq_attacked(p, 60, them) && !sq_attacked(p, 59, them) && !sq_attacked(p, 58, them))
                        add_move(l, 60, 58, 0, F_CASTLE);
                }
            }
        } else {
            int d0 = t == BISHOP ? 4 : 0, d1 = t == ROOK ? 4 : 8;
            for (int d = d0; d < d1; d++) {
                for (int i = 0; RAYS[s][d][i] >= 0; i++) {
                    int to = RAYS[s][d][i];
                    int8_t c = p->sq[to];
                    if (!c) { if (!caponly) add_move(l, s, to, 0, 0); continue; }
                    if ((c > 0) != white) add_move(l, s, to, 0, F_CAP);
                    break;
                }
            }
        }
    }
}

bool make_move(Pos *p, Move m)
{
    int from = MV_FROM(m), to = MV_TO(m), fl = MV_FLAGS(m);
    int us = p->side, them = us ^ 1;
    int8_t pc = p->sq[from];
    uint64_t k = p->key;

    k ^= Z_CASTLE[p->castle];
    if (p->ep >= 0) k ^= Z_EP[p->ep & 7];
    p->halfmove++;
    if (piece_type(pc) == PAWN) p->halfmove = 0;

    if (fl & F_EP) {
        int cs = to + (us == WHITE ? -8 : 8);
        k ^= Z_PIECE[p->sq[cs] + 6][cs];
        p->sq[cs] = 0;
    } else if (p->sq[to]) {
        k ^= Z_PIECE[p->sq[to] + 6][to];
        p->halfmove = 0;
    }
    k ^= Z_PIECE[pc + 6][from];
    p->sq[from] = 0;
    int8_t placed = pc;
    if (fl & F_PROMO) placed = (int8_t)(us == WHITE ? MV_PROMO(m) : -MV_PROMO(m));
    p->sq[to] = placed;
    k ^= Z_PIECE[placed + 6][to];

    if (piece_type(pc) == KING) {
        p->king[us] = to;
        if (fl & F_CASTLE) {
            int rf, rt;
            if (to > from) { rf = from + 3; rt = from + 1; }
            else { rf = from - 4; rt = from - 1; }
            int8_t rk = p->sq[rf];
            k ^= Z_PIECE[rk + 6][rf];
            p->sq[rf] = 0;
            p->sq[rt] = rk;
            k ^= Z_PIECE[rk + 6][rt];
        }
    }
    p->castle &= CASTLE_MASK[from] & CASTLE_MASK[to];
    p->ep = -1;
    if (fl & F_DOUBLE) {
        int f = to & 7;
        int8_t enemy_pawn = us == WHITE ? -PAWN : PAWN;
        if ((f > 0 && p->sq[to - 1] == enemy_pawn) || (f < 7 && p->sq[to + 1] == enemy_pawn))
            p->ep = (from + to) / 2;
    }
    k ^= Z_CASTLE[p->castle];
    if (p->ep >= 0) k ^= Z_EP[p->ep & 7];
    if (us == BLACK) p->fullmove++;
    p->side = them;
    k ^= Z_SIDE;
    p->key = k;
    return !sq_attacked(p, p->king[us], them);
}

void make_null(Pos *p)
{
    if (p->ep >= 0) p->key ^= Z_EP[p->ep & 7];
    p->ep = -1;
    p->side ^= 1;
    p->key ^= Z_SIDE;
    p->halfmove++;
}

void gen_legal(const Pos *p, MoveList *l)
{
    MoveList ps;
    gen_pseudo(p, &ps, false);
    l->n = 0;
    for (int i = 0; i < ps.n; i++) {
        Pos n = *p;
        if (make_move(&n, ps.m[i])) l->m[l->n++] = ps.m[i];
    }
}

bool move_is_legal(const Pos *p, Move m)
{
    MoveList l;
    gen_legal(p, &l);
    for (int i = 0; i < l.n; i++)
        if (l.m[i] == m) return true;
    return false;
}

bool has_nonpawn_material(const Pos *p, int side)
{
    for (int s = 0; s < 64; s++) {
        int8_t x = p->sq[s];
        if (x && piece_color(x) == side) {
            int t = piece_type(x);
            if (t != PAWN && t != KING) return true;
        }
    }
    return false;
}

int material(const Pos *p, int side)
{
    int m = 0;
    for (int s = 0; s < 64; s++) {
        int8_t x = p->sq[s];
        if (x && piece_color(x) == side && piece_type(x) != KING) m += PIECE_VALUE[piece_type(x)];
    }
    return m;
}

bool insufficient_material(const Pos *p)
{
    int minors = 0, bishops_sqcolor[2] = { -1, -1 }, nb = 0;
    for (int s = 0; s < 64; s++) {
        int8_t x = p->sq[s];
        if (!x) continue;
        int t = piece_type(x);
        if (t == PAWN || t == ROOK || t == QUEEN) return false;
        if (t == KNIGHT || t == BISHOP) {
            minors++;
            if (t == BISHOP && nb < 2) bishops_sqcolor[nb++] = ((s >> 3) + (s & 7)) & 1;
        }
    }
    if (minors <= 1) return true;
    if (minors == 2 && nb == 2 && bishops_sqcolor[0] == bishops_sqcolor[1]) {
        /* K+B vs K+B on same colour (or K+BB same colour, still a draw) */
        return true;
    }
    return false;
}

/* ---- static exchange evaluation ---- */

static bool least_valuable_attacker(const Pos *p, int sq, int side, int *from)
{
    int f = sq & 7, r = sq >> 3, sgn = side == WHITE ? 1 : -1;
    if (side == WHITE && r > 0) {
        if (f > 0 && p->sq[sq - 9] == PAWN) { *from = sq - 9; return true; }
        if (f < 7 && p->sq[sq - 7] == PAWN) { *from = sq - 7; return true; }
    } else if (side == BLACK && r < 7) {
        if (f > 0 && p->sq[sq + 7] == -PAWN) { *from = sq + 7; return true; }
        if (f < 7 && p->sq[sq + 9] == -PAWN) { *from = sq + 9; return true; }
    }
    for (int i = 0; KN_T[sq][i] >= 0; i++)
        if (p->sq[KN_T[sq][i]] == sgn * KNIGHT) { *from = KN_T[sq][i]; return true; }
    int best = -1, bestv = 1 << 30;
    for (int d = 0; d < 8; d++) {
        for (int i = 0; RAYS[sq][d][i] >= 0; i++) {
            int s2 = RAYS[sq][d][i];
            int8_t x = p->sq[s2];
            if (!x) continue;
            if (x == sgn * QUEEN || x == sgn * (d < 4 ? ROOK : BISHOP)) {
                int v = PIECE_VALUE[piece_type(x)];
                if (v < bestv) { bestv = v; best = s2; }
            }
            break;
        }
    }
    if (best >= 0) { *from = best; return true; }
    for (int i = 0; KG_T[sq][i] >= 0; i++)
        if (p->sq[KG_T[sq][i]] == sgn * KING) { *from = KG_T[sq][i]; return true; }
    return false;
}

static int see_rec(const Pos *p, int sq, int side, int depth)
{
    int from;
    if (depth > 30 || !least_valuable_attacker(p, sq, side, &from)) return 0;
    int captured = piece_type(p->sq[sq]);
    if (captured == KING) return 0;
    Pos n = *p;
    int8_t att = n.sq[from];
    n.sq[sq] = att;
    n.sq[from] = 0;
    if (piece_type(att) == KING) {
        n.king[side] = sq;
        if (sq_attacked(&n, sq, side ^ 1)) return 0;
    }
    int v = PIECE_VALUE[captured] - see_rec(&n, sq, side ^ 1, depth + 1);
    return v > 0 ? v : 0;
}

int see_gain(const Pos *p, int sq, int capturing_side)
{
    if (!p->sq[sq]) return 0;
    return see_rec(p, sq, capturing_side, 0);
}

int hanging_value(const Pos *p, int sq)
{
    int8_t x = p->sq[sq];
    if (!x || piece_type(x) == KING) return 0;
    return see_gain(p, sq, piece_color(x) ^ 1);
}

/* ---- notation ---- */

const char *piece_name(int type)
{
    static const char *names[] = { "nothing", "pawn", "knight", "bishop", "rook", "queen", "king" };
    return (type >= 0 && type <= 6) ? names[type] : "piece";
}

void sq_name(int sq, char *out)
{
    out[0] = (char)('a' + (sq & 7));
    out[1] = (char)('1' + (sq >> 3));
    out[2] = 0;
}

void move_to_uci(Move m, char *out)
{
    if (m == MOVE_NONE) { strcpy(out, "0000"); return; }
    sq_name(MV_FROM(m), out);
    sq_name(MV_TO(m), out + 2);
    if (MV_FLAGS(m) & F_PROMO) {
        out[4] = " pnbrqk"[MV_PROMO(m)];
        out[5] = 0;
    }
}

void move_to_san(const Pos *p, Move m, char *out)
{
    int from = MV_FROM(m), to = MV_TO(m), fl = MV_FLAGS(m);
    int8_t pc = p->sq[from];
    int t = piece_type(pc);
    char *o = out;
    if (m == MOVE_NONE) { strcpy(out, "--"); return; }
    if (fl & F_CASTLE) {
        strcpy(o, to > from ? "O-O" : "O-O-O");
        o += strlen(o);
    } else if (t == PAWN) {
        if (fl & F_CAP) { *o++ = (char)('a' + (from & 7)); *o++ = 'x'; }
        *o++ = (char)('a' + (to & 7));
        *o++ = (char)('1' + (to >> 3));
        if (fl & F_PROMO) { *o++ = '='; *o++ = "?PNBRQK"[MV_PROMO(m)]; }
    } else {
        *o++ = "?PNBRQK"[t];
        MoveList l;
        gen_legal(p, &l);
        bool amb = false, samef = false, samer = false;
        for (int i = 0; i < l.n; i++) {
            Move x = l.m[i];
            if (x != m && MV_TO(x) == to && p->sq[MV_FROM(x)] == pc) {
                amb = true;
                if ((MV_FROM(x) & 7) == (from & 7)) samef = true;
                if ((MV_FROM(x) >> 3) == (from >> 3)) samer = true;
            }
        }
        if (amb) {
            if (!samef) *o++ = (char)('a' + (from & 7));
            else if (!samer) *o++ = (char)('1' + (from >> 3));
            else { *o++ = (char)('a' + (from & 7)); *o++ = (char)('1' + (from >> 3)); }
        }
        if (fl & F_CAP) *o++ = 'x';
        *o++ = (char)('a' + (to & 7));
        *o++ = (char)('1' + (to >> 3));
    }
    Pos n = *p;
    make_move(&n, m);
    if (in_check(&n, n.side)) {
        MoveList l2;
        gen_legal(&n, &l2);
        *o++ = l2.n == 0 ? '#' : '+';
    }
    *o = 0;
}

static void normalize_san(const char *in, char *out, size_t cap)
{
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < cap; i++) {
        char c = in[i];
        if (c == '+' || c == '#' || c == '!' || c == '?' || c == '=' || c == ' ') continue;
        if (c == '0') c = 'O';
        out[j++] = c;
    }
    out[j] = 0;
    /* strip trailing "e.p." */
    size_t L = strlen(out);
    if (L > 4 && strcmp(out + L - 4, "e.p.") == 0) out[L - 4] = 0;
}

Move parse_move(const Pos *p, const char *text)
{
    char buf[32];
    size_t L = 0;
    while (*text == ' ') text++;
    while (text[L] && text[L] != ' ' && text[L] != '\n' && L < sizeof buf - 1) { buf[L] = text[L]; L++; }
    buf[L] = 0;
    if (!L) return MOVE_NONE;

    MoveList l;
    gen_legal(p, &l);

    /* UCI style: e2e4, e7e8q */
    if ((L == 4 || L == 5) && buf[0] >= 'a' && buf[0] <= 'h' && buf[1] >= '1' && buf[1] <= '8' &&
        buf[2] >= 'a' && buf[2] <= 'h' && buf[3] >= '1' && buf[3] <= '8') {
        int from = (buf[1] - '1') * 8 + (buf[0] - 'a');
        int to = (buf[3] - '1') * 8 + (buf[2] - 'a');
        int promo = 0;
        if (L == 5) {
            switch (tolower((unsigned char)buf[4])) {
            case 'n': promo = KNIGHT; break;
            case 'b': promo = BISHOP; break;
            case 'r': promo = ROOK; break;
            case 'q': promo = QUEEN; break;
            default: break;
            }
        }
        for (int i = 0; i < l.n; i++) {
            Move m = l.m[i];
            if (MV_FROM(m) != from || MV_TO(m) != to) continue;
            if (MV_FLAGS(m) & F_PROMO) {
                if ((promo ? promo : QUEEN) == MV_PROMO(m)) return m;
            } else return m;
        }
    }

    char want[32], have[32], san[16];
    normalize_san(buf, want, sizeof want);
    for (int i = 0; i < l.n; i++) {
        move_to_san(p, l.m[i], san);
        normalize_san(san, have, sizeof have);
        if (strcmp(want, have) == 0) return l.m[i];
    }
    /* lenient: case-insensitive piece letter (e.g. "nf3"), and a pawn
     * promotion written without a piece ("e8" -> queen) */
    Move found = MOVE_NONE;
    int nfound = 0;
    for (int i = 0; i < l.n; i++) {
        move_to_san(p, l.m[i], san);
        normalize_san(san, have, sizeof have);
        bool match = strcasecmp(want, have) == 0;
        if (!match && (MV_FLAGS(l.m[i]) & F_PROMO) && MV_PROMO(l.m[i]) == QUEEN) {
            size_t hl = strlen(have);
            if (hl > 1 && strlen(want) == hl - 1 && strncmp(want, have, hl - 1) == 0) match = true;
        }
        if (match) { found = l.m[i]; nfound++; }
    }
    if (nfound == 1) return found;
    /* "nf3" vs "bxc3"-style ambiguity: prefer the piece interpretation */
    if (nfound > 1) {
        for (int i = 0; i < l.n; i++) {
            move_to_san(p, l.m[i], san);
            normalize_san(san, have, sizeof have);
            if (strcasecmp(want, have) == 0 && isupper((unsigned char)have[0])) return l.m[i];
        }
    }
    return MOVE_NONE;
}

uint64_t perft(const Pos *p, int depth)
{
    MoveList l;
    gen_pseudo(p, &l, false);
    uint64_t n = 0;
    for (int i = 0; i < l.n; i++) {
        Pos c = *p;
        if (!make_move(&c, l.m[i])) continue;
        n += depth > 1 ? perft(&c, depth - 1) : 1;
    }
    return n;
}
