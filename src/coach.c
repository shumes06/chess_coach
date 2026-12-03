/* coach.c - Coach Biscuit, an orange tabby with opinions.
 *
 * Everything the coach says is grounded in engine facts computed here.
 * The quip (personality line) comes from the on-device LLM when available,
 * otherwise from the template pools below. The facts line is always
 * deterministic so a small model can't mislead the student.
 */
#include "coach.h"
#include "book.h"
#include "llm.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

CoachSettings COACH = { true, 1, true, true, true, 700 };

const char *CLASS_NAMES[CL_COUNT] = {
    "", "Book", "Forced", "Brilliant", "Great", "Best", "Excellent",
    "Good", "Inaccuracy", "Mistake", "Miss", "Blunder"
};
const char *CLASS_SYMBOL[CL_COUNT] = {
    "", "bk", "->", "!!", "!", "*", "+", "ok", "?!", "?", "x", "??"
};

const char *coach_name(void) { return "Coach Biscuit"; }

/* ------------------------------------------------------------------ */
/* template pools (all original lines)                                 */
/* ------------------------------------------------------------------ */

#define POOL(name) static const char *name[]
POOL(T_BRILLIANT) = {
    "BRILLIANT! You gave up material and it actually works. I'm purring at maximum volume.",
    "Absolutely brilliant. I'm framing this one and hanging it next to my food bowl.",
    "A sacrifice that holds up? Who taught you that? Oh right. Me.",
    "Brilliant move! Bold, sound, and frankly a little rude to your opponent.",
    "That's the kind of move that makes a cat knock things off a table in celebration.",
    NULL };
POOL(T_GREAT) = {
    "Great move! That was the only way to keep things going.",
    "The only good move, and you found it. Very impressive.",
    "Great find! Everything else was noticeably worse.",
    "Under pressure and you still found {san}. Nerves of steel. Or tuna.",
    "That's a move my whiskers didn't expect you to see. Lovely.",
    NULL };
POOL(T_BEST) = {
    "Purrfect. That's exactly what I'd play, and I have a lot of free time.",
    "{san}! Top choice. Are you secretly reading my notes?",
    "Spot on. I'd give you a treat, but I ate them all.",
    "That's the move. Clean, precise, mildly intimidating.",
    "Best move. My tail is doing the happy swish.",
    "Exactly right. Keep this up and I'll have nothing to complain about. Unacceptable.",
    "You found it. {san} is the strongest move here.",
    "Correct! I'd slow-blink at you if you could see me.",
    NULL };
POOL(T_EXCELLENT) = {
    "Very nice. Not the only good move, but a really good one.",
    "Excellent. {san} keeps everything under control.",
    "Smooth. I'd have played that too, right after my nap.",
    "Strong move. My whiskers approve.",
    "Solid and sharp, like a freshly groomed claw.",
    NULL };
POOL(T_GOOD) = {
    "Reasonable. {best} was a touch more precise, but you're fine.",
    "Good move. Not flashy, but it does the job.",
    "That works. There was a slightly stronger idea, though.",
    "Fine by me. I'd rate that a contented purr.",
    "Decent! You're keeping the position together.",
    NULL };
POOL(T_INACCURACY) = {
    "Hmm. Not a disaster, but {best} was cleaner.",
    "That's a bit loose. Like a collar one notch too wide.",
    "Slight inaccuracy. Your position just lost a little shine.",
    "I'd raise an eyebrow at that, if cats had eyebrows.",
    "Playable, but you let some of your edge wriggle away.",
    NULL };
POOL(T_MISTAKE) = {
    "Oof. That one stings. {best} was the move.",
    "Mistake! My ears just went flat.",
    "That hands your opponent real chances. Let's not make it a habit.",
    "I wouldn't have done that. And I lick my own feet.",
    "That's a mistake. Before you move, ask what your opponent wants to do next.",
    NULL };
POOL(T_BLUNDER) = {
    "BLUNDER! I just fell off the windowsill.",
    "Oh no. Oh no no no. That's a blunder.",
    "That move made me cough up a hairball.",
    "Big mistake. Huge. Like knocking a full glass off the counter.",
    "Yikes. Let's pretend I didn't see that. I saw it.",
    "I'm not mad. I'm just visibly, audibly disappointed.",
    NULL };
POOL(T_MISS) = {
    "You missed a big chance! They slipped and you walked right past it.",
    "So close! There was a gift on the table and you didn't open it.",
    "Missed it! {best} was the way to cash in on their mistake.",
    "Your opponent left the door open and you closed it for them.",
    NULL };
POOL(T_BOOK) = {
    "Book move. Straight out of the {opening}.",
    "Theory! This is the {opening}.",
    "A well-known move. I know it, you know it, the cat next door knows it.",
    "Opening theory. So far, so good.",
    "Textbook. And I've sat on many textbooks.",
    NULL };
POOL(T_FORCED) = {
    "Only legal move. Not much to think about there.",
    "Forced. Even I couldn't find an alternative.",
    NULL };
POOL(T_MATE_GIVEN) = {
    "CHECKMATE! I'm doing zoomies around the room.",
    "That's mate! Victory tastes like tuna.",
    "Checkmate. Please bow to your adoring cat coach.",
    NULL };
POOL(T_CASTLE) = {
    "Castled! Your king is tucked in like a cat in a sunbeam.",
    "King safety first. I approve.",
    "Castling: the chess version of finding a warm laundry basket.",
    NULL };
POOL(T_OPP_BLUNDER) = {
    "{opp} just slipped! There's something good for you here. Look carefully.",
    "Ooh, did you see what {opp} just did? Find the punishment.",
    "I smell a mistake. Like tuna left on the counter. Go get it.",
    "That was not {opp}'s finest moment. Can you take advantage?",
    NULL };
POOL(T_OPP_STRONG) = {
    "{opp} found a strong move there. Stay alert.",
    "Good move from {opp}. Time to defend carefully.",
    "Hmm, {opp} is playing well. Don't let them push you around.",
    NULL };
POOL(T_OPP_CHECK) = {
    "Check! Deal with your king first.",
    "Your king is under fire. Block, capture, or step aside.",
    "Check. Stay calm and look at all three ways out.",
    NULL };
POOL(T_OPP_CAPTURE) = {
    "{opp} grabbed your {cap}. Is there a recapture?",
    "There goes your {cap}. Let's see if we can get something back.",
    "{opp} took a {cap}. Check what you can take in return.",
    NULL };
POOL(T_OPP_NORMAL) = {
    "{opp} played {san}. What's the idea behind it?",
    "{san}. Your turn. Check for threats first.",
    "{opp} chose {san}. I have thoughts, but I'll keep them to myself. For now.",
    NULL };
POOL(T_OPP_MATE) = {
    "Checkmated. Ouch. Let's review and find where it slipped.",
    "That's mate against us. Even great cats land on their backs sometimes.",
    NULL };
POOL(T_THREAT) = {
    "Heads up! {opp} has a threat.",
    "Careful, something of yours is in danger.",
    "Watch out. If you ignore this, {opp} will pounce.",
    "I've got a bad feeling about this. Check what {opp} wants to do.",
    NULL };
POOL(T_TAKEBACK) = {
    "Takeback granted. I won't tell anyone. Except the other cats.",
    "Fine, one more try. Find something better.",
    "Undo! Like it never happened. Mostly.",
    "Rewinding. Use this power wisely.",
    NULL };
POOL(T_GREET) = {
    "Hi! I'm Coach Biscuit. You're up against {opp}. Type 'hint' if you get stuck.",
    "Coach Biscuit, reporting for duty. Today's opponent: {opp}. Let's go!",
    "Ready when you are. {opp} looks confident. Let's change that.",
    "Paws on the board! You're playing {opp}. I'll be watching. Closely. Always.",
    NULL };
POOL(T_WIN) = {
    "You won! I knew you had it in you. Mostly. Type 'review' to see the game breakdown.",
    "Victory! Type 'review' and let's admire your work.",
    "A win! I'm going to celebrate by sleeping for fourteen hours. Type 'review' for the breakdown.",
    NULL };
POOL(T_LOSS) = {
    "That one got away. Type 'review' and let's find the turning point.",
    "A loss, but every loss is a lesson. And a nap opportunity. Type 'review'.",
    "Not our day. The review will show us exactly what to fix.",
    NULL };
POOL(T_OVER) = {
    "Game over! Type 'review' and I'll walk you through both sides.",
    "And that's the game. Type 'review' for the full breakdown.",
    NULL };
POOL(T_BOARD_GREET) = {
    "Analysis board! Play moves for both sides and I'll judge every single one. Lovingly.",
    "Free play mode. Move for both sides and I'll comment as you go.",
    NULL };
POOL(T_DRAW) = {
    "A draw! Shared tuna for everyone.",
    "Half a point each. Very diplomatic.",
    NULL };

static const char *pick(const char **pool)
{
    static const char **last_pool;
    static int last_idx = -1;
    int n = 0;
    while (pool[n]) n++;
    int i = rand() % n;
    if (n > 1 && pool == last_pool && i == last_idx) i = (i + 1) % n;
    last_pool = pool;
    last_idx = i;
    return pool[i];
}

/* ------------------------------------------------------------------ */
/* placeholder substitution                                            */
/* ------------------------------------------------------------------ */

typedef struct { const char *key, *val; } Var;

static void subst(const char *tpl, const Var *vars, int nvars, char *out, size_t cap)
{
    size_t o = 0;
    for (const char *s = tpl; *s && o + 1 < cap;) {
        if (*s == '{') {
            const char *e = strchr(s, '}');
            if (e) {
                size_t kl = (size_t)(e - s - 1);
                bool done = false;
                for (int i = 0; i < nvars; i++) {
                    if (strlen(vars[i].key) == kl && strncmp(vars[i].key, s + 1, kl) == 0) {
                        const char *v = vars[i].val ? vars[i].val : "";
                        size_t vl = strlen(v);
                        if (o + vl >= cap) vl = cap - o - 1;
                        memcpy(out + o, v, vl);
                        o += vl;
                        s = e + 1;
                        done = true;
                        break;
                    }
                }
                if (done) continue;
            }
        }
        out[o++] = *s++;
    }
    out[o] = 0;
}

static void appendf(char *buf, size_t cap, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
#include <stdarg.h>
static void appendf(char *buf, size_t cap, const char *fmt, ...)
{
    size_t L = strlen(buf);
    if (L >= cap - 1) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + L, cap - L, fmt, ap);
    va_end(ap);
}

static const char *side_name(int side) { return side == WHITE ? "White" : "Black"; }

static const char *opp_name(const Game *g, int mover_is_student_side)
{
    (void)mover_is_student_side;
    if (g->human == WHITE) return g->black;
    if (g->human == BLACK) return g->white;
    return "your opponent";
}

/* ------------------------------------------------------------------ */
/* review + classification                                             */
/* ------------------------------------------------------------------ */

static int count_forked(const Pos *a, int sq, int *types)
{
    int att[32], n = attacks_from(a, sq, att), c = 0;
    int8_t me = a->sq[sq];
    if (!me) return 0;
    int myv = PIECE_VALUE[piece_type(me)];
    for (int i = 0; i < n; i++) {
        int8_t x = a->sq[att[i]];
        if (!x || piece_color(x) == piece_color(me)) continue;
        int t = piece_type(x);
        if (t == PAWN) continue;
        bool juicy = t == KING || PIECE_VALUE[t] > myv || see_gain(a, att[i], piece_color(me)) >= 100;
        if (juicy && c < 4) types[c++] = t;
    }
    return c;
}

void coach_review_ply(Game *g, int ply, int ms)
{
    if (ply < 0 || ply >= g->nply) return;
    MoveReview *r = &g->rev[ply];
    game_analyze_pos(g, ply, ms);
    game_analyze_pos(g, ply + 1, ms);
    const Pos *b = &g->pos[ply], *a = &g->pos[ply + 1];
    const Analysis *ab = &g->an[ply], *aa = &g->an[ply + 1];
    Move m = g->moves[ply];
    int from = MV_FROM(m), to = MV_TO(m), fl = MV_FLAGS(m);

    memset(r, 0, sizeof *r);
    r->done = true;
    r->score_before = ab->score;
    r->score_after = -aa->score;
    r->is_best = (m == ab->best);
    if (r->is_best && r->score_after < r->score_before) r->score_after = r->score_before;
    r->wp_before = win_percent(r->score_before);
    r->wp_after = win_percent(r->score_after);
    double loss = r->wp_before - r->wp_after;
    if (loss < 0 || r->is_best) loss = 0;
    r->loss = loss;

    r->moved_type = piece_type(b->sq[from]);
    r->captured_type = (fl & F_EP) ? PAWN : piece_type(b->sq[to]);
    r->promo_type = (fl & F_PROMO) ? MV_PROMO(m) : 0;
    r->is_castle = (fl & F_CASTLE) != 0;
    r->is_check = in_check(a, a->side);
    r->is_mate = r->is_check && aa->nlegal == 0;

    if (r->moved_type != KING) {
        r->hang_value = hanging_value(a, to);
        r->hang_type = r->promo_type ? r->promo_type : r->moved_type;
        r->hang_sq = to;
        r->sac_value = r->hang_value - PIECE_VALUE[r->captured_type];
    }
    if (r->moved_type != KING && r->moved_type != PAWN)
        r->fork_count = r->hang_value ? 0 : count_forked(a, to, r->fork_types);
    else if (r->moved_type == PAWN && !r->hang_value)
        r->fork_count = count_forked(a, to, r->fork_types);

    if (ab->best) {
        move_to_san(b, ab->best, r->best_san);
        if (MV_FLAGS(ab->best) & F_CAP)
            r->best_capture_type = (MV_FLAGS(ab->best) & F_EP) ? PAWN : piece_type(b->sq[MV_TO(ab->best)]);
        Pos t = *b;
        make_move(&t, ab->best);
        r->best_is_check = in_check(&t, t.side);
        int ft[4];
        if (piece_type(t.sq[MV_TO(ab->best)]) != KING && !hanging_value(&t, MV_TO(ab->best)))
            r->best_fork = count_forked(&t, MV_TO(ab->best), ft);
        game_pv_text(b, ab->pv, ab->pvlen, 6, r->pv_text, sizeof r->pv_text);
    }
    if (ab->second) move_to_san(b, ab->second, r->second_san);
    if (aa->best && aa->nlegal > 0) {
        move_to_san(a, aa->best, r->reply_san);
        if (MV_FLAGS(aa->best) & F_CAP)
            r->reply_capture_type = (MV_FLAGS(aa->best) & F_EP) ? PAWN : piece_type(a->sq[MV_TO(aa->best)]);
        Pos t = *a;
        make_move(&t, aa->best);
        r->reply_is_check = in_check(&t, t.side);
    }
    if (r->score_before > MATE_BOUND && !(r->score_after > MATE_BOUND)) r->missed_mate_in = mate_in_moves(r->score_before);
    if (r->score_after < -MATE_BOUND) r->allows_mate_in = mate_in_moves(-r->score_after);
    if (r->score_after > MATE_BOUND && !r->is_mate) r->gives_mate_in = mate_in_moves(r->score_after);

    /* ---- classification ---- */
    MoveClass cls;
    r->in_book = ply < 30 && book_has_move(b, m);
    if (ab->nlegal == 1) cls = CL_FORCED;
    else if (r->in_book) cls = CL_BOOK;
    else {
        if (r->is_best || loss <= 1.0) cls = CL_BEST;
        else if (loss <= 4) cls = CL_EXCELLENT;
        else if (loss <= 10) cls = CL_GOOD;
        else if (loss <= 18) cls = CL_INACCURACY;
        else if (loss <= 28) cls = CL_MISTAKE;
        else cls = CL_BLUNDER;
        if (r->missed_mate_in && r->score_after < 400 && cls < CL_MISTAKE) cls = CL_MISTAKE;

        if ((cls == CL_BEST || cls == CL_EXCELLENT) && loss <= 2.5 && r->moved_type != PAWN &&
            r->moved_type != KING && !r->promo_type && r->sac_value >= 200 && r->wp_after >= 50 &&
            r->wp_before <= 97) {
            cls = CL_BRILLIANT;
        } else if (cls == CL_BEST && ab->second != MOVE_NONE && ab->nlegal > 2) {
            double gap = win_percent(ab->score) - win_percent(ab->second_score);
            bool recapture = ply > 0 && (MV_FLAGS(g->moves[ply - 1]) & F_CAP) && MV_TO(g->moves[ply - 1]) == to;
            bool obvious_free_capture = r->captured_type && !r->hang_value && PIECE_VALUE[r->captured_type] >= 300 &&
                                        hanging_value(b, to) >= PIECE_VALUE[r->captured_type];
            if (gap >= 15 && !recapture && !obvious_free_capture && r->wp_after >= 30 && !r->is_mate) cls = CL_GREAT;
        }
        if ((cls == CL_MISTAKE || cls == CL_BLUNDER) && ply > 0 && g->rev[ply - 1].done &&
            g->rev[ply - 1].loss >= 10) {
            double prev = 100.0 - g->rev[ply - 1].wp_before;
            if (r->wp_after >= prev - 5) cls = CL_MISS;
        }
    }
    r->cls = cls;
    if (cls == CL_BOOK || cls == CL_FORCED) r->accuracy = 100;
    else {
        double acc = 103.1668 * exp(-0.04354 * loss) - 3.1669;
        r->accuracy = acc < 0 ? 0 : acc > 100 ? 100 : acc;
    }
}

/* ------------------------------------------------------------------ */
/* facts and tips                                                      */
/* ------------------------------------------------------------------ */

static void describe_types(const int *types, int n, char *out, size_t cap)
{
    out[0] = 0;
    for (int i = 0; i < n; i++)
        appendf(out, cap, "%s%s", i == 0 ? "" : (i == n - 1 ? " and " : ", "), piece_name(types[i]));
}

static void build_facts(const Game *g, int ply, bool student, char *out, size_t cap)
{
    const MoveReview *r = &g->rev[ply];
    const Pos *b = &g->pos[ply];
    int mover = b->side;
    const char *opp = side_name(mover ^ 1);
    const char *you = student ? "you" : side_name(mover);
    const char *your = student ? "your" : (mover == WHITE ? "White's" : "Black's");
    char sq[3];
    sq_name(r->hang_sq, sq);
    out[0] = 0;

    if (r->is_mate) { appendf(out, cap, "%s is checkmate.", g->san[ply]); return; }
    if (r->cls == CL_BOOK) {
        appendf(out, cap, "Book move%s%s.", g->opening[0] ? " - " : "", g->opening);
        return;
    }
    if (r->cls == CL_FORCED) { appendf(out, cap, "It was the only legal move."); return; }

    bool bad = r->cls >= CL_INACCURACY;
    if (r->score_before < -MATE_BOUND && !bad) {
        appendf(out, cap, "No escape here: mate was coming whatever %s played.", student ? "you" : side_name(mover));
        if (r->allows_mate_in) appendf(out, cap, " Now it's mate in %d.", r->allows_mate_in);
        return;
    }
    int cp_drop = r->score_before - r->score_after;
    if (bad) {
        if (r->allows_mate_in)
            appendf(out, cap, "This allows mate in %d, starting with %s. ", r->allows_mate_in, r->reply_san);
        else if (r->missed_mate_in)
            appendf(out, cap, "%s had mate in %d starting with %s. ", student ? "You" : side_name(mover), r->missed_mate_in, r->best_san);
        else if (r->hang_value >= 200 && r->reply_capture_type == r->hang_type)
            appendf(out, cap, "%s %s on %s can be taken: %s plays %s. ", student ? "Your" : (mover == WHITE ? "White's" : "Black's"),
                    piece_name(r->hang_type), sq, opp, r->reply_san);
        else if (r->reply_capture_type && r->reply_capture_type != PAWN)
            appendf(out, cap, "It lets %s play %s, winning %s %s. ", opp, r->reply_san, your, piece_name(r->reply_capture_type));
        else if (r->reply_capture_type == PAWN && cp_drop > 250)
            appendf(out, cap, "It lets %s play %s, grabbing a pawn with a dangerous attack. ", opp, r->reply_san);
        else if (r->reply_capture_type == PAWN)
            appendf(out, cap, "It lets %s play %s and pick up a pawn. ", opp, r->reply_san);
        else if (r->reply_is_check)
            appendf(out, cap, "It lets %s start an attack with %s. ", opp, r->reply_san);
        else if (r->reply_san[0])
            appendf(out, cap, "%s's strong reply is %s. ", opp, r->reply_san);

        if (!r->missed_mate_in && r->best_san[0]) {
            if (r->best_capture_type && r->best_capture_type != PAWN)
                appendf(out, cap, "%s would have won a %s. ", r->best_san, piece_name(r->best_capture_type));
            else if (r->best_fork >= 2)
                appendf(out, cap, "%s was a fork. ", r->best_san);
            else
                appendf(out, cap, "Better was %s. ", r->best_san);
        }
        if (r->pv_text[0] && r->cls >= CL_MISTAKE) appendf(out, cap, "Line: %s", r->pv_text);
        return;
    }

    /* good moves: say what it achieves */
    if (r->gives_mate_in) appendf(out, cap, "%s forces mate in %d. ", g->san[ply], r->gives_mate_in);
    if (r->cls == CL_BRILLIANT)
        appendf(out, cap, "%s offers the %s, and it can't safely be taken. ", g->san[ply], piece_name(r->hang_type));
    if (r->captured_type && !r->hang_value)
        appendf(out, cap, "Wins a %s. ", piece_name(r->captured_type));
    else if (r->captured_type && r->cls != CL_BRILLIANT)
        appendf(out, cap, "Trades into a capture on %c%c. ", 'a' + (MV_TO(g->moves[ply]) & 7), '1' + (MV_TO(g->moves[ply]) >> 3));
    if (r->fork_count >= 2) {
        char t[64];
        describe_types(r->fork_types, r->fork_count, t, sizeof t);
        appendf(out, cap, "Forks the %s! ", t);
    }
    if (r->is_castle) appendf(out, cap, "King to safety. ");
    if (r->is_check && !r->gives_mate_in) appendf(out, cap, "Check. ");
    if (r->promo_type) appendf(out, cap, "Promotes to a %s. ", piece_name(r->promo_type));
    if (r->cls == CL_GREAT && r->second_san[0]) appendf(out, cap, "Other moves, like %s, were much worse. ", r->second_san);
    if (r->cls == CL_GOOD && r->best_san[0]) appendf(out, cap, "Engine preferred %s. ", r->best_san);
    if (!out[0]) {
        if (r->moved_type == KNIGHT || r->moved_type == BISHOP) {
            int fr = MV_FROM(g->moves[ply]) >> 3;
            if ((mover == WHITE && fr == 0) || (mover == BLACK && fr == 7)) appendf(out, cap, "Develops a piece. ");
        }
        if (r->moved_type == PAWN) {
            int tf = MV_TO(g->moves[ply]) & 7, tr = MV_TO(g->moves[ply]) >> 3;
            if ((tf == 3 || tf == 4) && tr >= 2 && tr <= 5) appendf(out, cap, "Claims the center. ");
        }
    }
    (void)you;
    /* trim trailing space */
    size_t L = strlen(out);
    while (L && out[L - 1] == ' ') out[--L] = 0;
}

static void opening_tip(const Game *g, int ply, char *out, size_t cap)
{
    out[0] = 0;
    const Pos *b = &g->pos[ply];
    const MoveReview *r = &g->rev[ply];
    int mover = b->side;
    int move_no = b->fullmove;
    if (r->cls == CL_BOOK || r->cls == CL_BEST || r->cls == CL_BRILLIANT || r->cls == CL_GREAT ||
        r->cls == CL_EXCELLENT || r->cls == CL_FORCED) return;
    Move m = g->moves[ply];
    int from = MV_FROM(m), to = MV_TO(m);
    if (move_no <= 6 && r->moved_type == QUEEN && !r->captured_type) {
        snprintf(out, cap, "Tip: bringing the queen out early lets your opponent chase it while developing.");
        return;
    }
    if (move_no <= 8 && r->moved_type == KNIGHT && ((to & 7) == 0 || (to & 7) == 7)) {
        snprintf(out, cap, "Tip: a knight on the rim is dim. Knights love central squares.");
        return;
    }
    if (move_no <= 6 && r->moved_type == PAWN && (from & 7) == 5) {
        snprintf(out, cap, "Tip: moving the f-pawn early opens a path to your king.");
        return;
    }
    if (move_no <= 12 && r->moved_type == KING && !r->is_castle) {
        snprintf(out, cap, "Tip: your king is usually safest after castling.");
        return;
    }
    if (move_no <= 8 && (r->moved_type == KNIGHT || r->moved_type == BISHOP) && !r->captured_type) {
        /* moved the same piece twice? */
        for (int i = ply - 2; i >= 0 && i >= ply - 10; i -= 2)
            if (MV_TO(g->moves[i]) == from) {
                snprintf(out, cap, "Tip: in the opening, try to develop a new piece each move instead of moving one twice.");
                return;
            }
    }
    if (move_no >= 10 && move_no <= 14) {
        int rights = mover == WHITE ? (b->castle & (CASTLE_WK | CASTLE_WQ)) : (b->castle & (CASTLE_BK | CASTLE_BQ));
        int kr = b->king[mover] >> 3;
        if (rights && ((mover == WHITE && kr == 0) || (mover == BLACK && kr == 7)) && !r->is_castle)
            snprintf(out, cap, "Tip: it's move %d and your king is still in the middle. Consider castling.", move_no);
    }
}

static Mood mood_for(MoveClass c, bool student)
{
    if (!student) {
        switch (c) {
        case CL_BLUNDER: case CL_MISTAKE: case CL_MISS: return MOOD_SMUG;
        case CL_BRILLIANT: case CL_GREAT: return MOOD_WORRIED;
        default: return MOOD_NEUTRAL;
        }
    }
    switch (c) {
    case CL_BRILLIANT: case CL_GREAT: return MOOD_EXCITED;
    case CL_BEST: case CL_EXCELLENT: return MOOD_HAPPY;
    case CL_GOOD: case CL_BOOK: case CL_FORCED: return MOOD_NEUTRAL;
    case CL_INACCURACY: return MOOD_THINK;
    case CL_MISTAKE: case CL_MISS: return MOOD_WORRIED;
    case CL_BLUNDER: return MOOD_SHOCKED;
    default: return MOOD_NEUTRAL;
    }
}

/* ------------------------------------------------------------------ */
/* LLM glue                                                            */
/* ------------------------------------------------------------------ */

void coach_llm_instructions(char *buf, size_t cap)
{
    snprintf(buf, cap,
        "You are Coach Biscuit, a witty orange tabby cat who coaches chess inside a terminal game. "
        "You talk directly to the student in a playful, warm, slightly sassy voice, with the occasional cat pun. "
        "You are reacting to events in a chess game. Every chess fact you need is given to you in FACTS. "
        "Never invent moves, squares, pieces or evaluations that are not in FACTS, and never contradict FACTS. "
        "If you mention a move, copy it exactly as written in FACTS. "
        "Reply with at most two short sentences (under 40 words total). "
        "No emojis, no markdown, no lists, no quotation marks, no stage directions.");
}

static void sanitize_llm(char *s, size_t maxlen)
{
    /* strip quotes / asterisks, collapse whitespace, cap length at a sentence boundary */
    size_t o = 0;
    bool sp = false;
    for (size_t i = 0; s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"' || c == '*' || c == '#' || c == '`') continue;
        /* drop emoji and pictographs: they're double-width and break the panel */
        if (c >= 0xF0) { while (s[i + 1] && ((unsigned char)s[i + 1] & 0xC0) == 0x80) i++; continue; }
        if (c == 0xE2 && ((unsigned char)s[i + 1] == 0x98 || (unsigned char)s[i + 1] == 0x99 ||
                          (unsigned char)s[i + 1] == 0x9A || (unsigned char)s[i + 1] == 0x9B ||
                          (unsigned char)s[i + 1] == 0x9C || (unsigned char)s[i + 1] == 0x9D) && s[i + 2]) { i += 2; continue; }
        if (c == 0xEF && (unsigned char)s[i + 1] == 0xB8 && (unsigned char)s[i + 2] == 0x8F) { i += 2; continue; }
        if (isspace(c)) { if (!sp && o) { s[o++] = ' '; sp = true; } continue; }
        sp = false;
        s[o++] = (char)c;
    }
    while (o && s[o - 1] == ' ') o--;
    s[o] = 0;
    /* "choice ." -> "choice." (left behind when an emoji is dropped) */
    size_t w = 0;
    for (size_t r = 0; s[r]; r++) {
        if (s[r] == ' ' && (s[r + 1] == '.' || s[r + 1] == ',' || s[r + 1] == '!' || s[r + 1] == '?')) continue;
        s[w++] = s[r];
    }
    s[w] = 0;
    if (strlen(s) > maxlen) {
        s[maxlen] = 0;
        char *end = strrchr(s, '.');
        char *ex = strrchr(s, '!');
        if (ex > end) end = ex;
        if (end && end > s + 20) end[1] = 0;
    }
}

static bool llm_quip(const char *event, const char *verdict, const char *facts, char *out, size_t cap)
{
    if (!COACH.use_llm || !llm_available()) return false;
    char prompt[2048];
    snprintf(prompt, sizeof prompt,
             "EVENT: %s\nVERDICT: %s\nFACTS: %s\nReact as Coach Biscuit.", event, verdict, facts[0] ? facts : "(none)");
    char reply[1024];
    if (!llm_ask(prompt, reply, sizeof reply, 9000)) return false;
    sanitize_llm(reply, 260);
    if (strlen(reply) < 4) return false;
    snprintf(out, cap, "%s", reply);
    return true;
}

/* ------------------------------------------------------------------ */
/* commentary entry points                                             */
/* ------------------------------------------------------------------ */

void coach_on_move(Game *g, int ply, bool student, CoachMsg *out)
{
    memset(out, 0, sizeof *out);
    const MoveReview *r = &g->rev[ply];
    const Pos *b = &g->pos[ply];
    int mover = b->side;
    const char *opp = student ? opp_name(g, 1) : (mover == WHITE ? g->white : g->black);
    const char *cap_name = piece_name(r->captured_type);
    Var vars[] = {
        { "san", g->san[ply] }, { "best", r->best_san }, { "opening", g->opening[0] ? g->opening : "opening" },
        { "opp", opp }, { "cap", cap_name },
    };
    int nv = (int)(sizeof vars / sizeof vars[0]);
    out->cls = r->cls;
    out->mood = mood_for(r->cls, student);

    const char **pool = NULL;
    if (student) {
        if (r->is_mate) pool = T_MATE_GIVEN;
        else switch (r->cls) {
        case CL_BRILLIANT: pool = T_BRILLIANT; break;
        case CL_GREAT: pool = T_GREAT; break;
        case CL_BEST: pool = r->is_castle && rand() % 2 ? T_CASTLE : T_BEST; break;
        case CL_EXCELLENT: pool = r->is_castle ? T_CASTLE : T_EXCELLENT; break;
        case CL_GOOD: pool = T_GOOD; break;
        case CL_INACCURACY: pool = T_INACCURACY; break;
        case CL_MISTAKE: pool = T_MISTAKE; break;
        case CL_MISS: pool = T_MISS; break;
        case CL_BLUNDER: pool = T_BLUNDER; break;
        case CL_BOOK: pool = T_BOOK; break;
        case CL_FORCED: pool = T_FORCED; break;
        default: pool = T_GOOD; break;
        }
        build_facts(g, ply, true, out->facts, sizeof out->facts);
        opening_tip(g, ply, out->tip, sizeof out->tip);
    } else {
        /* opponent move: we talk to the student about it */
        if (r->is_mate) pool = T_OPP_MATE;
        else if (r->cls >= CL_MISTAKE) pool = T_OPP_BLUNDER;
        else if (r->cls == CL_BRILLIANT || r->cls == CL_GREAT) pool = T_OPP_STRONG;
        else if (r->is_check) pool = T_OPP_CHECK;
        else if (r->captured_type) pool = T_OPP_CAPTURE;
        else pool = T_OPP_NORMAL;
        out->facts[0] = 0;
        if (r->is_mate) appendf(out->facts, sizeof out->facts, "%s is checkmate.", g->san[ply]);
        else {
            appendf(out->facts, sizeof out->facts, "%s played %s", opp, g->san[ply]);
            if (r->captured_type) appendf(out->facts, sizeof out->facts, ", taking your %s", cap_name);
            appendf(out->facts, sizeof out->facts, ".");
            if (r->cls >= CL_MISTAKE) appendf(out->facts, sizeof out->facts, " That was a %s - there's a chance for you here.", CLASS_NAMES[r->cls]);
            else if (r->cls == CL_BOOK && g->opening[0]) appendf(out->facts, sizeof out->facts, " (%s)", g->opening);
        }
    }

    subst(pick(pool), vars, nv, out->quip, sizeof out->quip);

    /* LLM flavour - only for moments worth talking about */
    bool worth = student ? (r->cls != CL_FORCED && (r->cls != CL_BOOK || rand() % 3 == 0))
                         : (r->is_mate || r->cls >= CL_MISTAKE || r->cls == CL_BRILLIANT || r->cls == CL_GREAT ||
                            r->is_check || r->captured_type || COACH.chattiness >= 2);
    if (worth) {
        char event[256], verdict[64];
        if (student)
            snprintf(event, sizeof event, "The student (playing %s) just played %s.", side_name(mover), g->san[ply]);
        else
            snprintf(event, sizeof event, "The opponent %s (playing %s) just played %s against the student. Speak to the student about it.",
                     opp, side_name(mover), g->san[ply]);
        snprintf(verdict, sizeof verdict, "%s%s", r->is_mate ? "Checkmate" : CLASS_NAMES[r->cls],
                 student ? "" : " (by the opponent)");
        char q[600];
        if (llm_quip(event, verdict, out->facts, q, sizeof q)) {
            snprintf(out->quip, sizeof out->quip, "%s", q);
            out->from_llm = true;
        }
    }
}

void coach_greeting(const Game *g, CoachMsg *out)
{
    memset(out, 0, sizeof *out);
    const char *opp = opp_name(g, 1);
    Var vars[] = { { "opp", opp } };
    subst(pick(g->human >= 0 ? T_GREET : T_BOARD_GREET), vars, 1, out->quip, sizeof out->quip);
    out->mood = MOOD_HAPPY;
    if (g->human < 0) {
        snprintf(out->facts, sizeof out->facts, "Type 'hint' for ideas, 'undo' to step back, 'review' to analyse the whole game.");
        return;
    }
    if (g->human >= 0 && g->level >= 1 && g->level <= NUM_LEVELS)
        snprintf(out->facts, sizeof out->facts, "%s (~%d): %s You play %s.", BOT_LEVELS[g->level - 1].name,
                 BOT_LEVELS[g->level - 1].elo, BOT_LEVELS[g->level - 1].tagline, side_name(g->human));
    char event[256], q[600];
    snprintf(event, sizeof event, "A new game is starting. The student plays %s against the bot %s.",
             g->human >= 0 ? side_name(g->human) : "both sides", opp);
    if (llm_quip(event, "Greeting", out->facts, q, sizeof q)) {
        snprintf(out->quip, sizeof out->quip, "%s", q);
        out->from_llm = true;
    }
}

void coach_game_over(const Game *g, CoachMsg *out)
{
    memset(out, 0, sizeof *out);
    const char **pool = T_OVER;
    const char *verdict = "Game over";
    if (!strcmp(g->result, "1/2-1/2")) { pool = T_DRAW; verdict = "Draw"; }
    if (g->human >= 0) {
        if ((!strcmp(g->result, "1-0") && g->human == WHITE) || (!strcmp(g->result, "0-1") && g->human == BLACK)) { pool = T_WIN; verdict = "Student won"; out->mood = MOOD_EXCITED; }
        else if (!strcmp(g->result, "1/2-1/2")) { pool = T_DRAW; out->mood = MOOD_NEUTRAL; }
        else { pool = T_LOSS; verdict = "Student lost"; out->mood = MOOD_SAD; }
    }
    subst(pick(pool), NULL, 0, out->quip, sizeof out->quip);
    GameStatus st = game_status(g);
    if (g->resigned) snprintf(out->facts, sizeof out->facts, "Game over by resignation (%s).", g->result);
    else snprintf(out->facts, sizeof out->facts, "%s (%s).", game_status_text(st, game_cur(g)->side), g->result);
    char q[600];
    if (llm_quip("The game just ended.", verdict, out->facts, q, sizeof q)) {
        snprintf(out->quip, sizeof out->quip, "%s Type 'review' for the breakdown.", q);
        out->from_llm = true;
    }
}

void coach_takeback(CoachMsg *out)
{
    memset(out, 0, sizeof *out);
    snprintf(out->quip, sizeof out->quip, "%s", pick(T_TAKEBACK));
    out->mood = MOOD_SMUG;
}

bool coach_threat(Game *g, CoachMsg *out)
{
    memset(out, 0, sizeof *out);
    const Pos *p = game_cur(g);
    if (in_check(p, p->side)) return false;
    game_analyze_pos(g, g->nply, COACH.analysis_ms);
    const Analysis *cur = &g->an[g->nply];
    Pos t = *p;
    make_null(&t);
    if (in_check(&t, t.side ^ 1)) return false;
    Analysis a;
    engine_analyze(&t, NULL, 0, 150, 5, false, &a);
    if (!a.best) return false;
    int gain = a.score + cur->score; /* how much better the opponent does if we pass */
    if (gain < 150 && !(a.score > MATE_BOUND)) return false;
    char san[16];
    move_to_san(&t, a.best, san);
    const char *opp = opp_name(g, 1);
    Var vars[] = { { "opp", opp } };
    subst(pick(T_THREAT), vars, 1, out->quip, sizeof out->quip);
    out->mood = MOOD_WORRIED;
    if (a.score > MATE_BOUND)
        snprintf(out->facts, sizeof out->facts, "They threaten %s with mate in %d.", san, mate_in_moves(a.score));
    else if (MV_FLAGS(a.best) & F_CAP) {
        int ct = (MV_FLAGS(a.best) & F_EP) ? PAWN : piece_type(t.sq[MV_TO(a.best)]);
        char sq[3];
        sq_name(MV_TO(a.best), sq);
        snprintf(out->facts, sizeof out->facts, "They threaten %s, winning your %s on %s.", san, piece_name(ct), sq);
    } else {
        Pos t2 = t;
        make_move(&t2, a.best);
        int ft[4];
        int nf = count_forked(&t2, MV_TO(a.best), ft);
        if (nf >= 2) {
            char d[64];
            describe_types(ft, nf, d, sizeof d);
            snprintf(out->facts, sizeof out->facts, "They threaten %s, forking your %s.", san, d);
        } else snprintf(out->facts, sizeof out->facts, "They threaten %s.", san);
    }
    char q[600];
    if (llm_quip("The student must spot an opponent threat before moving. Warn them.", "Threat warning", out->facts, q, sizeof q)) {
        snprintf(out->quip, sizeof out->quip, "%s", q);
        out->from_llm = true;
    }
    return true;
}

void coach_hint(Game *g, int level, CoachMsg *out, int *hl_from, int *hl_to)
{
    memset(out, 0, sizeof *out);
    *hl_from = *hl_to = -1;
    const Pos *p = game_cur(g);
    game_analyze_pos(g, g->nply, COACH.analysis_ms * 2);
    const Analysis *a = &g->an[g->nply];
    if (!a->best) { snprintf(out->quip, sizeof out->quip, "There are no moves to hint at. The game is over!"); return; }
    Move m = a->best;
    int from = MV_FROM(m), to = MV_TO(m);
    char fsq[3], tsq[3], san[16];
    sq_name(from, fsq);
    sq_name(to, tsq);
    move_to_san(p, m, san);
    Pos t = *p;
    make_move(&t, m);
    bool check = in_check(&t, t.side);
    int cap = (MV_FLAGS(m) & F_CAP) ? ((MV_FLAGS(m) & F_EP) ? PAWN : piece_type(p->sq[to])) : 0;
    int ft[4];
    int fork = piece_type(t.sq[to]) != KING && !hanging_value(&t, to) ? count_forked(&t, to, ft) : 0;
    bool under_threat = false;
    for (int s = 0; s < 64; s++) {
        int8_t x = p->sq[s];
        if (x && piece_color(x) == p->side && piece_type(x) != KING && piece_type(x) != PAWN && hanging_value(p, s) >= 200) {
            under_threat = true;
            break;
        }
    }
    out->mood = MOOD_THINK;
    if (level <= 1) {
        if (a->score > MATE_BOUND) snprintf(out->quip, sizeof out->quip, "There's a forced mate here! Look for checks.");
        else if (cap && PIECE_VALUE[cap] >= 300) snprintf(out->quip, sizeof out->quip, "Something is up for grabs. Look at every capture.");
        else if (fork >= 2) snprintf(out->quip, sizeof out->quip, "One move can attack two things at once.");
        else if (check) snprintf(out->quip, sizeof out->quip, "A check might be very effective here.");
        else if (under_threat) snprintf(out->quip, sizeof out->quip, "One of your pieces is in trouble. Take care of it.");
        else if (MV_FLAGS(m) & F_CASTLE) snprintf(out->quip, sizeof out->quip, "Your king would like a safer home.");
        else snprintf(out->quip, sizeof out->quip, "No fireworks needed. Find a move that improves your position.");
        snprintf(out->facts, sizeof out->facts, "Type 'hint' again for a bigger hint.");
    } else if (level == 2) {
        snprintf(out->quip, sizeof out->quip, "Look at your %s on %s.", piece_name(piece_type(p->sq[from])), fsq);
        snprintf(out->facts, sizeof out->facts, "It's highlighted. Type 'hint' once more to see the move.");
        *hl_from = from;
    } else {
        snprintf(out->quip, sizeof out->quip, "Play %s.", san);
        char pv[128];
        game_pv_text(p, a->pv, a->pvlen, 6, pv, sizeof pv);
        snprintf(out->facts, sizeof out->facts, "Engine line: %s", pv);
        *hl_from = from;
        *hl_to = to;
    }
}

static void eval_text(int score_white, char *out, size_t cap)
{
    if (score_is_mate(score_white)) {
        int n = mate_in_moves(score_white);
        snprintf(out, cap, "%s has mate in %d", n > 0 ? "White" : "Black", n > 0 ? n : -n);
    } else snprintf(out, cap, "%+.2f", score_white / 100.0);
}

void coach_ask(Game *g, const char *question, CoachMsg *out)
{
    memset(out, 0, sizeof *out);
    const Pos *p = game_cur(g);
    game_analyze_pos(g, g->nply, COACH.analysis_ms * 2);
    const Analysis *a = &g->an[g->nply];
    char facts[1500] = "";
    int sw = p->side == WHITE ? a->score : -a->score;
    char ev[64];
    eval_text(sw, ev, sizeof ev);
    int mw = material(p, WHITE), mb = material(p, BLACK);
    appendf(facts, sizeof facts, "The student plays %s. It is move %d and %s is to move. ",
            g->human >= 0 ? side_name(g->human) : "both sides", p->fullmove, side_name(p->side));
    appendf(facts, sizeof facts, "Engine evaluation: %s (positive favours White). ", ev);
    if (mw != mb) appendf(facts, sizeof facts, "%s is up %d points of material. ", mw > mb ? "White" : "Black", abs(mw - mb) / 100);
    else appendf(facts, sizeof facts, "Material is equal. ");
    if (g->opening[0]) appendf(facts, sizeof facts, "Opening: %s. ", g->opening);
    if (a->best) {
        char san[16], pv[128];
        move_to_san(p, a->best, san);
        game_pv_text(p, a->pv, a->pvlen, 6, pv, sizeof pv);
        appendf(facts, sizeof facts, "Best move: %s. Main line: %s. ", san, pv);
    }
    if (g->nply > 0) {
        int lp = g->nply - 1;
        appendf(facts, sizeof facts, "Last move: %s", g->san[lp]);
        if (g->rev[lp].done && g->rev[lp].cls) appendf(facts, sizeof facts, " (%s)", CLASS_NAMES[g->rev[lp].cls]);
        appendf(facts, sizeof facts, ". ");
        if (g->rev[lp].done && g->rev[lp].cls >= CL_INACCURACY) {
            char f2[400];
            build_facts(g, lp, g->human < 0 || g->pos[lp].side == g->human, f2, sizeof f2);
            appendf(facts, sizeof facts, "About that move: %s ", f2);
        }
    }
    snprintf(out->facts, sizeof out->facts, "Eval %s%s%s", ev, a->best ? " | best " : "", "");
    if (a->best) {
        char san[16];
        move_to_san(p, a->best, san);
        appendf(out->facts, sizeof out->facts, "%s", san);
    }
    out->mood = MOOD_THINK;
    if (COACH.use_llm && llm_available()) {
        char prompt[3000], reply[1500];
        snprintf(prompt, sizeof prompt,
                 "STUDENT QUESTION: %s\nFACTS: %s\n"
                 "Answer the question as Coach Biscuit in at most three short sentences, using only FACTS. "
                 "If FACTS don't contain the answer, say so playfully and suggest typing hint or best.",
                 question, facts);
        if (llm_ask(prompt, reply, sizeof reply, 12000)) {
            sanitize_llm(reply, 420);
            snprintf(out->quip, sizeof out->quip, "%s", reply);
            out->from_llm = true;
            return;
        }
    }
    {
        char san[16] = "-", pv[128] = "";
        if (a->best) { move_to_san(p, a->best, san); game_pv_text(p, a->pv, a->pvlen, 5, pv, sizeof pv); }
        const char *who = sw > 60 ? "White is better" : sw < -60 ? "Black is better" : "it's roughly balanced";
        if (score_is_mate(sw)) who = "there's a forced mate on the board";
        snprintf(out->quip, sizeof out->quip,
                 "Free-form chat needs a local language model (Apple Intelligence or Ollama), but here's my read: %s. I'd play %s, with the idea %s.",
                 who, san, pv[0] ? pv : san);
    }
}

/* ------------------------------------------------------------------ */
/* stats                                                               */
/* ------------------------------------------------------------------ */

void coach_game_stats(const Game *g, int side, double *accuracy, int counts[CL_COUNT])
{
    memset(counts, 0, sizeof(int) * CL_COUNT);
    double sum = 0;
    int n = 0;
    for (int i = 0; i < g->nply; i++) {
        if (g->pos[i].side != side || !g->rev[i].done) continue;
        counts[g->rev[i].cls]++;
        sum += g->rev[i].accuracy;
        n++;
    }
    *accuracy = n ? sum / n : 0;
}

int coach_estimated_rating(double acc)
{
    static const double A[] = { 0, 40, 50, 60, 70, 80, 88, 93, 97, 100 };
    static const double R[] = { 100, 250, 400, 700, 1000, 1400, 1800, 2200, 2600, 2900 };
    for (int i = 1; i < 10; i++)
        if (acc <= A[i]) return (int)(R[i - 1] + (R[i] - R[i - 1]) * (acc - A[i - 1]) / (A[i] - A[i - 1]));
    return 2900;
}

void coach_review_summary(Game *g, int student, CoachMsg *out)
{
    memset(out, 0, sizeof *out);
    double acc;
    int counts[CL_COUNT];
    coach_game_stats(g, student, &acc, counts);
    const char *line;
    if (acc >= 90) { line = "That was a seriously clean game. I'm almost out of material to roast."; out->mood = MOOD_EXCITED; }
    else if (acc >= 78) { line = "Solid game with a few rough edges. Let's sand them down."; out->mood = MOOD_HAPPY; }
    else if (acc >= 62) { line = "Some good ideas, some fumbles. The key moments will show you where."; out->mood = MOOD_THINK; }
    else { line = "That one was a bit chaotic. Don't worry, chaos is my natural habitat. Let's clean it up."; out->mood = MOOD_WORRIED; }
    snprintf(out->quip, sizeof out->quip, "%s", line);
    snprintf(out->facts, sizeof out->facts, "Accuracy %.1f%%: %d best/great/brilliant, %d inaccuracies, %d mistakes, %d blunders.",
             acc, counts[CL_BEST] + counts[CL_GREAT] + counts[CL_BRILLIANT], counts[CL_INACCURACY],
             counts[CL_MISTAKE] + counts[CL_MISS], counts[CL_BLUNDER]);
    char event[256], q[600];
    snprintf(event, sizeof event, "The game review is complete. The student played %s.", side_name(student));
    if (llm_quip(event, "Game summary", out->facts, q, sizeof q)) {
        snprintf(out->quip, sizeof out->quip, "%s", q);
        out->from_llm = true;
    }
}

void coach_init(void) { }
