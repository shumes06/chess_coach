/* book.h - small opening book with names */
#ifndef BOOK_H
#define BOOK_H
#include "chess.h"

void        book_init(void);
bool        book_has_move(const Pos *before, Move m);
const char *book_name_for(const Pos *p);   /* name if p is the end of a named line, else NULL */
bool        book_in_book(const Pos *p);    /* position appears somewhere in the book */
Move        book_pick(const Pos *p, const uint64_t *hist, int nhist);

#endif
