/* coach.h - Coach Biscuit: move review, commentary, hints, threats */
#ifndef COACH_H
#define COACH_H

#include "game.h"

typedef enum { MOOD_NEUTRAL, MOOD_HAPPY, MOOD_EXCITED, MOOD_SMUG, MOOD_WORRIED, MOOD_SHOCKED, MOOD_SAD, MOOD_THINK } Mood;

typedef struct {
    char quip[600];     /* the personality line (template or LLM) */
    char facts[400];    /* deterministic, engine-grounded explanation */
    char tip[200];      /* optional opening/principle tip */
    Mood mood;
    MoveClass cls;
    bool from_llm;
} CoachMsg;

typedef struct {
    bool use_llm;
    int  chattiness;      /* 0 quiet, 1 normal, 2 chatty */
    bool offer_takebacks;
    bool warn_threats;
    bool tactic_alerts;
    int  analysis_ms;     /* per-position budget during play */
} CoachSettings;

extern CoachSettings COACH;
extern const char *CLASS_NAMES[CL_COUNT];
extern const char *CLASS_SYMBOL[CL_COUNT];

void coach_init(void);
const char *coach_name(void);
void coach_llm_instructions(char *buf, size_t cap);

/* analysis + classification of g->moves[ply] (fills g->rev[ply]) */
void coach_review_ply(Game *g, int ply, int ms);

/* commentary */
void coach_on_move(Game *g, int ply, bool student_moved, CoachMsg *out);
void coach_greeting(const Game *g, CoachMsg *out);
void coach_game_over(const Game *g, CoachMsg *out);
void coach_takeback(CoachMsg *out);
bool coach_threat(Game *g, CoachMsg *out);                 /* threat against side to move */
void coach_hint(Game *g, int level, CoachMsg *out, int *hl_from, int *hl_to);
void coach_ask(Game *g, const char *question, CoachMsg *out);
void coach_review_summary(Game *g, int student, CoachMsg *out);

/* stats */
void coach_game_stats(const Game *g, int side, double *accuracy, int counts[CL_COUNT]);
int  coach_estimated_rating(double accuracy);

#endif
