/* durak_engine.h — C port of games/durak/durak_engine.py (Podkidnoy Durak, 2 players, 36 cards).
 *
 * The Python file is the oracle: every function here mirrors the method of the same name there, including
 * list order (hands, table, deck), first-minimum tie breaking of min(), and the use of the random stream
 * (only make_deck() draws from it: one random.shuffle of the 36 cards per start_game()).
 * apps/durak/test_diff.py plays 10,000 seeded AI-vs-AI games in both and compares every move.
 *
 * Cards are bytes 0..35: suit_index * 9 + rank_index, with SUITS = S H D C (the order make_deck() builds
 * the deck in) and ranks 6 7 8 9 10 J Q K A; value = rank_index + 6. DK_NOCARD = no card.
 */
#ifndef DURAK_ENGINE_H
#define DURAK_ENGINE_H

#include <stddef.h>
#include <stdint.h>
#include "g80_rng.h"

#define DK_PLAYER 0
#define DK_BOT 1
#define DK_NOCARD 255
#define DK_NCARDS 36
#define DK_MAXTABLE 6

/* winner values (Python: None, 0, 1, -1) */
#define DK_WIN_NONE (-2)
#define DK_WIN_DRAW (-1)

#define DK_SUIT(c)  ((c) / 9)
#define DK_RANKI(c) ((c) % 9)
#define DK_VALUE(c) (DK_RANKI(c) + 6)
#define DK_CARD(suit, ranki) ((uint8_t)((suit) * 9 + (ranki)))

enum { DK_S = 0, DK_H = 1, DK_D = 2, DK_C = 3 };

/* status keys, as DurakGame.set_status(key, *args) */
typedef enum {
    DK_ST_NEW_GAME = 0, DK_ST_LOWEST_TRUMP_P, DK_ST_LOWEST_TRUMP_B, DK_ST_NO_TRUMPS, DK_ST_ATTACKED,
    DK_ST_DEFENDED, DK_ST_TAKE_DECLARED, DK_ST_BITO, DK_ST_TAKEN, DK_ST_WIN_PLAYER, DK_ST_WIN_BOT,
    DK_ST_WIN_DRAW, DK_ST_COUNT
} dk_status;

typedef struct dk_game {
    g80_rng rng;                 /* the module-level `random` instance of the oracle */
    uint8_t deck[DK_NCARDS];     /* deck[0] = trump card (bottom); draws pop() from the end */
    int ndeck;
    uint8_t trump_card;
    int trump_suit;
    uint8_t discard[DK_NCARDS];
    int ndiscard;
    uint8_t hand[2][DK_NCARDS];
    int nhand[2];
    int attacker, defender;
    uint8_t tab_atk[DK_MAXTABLE], tab_def[DK_MAXTABLE];   /* tab_def = DK_NOCARD while undefended */
    int ntable;
    int taking;                  /* defender_taking */
    int over;                    /* game_over */
    int winner;                  /* DK_WIN_NONE, DK_PLAYER, DK_BOT, DK_WIN_DRAW */
    int bout;                    /* bout_count */
    int st_key;                  /* dk_status */
    int st_a[3];                 /* status args: player ids or cards, as set_status got them */
    int st_n;
} dk_game;

/* AI / driver move: ('attack', card), ('defend', card, pair_idx), ('take',), ('pass',), ('wait',) */
typedef enum { DK_MV_WAIT = 0, DK_MV_ATTACK, DK_MV_DEFEND, DK_MV_TAKE, DK_MV_PASS } dk_mvkind;
typedef struct dk_move { int kind; int card; int pair; } dk_move;

/* Card text. dk_card_str: "10H" (Card.to_str / repr). dk_rank_display: "10", or the Russian letters
 * В Д К Т for J Q K A when lang is "ru" (UTF-8). dk_suit_symbol: ♠ ♥ ♦ ♣ (UTF-8). */
const char *dk_card_str(int card, char out[4]);
const char *dk_rank_display(int card, const char *lang);
const char *dk_suit_symbol(int suit);
char        dk_suit_letter(int suit);
int         dk_card_from_str(const char *s);   /* "10H" -> card, -1 if invalid */
int         dk_beats(int a, int b, int trump_suit); /* Card.beats(self=a, other=b) */
int         dk_is_red(int card);

/* DurakGame(seed): has_seed != 0 -> random.seed(seed); then start_game(). Without a seed the rng keeps
 * whatever state g->rng already has (the caller seeds it, e.g. from the clock). */
void dk_game_init(dk_game *g, int has_seed, int64_t seed);
void dk_start_game(dk_game *g);                   /* new deal from the current rng stream */
void dk_set_status(dk_game *g, int key, int n, int a0, int a1, int a2);
void dk_sort_hand(dk_game *g, int pid);
int  dk_active_player(const dk_game *g);          /* -1 = None (game over) */
int  dk_undefended_count(const dk_game *g);
int  dk_first_undefended(const dk_game *g);       /* pair index, -1 if none */
int  dk_rank_on_table(const dk_game *g, int ranki);
int  dk_hand_index(const dk_game *g, int pid, int card);   /* -1 if not in hand */
int  dk_can_attack(const dk_game *g, int pid, int card);
int  dk_attack(dk_game *g, int pid, int card);
int  dk_can_defend(const dk_game *g, int pid, int card, int atk_card);   /* atk_card -1 = any */
int  dk_defend(dk_game *g, int pid, int card, int pair_index);            /* pair_index -1 = None */
int  dk_take(dk_game *g, int pid);
int  dk_pass_turn(dk_game *g, int pid);

/* DurakAI(bot_id).decide_move(game) */
dk_move dk_ai_decide(const dk_game *g, int bot_id);
/* selftest dispatch: apply move m as player pid; returns the engine method's result (0 = refused). */
int dk_apply(dk_game *g, int pid, dk_move m);

/* format_status(lang) into out (UTF-8, always NUL-terminated); returns out. */
const char *dk_format_status(const dk_game *g, const char *lang, char *out, size_t outlen);

/* Validate a game state (cards unique, all 36 accounted for, counts in range, roles consistent).
 * Returns 1 if it is a state the engine can continue from. Used by the save loader. */
int dk_validate(const dk_game *g);

#endif
