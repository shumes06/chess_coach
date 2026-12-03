/* main.c - Chess_coach: a terminal chess trainer with Coach Biscuit */
#include "chess.h"
#include "engine.h"
#include "book.h"
#include "game.h"
#include "coach.h"
#include "llm.h"
#include "ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <time.h>
#include <unistd.h>
#include <limits.h>
#include <libgen.h>

static Game G;
static char helper_path[PATH_MAX] = "";
static char llm_status[256] = "not started";
static bool llm_wanted = true;
static char llm_prefer[16] = "auto";
static char ollama_model_pref[128] = "";

/* ------------------------------------------------------------------ */

static bool read_line(char *buf, size_t n)
{
    fflush(stdout);
    if (!fgets(buf, (int)n, stdin)) return false;
    size_t L = strlen(buf);
    while (L && (buf[L - 1] == '\n' || buf[L - 1] == '\r' || buf[L - 1] == ' ')) buf[--L] = 0;
    char *s = buf;
    while (*s == ' ' || *s == '\t') s++;
    if (s != buf) memmove(buf, s, strlen(s) + 1);
    return true;
}

static void must_read(char *buf, size_t n)
{
    if (!read_line(buf, n)) {
        printf("\n%sBye!%s\n", C_DIM(), C_RESET());
        llm_stop();
        exit(0);
    }
}

static int eval_white_of(const Game *g, int idx, bool *have)
{
    *have = g->an_ms[idx] > 0;
    if (!*have) return 0;
    int s = g->an[idx].score;
    return g->pos[idx].side == WHITE ? s : -s;
}

static void find_helper(const char *argv0)
{
    const char *env = getenv("CHESS_COACH_LLM");
    if (env && access(env, X_OK) == 0) { snprintf(helper_path, sizeof helper_path, "%s", env); return; }
    char exe[PATH_MAX];
    if (realpath(argv0, exe)) {
        char *d = dirname(exe);
        snprintf(helper_path, sizeof helper_path, "%s/chess_coach_llm", d);
        if (access(helper_path, X_OK) == 0) return;
    }
    if (access("./chess_coach_llm", X_OK) == 0) { snprintf(helper_path, sizeof helper_path, "./chess_coach_llm"); return; }
    helper_path[0] = 0;
}

static void start_llm(void)
{
    if (!llm_wanted) { snprintf(llm_status, sizeof llm_status, "off (--no-llm)"); COACH.use_llm = false; return; }
    char instr[2048];
    coach_llm_instructions(instr, sizeof instr);
    printf(" %sWaking up the coach's brain...%s", C_DIM(), C_RESET());
    fflush(stdout);
    LlmConfig cfg = { llm_prefer, helper_path[0] ? helper_path : NULL,
                      ollama_model_pref[0] ? ollama_model_pref : NULL, instr };
    bool ok = llm_start(&cfg, llm_status, sizeof llm_status);
    COACH.use_llm = ok;
    printf("\r%60s\r", "");
}

static void save_pgn_dialog(const Game *g, CoachMsg *msg)
{
    char path[256];
    time_t t = time(NULL);
    strftime(path, sizeof path, "chess_coach_%Y%m%d_%H%M%S.pgn", localtime(&t));
    if (game_save_pgn(g, path, true)) {
        snprintf(msg->quip, sizeof msg->quip, "Saved! I filed it neatly. Then I sat on it.");
        snprintf(msg->facts, sizeof msg->facts, "Wrote %s", path);
    } else {
        snprintf(msg->quip, sizeof msg->quip, "I couldn't save the file. My paws are too soft for disk I/O.");
        msg->facts[0] = 0;
    }
    msg->cls = CL_NONE;
    msg->tip[0] = 0;
}

static const char *HELP_TEXT =
    "Moves: e4, Nf3, exd5, O-O, e7e8q (SAN or coordinates). "
    "Commands: hint (again for more), best, undo, ask <question>, threats, eval, flip, theme, "
    "save, fen, review (analyse so far), resign, menu.";

/* ------------------------------------------------------------------ */
/* review / analysis mode                                              */
/* ------------------------------------------------------------------ */

static CoachMsg review_cache[MAX_GAME_PLY];
static bool review_cached[MAX_GAME_PLY];

static bool is_key_moment(const Game *g, int i, int student)
{
    if (!g->rev[i].done) return false;
    if (student >= 0 && g->pos[i].side != student) return g->rev[i].cls == CL_BLUNDER;
    MoveClass c = g->rev[i].cls;
    return c == CL_BLUNDER || c == CL_MISTAKE || c == CL_MISS || c == CL_BRILLIANT || c == CL_GREAT;
}

static void show_summary(Game *g, int student)
{
    double accw, accb;
    int cw[CL_COUNT], cb[CL_COUNT];
    coach_game_stats(g, WHITE, &accw, cw);
    coach_game_stats(g, BLACK, &accb, cb);
    CoachMsg sm;
    coach_review_summary(g, student >= 0 ? student : WHITE, &sm);
    ui_clear();
    printf(" %s%sGame Review%s   %s vs %s   %s%s%s\n\n", C_BOLD(), C_FG(215), C_RESET(), g->white, g->black,
           C_DIM(), g->opening[0] ? g->opening : "", C_RESET());
    printf("   %s /\\_/\\ %s  %s\n", C_FG(208), C_RESET(), coach_name());
    printf("   %s( ^.^ )%s ", C_FG(208), C_RESET());
    printf("%s%s%s\n", C_DIM(), sm.from_llm ? llm_label() : "", C_RESET());
    printf("   %s > ^ < %s\n", C_FG(208), C_RESET());
    ui_print_wrapped(sm.quip, 70, "   ");
    printf("\n");
    printf("   %-14s %10s %10s\n", "", "White", "Black");
    printf("   %-14s %9.1f%% %9.1f%%\n", "Accuracy", accw, accb);
    printf("   %-14s %10d %10d\n", "Game rating~", coach_estimated_rating(accw), coach_estimated_rating(accb));
    printf("   %s\n", "------------------------------------");
    static const MoveClass order[] = { CL_BRILLIANT, CL_GREAT, CL_BEST, CL_EXCELLENT, CL_GOOD, CL_BOOK,
                                       CL_INACCURACY, CL_MISTAKE, CL_MISS, CL_BLUNDER };
    for (size_t k = 0; k < sizeof order / sizeof order[0]; k++) {
        MoveClass c = order[k];
        printf("   %s%-3s %-10s%s %10d %10d\n", ui_class_color(c), CLASS_SYMBOL[c], CLASS_NAMES[c], C_RESET(), cw[c], cb[c]);
    }
    printf("\n   %sKey moments%s\n", C_BOLD(), C_RESET());
    int shown = 0;
    for (int i = 0; i < g->nply && shown < 8; i++) {
        if (!is_key_moment(g, i, student)) continue;
        const Pos *p = &g->pos[i];
        MoveClass c = g->rev[i].cls;
        printf("   %3d%s %-8s %s%-10s%s", p->fullmove, p->side == WHITE ? "." : "...", g->san[i],
               ui_class_color(c), CLASS_NAMES[c], C_RESET());
        if (c >= CL_INACCURACY && g->rev[i].best_san[0]) printf("  best was %s", g->rev[i].best_san);
        printf("\n");
        shown++;
    }
    if (!shown) printf("   None! A smooth game.\n");
    printf("\n   %sEnter%s step through   %sk%s jump to key moments   %sq%s back\n > ",
           C_BOLD(), C_RESET(), C_BOLD(), C_RESET(), C_BOLD(), C_RESET());
}

static void retry_moment(Game *g, int idx, int student, CoachMsg *msg)
{
    /* idx = ply index of the move to improve on */
    const Pos *b = &g->pos[idx];
    game_analyze_pos(g, idx, COACH.analysis_ms * 2);
    const Analysis *ab = &g->an[idx];
    char buf[256];
    for (int attempt = 1; attempt <= 3; attempt++) {
        UiView v = { 0 };
        v.g = g;
        v.ply = idx;
        v.flip = student == BLACK;
        v.hl_from = v.hl_to = v.alt_from = v.alt_to = -1;
        v.have_eval = false;
        char header[160];
        snprintf(header, sizeof header, "Retry: find a better move than %s  (attempt %d/3)", g->san[idx], attempt);
        v.header = header;
        CoachMsg m = { 0 };
        snprintf(m.quip, sizeof m.quip, attempt == 1 ? "Let's try that again. You played %s here. Can you find something stronger?" :
                 "Not quite. Have another look - check every capture and every check.", g->san[idx]);
        if (attempt == 3 && ab->best) {
            int f = MV_FROM(ab->best);
            char sq[3];
            sq_name(f, sq);
            snprintf(m.facts, sizeof m.facts, "Hint: it's your %s on %s.", piece_name(piece_type(b->sq[f])), sq);
            v.hl_from = f;
        }
        m.mood = MOOD_THINK;
        v.msg = &m;
        v.review_mode = true;
        v.status = "Type a move, or 'skip'.";
        ui_render(&v);
        printf(" > ");
        must_read(buf, sizeof buf);
        if (!strcasecmp(buf, "skip") || !strcasecmp(buf, "q") || !buf[0]) break;
        Move mv = parse_move(b, buf);
        if (!mv) { attempt--; continue; }
        if (mv == ab->best) {
            snprintf(msg->quip, sizeof msg->quip, "Yes! That's the move. See, you had it in you all along.");
            move_to_san(b, mv, buf);
            snprintf(msg->facts, sizeof msg->facts, "%s is the engine's top choice. Line: %s", buf, g->rev[idx].pv_text);
            msg->mood = MOOD_EXCITED;
            msg->cls = CL_BEST;
            msg->tip[0] = 0;
            return;
        }
        Pos a = *b;
        make_move(&a, mv);
        Analysis aa;
        engine_analyze(&a, NULL, 0, COACH.analysis_ms, 0, false, &aa);
        double loss = win_percent(ab->score) - win_percent(-aa.score);
        if (loss <= 4) {
            snprintf(msg->quip, sizeof msg->quip, "Very good! That works just as well. Purr.");
            move_to_san(b, mv, buf);
            snprintf(msg->facts, sizeof msg->facts, "%s is about as strong as the top move, %s.", buf, g->rev[idx].best_san);
            msg->mood = MOOD_HAPPY;
            msg->cls = CL_EXCELLENT;
            msg->tip[0] = 0;
            return;
        }
        if (loss + 3 < g->rev[idx].loss && attempt == 3) {
            snprintf(msg->quip, sizeof msg->quip, "Better than the game, but not the best.");
            break;
        }
    }
    snprintf(msg->quip, sizeof msg->quip, "Here's the idea I was hoping you'd find.");
    snprintf(msg->facts, sizeof msg->facts, "Best was %s. Line: %s", g->rev[idx].best_san, g->rev[idx].pv_text);
    msg->mood = MOOD_NEUTRAL;
    msg->cls = CL_NONE;
    msg->tip[0] = 0;
}

static void review_game(Game *g, int student)
{
    if (g->nply == 0) return;
    int ms = COACH.analysis_ms < 400 ? 400 : COACH.analysis_ms;
    ui_clear();
    printf("\n  %s /\\_/\\   %s%s is reviewing the game...\n  %s( o.- )%s  This takes about %d seconds.\n  %s > ^ < %s\n\n",
           C_FG(208), C_RESET(), coach_name(), C_FG(208), C_RESET(), (g->nply + 1) * ms * 2 / 1000 / 2 + 1, C_FG(208), C_RESET());
    for (int i = 0; i < g->nply; i++) {
        ui_progress("Analysing", i, g->nply);
        if (!g->rev[i].done || g->an_ms[i] < ms || g->an_ms[i + 1] < ms) coach_review_ply(g, i, ms);
    }
    ui_progress("Analysing", g->nply, g->nply);
    memset(review_cached, 0, sizeof review_cached);

    char buf[256];
    show_summary(g, student);
    must_read(buf, sizeof buf);
    if (!strcasecmp(buf, "q")) return;

    int cur = 1; /* position index shown: after move cur-1 */
    if (!strcasecmp(buf, "k")) {
        for (int i = 0; i < g->nply; i++) if (is_key_moment(g, i, student)) { cur = i + 1; break; }
    }
    CoachMsg extra = { 0 };
    bool use_extra = false;
    bool show_best = false;
    for (;;) {
        if (cur < 0) cur = 0;
        if (cur > g->nply) cur = g->nply;
        UiView v = { 0 };
        v.g = g;
        v.ply = cur;
        v.flip = student == BLACK;
        v.hl_from = v.hl_to = v.alt_from = v.alt_to = -1;
        v.have_eval = true;
        v.eval_white = eval_white_of(g, cur, &v.have_eval);
        v.review_mode = true;
        char header[200], tag[64];
        snprintf(header, sizeof header, "Review  %s vs %s  %s", g->white, g->black, g->opening);
        v.header = header;
        CoachMsg m = { 0 };
        if (cur > 0) {
            int i = cur - 1;
            const MoveReview *r = &g->rev[i];
            bool stud = student < 0 || g->pos[i].side == student;
            if (!review_cached[i]) {
                coach_on_move(g, i, stud, &review_cache[i]);
                if (!stud) {
                    /* in review, explain the opponent's move too */
                    char f[400];
                    snprintf(f, sizeof f, "%s", review_cache[i].facts);
                    if (r->cls >= CL_INACCURACY && r->best_san[0])
                        snprintf(review_cache[i].facts, sizeof review_cache[i].facts, "%s Their best was %s.", f, r->best_san);
                }
                review_cached[i] = true;
            }
            m = review_cache[i];
            m.cls = r->cls;
            snprintf(tag, sizeof tag, "%d%s %s", g->pos[i].fullmove, g->pos[i].side == WHITE ? "." : "...", g->san[i]);
            v.msg_tag = tag;
            if ((r->cls >= CL_INACCURACY || show_best) && g->an[i].best && !r->is_best) {
                v.alt_from = MV_FROM(g->an[i].best);
                v.alt_to = MV_TO(g->an[i].best);
            }
            if (show_best && r->pv_text[0]) {
                char f[400];
                snprintf(f, sizeof f, "%s", m.facts);
                snprintf(m.facts, sizeof m.facts, "%s Best line: %s", f, r->pv_text);
            }
        } else {
            snprintf(m.quip, sizeof m.quip, "Starting position. Press Enter to step forward.");
            m.mood = MOOD_NEUTRAL;
        }
        if (use_extra) { m = extra; use_extra = false; }
        v.msg = &m;
        v.status = "[Enter/n] next  [p] prev  [f/l] first/last  [k/K] next/prev key moment  [b] best line\n"
                   " [r] retry this move  [j N] jump to move N  [s] save annotated PGN  [y] summary  [q] quit";
        ui_render(&v);
        printf(" > ");
        must_read(buf, sizeof buf);
        show_best = false;
        if (!buf[0] || !strcasecmp(buf, "n")) cur++;
        else if (!strcasecmp(buf, "p")) cur--;
        else if (!strcasecmp(buf, "f")) cur = 0;
        else if (!strcasecmp(buf, "l")) cur = g->nply;
        else if (!strcmp(buf, "k")) {
            for (int i = cur; i < g->nply; i++) if (is_key_moment(g, i, student)) { cur = i + 1; break; }
        } else if (!strcmp(buf, "K")) {
            for (int i = cur - 2; i >= 0; i--) if (is_key_moment(g, i, student)) { cur = i + 1; break; }
        } else if (!strcasecmp(buf, "b")) show_best = true;
        else if (!strcasecmp(buf, "y")) { show_summary(g, student); must_read(buf, sizeof buf); }
        else if (!strcasecmp(buf, "s")) { save_pgn_dialog(g, &extra); use_extra = true; }
        else if (!strcasecmp(buf, "r")) {
            if (cur == 0) continue;
            int i = cur - 1;
            if (student >= 0 && g->pos[i].side != student) {
                snprintf(extra.quip, sizeof extra.quip, "That was your opponent's move. Step to one of yours to retry it.");
                extra.facts[0] = extra.tip[0] = 0;
                extra.cls = CL_NONE;
                use_extra = true;
                continue;
            }
            if (g->rev[i].cls < CL_INACCURACY) {
                memset(&extra, 0, sizeof extra);
                snprintf(extra.quip, sizeof extra.quip, "%s was already a %s move. Nothing to fix here!", g->san[i],
                         CLASS_NAMES[g->rev[i].cls]);
                snprintf(extra.facts, sizeof extra.facts, "Retry is for inaccuracies, mistakes and blunders. Press k to jump to the next key moment.");
                extra.mood = MOOD_SMUG;
                use_extra = true;
                continue;
            }
            retry_moment(g, i, student, &extra);
            use_extra = true;
        } else if (buf[0] == 'j' || buf[0] == 'J') {
            int n = atoi(buf + 1);
            if (n >= 1) {
                for (int i = 0; i < g->nply; i++)
                    if (g->pos[i].fullmove == n && (student < 0 || g->pos[i].side == student || g->pos[i].side == WHITE)) { cur = i + 1; break; }
            }
        } else if (!strcasecmp(buf, "q") || !strcasecmp(buf, "quit") || !strcasecmp(buf, "menu")) return;
    }
}

/* ------------------------------------------------------------------ */
/* play                                                                */
/* ------------------------------------------------------------------ */

static void play(Game *g)
{
    CoachMsg msg;
    coach_greeting(g, &msg);
    int hint_level = 0, hl_from = -1, hl_to = -1;
    bool flip = g->human == BLACK;
    char buf[512], header[256], status[256];
    bool analysis_board = g->human < 0;

    for (;;) {
        const Pos *p = game_cur(g);
        GameStatus st = game_status(g);
        if (st != ST_ONGOING || g->resigned) {
            if (!g->resigned) game_set_result(g);
            coach_game_over(g, &msg);
            for (;;) {
                UiView v = { 0 };
                v.g = g; v.ply = g->nply; v.flip = flip;
                v.hl_from = v.hl_to = v.alt_from = v.alt_to = -1;
                v.eval_white = eval_white_of(g, g->nply, &v.have_eval);
                snprintf(header, sizeof header, "%s vs %s   %s   Game over: %s", g->white, g->black, g->opening, g->result);
                v.header = header;
                v.msg = &msg;
                v.status = "[review] game review   [save] save PGN   [new] rematch   [menu] main menu";
                ui_render(&v);
                printf(" > ");
                must_read(buf, sizeof buf);
                if (!strcasecmp(buf, "review") || !strcasecmp(buf, "r")) review_game(g, g->human);
                else if (!strcasecmp(buf, "save")) save_pgn_dialog(g, &msg);
                else if (!strcasecmp(buf, "new") || !strcasecmp(buf, "rematch")) {
                    Pos start = g->pos[0];
                    int human = g->human, level = g->level;
                    char w[48], b[48];
                    strcpy(w, g->white); strcpy(b, g->black);
                    game_init(g, &start);
                    g->human = human; g->level = level;
                    strcpy(g->white, w); strcpy(g->black, b);
                    engine_new_game();
                    play(g);
                    return;
                } else if (!strcasecmp(buf, "menu") || !strcasecmp(buf, "q") || !strcasecmp(buf, "quit")) return;
            }
        }

        bool bot_turn = !analysis_board && p->side != g->human;
        UiView v = { 0 };
        v.g = g; v.ply = g->nply; v.flip = flip;
        v.hl_from = hl_from; v.hl_to = hl_to; v.alt_from = v.alt_to = -1;
        v.eval_white = eval_white_of(g, g->nply, &v.have_eval);
        if (analysis_board) snprintf(header, sizeof header, "Analysis board   %s", g->opening);
        else snprintf(header, sizeof header, "You (%s) vs %s (~%d)   %s", g->human == WHITE ? "White" : "Black",
                      BOT_LEVELS[g->level - 1].name, BOT_LEVELS[g->level - 1].elo, g->opening);
        v.header = header;
        v.msg = &msg;

        if (bot_turn) {
            snprintf(status, sizeof status, "%s%s is thinking...%s", C_DIM(), BOT_LEVELS[g->level - 1].name, C_RESET());
            v.status = status;
            ui_render(&v);
            Move m = engine_bot_move(p, g->keys, g->nply + 1, g->level);
            if (!m) continue;
            game_push(g, m);
            coach_review_ply(g, g->nply - 1, COACH.analysis_ms);
            CoachMsg om, tm;
            coach_on_move(g, g->nply - 1, false, &om);
            msg = om;
            const MoveReview *r = &g->rev[g->nply - 1];
            bool opp_erred = r->cls >= CL_MISTAKE;
            if (COACH.warn_threats && !opp_erred && game_status(g) == ST_ONGOING && coach_threat(g, &tm)) {
                char f[400];
                snprintf(f, sizeof f, "%s %s", om.facts, tm.facts);
                msg = tm;
                snprintf(msg.facts, sizeof msg.facts, "%s", f);
                msg.cls = r->cls;
            }
            if (opp_erred && !COACH.tactic_alerts) {
                snprintf(msg.quip, sizeof msg.quip, "%s played %s. Your move.", BOT_LEVELS[g->level - 1].name, g->san[g->nply - 1]);
                msg.facts[0] = 0;
            }
            hint_level = 0; hl_from = hl_to = -1;
            continue;
        }

        snprintf(status, sizeof status, "%s to move. Enter a move, or 'help'.", p->side == WHITE ? "White" : "Black");
        v.status = status;
        ui_render(&v);
        printf(" > ");
        must_read(buf, sizeof buf);
        if (!buf[0]) continue;

        char lower[512];
        size_t k;
        for (k = 0; buf[k] && k < sizeof lower - 1; k++) lower[k] = (char)tolower((unsigned char)buf[k]);
        lower[k] = 0;

        if (!strcmp(lower, "help") || !strcmp(lower, "?")) {
            memset(&msg, 0, sizeof msg);
            snprintf(msg.quip, sizeof msg.quip, "Here's what I understand. I'm a cat, so it's a short list.");
            snprintf(msg.facts, sizeof msg.facts, "%s", HELP_TEXT);
            msg.mood = MOOD_SMUG;
            continue;
        }
        if (!strcmp(lower, "hint") || !strcmp(lower, "h")) {
            hint_level++;
            if (hint_level > 3) hint_level = 3;
            coach_hint(g, hint_level, &msg, &hl_from, &hl_to);
            continue;
        }
        if (!strcmp(lower, "best") || !strcmp(lower, "show")) {
            hint_level = 3;
            coach_hint(g, 3, &msg, &hl_from, &hl_to);
            continue;
        }
        if (!strcmp(lower, "threats") || !strcmp(lower, "threat")) {
            if (!coach_threat(g, &msg)) {
                memset(&msg, 0, sizeof msg);
                snprintf(msg.quip, sizeof msg.quip, in_check(p, p->side) ? "You're in check - that's the threat!" :
                         "No immediate threats that I can see. Breathe. Stretch. Then move.");
                msg.mood = MOOD_NEUTRAL;
            }
            continue;
        }
        if (!strcmp(lower, "undo") || !strcmp(lower, "takeback") || !strcmp(lower, "u")) {
            if (g->nply == 0) continue;
            if (analysis_board) game_pop(g);
            else {
                /* pop back to the student's previous decision */
                int popped_student = 0;
                while (g->nply > 0 && !popped_student) {
                    int mover = g->pos[g->nply - 1].side;
                    game_pop(g);
                    if (mover == g->human) popped_student = 1;
                }
            }
            coach_takeback(&msg);
            hint_level = 0; hl_from = hl_to = -1;
            continue;
        }
        if (!strcmp(lower, "flip")) { flip = !flip; continue; }
        if (!strcmp(lower, "eval")) { UI.show_eval = !UI.show_eval; continue; }
        if (!strcmp(lower, "theme")) { UI.theme = (UI.theme + 1) % ui_theme_count(); continue; }
        if (!strcmp(lower, "fen")) {
            memset(&msg, 0, sizeof msg);
            char fen[128];
            pos_to_fen(p, fen);
            snprintf(msg.quip, sizeof msg.quip, "Here's the position, in robot language:");
            snprintf(msg.facts, sizeof msg.facts, "%s", fen);
            continue;
        }
        if (!strcmp(lower, "save") || !strcmp(lower, "pgn")) { save_pgn_dialog(g, &msg); continue; }
        if (!strcmp(lower, "review")) {
            review_game(g, analysis_board ? -1 : g->human);
            continue;
        }
        if (!strcmp(lower, "resign")) {
            printf(" Resign? [y/N] ");
            must_read(buf, sizeof buf);
            if (buf[0] == 'y' || buf[0] == 'Y') {
                g->resigned = true;
                strcpy(g->result, analysis_board ? "*" : (g->human == WHITE ? "0-1" : "1-0"));
            }
            continue;
        }
        if (!strcmp(lower, "menu") || !strcmp(lower, "quit") || !strcmp(lower, "q")) {
            printf(" Leave this game? [y/N] ");
            must_read(buf, sizeof buf);
            if (buf[0] == 'y' || buf[0] == 'Y') return;
            continue;
        }
        if (!strncmp(lower, "ask", 3) && (lower[3] == ' ' || !lower[3])) {
            const char *q = buf + 3;
            while (*q == ' ') q++;
            if (!*q) q = "What should I be thinking about in this position?";
            printf(" %s%s is thinking...%s", C_DIM(), coach_name(), C_RESET());
            fflush(stdout);
            coach_ask(g, q, &msg);
            continue;
        }

        Move m = parse_move(p, buf);
        if (!m) {
            memset(&msg, 0, sizeof msg);
            MoveList l;
            gen_legal(p, &l);
            snprintf(msg.quip, sizeof msg.quip, "'%s' isn't a legal move here. Even I know that, and I chase laser pointers.", buf);
            snprintf(msg.facts, sizeof msg.facts, "You have %d legal moves. Try SAN like Nf3 or coordinates like g1f3. Type 'help' for commands.", l.n);
            msg.mood = MOOD_SMUG;
            continue;
        }

        printf(" %s%s is watching closely...%s", C_DIM(), coach_name(), C_RESET());
        fflush(stdout);
        game_push(g, m);
        int ply = g->nply - 1;
        coach_review_ply(g, ply, COACH.analysis_ms);
        coach_on_move(g, ply, true, &msg);
        hint_level = 0; hl_from = hl_to = -1;

        MoveClass c = g->rev[ply].cls;
        if (!analysis_board && COACH.offer_takebacks && (c == CL_MISTAKE || c == CL_MISS || c == CL_BLUNDER) &&
            game_status(g) == ST_ONGOING) {
            UiView v2 = v;
            v2.ply = g->nply;
            v2.hl_from = v2.hl_to = v2.alt_from = v2.alt_to = -1;
            v2.eval_white = eval_white_of(g, g->nply, &v2.have_eval);
            v2.msg = &msg;
            v2.status = "Take it back and try again? [y/N]";
            ui_render(&v2);
            printf(" > ");
            must_read(buf, sizeof buf);
            if (buf[0] == 'y' || buf[0] == 'Y') {
                game_pop(g);
                coach_takeback(&msg);
                snprintf(msg.facts, sizeof msg.facts, "Think about what your opponent wants to do next. Type 'hint' if you want a nudge.");
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* menus                                                               */
/* ------------------------------------------------------------------ */

static void banner(void)
{
    ui_clear();
    printf("\n");
    printf("  %s%s  ___ _                 ___              _    %s\n", C_BOLD(), C_FG(215), C_RESET());
    printf("  %s%s / __| |_  ___ ______  / __|___  __ _ __| |_  %s   %s /\\_/\\ %s\n", C_BOLD(), C_FG(215), C_RESET(), C_FG(208), C_RESET());
    printf("  %s%s| (__| ' \\/ -_|_-<_-< | (__/ _ \\/ _` / _| ' \\ %s   %s( ^.^ )%s  Hi, I'm Biscuit!\n", C_BOLD(), C_FG(215), C_RESET(), C_FG(208), C_RESET());
    printf("  %s%s \\___|_||_\\___/__/__/  \\___\\___/\\__,_\\__|_||_|%s   %s > ^ < %s  Let's play some chess.\n", C_BOLD(), C_FG(215), C_RESET(), C_FG(208), C_RESET());
    printf("\n   %sTerminal chess trainer%s   coach voice: %s%s%s\n\n", C_DIM(), C_RESET(),
           COACH.use_llm ? C_FG(114) : C_FG(244), COACH.use_llm ? llm_label() : "built-in quips", C_RESET());
    if (!COACH.use_llm) printf("   %s(%s)%s\n\n", C_DIM(), llm_status, C_RESET());
}

static void setup_bot_game(void)
{
    char buf[128];
    ui_clear();
    printf("\n   %sChoose your opponent%s\n\n", C_BOLD(), C_RESET());
    for (int i = 0; i < NUM_LEVELS; i++)
        printf("   [%2d] %-18s ~%-5d %s%s%s\n", i + 1, BOT_LEVELS[i].name, BOT_LEVELS[i].elo, C_DIM(), BOT_LEVELS[i].tagline, C_RESET());
    printf("\n   Level (1-10, default 4): ");
    must_read(buf, sizeof buf);
    int level = atoi(buf);
    if (level < 1 || level > NUM_LEVELS) level = 4;
    printf("   Play as [w]hite, [b]lack or [r]andom (default w): ");
    must_read(buf, sizeof buf);
    int human = WHITE;
    if (buf[0] == 'b' || buf[0] == 'B') human = BLACK;
    else if (buf[0] == 'r' || buf[0] == 'R') human = rand() % 2 ? WHITE : BLACK;
    Pos start;
    pos_startpos(&start);
    game_init(&G, &start);
    G.human = human;
    G.level = level;
    snprintf(human == WHITE ? G.white : G.black, 48, "You");
    snprintf(human == WHITE ? G.black : G.white, 48, "%s", BOT_LEVELS[level - 1].name);
    engine_new_game();
    play(&G);
}

static void setup_analysis_board(void)
{
    char buf[256];
    ui_clear();
    printf("\n   %sAnalysis board%s: you move for both sides and %s comments on every move.\n\n", C_BOLD(), C_RESET(), coach_name());
    printf("   Paste a FEN to start from, or press Enter for the starting position:\n   > ");
    must_read(buf, sizeof buf);
    Pos start;
    if (!buf[0] || !pos_from_fen(&start, buf)) {
        if (buf[0]) { printf("   That FEN didn't parse; using the starting position. (Enter)"); must_read(buf, sizeof buf); }
        pos_startpos(&start);
    }
    game_init(&G, &start);
    G.human = -1;
    strcpy(G.white, "White");
    strcpy(G.black, "Black");
    engine_new_game();
    play(&G);
}

static void setup_pgn_review(const char *preset)
{
    char buf[512];
    if (preset) snprintf(buf, sizeof buf, "%s", preset);
    else {
        ui_clear();
        printf("\n   %sReview a PGN%s\n\n   Path to .pgn file: ", C_BOLD(), C_RESET());
        must_read(buf, sizeof buf);
    }
    /* allow drag-and-drop paths with quotes or escaped spaces */
    size_t L = strlen(buf);
    if (L >= 2 && (buf[0] == '\'' || buf[0] == '"') && buf[L - 1] == buf[0]) { memmove(buf, buf + 1, L - 2); buf[L - 2] = 0; }
    char clean[512];
    size_t o = 0;
    for (size_t i = 0; buf[i] && o < sizeof clean - 1; i++) {
        if (buf[i] == '\\' && buf[i + 1]) i++;
        clean[o++] = buf[i];
    }
    clean[o] = 0;
    char err[256];
    if (!game_load_pgn(&G, clean, err, sizeof err)) {
        printf("   %s\n   (Enter)", err);
        must_read(buf, sizeof buf);
        return;
    }
    if (err[0]) { printf("   Note: %s\n   (Enter)", err); must_read(buf, sizeof buf); }
    printf("   Loaded %d moves: %s vs %s. Review from whose side? [w]hite, [b]lack, [n]either: ", G.nply, G.white, G.black);
    must_read(buf, sizeof buf);
    int student = -1;
    if (buf[0] == 'w' || buf[0] == 'W') student = WHITE;
    else if (buf[0] == 'b' || buf[0] == 'B') student = BLACK;
    G.human = student;
    engine_new_game();
    review_game(&G, student);
}

static void settings_menu(void)
{
    char buf[64];
    static const char *chat[] = { "quiet", "normal", "chatty" };
    for (;;) {
        ui_clear();
        printf("\n   %sSettings%s\n\n", C_BOLD(), C_RESET());
        printf("   [1] Coach voice (local LLM)            : %s %s(%s)%s\n", COACH.use_llm ? llm_label() : "off", C_DIM(), llm_status, C_RESET());
        printf("   [2] Offer takebacks after mistakes     : %s\n", COACH.offer_takebacks ? "on" : "off");
        printf("   [3] Warn about opponent threats        : %s\n", COACH.warn_threats ? "on" : "off");
        printf("   [4] Alert when opponent blunders       : %s\n", COACH.tactic_alerts ? "on" : "off");
        printf("   [5] Chattiness                         : %s\n", chat[COACH.chattiness]);
        printf("   [6] Coach analysis time                : %d ms\n", COACH.analysis_ms);
        printf("   [7] Board theme                        : %s\n", ui_theme_name(UI.theme));
        printf("   [8] Pieces                             : %s\n", UI.ascii ? "letters (ASCII)" : "chess glyphs");
        printf("   [9] Eval bar                           : %s\n", UI.show_eval ? "on" : "off");
        printf("   [0] Board size                         : %s\n", UI.board_size == 0 ? "auto (large in big windows)" : UI.board_size == 1 ? "small" : "large");
        printf("   [b] Back\n\n   > ");
        must_read(buf, sizeof buf);
        switch (buf[0]) {
        case '1':
            if (COACH.use_llm) COACH.use_llm = false;
            else { llm_wanted = true; start_llm(); }
            break;
        case '2': COACH.offer_takebacks = !COACH.offer_takebacks; break;
        case '3': COACH.warn_threats = !COACH.warn_threats; break;
        case '4': COACH.tactic_alerts = !COACH.tactic_alerts; break;
        case '5': COACH.chattiness = (COACH.chattiness + 1) % 3; break;
        case '6': COACH.analysis_ms = COACH.analysis_ms >= 1500 ? 300 : COACH.analysis_ms < 700 ? 700 : 1500; break;
        case '7': UI.theme = (UI.theme + 1) % ui_theme_count(); break;
        case '8': UI.ascii = !UI.ascii; break;
        case '9': UI.show_eval = !UI.show_eval; break;
        case '0': UI.board_size = (UI.board_size + 1) % 3; break;
        default: return;
        }
    }
}

static void usage(void)
{
    printf("usage: chess_coach [options]\n"
           "  --ascii          letters instead of chess glyphs\n"
           "  --no-color       no ANSI colours\n"
           "  --no-llm         built-in quips only (no language model)\n"
           "  --apple          coach voice from Apple Intelligence only (macOS 26+)\n"
           "  --ollama [MODEL] coach voice from a local Ollama model only\n"
           "  --llm PATH       path to the chess_coach_llm helper (default: next to chess_coach)\n"
           "  --theme N        board theme 0-%d\n"
           "  --big / --small  force board size (default: auto by window size)\n"
           "  --review FILE    open a PGN straight into game review\n"
           "  --perft N        run a move generator self-test to depth N and exit\n", ui_theme_count() - 1);
}

int main(int argc, char **argv)
{
    chess_init();
    engine_init();
    book_init();
    coach_init();
    const char *review_file = NULL;
    find_helper(argv[0]);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--ascii")) UI.ascii = true;
        else if (!strcmp(argv[i], "--no-color")) { UI.color = false; UI.ascii = true; }
        else if (!strcmp(argv[i], "--no-llm")) llm_wanted = false;
        else if (!strcmp(argv[i], "--apple")) snprintf(llm_prefer, sizeof llm_prefer, "apple");
        else if (!strcmp(argv[i], "--ollama")) {
            snprintf(llm_prefer, sizeof llm_prefer, "ollama");
            if (i + 1 < argc && argv[i + 1][0] != '-') snprintf(ollama_model_pref, sizeof ollama_model_pref, "%s", argv[++i]);
        }
        else if (!strcmp(argv[i], "--llm") && i + 1 < argc) snprintf(helper_path, sizeof helper_path, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--big")) UI.board_size = 2;
        else if (!strcmp(argv[i], "--small")) UI.board_size = 1;
        else if (!strcmp(argv[i], "--theme") && i + 1 < argc) UI.theme = atoi(argv[++i]) % ui_theme_count();
        else if (!strcmp(argv[i], "--review") && i + 1 < argc) review_file = argv[++i];
        else if (!strcmp(argv[i], "--perft") && i + 1 < argc) {
            Pos p;
            pos_startpos(&p);
            int d = atoi(argv[++i]);
            printf("perft(%d) = %llu\n", d, (unsigned long long)perft(&p, d));
            return 0;
        } else { usage(); return argv[i][1] == 'h' || !strcmp(argv[i], "--help") ? 0 : 1; }
    }
    if (!isatty(STDOUT_FILENO)) { UI.color = false; UI.ascii = true; }
    start_llm();

    if (review_file) setup_pgn_review(review_file);

    char buf[64];
    for (;;) {
        banner();
        printf("   [1] Play vs a bot\n");
        printf("   [2] Analysis board %s(both sides, coach comments on every move)%s\n", C_DIM(), C_RESET());
        printf("   [3] Review a PGN file\n");
        printf("   [4] Settings\n");
        printf("   [q] Quit\n\n   > ");
        must_read(buf, sizeof buf);
        switch (buf[0]) {
        case '1': setup_bot_game(); break;
        case '2': setup_analysis_board(); break;
        case '3': setup_pgn_review(NULL); break;
        case '4': settings_menu(); break;
        case 'q': case 'Q':
            llm_stop();
            printf("\n   %s( -.- ) zzz%s  See you next game.\n\n", C_FG(208), C_RESET());
            return 0;
        default: break;
        }
    }
}
