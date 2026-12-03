/* book.c - small opening book with names, indexed by position key */
#include "book.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct { const char *name; const char *moves; } Line;

static const Line LINES[] = {
    { "King's Pawn Opening",            "e2e4" },
    { "Queen's Pawn Opening",           "d2d4" },
    { "English Opening",                "c2c4" },
    { "Reti Opening",                   "g1f3" },
    { "Bird's Opening",                 "f2f4" },
    { "Open Game",                      "e2e4 e7e5" },
    { "King's Knight Opening",          "e2e4 e7e5 g1f3" },
    { "Italian Game",                   "e2e4 e7e5 g1f3 b8c6 f1c4" },
    { "Italian Game: Giuoco Piano",     "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5" },
    { "Italian Game: Main Line",        "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 c2c3 g8f6 d2d4" },
    { "Italian Game: Giuoco Pianissimo","e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 d2d3 g8f6" },
    { "Evans Gambit",                   "e2e4 e7e5 g1f3 b8c6 f1c4 f8c5 b2b4" },
    { "Two Knights Defense",            "e2e4 e7e5 g1f3 b8c6 f1c4 g8f6" },
    { "Two Knights: Fried Liver Attack","e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 f3g5 d7d5 e4d5 f6d5 g5f7" },
    { "Two Knights: Main Line",         "e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 f3g5 d7d5 e4d5 c6a5" },
    { "Ruy Lopez",                      "e2e4 e7e5 g1f3 b8c6 f1b5" },
    { "Ruy Lopez: Morphy Defense",      "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5a4 g8f6 e1g1 f8e7" },
    { "Ruy Lopez: Exchange Variation",  "e2e4 e7e5 g1f3 b8c6 f1b5 a7a6 b5c6 d7c6" },
    { "Ruy Lopez: Berlin Defense",      "e2e4 e7e5 g1f3 b8c6 f1b5 g8f6 e1g1 f6e4" },
    { "Scotch Game",                    "e2e4 e7e5 g1f3 b8c6 d2d4 e5d4 f3d4" },
    { "Four Knights Game",              "e2e4 e7e5 g1f3 b8c6 b1c3 g8f6" },
    { "Petrov's Defense",               "e2e4 e7e5 g1f3 g8f6" },
    { "Philidor Defense",               "e2e4 e7e5 g1f3 d7d6" },
    { "King's Gambit",                  "e2e4 e7e5 f2f4" },
    { "King's Gambit Accepted",         "e2e4 e7e5 f2f4 e5f4" },
    { "Vienna Game",                    "e2e4 e7e5 b1c3" },
    { "Danish Gambit",                  "e2e4 e7e5 d2d4 e5d4 c2c3" },
    { "Center Game",                    "e2e4 e7e5 d2d4 e5d4 d1d4" },
    { "Sicilian Defense",               "e2e4 c7c5" },
    { "Sicilian: Alapin Variation",     "e2e4 c7c5 c2c3 g8f6 e4e5 f6d5" },
    { "Sicilian: Smith-Morra Gambit",   "e2e4 c7c5 d2d4 c5d4 c2c3" },
    { "Sicilian: Closed",               "e2e4 c7c5 b1c3 b8c6 g2g3" },
    { "Sicilian: Open",                 "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3" },
    { "Sicilian: Najdorf Variation",    "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6" },
    { "Sicilian: Dragon Variation",     "e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 g7g6" },
    { "Sicilian: Classical",            "e2e4 c7c5 g1f3 b8c6 d2d4 c5d4 f3d4 g8f6 b1c3 d7d6" },
    { "Sicilian: Taimanov",             "e2e4 c7c5 g1f3 e7e6 d2d4 c5d4 f3d4 b8c6" },
    { "French Defense",                 "e2e4 e7e6 d2d4 d7d5" },
    { "French: Advance Variation",      "e2e4 e7e6 d2d4 d7d5 e4e5 c7c5 c2c3" },
    { "French: Exchange Variation",     "e2e4 e7e6 d2d4 d7d5 e4d5 e6d5" },
    { "French: Winawer Variation",      "e2e4 e7e6 d2d4 d7d5 b1c3 f8b4" },
    { "French: Tarrasch Variation",     "e2e4 e7e6 d2d4 d7d5 b1d2" },
    { "Caro-Kann Defense",              "e2e4 c7c6 d2d4 d7d5" },
    { "Caro-Kann: Advance Variation",   "e2e4 c7c6 d2d4 d7d5 e4e5 c8f5" },
    { "Caro-Kann: Classical",           "e2e4 c7c6 d2d4 d7d5 b1c3 d5e4 c3e4 c8f5" },
    { "Scandinavian Defense",           "e2e4 d7d5 e4d5 d8d5 b1c3 d5a5" },
    { "Pirc Defense",                   "e2e4 d7d6 d2d4 g8f6 b1c3 g7g6" },
    { "Modern Defense",                 "e2e4 g7g6 d2d4 f8g7" },
    { "Alekhine's Defense",             "e2e4 g8f6 e4e5 f6d5" },
    { "Queen's Gambit",                 "d2d4 d7d5 c2c4" },
    { "Queen's Gambit Declined",        "d2d4 d7d5 c2c4 e7e6 b1c3 g8f6" },
    { "Queen's Gambit Accepted",        "d2d4 d7d5 c2c4 d5c4" },
    { "Slav Defense",                   "d2d4 d7d5 c2c4 c7c6 g1f3 g8f6" },
    { "London System",                  "d2d4 d7d5 c1f4" },
    { "London System",                  "d2d4 g8f6 c1f4" },
    { "London System",                  "d2d4 d7d5 g1f3 g8f6 c1f4" },
    { "Indian Defense",                 "d2d4 g8f6" },
    { "King's Indian Defense",          "d2d4 g8f6 c2c4 g7g6 b1c3 f8g7 e2e4 d7d6" },
    { "Grunfeld Defense",               "d2d4 g8f6 c2c4 g7g6 b1c3 d7d5" },
    { "Nimzo-Indian Defense",           "d2d4 g8f6 c2c4 e7e6 b1c3 f8b4" },
    { "Queen's Indian Defense",         "d2d4 g8f6 c2c4 e7e6 g1f3 b7b6" },
    { "Catalan Opening",                "d2d4 g8f6 c2c4 e7e6 g2g3 d7d5 f1g2" },
    { "Benoni Defense",                 "d2d4 g8f6 c2c4 c7c5 d4d5 e7e6" },
    { "Dutch Defense",                  "d2d4 f7f5" },
    { "English: Symmetrical",           "c2c4 c7c5" },
    { "English: Reversed Sicilian",     "c2c4 e7e5 b1c3 g8f6" },
    { "Reti Opening: Main Line",        "g1f3 d7d5 c2c4" },
};
#define NLINES ((int)(sizeof LINES / sizeof LINES[0]))

typedef struct { uint64_t key; Move move; int line; } Entry;
static Entry *entries;
static int nentries, cap;
typedef struct { uint64_t key; int line; } Named;
static Named named[NLINES];

static void add_entry(uint64_t key, Move m, int line)
{
    for (int i = 0; i < nentries; i++)
        if (entries[i].key == key && entries[i].move == m) return;
    if (nentries == cap) {
        cap = cap ? cap * 2 : 256;
        entries = realloc(entries, (size_t)cap * sizeof(Entry));
    }
    entries[nentries++] = (Entry){ key, m, line };
}

void book_init(void)
{
    for (int i = 0; i < NLINES; i++) {
        Pos p;
        pos_startpos(&p);
        char buf[512];
        snprintf(buf, sizeof buf, "%s", LINES[i].moves);
        for (char *tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
            Move m = parse_move(&p, tok);
            if (m == MOVE_NONE) { fprintf(stderr, "book: bad move %s in %s\n", tok, LINES[i].name); break; }
            add_entry(p.key, m, i);
            make_move(&p, m);
        }
        named[i].key = p.key;
        named[i].line = i;
    }
}

bool book_has_move(const Pos *before, Move m)
{
    for (int i = 0; i < nentries; i++)
        if (entries[i].key == before->key && entries[i].move == m) return true;
    return false;
}

const char *book_name_for(const Pos *p)
{
    for (int i = NLINES - 1; i >= 0; i--)
        if (named[i].key == p->key) return LINES[named[i].line].name;
    return NULL;
}

bool book_in_book(const Pos *p)
{
    for (int i = 0; i < nentries; i++)
        if (entries[i].key == p->key) return true;
    for (int i = 0; i < NLINES; i++)
        if (named[i].key == p->key) return true;
    return false;
}

Move book_pick(const Pos *p, const uint64_t *hist, int nhist)
{
    (void)hist;
    (void)nhist;
    Move cand[64];
    int n = 0;
    for (int i = 0; i < nentries && n < 64; i++)
        if (entries[i].key == p->key) cand[n++] = entries[i].move;
    if (!n) return MOVE_NONE;
    return cand[rand() % n];
}
