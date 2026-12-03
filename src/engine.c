/* engine.c - alpha-beta search with a hand-tuned evaluation */
#include "engine.h"
#include "book.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

const BotLevel BOT_LEVELS[NUM_LEVELS] = {
    { "Yarnball",          "Moves pieces mostly at random. Mostly.",          400 },
    { "Sir Naps-a-Lot",    "Wakes up for captures. Sometimes.",               600 },
    { "Pip",               "Loves attacking. Forgets defending.",             800 },
    { "Marmalade",         "Knows the rules and a few tricks.",              1000 },
    { "Tuxedo",            "Dresses sharp, plays solid.",                    1200 },
    { "Professor Paws",    "Spots most two-move tactics.",                   1400 },
    { "Duchess",           "Positional, patient, a bit smug.",               1600 },
    { "Shadow",            "You won't see the tactic coming.",               1800 },
    { "The Grand Mewster", "Calculates while you blink.",                    2000 },
    { "Big Cat",           "Full strength. Good luck.",                      2300 },
};

/* ---------------- evaluation ---------------- */

/* tables are written from White's point of view, rank 8 first */
static const int PST_P[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
     5,  5, 10, 25, 25, 10,  5,  5,
     0,  0,  0, 20, 20,  0,  0,  0,
     5, -5,-10,  0,  0,-10, -5,  5,
     5, 10, 10,-20,-20, 10, 10,  5,
     0,  0,  0,  0,  0,  0,  0,  0 };
static const int PST_N[64] = {
   -50,-40,-30,-30,-30,-30,-40,-50,
   -40,-20,  0,  0,  0,  0,-20,-40,
   -30,  0, 10, 15, 15, 10,  0,-30,
   -30,  5, 15, 20, 20, 15,  5,-30,
   -30,  0, 15, 20, 20, 15,  0,-30,
   -30,  5, 10, 15, 15, 10,  5,-30,
   -40,-20,  0,  5,  5,  0,-20,-40,
   -50,-40,-30,-30,-30,-30,-40,-50 };
static const int PST_B[64] = {
   -20,-10,-10,-10,-10,-10,-10,-20,
   -10,  0,  0,  0,  0,  0,  0,-10,
   -10,  0,  5, 10, 10,  5,  0,-10,
   -10,  5,  5, 10, 10,  5,  5,-10,
   -10,  0, 10, 10, 10, 10,  0,-10,
   -10, 10, 10, 10, 10, 10, 10,-10,
   -10,  5,  0,  0,  0,  0,  5,-10,
   -20,-10,-10,-10,-10,-10,-10,-20 };
static const int PST_R[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
     5, 10, 10, 10, 10, 10, 10,  5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
     0,  0,  0,  5,  5,  0,  0,  0 };
static const int PST_Q[64] = {
   -20,-10,-10, -5, -5,-10,-10,-20,
   -10,  0,  0,  0,  0,  0,  0,-10,
   -10,  0,  5,  5,  5,  5,  0,-10,
    -5,  0,  5,  5,  5,  5,  0, -5,
     0,  0,  5,  5,  5,  5,  0, -5,
   -10,  5,  5,  5,  5,  5,  0,-10,
   -10,  0,  5,  0,  0,  0,  0,-10,
   -20,-10,-10, -5, -5,-10,-10,-20 };
static const int PST_K_MG[64] = {
   -30,-40,-40,-50,-50,-40,-40,-30,
   -30,-40,-40,-50,-50,-40,-40,-30,
   -30,-40,-40,-50,-50,-40,-40,-30,
   -30,-40,-40,-50,-50,-40,-40,-30,
   -20,-30,-30,-40,-40,-30,-30,-20,
   -10,-20,-20,-20,-20,-20,-20,-10,
    20, 20,  0,  0,  0,  0, 20, 20,
    20, 30, 10,  0,  0, 10, 30, 20 };
static const int PST_K_EG[64] = {
   -50,-40,-30,-20,-20,-30,-40,-50,
   -30,-20,-10,  0,  0,-10,-20,-30,
   -30,-10, 20, 30, 30, 20,-10,-30,
   -30,-10, 30, 40, 40, 30,-10,-30,
   -30,-10, 30, 40, 40, 30,-10,-30,
   -30,-10, 20, 30, 30, 20,-10,-30,
   -30,-30,  0,  0,  0,  0,-30,-30,
   -50,-30,-30,-30,-30,-30,-30,-50 };

static const int PASSED_MG[8] = { 0, 5, 10, 15, 25, 40, 60, 0 };
static const int PASSED_EG[8] = { 0, 10, 20, 35, 60, 90, 130, 0 };
static const int PHASE_W[7] = { 0, 0, 1, 1, 2, 4, 0 };

static inline int pst_index(int sq, int color)
{
    return color == WHITE ? (7 - (sq >> 3)) * 8 + (sq & 7) : sq;
}

static inline int center_dist(int sq)
{
    int f = sq & 7, r = sq >> 3;
    int df = f < 4 ? 3 - f : f - 4;
    int dr = r < 4 ? 3 - r : r - 4;
    return df + dr;
}

int evaluate(const Pos *p)
{
    int mg[2] = { 0, 0 }, eg[2] = { 0, 0 }, phase = 0;
    int pawn_cnt[2][8];
    int pawn_hi[2][8], pawn_lo[2][8]; /* most/least advanced rank per file */
    int bishops[2] = { 0, 0 };
    memset(pawn_cnt, 0, sizeof pawn_cnt);
    for (int c = 0; c < 2; c++)
        for (int f = 0; f < 8; f++) { pawn_hi[c][f] = -1; pawn_lo[c][f] = 8; }

    for (int s = 0; s < 64; s++) {
        int8_t x = p->sq[s];
        if (x == PAWN || x == -PAWN) {
            int c = piece_color(x), f = s & 7, r = s >> 3;
            pawn_cnt[c][f]++;
            if (r > pawn_hi[c][f]) pawn_hi[c][f] = r;
            if (r < pawn_lo[c][f]) pawn_lo[c][f] = r;
        }
    }

    for (int s = 0; s < 64; s++) {
        int8_t x = p->sq[s];
        if (!x) continue;
        int c = piece_color(x), t = piece_type(x), idx = pst_index(s, c);
        int v = PIECE_VALUE[t];
        phase += PHASE_W[t];
        switch (t) {
        case PAWN: {
            mg[c] += v + PST_P[idx];
            eg[c] += v + 20 + PST_P[idx] / 2;
            int f = s & 7, r = s >> 3;
            int rel = c == WHITE ? r : 7 - r;
            bool passed = true;
            for (int df = -1; df <= 1 && passed; df++) {
                int nf = f + df;
                if (nf < 0 || nf > 7) continue;
                if (c == WHITE) { if (pawn_hi[BLACK][nf] > r) passed = false; }
                else { if (pawn_lo[WHITE][nf] < r) passed = false; }
            }
            if (passed) { mg[c] += PASSED_MG[rel]; eg[c] += PASSED_EG[rel]; }
            bool isolated = (f == 0 || !pawn_cnt[c][f - 1]) && (f == 7 || !pawn_cnt[c][f + 1]);
            if (isolated) { mg[c] -= 10; eg[c] -= 15; }
            break;
        }
        case KNIGHT: mg[c] += v + PST_N[idx]; eg[c] += v + PST_N[idx]; break;
        case BISHOP: mg[c] += v + PST_B[idx]; eg[c] += v + PST_B[idx]; bishops[c]++; break;
        case ROOK: {
            mg[c] += v + PST_R[idx];
            eg[c] += v + PST_R[idx];
            int f = s & 7;
            if (!pawn_cnt[c][f]) {
                int b = pawn_cnt[c ^ 1][f] ? 10 : 22;
                mg[c] += b; eg[c] += b / 2;
            }
            break;
        }
        case QUEEN: mg[c] += v + PST_Q[idx]; eg[c] += v + PST_Q[idx]; break;
        case KING: {
            mg[c] += PST_K_MG[idx];
            eg[c] += PST_K_EG[idx];
            /* pawn shield */
            int f = s & 7, r = s >> 3;
            int rel = c == WHITE ? r : 7 - r;
            if (rel <= 1) {
                int dir = c == WHITE ? 8 : -8, shield = 0;
                for (int df = -1; df <= 1; df++) {
                    int nf = f + df;
                    if (nf < 0 || nf > 7) continue;
                    int s1 = s + dir + df, s2 = s + 2 * dir + df;
                    int8_t own = c == WHITE ? PAWN : -PAWN;
                    if (s1 >= 0 && s1 < 64 && p->sq[s1] == own) shield += 12;
                    else if (s2 >= 0 && s2 < 64 && p->sq[s2] == own) shield += 6;
                }
                mg[c] += shield;
            }
            break;
        }
        }
    }
    for (int c = 0; c < 2; c++) {
        for (int f = 0; f < 8; f++)
            if (pawn_cnt[c][f] > 1) { mg[c] -= 12 * (pawn_cnt[c][f] - 1); eg[c] -= 20 * (pawn_cnt[c][f] - 1); }
        if (bishops[c] >= 2) { mg[c] += 30; eg[c] += 45; }
    }
    if (phase > 24) phase = 24;

    int mgs = mg[WHITE] - mg[BLACK];
    int egs = eg[WHITE] - eg[BLACK];

    /* mop-up: drive the lone king to the edge when clearly winning */
    if (phase <= 8) {
        int mw = material(p, WHITE), mb = material(p, BLACK);
        int diff = mw - mb;
        if (diff > 300 || diff < -300) {
            int strong = diff > 0 ? WHITE : BLACK, weak = strong ^ 1;
            int ks = p->king[strong], kw = p->king[weak];
            int kd = abs((ks & 7) - (kw & 7)) + abs((ks >> 3) - (kw >> 3));
            int bonus = 10 * center_dist(kw) + 4 * (14 - kd);
            egs += strong == WHITE ? bonus : -bonus;
        }
    }

    int score = (mgs * phase + egs * (24 - phase)) / 24;
    score += p->side == WHITE ? 10 : -10; /* tempo */
    return p->side == WHITE ? score : -score;
}

double win_percent(int score)
{
    double cp = score;
    if (score > MATE_BOUND) cp = 10000;
    else if (score < -MATE_BOUND) cp = -10000;
    if (cp > 2000) cp = 2000;
    if (cp < -2000) cp = -2000;
    return 50.0 + 50.0 * (2.0 / (1.0 + exp(-0.00368208 * cp)) - 1.0);
}

/* ---------------- transposition table ---------------- */

enum { TT_EXACT = 1, TT_LOWER = 2, TT_UPPER = 3 };
typedef struct { uint64_t key; Move move; int16_t score; int8_t depth; uint8_t flag; } TTEntry;
#define TT_BITS 20
#define TT_SIZE (1u << TT_BITS)
static TTEntry *tt;

static inline int score_to_tt(int s, int ply)
{
    if (s > MATE_BOUND) return s + ply;
    if (s < -MATE_BOUND) return s - ply;
    return s;
}
static inline int score_from_tt(int s, int ply)
{
    if (s > MATE_BOUND) return s - ply;
    if (s < -MATE_BOUND) return s + ply;
    return s;
}

/* ---------------- search ---------------- */

typedef struct {
    long nodes;
    long long deadline;
    bool stop;
    bool timed;
    int iter_depth;
    Move killers[MAX_PLY][2];
    int history[2][64][64];
    Move pv[MAX_PLY][MAX_PLY];
    int pvlen[MAX_PLY];
    uint64_t keys[1200];
    int nkeys;
    Move exclude_root;
} Search;

static Search S;

static long long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void engine_init(void)
{
    if (!tt) tt = calloc(TT_SIZE, sizeof(TTEntry));
    srand((unsigned)time(NULL));
}

void engine_new_game(void)
{
    if (tt) memset(tt, 0, TT_SIZE * sizeof(TTEntry));
    memset(S.history, 0, sizeof S.history);
}

static inline void check_time(void)
{
    if (S.timed && (S.nodes & 1023) == 0 && S.iter_depth > 1 && now_ms() >= S.deadline) S.stop = true;
}

static bool is_repetition(const Pos *p)
{
    int lim = S.nkeys - 1 - p->halfmove;
    if (lim < 0) lim = 0;
    for (int i = S.nkeys - 3; i >= lim; i -= 2)
        if (S.keys[i] == p->key) return true;
    return false;
}

static void score_moves(const Pos *p, const MoveList *l, int *sc, Move ttm, int ply)
{
    for (int i = 0; i < l->n; i++) {
        Move m = l->m[i];
        int fl = MV_FLAGS(m);
        if (m == ttm) { sc[i] = 10000000; continue; }
        if (fl & (F_CAP | F_PROMO)) {
            int victim = (fl & F_EP) ? PAWN : piece_type(p->sq[MV_TO(m)]);
            int attacker = piece_type(p->sq[MV_FROM(m)]);
            sc[i] = 1000000 + PIECE_VALUE[victim] * 10 - attacker + ((fl & F_PROMO) ? PIECE_VALUE[MV_PROMO(m)] * 10 : 0);
            continue;
        }
        if (ply < MAX_PLY && m == S.killers[ply][0]) { sc[i] = 900000; continue; }
        if (ply < MAX_PLY && m == S.killers[ply][1]) { sc[i] = 800000; continue; }
        sc[i] = S.history[p->side][MV_FROM(m)][MV_TO(m)];
    }
}

static inline Move pick_next(MoveList *l, int *sc, int i)
{
    int best = i;
    for (int j = i + 1; j < l->n; j++)
        if (sc[j] > sc[best]) best = j;
    if (best != i) {
        Move tm = l->m[i]; l->m[i] = l->m[best]; l->m[best] = tm;
        int ts = sc[i]; sc[i] = sc[best]; sc[best] = ts;
    }
    return l->m[i];
}

static int quiesce(const Pos *p, int alpha, int beta, int ply)
{
    S.nodes++;
    check_time();
    if (S.stop) return 0;
    int stand = evaluate(p);
    if (ply >= MAX_PLY - 1) return stand;
    if (stand >= beta) return stand;
    if (stand > alpha) alpha = stand;

    MoveList l;
    int sc[MAX_MOVES];
    gen_pseudo(p, &l, true);
    score_moves(p, &l, sc, MOVE_NONE, MAX_PLY);
    for (int i = 0; i < l.n; i++) {
        Move m = pick_next(&l, sc, i);
        int fl = MV_FLAGS(m);
        if (!(fl & F_PROMO)) {
            int victim = (fl & F_EP) ? PAWN : piece_type(p->sq[MV_TO(m)]);
            if (stand + PIECE_VALUE[victim] + 200 < alpha) continue; /* delta pruning */
        }
        Pos n = *p;
        if (!make_move(&n, m)) continue;
        int s = -quiesce(&n, -beta, -alpha, ply + 1);
        if (S.stop) return 0;
        if (s > alpha) {
            alpha = s;
            if (s >= beta) return s;
        }
    }
    return alpha;
}

static int search(const Pos *p, int depth, int alpha, int beta, int ply, bool null_ok)
{
    S.pvlen[ply] = 0;
    check_time();
    if (S.stop) return 0;

    if (ply > 0) {
        if (p->halfmove >= 100 || is_repetition(p) || insufficient_material(p)) return 0;
        if (alpha < -MATE + ply) alpha = -MATE + ply;
        if (beta > MATE - ply - 1) beta = MATE - ply - 1;
        if (alpha >= beta) return alpha;
    }
    if (ply >= MAX_PLY - 2) return evaluate(p);

    bool incheck = in_check(p, p->side);
    if (incheck) depth++;
    if (depth <= 0) return quiesce(p, alpha, beta, ply);
    S.nodes++;

    bool pvnode = beta - alpha > 1;
    Move ttm = MOVE_NONE;
    TTEntry *e = &tt[p->key & (TT_SIZE - 1)];
    if (e->key == p->key) {
        ttm = e->move;
        if (ply > 0 && e->depth >= depth && !pvnode) {
            int s = score_from_tt(e->score, ply);
            if (e->flag == TT_EXACT) return s;
            if (e->flag == TT_LOWER && s >= beta) return s;
            if (e->flag == TT_UPPER && s <= alpha) return s;
        }
    }

    if (null_ok && !incheck && !pvnode && depth >= 3 && ply > 0 &&
        has_nonpawn_material(p, p->side) && evaluate(p) >= beta) {
        Pos n = *p;
        make_null(&n);
        S.keys[S.nkeys++] = n.key;
        int s = -search(&n, depth - 3, -beta, -beta + 1, ply + 1, false);
        S.nkeys--;
        if (S.stop) return 0;
        if (s >= beta) return s > MATE_BOUND ? beta : s;
    }

    MoveList l;
    int sc[MAX_MOVES];
    gen_pseudo(p, &l, false);
    score_moves(p, &l, sc, ttm, ply);

    int best = -INF_SCORE, legal = 0, orig_alpha = alpha;
    Move bestm = MOVE_NONE;
    for (int i = 0; i < l.n; i++) {
        Move m = pick_next(&l, sc, i);
        if (ply == 0 && m == S.exclude_root) continue;
        Pos n = *p;
        if (!make_move(&n, m)) continue;
        legal++;
        bool quiet = !(MV_FLAGS(m) & (F_CAP | F_PROMO));
        S.keys[S.nkeys++] = n.key;
        int s;
        if (legal == 1) {
            s = -search(&n, depth - 1, -beta, -alpha, ply + 1, true);
        } else {
            int r = 0;
            if (depth >= 3 && legal > 3 && quiet && !incheck && !in_check(&n, n.side))
                r = 1 + (legal > 10) + (depth > 6);
            s = -search(&n, depth - 1 - r, -alpha - 1, -alpha, ply + 1, true);
            if (s > alpha && r) s = -search(&n, depth - 1, -alpha - 1, -alpha, ply + 1, true);
            if (s > alpha && s < beta) s = -search(&n, depth - 1, -beta, -alpha, ply + 1, true);
        }
        S.nkeys--;
        if (S.stop) return 0;
        if (s > best) {
            best = s;
            bestm = m;
            if (s > alpha) {
                alpha = s;
                S.pv[ply][0] = m;
                int cl = S.pvlen[ply + 1];
                if (cl > MAX_PLY - ply - 2) cl = MAX_PLY - ply - 2;
                memcpy(&S.pv[ply][1], &S.pv[ply + 1][0], (size_t)cl * sizeof(Move));
                S.pvlen[ply] = cl + 1;
                if (s >= beta) {
                    if (quiet) {
                        if (S.killers[ply][0] != m) { S.killers[ply][1] = S.killers[ply][0]; S.killers[ply][0] = m; }
                        S.history[p->side][MV_FROM(m)][MV_TO(m)] += depth * depth;
                        if (S.history[p->side][MV_FROM(m)][MV_TO(m)] > 400000)
                            for (int a = 0; a < 64; a++) for (int b = 0; b < 64; b++) S.history[p->side][a][b] /= 2;
                    }
                    break;
                }
            }
        }
    }
    if (legal == 0) return (ply == 0 && S.exclude_root) ? -INF_SCORE : (incheck ? -MATE + ply : 0);

    if (!(ply == 0 && S.exclude_root)) {
        e->key = p->key;
        e->move = bestm;
        e->score = (int16_t)score_to_tt(best, ply);
        e->depth = (int8_t)depth;
        e->flag = best >= beta ? TT_LOWER : (best > orig_alpha ? TT_EXACT : TT_UPPER);
    }
    return best;
}

static void setup_search(const Pos *p, const uint64_t *hist, int nhist, int max_ms)
{
    S.nodes = 0;
    S.stop = false;
    S.timed = max_ms > 0;
    S.deadline = now_ms() + max_ms;
    S.exclude_root = MOVE_NONE;
    memset(S.killers, 0, sizeof S.killers);
    S.nkeys = 0;
    if (hist && nhist > 0) {
        int start = nhist > 1000 ? nhist - 1000 : 0;
        for (int i = start; i < nhist; i++) S.keys[S.nkeys++] = hist[i];
    }
    if (S.nkeys == 0 || S.keys[S.nkeys - 1] != p->key) S.keys[S.nkeys++] = p->key;
}

static void run_id(const Pos *p, int max_depth, int max_ms, Move exclude, Move *best, int *score,
                   Move *pv, int *pvlen, int *depth_out)
{
    long long start = now_ms();
    S.exclude_root = exclude;
    S.stop = false;
    S.deadline = start + max_ms;
    *best = MOVE_NONE;
    *score = 0;
    *pvlen = 0;
    *depth_out = 0;
    for (int d = 1; d <= max_depth; d++) {
        S.iter_depth = d;
        int s = search(p, d, -INF_SCORE, INF_SCORE, 0, false);
        if (S.stop) break;
        *score = s;
        *depth_out = d;
        if (S.pvlen[0] > 0) {
            *best = S.pv[0][0];
            *pvlen = S.pvlen[0];
            memcpy(pv, S.pv[0], (size_t)S.pvlen[0] * sizeof(Move));
        }
        if (s == -INF_SCORE) break;
        if (score_is_mate(s) && d >= 2 * mate_in_moves(s < 0 ? -s : s) + 2) break;
        if (S.timed && now_ms() - start > max_ms / 2) break;
    }
    S.exclude_root = MOVE_NONE;
}

void engine_analyze(const Pos *p, const uint64_t *hist, int nhist, int max_ms, int max_depth,
                    bool multipv, Analysis *out)
{
    memset(out, 0, sizeof *out);
    MoveList l;
    gen_legal(p, &l);
    out->nlegal = l.n;
    if (l.n == 0) {
        out->score = in_check(p, p->side) ? -MATE : 0;
        return;
    }
    if (max_depth <= 0 || max_depth > MAX_PLY - 4) max_depth = MAX_PLY - 4;
    setup_search(p, hist, nhist, max_ms);
    int main_ms = multipv && l.n > 1 ? max_ms * 2 / 3 : max_ms;
    run_id(p, max_depth, main_ms, MOVE_NONE, &out->best, &out->score, out->pv, &out->pvlen, &out->depth);
    if (out->best == MOVE_NONE) out->best = l.m[0];
    out->nodes = S.nodes;
    if (multipv && l.n > 1) {
        Move pv2[MAX_PLY];
        int pvlen2, d2;
        int lim = out->depth > 0 ? out->depth : max_depth;
        S.timed = true;
        run_id(p, lim, max_ms - main_ms + 50, out->best, &out->second, &out->second_score, pv2, &pvlen2, &d2);
        if (out->second == MOVE_NONE) {
            for (int i = 0; i < l.n; i++)
                if (l.m[i] != out->best) { out->second = l.m[i]; out->second_score = -MATE; break; }
        }
        out->nodes = S.nodes;
    } else {
        out->second = MOVE_NONE;
    }
}

/* ---------------- bots ---------------- */

typedef struct { int depth; int ms; int sigma; int random_pct; int book_pct; } LevelCfg;
static const LevelCfg LEVEL_CFG[NUM_LEVELS] = {
    { 1,    0, 320, 25,  20 },
    { 1,    0, 200, 12,  40 },
    { 2,    0, 130,  6,  60 },
    { 2,    0,  80,  3,  70 },
    { 3,    0,  50,  1,  80 },
    { 4,    0,  32,  0,  85 },
    { 64, 250,  16,  0,  90 },
    { 64, 500,   8,  0,  95 },
    { 64, 1000,  3,  0, 100 },
    { 64, 2000,  0,  0, 100 },
};

static double gauss(void)
{
    double u1 = (rand() + 1.0) / ((double)RAND_MAX + 2.0);
    double u2 = (rand() + 1.0) / ((double)RAND_MAX + 2.0);
    return sqrt(-2.0 * log(u1)) * cos(6.283185307179586 * u2);
}

Move engine_bot_move(const Pos *p, const uint64_t *hist, int nhist, int level)
{
    if (level < 1) level = 1;
    if (level > NUM_LEVELS) level = NUM_LEVELS;
    const LevelCfg *cfg = &LEVEL_CFG[level - 1];
    MoveList l;
    gen_legal(p, &l);
    if (l.n == 0) return MOVE_NONE;
    if (l.n == 1) return l.m[0];

    if (hist && rand() % 100 < cfg->book_pct) {
        Move bm = book_pick(p, hist, nhist);
        if (bm != MOVE_NONE && move_is_legal(p, bm)) return bm;
    }

    if (cfg->ms > 0) {
        Analysis a;
        engine_analyze(p, hist, nhist, cfg->ms, cfg->depth, cfg->sigma > 0, &a);
        if (cfg->sigma > 0 && a.second != MOVE_NONE) {
            /* occasionally prefer the second line when it's close */
            double s1 = a.score + gauss() * cfg->sigma;
            double s2 = a.second_score + gauss() * cfg->sigma;
            if (s2 > s1) return a.second;
        }
        return a.best;
    }

    if (rand() % 100 < cfg->random_pct) return l.m[rand() % l.n];

    /* score every root move with a shallow search, then add noise */
    setup_search(p, hist, nhist, 0);
    S.iter_depth = 1;
    double best = -1e18;
    Move bm = l.m[0];
    for (int i = 0; i < l.n; i++) {
        Pos n = *p;
        make_move(&n, l.m[i]);
        S.keys[S.nkeys++] = n.key;
        int s = -search(&n, cfg->depth - 1, -INF_SCORE, INF_SCORE, 1, true);
        S.nkeys--;
        double noisy = s + gauss() * cfg->sigma;
        /* weak bots still don't miss mate-in-one */
        if (s > MATE_BOUND) noisy += 5000;
        if (noisy > best) { best = noisy; bm = l.m[i]; }
    }
    return bm;
}
