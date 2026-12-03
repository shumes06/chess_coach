/* ui.c - ANSI terminal rendering (256-colour, works in Terminal.app and iTerm2) */
#include "ui.h"
#include "llm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ioctl.h>

UiOpts UI = { false, true, 0, true, 0 };

typedef struct {
    const char *name;
    int light, dark, light_last, dark_last, light_hint, dark_hint, light_alt, dark_alt, check, wfg, bfg;
} Theme;

static const Theme THEMES[] = {
    { "Wood",   180, 137, 186, 143, 117, 74, 151, 108, 167, 231, 16 },
    { "Forest", 187, 107, 228, 184, 117, 74, 223, 179, 167, 231, 16 },
    { "Ocean",  153,  67, 186, 143, 223, 173, 151, 108, 167, 231, 16 },
    { "Slate",  250, 244, 186, 143, 117, 74, 151, 108, 167, 231, 16 },
};
#define NTHEMES ((int)(sizeof THEMES / sizeof THEMES[0]))

int ui_theme_count(void) { return NTHEMES; }
const char *ui_theme_name(int t) { return THEMES[t % NTHEMES].name; }

static char fgbuf[8][24];
static int fgi;
const char *C_RESET(void) { return UI.color ? "\x1b[0m" : ""; }
const char *C_BOLD(void) { return UI.color ? "\x1b[1m" : ""; }
const char *C_DIM(void) { return UI.color ? "\x1b[2m" : ""; }
const char *C_FG(int n)
{
    if (!UI.color) return "";
    char *b = fgbuf[fgi++ & 7];
    snprintf(b, 24, "\x1b[38;5;%dm", n);
    return b;
}
static const char *C_BG(int n)
{
    if (!UI.color) return "";
    char *b = fgbuf[fgi++ & 7];
    snprintf(b, 24, "\x1b[48;5;%dm", n);
    return b;
}

static const int CLASS_COLOR[CL_COUNT] = { 250, 180, 250, 51, 75, 76, 113, 150, 221, 208, 203, 196 };
const char *ui_class_color(MoveClass c) { return C_FG(CLASS_COLOR[c]); }

void ui_clear(void)
{
    if (UI.color) printf("\x1b[2J\x1b[H");
    else printf("\n\n");
}

/* visible width of a string containing ANSI escapes and UTF-8 */
static int vis_len(const char *s)
{
    int n = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if (*p == 0x1b) {
            while (*p && *p != 'm') p++;
            if (!*p) break;
            continue;
        }
        if ((*p & 0xC0) == 0x80) continue;
        if (p[0] == 0xEF && p[1] == 0xB8 && p[2] == 0x8E) { p += 2; continue; } /* VS15 */
        n++;
    }
    return n;
}

/* word-wrap plain text to width; returns number of lines written into lines[] */
static int wrap(const char *text, int width, char lines[][256], int maxlines)
{
    int n = 0;
    const char *s = text;
    while (*s && n < maxlines) {
        while (*s == ' ') s++;
        if (!*s) break;
        int col = 0;
        const char *line_start = s, *last_space = NULL, *p = s;
        while (*p) {
            if (*p == ' ') last_space = p;
            if ((*(const unsigned char *)p & 0xC0) != 0x80) col++;
            if (col > width) break;
            p++;
        }
        const char *end;
        if (!*p) end = p;
        else if (last_space && last_space > line_start) end = last_space;
        else end = p;
        size_t L = (size_t)(end - line_start);
        if (L > 255) L = 255;
        memcpy(lines[n], line_start, L);
        lines[n][L] = 0;
        n++;
        s = end;
    }
    return n;
}

void ui_print_wrapped(const char *text, int width, const char *indent)
{
    char lines[40][256];
    int n = wrap(text, width, lines, 40);
    for (int i = 0; i < n; i++) printf("%s%s\n", indent, lines[i]);
}

static const char *glyph(int8_t pc)
{
    int t = piece_type(pc);
    if (UI.ascii) {
        static const char *W[] = { " ", "P", "N", "B", "R", "Q", "K" };
        static const char *B[] = { " ", "p", "n", "b", "r", "q", "k" };
        return pc > 0 ? W[t] : B[t];
    }
    /* filled glyphs for both colours, coloured by fg; the pawn gets VS15 so
     * it never renders as an emoji */
    static const char *G[] = { " ", "\xe2\x99\x9f\xef\xb8\x8e", "\xe2\x99\x9e", "\xe2\x99\x9d", "\xe2\x99\x9c", "\xe2\x99\x9b", "\xe2\x99\x9a" };
    return G[t];
}

static const char *face(Mood m)
{
    switch (m) {
    case MOOD_HAPPY: return "( ^.^ )";
    case MOOD_EXCITED: return "( *o* )";
    case MOOD_SMUG: return "( -.- )";
    case MOOD_WORRIED: return "( o.O )";
    case MOOD_SHOCKED: return "( O_O )";
    case MOOD_SAD: return "( ;.; )";
    case MOOD_THINK: return "( o.- )";
    default: return "( o.o )";
    }
}

#define PANEL_W 50  /* inner width */
#define MAXL 64

typedef struct { char s[MAXL][1024]; int n; } Lines;

static void addl(Lines *L, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void addl(Lines *L, const char *fmt, ...)
{
    if (L->n >= MAXL) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(L->s[L->n++], 1024, fmt, ap);
    va_end(ap);
}

static void panel_line(Lines *P, const char *content)
{
    const char *v = UI.ascii ? "|" : "\xe2\x94\x82";
    int pad = PANEL_W - vis_len(content);
    if (pad < 0) pad = 0;
    char padbuf[128];
    memset(padbuf, ' ', (size_t)pad);
    padbuf[pad] = 0;
    addl(P, "%s%s%s %s%s%s %s%s%s", C_FG(244), v, C_RESET(), content, C_RESET(), padbuf, C_FG(244), v, C_RESET());
}

static void panel_border(Lines *P, bool top)
{
    char b[512] = "";
    if (UI.ascii) {
        strcat(b, "+");
        for (int i = 0; i < PANEL_W + 2; i++) strcat(b, "-");
        strcat(b, "+");
    } else {
        strcat(b, top ? "\xe2\x95\xad" : "\xe2\x95\xb0");
        for (int i = 0; i < PANEL_W + 2; i++) strcat(b, "\xe2\x94\x80");
        strcat(b, top ? "\xe2\x95\xae" : "\xe2\x95\xaf");
    }
    addl(P, "%s%s%s", C_FG(244), b, C_RESET());
}

static void build_panel(const UiView *v, Lines *P)
{
    P->n = 0;
    const CoachMsg *m = v->msg;
    panel_border(P, true);
    char l[512];
    Mood mood = m ? m->mood : MOOD_NEUTRAL;
    snprintf(l, sizeof l, "%s /\\_/\\ %s   %s%s%s%s", C_FG(208), C_RESET(), C_BOLD(), C_FG(215), coach_name(), C_RESET());
    panel_line(P, l);
    char badge[160] = "";
    if (m && m->cls != CL_NONE)
        snprintf(badge, sizeof badge, "%s%s%s %s%s", ui_class_color(m->cls), C_BOLD(), CLASS_SYMBOL[m->cls], CLASS_NAMES[m->cls], C_RESET());
    snprintf(l, sizeof l, "%s%s%s  %s %s%s%s", C_FG(208), face(mood), C_RESET(), badge,
             C_DIM(), v->msg_tag ? v->msg_tag : "", C_RESET());
    panel_line(P, l);
    snprintf(l, sizeof l, "%s > ^ < %s   %s%s%s", C_FG(208), C_RESET(), C_DIM(),
             m && m->from_llm ? llm_label() : "", C_RESET());
    panel_line(P, l);
    panel_line(P, "");
    char wl[40][256];
    if (m && m->quip[0]) {
        int n = wrap(m->quip, PANEL_W, wl, 12);
        for (int i = 0; i < n; i++) {
            snprintf(l, sizeof l, "%s%s", C_FG(255), wl[i]);
            panel_line(P, l);
        }
    } else {
        panel_line(P, "...");
    }
    if (m && m->facts[0]) {
        panel_line(P, "");
        int n = wrap(m->facts, PANEL_W, wl, 10);
        for (int i = 0; i < n; i++) {
            snprintf(l, sizeof l, "%s%s", C_FG(152), wl[i]);
            panel_line(P, l);
        }
    }
    if (m && m->tip[0]) {
        panel_line(P, "");
        int n = wrap(m->tip, PANEL_W, wl, 6);
        for (int i = 0; i < n; i++) {
            snprintf(l, sizeof l, "%s%s", C_FG(222), wl[i]);
            panel_line(P, l);
        }
    }
    panel_border(P, false);
}

static int term_cols(void)
{
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) return ws.ws_col;
    const char *c = getenv("COLUMNS");
    return c && atoi(c) > 0 ? atoi(c) : 100;
}
static int term_rows(void)
{
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0) return ws.ws_row;
    const char *c = getenv("LINES");
    return c && atoi(c) > 0 ? atoi(c) : 30;
}

static bool large_board(void)
{
    if (UI.board_size == 1) return false;
    if (UI.board_size == 2) return true;
    return term_cols() >= 122 && term_rows() >= 42;
}

static void build_board(const UiView *v, Lines *B)
{
    B->n = 0;
    const Theme *th = &THEMES[UI.theme % NTHEMES];
    const Game *g = v->g;
    const Pos *p = &g->pos[v->ply];
    bool big = large_board() && UI.color;
    int sh = big ? 3 : 1;            /* text rows per square */
    int sw = big ? 7 : 3;            /* columns per square */
    int last_from = -1, last_to = -1;
    if (v->ply > 0) { last_from = MV_FROM(g->moves[v->ply - 1]); last_to = MV_TO(g->moves[v->ply - 1]); }
    int check_sq = in_check(p, p->side) ? p->king[p->side] : -1;

    int bottom = v->flip ? BLACK : WHITE;
    double wp_white = v->have_eval ? win_percent(v->eval_white) : 50;
    double wp_bottom = bottom == WHITE ? wp_white : 100 - wp_white;
    int total_half = 8 * sh * 2;
    int filled = (int)(wp_bottom / 100.0 * total_half + 0.5);

    for (int row = 0; row < 8; row++) {
        for (int sub = 0; sub < sh; sub++) {
            char line[1024] = "";
            size_t o = 0;
            int line_from_bottom = (8 * sh - 1) - (row * sh + sub);
            if (UI.show_eval) {
                int lo = line_from_bottom * 2;
                int bottom_col = bottom == WHITE ? 255 : 236, top_col = bottom == WHITE ? 236 : 255;
                if (UI.ascii || !UI.color) {
                    const char *c = (lo + 1 <= filled) ? (bottom == WHITE ? "##" : "  ") : (bottom == WHITE ? "  " : "##");
                    o += (size_t)snprintf(line + o, sizeof line - o, "|%s| ", c);
                } else if (lo + 2 <= filled) {
                    o += (size_t)snprintf(line + o, sizeof line - o, "%s  %s ", C_BG(bottom_col), C_RESET());
                } else if (lo + 1 == filled) {
                    o += (size_t)snprintf(line + o, sizeof line - o, "%s%s\xe2\x96\x84\xe2\x96\x84%s ", C_BG(top_col), C_FG(bottom_col), C_RESET());
                } else {
                    o += (size_t)snprintf(line + o, sizeof line - o, "%s  %s ", C_BG(top_col), C_RESET());
                }
            }
            int r = v->flip ? row : 7 - row;
            if (sub == sh / 2) o += (size_t)snprintf(line + o, sizeof line - o, "%s%d%s ", C_FG(245), r + 1, C_RESET());
            else o += (size_t)snprintf(line + o, sizeof line - o, "  ");
            for (int col = 0; col < 8; col++) {
                int f = v->flip ? 7 - col : col;
                int s = r * 8 + f;
                bool light = ((r + f) & 1) != 0;
                int bg = light ? th->light : th->dark;
                if (s == last_from || s == last_to) bg = light ? th->light_last : th->dark_last;
                if (s == v->alt_from || s == v->alt_to) bg = light ? th->light_alt : th->dark_alt;
                if (s == v->hl_from || s == v->hl_to) bg = light ? th->light_hint : th->dark_hint;
                if (s == check_sq) bg = th->check;
                int8_t pc = p->sq[s];
                const char *gl = (pc && sub == sh / 2) ? glyph(pc) : " ";
                if (!UI.color) {
                    char mark = ' ', mark2 = ' ';
                    if (s == v->hl_from || s == v->hl_to || s == v->alt_from || s == v->alt_to) { mark = '['; mark2 = ']'; }
                    else if (s == last_from || s == last_to) { mark = '('; mark2 = ')'; }
                    if (!pc) gl = light ? " " : ".";
                    o += (size_t)snprintf(line + o, sizeof line - o, "%c%s%c", mark, gl, mark2);
                } else {
                    int fg = pc > 0 ? th->wfg : th->bfg;
                    int padl = (sw - 1) / 2, padr = sw - 1 - padl;
                    o += (size_t)snprintf(line + o, sizeof line - o, "%s%s%s%*s%s%*s%s", C_BG(bg), C_FG(fg), C_BOLD(),
                                          padl, "", gl, padr, "", C_RESET());
                }
            }
            addl(B, "%s", line);
        }
    }
    char files[256] = "";
    snprintf(files, sizeof files, "%s%s  ", UI.show_eval ? "   " : "", C_FG(245));
    for (int col = 0; col < 8; col++) {
        char fc[16];
        int padl = (sw - 1) / 2, padr = sw - 1 - padl;
        snprintf(fc, sizeof fc, "%*s%c%*s", padl, "", 'a' + (v->flip ? 7 - col : col), padr, "");
        strcat(files, fc);
    }
    strcat(files, C_RESET());
    addl(B, "%s", files);
    char ev[64] = "";
    if (v->have_eval && UI.show_eval) {
        if (score_is_mate(v->eval_white)) {
            int n = mate_in_moves(v->eval_white);
            snprintf(ev, sizeof ev, "%sM%d", n > 0 ? "+" : "-", n > 0 ? n : -n);
        } else snprintf(ev, sizeof ev, "%+.1f", v->eval_white / 100.0);
        addl(B, "%s%s%s", C_BOLD(), ev, C_RESET());
    } else addl(B, " ");
}

static void move_list(const UiView *v)
{
    const Game *g = v->g;
    char out[8192] = "";
    size_t o = 0;
    int start = 0;
    if (!v->review_mode && g->nply > 24) start = (g->nply - 24) & ~1;
    if (v->review_mode && v->ply > 30) start = (v->ply - 24) & ~1;
    int end = g->nply;
    if (v->review_mode && end > start + 40) end = start + 40;
    for (int i = start; i < end; i++) {
        const Pos *p = &g->pos[i];
        char num[16] = "";
        if (p->side == WHITE) snprintf(num, sizeof num, "%d.", p->fullmove);
        else if (i == start) snprintf(num, sizeof num, "%d...", p->fullmove);
        bool cur = v->review_mode && i == v->ply - 1;
        const char *col = "";
        const char *sym = "";
        if (v->review_mode && g->rev[i].done) {
            col = ui_class_color(g->rev[i].cls);
            MoveClass c = g->rev[i].cls;
            if (c == CL_BRILLIANT) sym = "!!";
            else if (c == CL_GREAT) sym = "!";
            else if (c == CL_INACCURACY) sym = "?!";
            else if (c == CL_MISTAKE || c == CL_MISS) sym = "?";
            else if (c == CL_BLUNDER) sym = "??";
        }
        o += (size_t)snprintf(out + o, sizeof out - o, "%s%s%s%s%s%s%s%s ", C_FG(245), num, C_RESET(),
                              cur ? (UI.color ? "\x1b[7m" : "[") : "", col, g->san[i], sym,
                              cur ? (UI.color ? "\x1b[0m" : "]") : C_RESET());
        if (o > sizeof out - 200) break;
    }
    /* wrap by visible width ~ 90 */
    const char *s = out;
    char line[2048] = "";
    size_t lo = 0;
    int vis = 0;
    printf(" ");
    while (*s) {
        const char *sp = strchr(s, ' ');
        size_t L = sp ? (size_t)(sp - s + 1) : strlen(s);
        char tok[512];
        if (L > sizeof tok - 1) L = sizeof tok - 1;
        memcpy(tok, s, L);
        tok[L] = 0;
        int tv = vis_len(tok);
        if (vis + tv > 90) { printf("%s\n ", line); lo = 0; line[0] = 0; vis = 0; }
        if (lo + L < sizeof line) { memcpy(line + lo, tok, L); lo += L; line[lo] = 0; }
        vis += tv;
        s += L;
    }
    printf("%s%s\n", line, C_RESET());
}

static void eval_graph(const UiView *v)
{
    const Game *g = v->g;
    if (g->nply == 0) return;
    static const char *BLK[] = { "\xe2\x96\x81", "\xe2\x96\x82", "\xe2\x96\x83", "\xe2\x96\x84", "\xe2\x96\x85", "\xe2\x96\x86", "\xe2\x96\x87", "\xe2\x96\x88" };
    static const char *ABLK[] = { "_", ".", "-", "-", "=", "=", "#", "#" };
    int n = g->nply + 1;
    int width = n < 90 ? n : 90;
    printf(" %sEval%s ", C_DIM(), C_RESET());
    for (int x = 0; x < width; x++) {
        int idx = (int)((long)x * (n - 1) / (width > 1 ? width - 1 : 1));
        if (g->an_ms[idx] == 0) { printf(" "); continue; }
        int sw = g->pos[idx].side == WHITE ? g->an[idx].score : -g->an[idx].score;
        double wp = win_percent(sw);
        int b = (int)(wp / 100.0 * 7.99);
        if (b < 0) b = 0;
        if (b > 7) b = 7;
        int cur_idx = (int)((long)v->ply * (width - 1) / (n > 1 ? n - 1 : 1));
        const char *col = C_FG(x == cur_idx ? 214 : (wp >= 50 ? 255 : 240));
        int bad = idx > 0 && g->rev[idx - 1].done && g->rev[idx - 1].cls >= CL_MISTAKE;
        if (bad && x != cur_idx) col = ui_class_color(g->rev[idx - 1].cls);
        printf("%s%s", col, UI.ascii ? ABLK[b] : BLK[b]);
    }
    printf("%s\n", C_RESET());
}

void ui_render(const UiView *v)
{
    Lines B, P;
    build_board(v, &B);
    build_panel(v, &P);
    ui_clear();
    if (v->header) printf(" %s%s%s\n\n", C_BOLD(), v->header, C_RESET());
    int bw = 0;
    for (int i = 0; i < B.n; i++) { int w = vis_len(B.s[i]); if (w > bw) bw = w; }
    bw += 3;
    if (term_cols() >= bw + PANEL_W + 6) {
        int rows = B.n > P.n ? B.n : P.n;
        for (int i = 0; i < rows; i++) {
            const char *b = i < B.n ? B.s[i] : "";
            int pad = bw - vis_len(b);
            if (pad < 1) pad = 1;
            printf(" %s%*s%s\n", b, pad, "", i < P.n ? P.s[i] : "");
        }
    } else {
        /* narrow terminal: coach panel goes under the board */
        for (int i = 0; i < B.n; i++) printf(" %s\n", B.s[i]);
        for (int i = 0; i < P.n; i++) printf(" %s\n", P.s[i]);
    }
    printf("\n");
    if (v->review_mode) eval_graph(v);
    move_list(v);
    if (v->status && v->status[0]) printf("\n %s\n", v->status);
    fflush(stdout);
}

void ui_progress(const char *label, int done, int total)
{
    int w = 30;
    int f = total ? done * w / total : w;
    printf("\r %s [", label);
    for (int i = 0; i < w; i++) printf("%s", i < f ? (UI.ascii ? "#" : "\xe2\x96\x88") : (UI.ascii ? "." : "\xe2\x96\x91"));
    printf("] %d/%d ", done, total);
    fflush(stdout);
}
