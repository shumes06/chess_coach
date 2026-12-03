/* game.c - game record, analysis cache, PGN import/export */
#include "game.h"
#include "book.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

extern const char *CLASS_NAMES[CL_COUNT];

void game_init(Game *g, const Pos *start)
{
    memset(g, 0, sizeof *g);
    g->pos[0] = *start;
    g->keys[0] = start->key;
    strcpy(g->white, "?");
    strcpy(g->black, "?");
    strcpy(g->result, "*");
    g->human = WHITE;
    g->level = 5;
}

const Pos *game_cur(const Game *g) { return &g->pos[g->nply]; }

bool game_push(Game *g, Move m)
{
    if (g->nply >= MAX_GAME_PLY) return false;
    const Pos *p = &g->pos[g->nply];
    if (!move_is_legal(p, m)) return false;
    move_to_san(p, m, g->san[g->nply]);
    g->moves[g->nply] = m;
    g->pos[g->nply + 1] = *p;
    make_move(&g->pos[g->nply + 1], m);
    g->nply++;
    g->keys[g->nply] = g->pos[g->nply].key;
    g->an_ms[g->nply] = 0;
    memset(&g->rev[g->nply - 1], 0, sizeof(MoveReview));
    const char *nm = book_name_for(&g->pos[g->nply]);
    if (nm) snprintf(g->opening, sizeof g->opening, "%s", nm);
    return true;
}

void game_pop(Game *g)
{
    if (g->nply == 0) return;
    g->nply--;
    memset(&g->rev[g->nply], 0, sizeof(MoveReview));
    /* recompute opening name */
    g->opening[0] = 0;
    for (int i = 1; i <= g->nply; i++) {
        const char *nm = book_name_for(&g->pos[i]);
        if (nm) snprintf(g->opening, sizeof g->opening, "%s", nm);
    }
}

GameStatus game_status(const Game *g)
{
    const Pos *p = game_cur(g);
    MoveList l;
    gen_legal(p, &l);
    if (l.n == 0) return in_check(p, p->side) ? ST_CHECKMATE : ST_STALEMATE;
    if (p->halfmove >= 100) return ST_DRAW_50;
    if (insufficient_material(p)) return ST_DRAW_MATERIAL;
    int reps = 1;
    for (int i = g->nply - 2; i >= 0 && i >= g->nply - p->halfmove; i -= 2)
        if (g->keys[i] == p->key) reps++;
    if (reps >= 3) return ST_DRAW_REP;
    return ST_ONGOING;
}

const char *game_status_text(GameStatus st, int stm)
{
    switch (st) {
    case ST_CHECKMATE: return stm == WHITE ? "Checkmate - Black wins" : "Checkmate - White wins";
    case ST_STALEMATE: return "Stalemate - draw";
    case ST_DRAW_50: return "Draw by the 50-move rule";
    case ST_DRAW_REP: return "Draw by threefold repetition";
    case ST_DRAW_MATERIAL: return "Draw - insufficient material";
    default: return "In progress";
    }
}

void game_set_result(Game *g)
{
    GameStatus st = game_status(g);
    const Pos *p = game_cur(g);
    if (st == ST_CHECKMATE) strcpy(g->result, p->side == WHITE ? "0-1" : "1-0");
    else if (st != ST_ONGOING) strcpy(g->result, "1/2-1/2");
}

void game_analyze_pos(Game *g, int idx, int ms)
{
    if (idx < 0 || idx > g->nply) return;
    if (g->an_ms[idx] >= ms) return;
    engine_analyze(&g->pos[idx], g->keys, idx + 1, ms, 0, true, &g->an[idx]);
    g->an_ms[idx] = ms;
}

void game_pv_text(const Pos *p, const Move *pv, int n, int maxn, char *out, size_t cap)
{
    Pos c = *p;
    size_t L = 0;
    out[0] = 0;
    for (int i = 0; i < n && i < maxn; i++) {
        if (!move_is_legal(&c, pv[i])) break;
        char san[16];
        move_to_san(&c, pv[i], san);
        char num[16] = "";
        if (c.side == WHITE) snprintf(num, sizeof num, "%d.", c.fullmove);
        else if (i == 0) snprintf(num, sizeof num, "%d...", c.fullmove);
        int w = snprintf(out + L, cap - L, "%s%s%s", L ? " " : "", num, san);
        if (w < 0 || (size_t)w >= cap - L) break;
        L += (size_t)w;
        make_move(&c, pv[i]);
    }
}

bool game_save_pgn(const Game *g, const char *path, bool with_comments)
{
    FILE *f = fopen(path, "w");
    if (!f) return false;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    char date[16];
    strftime(date, sizeof date, "%Y.%m.%d", tm);
    fprintf(f, "[Event \"Chess_coach training game\"]\n[Site \"Terminal\"]\n[Date \"%s\"]\n", date);
    fprintf(f, "[White \"%s\"]\n[Black \"%s\"]\n[Result \"%s\"]\n", g->white, g->black, g->result);
    if (g->opening[0]) fprintf(f, "[Opening \"%s\"]\n", g->opening);
    Pos sp;
    pos_startpos(&sp);
    if (g->pos[0].key != sp.key) {
        char fen[128];
        pos_to_fen(&g->pos[0], fen);
        fprintf(f, "[SetUp \"1\"]\n[FEN \"%s\"]\n", fen);
    }
    fprintf(f, "\n");
    int col = 0;
    for (int i = 0; i < g->nply; i++) {
        char tok[128];
        const Pos *p = &g->pos[i];
        int n = 0;
        if (p->side == WHITE) n = snprintf(tok, sizeof tok, "%d. %s", p->fullmove, g->san[i]);
        else if (i == 0) n = snprintf(tok, sizeof tok, "%d... %s", p->fullmove, g->san[i]);
        else n = snprintf(tok, sizeof tok, "%s", g->san[i]);
        if (with_comments && g->rev[i].done && g->rev[i].cls != CL_NONE)
            snprintf(tok + n, sizeof tok - (size_t)n, " {%s}", CLASS_NAMES[g->rev[i].cls]);
        int L = (int)strlen(tok);
        if (col + L + 1 > 79) { fprintf(f, "\n"); col = 0; }
        else if (col) { fprintf(f, " "); col++; }
        fprintf(f, "%s", tok);
        col += L;
    }
    fprintf(f, "%s%s\n", col ? " " : "", g->result);
    fclose(f);
    return true;
}

bool game_load_pgn(Game *g, const char *path, char *err, size_t errsz)
{
    FILE *f = fopen(path, "r");
    if (!f) { snprintf(err, errsz, "Can't open %s", path); return false; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); snprintf(err, errsz, "PGN file is empty or too large"); return false; }
    char *buf = malloc((size_t)sz + 1);
    size_t rd = fread(buf, 1, (size_t)sz, f);
    buf[rd] = 0;
    fclose(f);

    char white[48] = "?", black[48] = "?", result[8] = "*", fen[128] = "";
    /* tags */
    char *c = buf;
    char *movetext = buf;
    bool seen_moves = false;
    while (*c) {
        while (*c == ' ' || *c == '\t' || *c == '\r' || *c == '\n') c++;
        if (*c == '[') {
            char tag[32], val[128];
            if (sscanf(c, "[%31s \"%127[^\"]\"]", tag, val) == 2) {
                if (!strcmp(tag, "White")) snprintf(white, sizeof white, "%s", val);
                else if (!strcmp(tag, "Black")) snprintf(black, sizeof black, "%s", val);
                else if (!strcmp(tag, "Result")) snprintf(result, sizeof result, "%s", val);
                else if (!strcmp(tag, "FEN")) snprintf(fen, sizeof fen, "%s", val);
            }
            while (*c && *c != '\n') c++;
        } else {
            movetext = c;
            seen_moves = true;
            break;
        }
    }
    Pos start;
    if (fen[0]) {
        if (!pos_from_fen(&start, fen)) { free(buf); snprintf(err, errsz, "Bad FEN tag"); return false; }
    } else pos_startpos(&start);
    game_init(g, &start);
    g->human = -1;
    snprintf(g->white, sizeof g->white, "%s", white);
    snprintf(g->black, sizeof g->black, "%s", black);
    if (!seen_moves) { free(buf); snprintf(err, errsz, "No moves found"); return false; }

    /* strip comments and variations, then tokenize */
    int depth_paren = 0;
    char *o = movetext;
    for (char *s = movetext; *s; s++) {
        if (*s == '{') { while (*s && *s != '}') s++; if (!*s) break; *o++ = ' '; continue; }
        if (*s == ';') { while (*s && *s != '\n') s++; if (!*s) break; continue; }
        if (*s == '(') { depth_paren++; continue; }
        if (*s == ')') { if (depth_paren) depth_paren--; continue; }
        if (depth_paren) continue;
        if (*s == '[') break; /* next game */
        *o++ = *s;
    }
    *o = 0;
    for (char *tok = strtok(movetext, " \t\r\n"); tok; tok = strtok(NULL, " \t\r\n")) {
        if (tok[0] == '$') continue;
        if (!strcmp(tok, "1-0") || !strcmp(tok, "0-1") || !strcmp(tok, "1/2-1/2") || !strcmp(tok, "*")) break;
        /* strip move numbers like "12." or "12..." possibly glued to the move */
        char *m = tok;
        while (isdigit((unsigned char)*m)) m++;
        while (*m == '.') m++;
        if (!*m) continue;
        if (m == tok && isdigit((unsigned char)tok[0])) continue;
        Move mv = parse_move(game_cur(g), m);
        if (mv == MOVE_NONE) {
            snprintf(err, errsz, "Illegal or unreadable move '%s' at ply %d", m, g->nply + 1);
            free(buf);
            return g->nply > 0; /* keep what we have */
        }
        game_push(g, mv);
    }
    snprintf(g->result, sizeof g->result, "%s", result);
    free(buf);
    if (g->nply == 0) { snprintf(err, errsz, "No moves found"); return false; }
    err[0] = 0;
    return true;
}
