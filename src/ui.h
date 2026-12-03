/* ui.h - ANSI terminal rendering */
#ifndef UI_H
#define UI_H

#include "game.h"
#include "coach.h"

typedef struct {
    bool ascii;        /* letters instead of chess glyphs, plain box chars */
    bool color;
    int  theme;
    bool show_eval;
    int  board_size;   /* 0 auto, 1 small, 2 large */
} UiOpts;

extern UiOpts UI;

typedef struct {
    const Game *g;
    int ply;               /* position index shown (0..nply) */
    bool flip;             /* black at bottom */
    int hl_from, hl_to;    /* hint highlight */
    int alt_from, alt_to;  /* best-move highlight (review) */
    bool have_eval;
    int eval_white;        /* centipawns or mate score, White POV */
    const char *header;
    const CoachMsg *msg;
    const char *msg_tag;   /* e.g. "Move 12. Nf3" shown next to the badge */
    bool review_mode;      /* colour moves by class, show graph */
    const char *status;    /* line under the board */
} UiView;

int  ui_theme_count(void);
const char *ui_theme_name(int t);
void ui_clear(void);
void ui_render(const UiView *v);
void ui_progress(const char *label, int done, int total);
const char *ui_class_color(MoveClass c);
void ui_print_wrapped(const char *text, int width, const char *indent);
const char *C_RESET(void);
const char *C_BOLD(void);
const char *C_DIM(void);
const char *C_FG(int n);

#endif
