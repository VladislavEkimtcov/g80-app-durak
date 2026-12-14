/* durak_engine.c — C port of games/durak/durak_engine.py. See durak_engine.h. Each function names the
 * Python method it mirrors; keep the statement order identical (it decides list order and tie breaks). */
#include "durak_engine.h"

#include <stdio.h>
#include <string.h>

static const char *const RANK_STR[9] = { "6", "7", "8", "9", "10", "J", "Q", "K", "A" };
static const char SUIT_LETTER[4] = { 'S', 'H', 'D', 'C' };
static const char *const SUIT_SYM[4] = { "\xe2\x99\xa0", "\xe2\x99\xa5", "\xe2\x99\xa6", "\xe2\x99\xa3" };
/* sort_hand: suit_order = {'S': 0, 'C': 1, 'D': 2, 'H': 3}, indexed by our suit index S H D C */
static const int SUIT_ORDER[4] = { 0, 3, 2, 1 };

/* Card.to_str(): rank + suit letter. */
const char *dk_card_str(int card, char out[4])
{
    if (card < 0 || card >= DK_NCARDS) { strcpy(out, "?"); return out; }
    snprintf(out, 4, "%s%c", RANK_STR[DK_RANKI(card)], SUIT_LETTER[DK_SUIT(card)]);
    return out;
}

/* Card.rank_display(lang) */
const char *dk_rank_display(int card, const char *lang)
{
    static const char *const RU[4] = { "\xd0\x92", "\xd0\x94", "\xd0\x9a", "\xd0\xa2" };   /* В Д К Т */
    int ri = (card >= 0 && card < DK_NCARDS) ? DK_RANKI(card) : 0;
    if (lang && strcmp(lang, "ru") == 0 && ri >= 5)
        return RU[ri - 5];
    return RANK_STR[ri];
}

/* SUIT_SYMBOLS[suit] (UTF-8) */
const char *dk_suit_symbol(int suit) { return (suit >= 0 && suit < 4) ? SUIT_SYM[suit] : "?"; }
/* SUITS[suit] */
char dk_suit_letter(int suit) { return (suit >= 0 && suit < 4) ? SUIT_LETTER[suit] : '?'; }
/* Card.is_red() */
int dk_is_red(int card) { return DK_SUIT(card) == DK_H || DK_SUIT(card) == DK_D; }

/* Parse "10H" / "6S" (the to_str form). -1 if not a card. */
int dk_card_from_str(const char *s)
{
    size_t n;
    int ri, si;
    if (!s) return -1;
    n = strlen(s);
    if (n < 2 || n > 3) return -1;
    for (si = 0; si < 4; si++) if (s[n - 1] == SUIT_LETTER[si]) break;
    if (si == 4) return -1;
    for (ri = 0; ri < 9; ri++)
        if (strlen(RANK_STR[ri]) == n - 1 && strncmp(s, RANK_STR[ri], n - 1) == 0) return DK_CARD(si, ri);
    return -1;
}

/* Card.beats(self=a, other=b, trump_suit) */
int dk_beats(int a, int b, int trump_suit)
{
    if (a < 0 || b < 0 || a >= DK_NCARDS || b >= DK_NCARDS) return 0;
    if (DK_SUIT(a) == DK_SUIT(b)) return DK_VALUE(a) > DK_VALUE(b);
    if (DK_SUIT(a) == trump_suit && DK_SUIT(b) != trump_suit) return 1;
    return 0;
}

/* make_deck(): build S H D C x 6..A, random.shuffle. */
static void make_deck(g80_rng *r, uint8_t deck[DK_NCARDS])
{
    int i;
    for (i = 0; i < DK_NCARDS; i++) deck[i] = (uint8_t)i;
    g80_rng_shuffle(r, deck, DK_NCARDS, 1);
}

/* DurakGame.__init__(seed) */
void dk_game_init(dk_game *g, int has_seed, int64_t seed)
{
    g80_rng keep = g->rng;
    memset(g, 0, sizeof *g);
    g->rng = keep;
    if (has_seed) g80_rng_seed(&g->rng, seed);
    g->attacker = DK_PLAYER;
    g->defender = DK_BOT;
    g->winner = DK_WIN_NONE;
    g->st_key = DK_ST_NEW_GAME;
    dk_start_game(g);
}

/* set_status(key, *args) (status_msg is formatted on demand by dk_format_status) */
void dk_set_status(dk_game *g, int key, int n, int a0, int a1, int a2)
{
    g->st_key = key;
    g->st_n = n;
    g->st_a[0] = a0; g->st_a[1] = a1; g->st_a[2] = a2;
}

/* DurakGame.start_game() */
void dk_start_game(dk_game *g)
{
    int i, p_min = 999, b_min = 999, p_card = -1, b_card = -1;
    make_deck(&g->rng, g->deck);
    g->ndeck = DK_NCARDS;
    g->ndiscard = 0;
    g->ntable = 0;
    g->taking = 0;
    g->over = 0;
    g->winner = DK_WIN_NONE;
    g->bout = 1;

    g->trump_card = g->deck[0];
    g->trump_suit = DK_SUIT(g->trump_card);

    g->nhand[DK_PLAYER] = g->nhand[DK_BOT] = 0;
    for (i = 0; i < 6; i++) {
        if (g->ndeck) g->hand[DK_PLAYER][g->nhand[DK_PLAYER]++] = g->deck[--g->ndeck];
        if (g->ndeck) g->hand[DK_BOT][g->nhand[DK_BOT]++] = g->deck[--g->ndeck];
    }
    dk_sort_hand(g, DK_PLAYER);
    dk_sort_hand(g, DK_BOT);

    /* min(p_trumps, key=value): first minimum in hand order */
    for (i = 0; i < g->nhand[DK_PLAYER]; i++) {
        int c = g->hand[DK_PLAYER][i];
        if (DK_SUIT(c) == g->trump_suit && DK_VALUE(c) < p_min) { p_min = DK_VALUE(c); p_card = c; }
    }
    for (i = 0; i < g->nhand[DK_BOT]; i++) {
        int c = g->hand[DK_BOT][i];
        if (DK_SUIT(c) == g->trump_suit && DK_VALUE(c) < b_min) { b_min = DK_VALUE(c); b_card = c; }
    }
    if (p_min < b_min) {
        g->attacker = DK_PLAYER; g->defender = DK_BOT;
        dk_set_status(g, DK_ST_LOWEST_TRUMP_P, 1, p_card, 0, 0);
    } else if (b_min < p_min) {
        g->attacker = DK_BOT; g->defender = DK_PLAYER;
        dk_set_status(g, DK_ST_LOWEST_TRUMP_B, 1, b_card, 0, 0);
    } else {
        g->attacker = DK_PLAYER; g->defender = DK_BOT;
        dk_set_status(g, DK_ST_NO_TRUMPS, 0, 0, 0, 0);
    }
}

static int sort_key(int c, int trump)
{
    return (DK_SUIT(c) == trump ? 1000 : 0) + SUIT_ORDER[DK_SUIT(c)] * 100 + DK_VALUE(c);
}

/* sort_hand(pid): key (is_trump, suit_order, value); keys are unique, so a stable insertion sort is exact */
void dk_sort_hand(dk_game *g, int pid)
{
    uint8_t *h = g->hand[pid];
    int n = g->nhand[pid], i, j;
    for (i = 1; i < n; i++) {
        uint8_t c = h[i];
        int k = sort_key(c, g->trump_suit);
        for (j = i - 1; j >= 0 && sort_key(h[j], g->trump_suit) > k; j--) h[j + 1] = h[j];
        h[j + 1] = c;
    }
}

/* len(undefended_pairs()) */
int dk_undefended_count(const dk_game *g)
{
    int i, n = 0;
    for (i = 0; i < g->ntable; i++) if (g->tab_def[i] == DK_NOCARD) n++;
    return n;
}

/* undefended_pairs()[0][0], or -1 */
int dk_first_undefended(const dk_game *g)
{
    int i;
    for (i = 0; i < g->ntable; i++) if (g->tab_def[i] == DK_NOCARD) return i;
    return -1;
}

/* active_player() */
int dk_active_player(const dk_game *g)
{
    if (g->over) return -1;
    if (g->ntable == 0) return g->attacker;
    if (g->taking) return g->attacker;
    if (dk_undefended_count(g) > 0) return g->defender;
    return g->attacker;
}

/* rank in ranks_on_table() */
int dk_rank_on_table(const dk_game *g, int ranki)
{
    int i;
    for (i = 0; i < g->ntable; i++) {
        if (DK_RANKI(g->tab_atk[i]) == ranki) return 1;
        if (g->tab_def[i] != DK_NOCARD && DK_RANKI(g->tab_def[i]) == ranki) return 1;
    }
    return 0;
}

/* hands[pid].index(card) or -1 */
int dk_hand_index(const dk_game *g, int pid, int card)
{
    int i;
    if (pid < 0 || pid > 1) return -1;
    for (i = 0; i < g->nhand[pid]; i++) if (g->hand[pid][i] == card) return i;
    return -1;
}

static void hand_remove(dk_game *g, int pid, int card)
{
    int i = dk_hand_index(g, pid, card);
    if (i < 0) return;
    memmove(&g->hand[pid][i], &g->hand[pid][i + 1], (size_t)(g->nhand[pid] - i - 1));
    g->nhand[pid]--;
}

/* can_attack(pid, card) */
int dk_can_attack(const dk_game *g, int pid, int card)
{
    if (g->over) return 0;
    if (pid != g->attacker) return 0;
    if (dk_hand_index(g, pid, card) < 0) return 0;
    if (g->ntable >= 6) return 0;
    if (!g->taking && dk_undefended_count(g) >= g->nhand[g->defender]) return 0;
    if (g->ntable == 0) return 1;
    return dk_rank_on_table(g, DK_RANKI(card));
}

/* attack(pid, card) */
int dk_attack(dk_game *g, int pid, int card)
{
    if (!dk_can_attack(g, pid, card)) return 0;
    hand_remove(g, pid, card);
    g->tab_atk[g->ntable] = (uint8_t)card;
    g->tab_def[g->ntable] = DK_NOCARD;
    g->ntable++;
    dk_set_status(g, DK_ST_ATTACKED, 2, pid, card, 0);
    return 1;
}

/* can_defend(pid, defense_card, attack_card=None) */
int dk_can_defend(const dk_game *g, int pid, int card, int atk_card)
{
    int i;
    if (g->over) return 0;
    if (pid != g->defender) return 0;
    if (g->taking) return 0;
    if (dk_hand_index(g, pid, card) < 0) return 0;
    if (dk_undefended_count(g) == 0) return 0;
    if (atk_card >= 0) return dk_beats(card, atk_card, g->trump_suit);
    for (i = 0; i < g->ntable; i++)
        if (g->tab_def[i] == DK_NOCARD && dk_beats(card, g->tab_atk[i], g->trump_suit)) return 1;
    return 0;
}

/* defend(pid, defense_card, pair_index=None) */
int dk_defend(dk_game *g, int pid, int card, int pair_index)
{
    int target = -1, i, atk;
    if (g->over || pid != g->defender || g->taking) return 0;
    if (dk_hand_index(g, pid, card) < 0) return 0;
    if (dk_undefended_count(g) == 0) return 0;
    if (pair_index >= 0) {
        if (pair_index < g->ntable && g->tab_def[pair_index] == DK_NOCARD &&
            dk_beats(card, g->tab_atk[pair_index], g->trump_suit))
            target = pair_index;
    } else {
        for (i = 0; i < g->ntable; i++)
            if (g->tab_def[i] == DK_NOCARD && dk_beats(card, g->tab_atk[i], g->trump_suit)) { target = i; break; }
    }
    if (target < 0) return 0;
    hand_remove(g, pid, card);
    atk = g->tab_atk[target];
    g->tab_def[target] = (uint8_t)card;
    dk_set_status(g, DK_ST_DEFENDED, 3, pid, atk, card);
    return 1;
}

/* take(pid) */
int dk_take(dk_game *g, int pid)
{
    if (g->over || pid != g->defender || g->taking) return 0;
    if (g->ntable == 0) return 0;
    g->taking = 1;
    dk_set_status(g, DK_ST_TAKE_DECLARED, 1, pid, 0, 0);
    return 1;
}

/* _refill_single(pid) */
static void refill_single(dk_game *g, int pid)
{
    while (g->nhand[pid] < 6 && g->ndeck) g->hand[pid][g->nhand[pid]++] = g->deck[--g->ndeck];
}

/* _check_game_over() */
static int check_game_over(dk_game *g)
{
    int p_empty, b_empty;
    if (g->ndeck > 0) return 0;
    p_empty = g->nhand[DK_PLAYER] == 0;
    b_empty = g->nhand[DK_BOT] == 0;
    if (p_empty && b_empty) {
        g->over = 1; g->winner = DK_WIN_DRAW; dk_set_status(g, DK_ST_WIN_DRAW, 0, 0, 0, 0); return 1;
    } else if (p_empty) {
        g->over = 1; g->winner = DK_PLAYER; dk_set_status(g, DK_ST_WIN_PLAYER, 0, 0, 0, 0); return 1;
    } else if (b_empty) {
        g->over = 1; g->winner = DK_BOT; dk_set_status(g, DK_ST_WIN_BOT, 0, 0, 0, 0); return 1;
    }
    return 0;
}

/* _conclude_bito() */
static void conclude_bito(dk_game *g)
{
    int i, prev_def;
    for (i = 0; i < g->ntable; i++) {
        g->discard[g->ndiscard++] = g->tab_atk[i];
        if (g->tab_def[i] != DK_NOCARD) g->discard[g->ndiscard++] = g->tab_def[i];
    }
    g->ntable = 0;
    g->taking = 0;
    g->bout++;
    /* _refill_hands() */
    refill_single(g, g->attacker);
    refill_single(g, g->defender);
    dk_sort_hand(g, DK_PLAYER);
    dk_sort_hand(g, DK_BOT);
    if (check_game_over(g)) return;
    prev_def = g->defender;
    g->defender = g->attacker;
    g->attacker = prev_def;
    dk_set_status(g, DK_ST_BITO, 1, g->attacker, 0, 0);
}

/* _conclude_take() */
static void conclude_take(dk_game *g)
{
    int i, d = g->defender;
    for (i = 0; i < g->ntable; i++) {
        g->hand[d][g->nhand[d]++] = g->tab_atk[i];
        if (g->tab_def[i] != DK_NOCARD) g->hand[d][g->nhand[d]++] = g->tab_def[i];
    }
    dk_sort_hand(g, d);
    g->ntable = 0;
    g->taking = 0;
    g->bout++;
    refill_single(g, g->attacker);
    dk_sort_hand(g, g->attacker);
    if (check_game_over(g)) return;
    dk_set_status(g, DK_ST_TAKEN, 1, g->attacker, 0, 0);
}

/* pass_turn(pid) */
int dk_pass_turn(dk_game *g, int pid)
{
    if (g->over || pid != g->attacker) return 0;
    if (g->ntable == 0) return 0;
    if (g->taking) { conclude_take(g); return 1; }
    if (dk_undefended_count(g) > 0) return 0;
    conclude_bito(g);
    return 1;
}

/* ---------------------------------------------------------------- DurakAI */

static dk_move mv(int kind, int card, int pair) { dk_move m; m.kind = kind; m.card = card; m.pair = pair; return m; }

/* DurakAI._decide_attack */
static dk_move decide_attack(const dk_game *g, int bot)
{
    const uint8_t *hand = g->hand[bot];
    int n = g->nhand[bot], i, best = -1;
    uint8_t valid[DK_NCARDS];
    int nvalid = 0;

    if (n == 0) return mv(DK_MV_PASS, -1, -1);

    if (g->ntable == 0) {
        for (i = 0; i < n; i++)
            if (DK_SUIT(hand[i]) != g->trump_suit && (best < 0 || DK_VALUE(hand[i]) < DK_VALUE(best))) best = hand[i];
        if (best < 0)
            for (i = 0; i < n; i++) if (best < 0 || DK_VALUE(hand[i]) < DK_VALUE(best)) best = hand[i];
        return mv(DK_MV_ATTACK, best, -1);
    }

    for (i = 0; i < n; i++) if (dk_can_attack(g, bot, hand[i])) valid[nvalid++] = hand[i];
    if (nvalid == 0) return mv(DK_MV_PASS, -1, -1);

    if (g->taking) {
        for (i = 0; i < nvalid; i++)
            if (DK_SUIT(valid[i]) != g->trump_suit && DK_VALUE(valid[i]) <= 10 &&
                (best < 0 || DK_VALUE(valid[i]) < DK_VALUE(best)))
                best = valid[i];
        if (best >= 0) return mv(DK_MV_ATTACK, best, -1);
        return mv(DK_MV_PASS, -1, -1);
    }

    {
        int has_non_trump = 0;
        for (i = 0; i < nvalid; i++) if (DK_SUIT(valid[i]) != g->trump_suit) { has_non_trump = 1; break; }
        if (has_non_trump) {
            if (g->ndeck > 6) {
                for (i = 0; i < nvalid; i++)
                    if (DK_SUIT(valid[i]) != g->trump_suit && DK_VALUE(valid[i]) <= 12 &&
                        (best < 0 || DK_VALUE(valid[i]) < DK_VALUE(best)))
                        best = valid[i];
                if (best >= 0) return mv(DK_MV_ATTACK, best, -1);
            } else {
                for (i = 0; i < nvalid; i++)
                    if (DK_SUIT(valid[i]) != g->trump_suit && (best < 0 || DK_VALUE(valid[i]) < DK_VALUE(best)))
                        best = valid[i];
                return mv(DK_MV_ATTACK, best, -1);
            }
        }
    }

    if (g->ndeck == 0 && n <= 3) {
        for (i = 0; i < nvalid; i++)
            if (DK_SUIT(valid[i]) == g->trump_suit && (best < 0 || DK_VALUE(valid[i]) < DK_VALUE(best)))
                best = valid[i];
        if (best >= 0) return mv(DK_MV_ATTACK, best, -1);
    }
    return mv(DK_MV_PASS, -1, -1);
}

/* DurakAI._decide_defense */
static dk_move decide_defense(const dk_game *g, int bot)
{
    const uint8_t *hand = g->hand[bot];
    int n = g->nhand[bot], i, pair_idx, atk, best_nt = -1, best_t = -1;

    pair_idx = dk_first_undefended(g);
    if (pair_idx < 0) return mv(DK_MV_WAIT, -1, -1);
    atk = g->tab_atk[pair_idx];

    for (i = 0; i < n; i++) {
        int c = hand[i];
        if (!dk_can_defend(g, bot, c, atk)) continue;
        if (DK_SUIT(c) != g->trump_suit) {
            if (best_nt < 0 || DK_VALUE(c) < DK_VALUE(best_nt)) best_nt = c;
        } else {
            if (best_t < 0 || DK_VALUE(c) < DK_VALUE(best_t)) best_t = c;
        }
    }
    if (best_nt < 0 && best_t < 0) return mv(DK_MV_TAKE, -1, -1);
    if (best_nt >= 0) return mv(DK_MV_DEFEND, best_nt, pair_idx);
    if (DK_SUIT(atk) != g->trump_suit) {
        if (g->ndeck > 12 && DK_VALUE(best_t) >= 13) return mv(DK_MV_TAKE, -1, -1);
        return mv(DK_MV_DEFEND, best_t, pair_idx);
    }
    return mv(DK_MV_DEFEND, best_t, pair_idx);
}

/* DurakAI(bot_id).decide_move(game) */
dk_move dk_ai_decide(const dk_game *g, int bot_id)
{
    if (g->over) return mv(DK_MV_WAIT, -1, -1);
    if (dk_active_player(g) != bot_id) return mv(DK_MV_WAIT, -1, -1);
    if (bot_id == g->attacker) return decide_attack(g, bot_id);
    return decide_defense(g, bot_id);
}

/* the action dispatch of selftest() / check_bot_turn() */
int dk_apply(dk_game *g, int pid, dk_move m)
{
    switch (m.kind) {
    case DK_MV_ATTACK: return dk_attack(g, pid, m.card);
    case DK_MV_DEFEND: return dk_defend(g, pid, m.card, m.pair);
    case DK_MV_TAKE:   return dk_take(g, pid);
    case DK_MV_PASS:   return dk_pass_turn(g, pid);
    default:           return 0;
    }
}

/* ---------------------------------------------------------------- status text */

/* c_str(card) of format_status */
static const char *c_str(int card, const char *lang, char *buf, size_t n)
{
    if (card < 0 || card >= DK_NCARDS) { snprintf(buf, n, "%d", card); return buf; }
    snprintf(buf, n, "%s%s", dk_rank_display(card, lang), dk_suit_symbol(DK_SUIT(card)));
    return buf;
}

/* format_status(lang) */
const char *dk_format_status(const dk_game *g, const char *lang, char *out, size_t outlen)
{
    char c0[16], c1[16];
    const int *a = g->st_a;
    int ru = lang && strcmp(lang, "ru") == 0;
    int you = a[0] == DK_PLAYER;
    if (!out || outlen == 0) return out;
    out[0] = 0;
    if (ru) {
        switch (g->st_key) {
        case DK_ST_NEW_GAME: snprintf(out, outlen, "Новая игра. Удачи!"); break;
        case DK_ST_LOWEST_TRUMP_P:
            snprintf(out, outlen, "У вас младший козырь (%s). Ваш ход!", c_str(a[0], lang, c0, sizeof c0)); break;
        case DK_ST_LOWEST_TRUMP_B:
            snprintf(out, outlen, "У бота младший козырь (%s). Бот атакует!", c_str(a[0], lang, c0, sizeof c0)); break;
        case DK_ST_NO_TRUMPS: snprintf(out, outlen, "Козырей на руках нет. Вы ходите первым!"); break;
        case DK_ST_ATTACKED:
            snprintf(out, outlen, "%s: ход картой %s.", you ? "Вы" : "Бот", c_str(a[1], lang, c0, sizeof c0)); break;
        case DK_ST_DEFENDED:
            snprintf(out, outlen, "%s: отбито %s картой %s.", you ? "Вы" : "Бот", c_str(a[1], lang, c0, sizeof c0),
                     c_str(a[2], lang, c1, sizeof c1));
            break;
        case DK_ST_TAKE_DECLARED:
            snprintf(out, outlen, "%s: беру карты. Можно подкинуть еще.", you ? "Вы" : "Бот"); break;
        case DK_ST_BITO: snprintf(out, outlen, "Бито! Чистый стол. %s ход.", you ? "Ваш" : "Бота"); break;
        case DK_ST_TAKEN: snprintf(out, outlen, "Карты взяты. %s ходит снова.", you ? "Вы" : "Бот"); break;
        case DK_ST_WIN_PLAYER: snprintf(out, outlen, "ВЫ ПОБЕДИЛИ! Бот остался в Дураках!"); break;
        case DK_ST_WIN_BOT: snprintf(out, outlen, "БОТ ПОБЕДИЛ! Вы остались в Дураках!"); break;
        case DK_ST_WIN_DRAW: snprintf(out, outlen, "Ничья! Карты закончились у обоих игроков."); break;
        default: break;
        }
    } else {
        switch (g->st_key) {
        case DK_ST_NEW_GAME: snprintf(out, outlen, "New Game. Good luck!"); break;
        case DK_ST_LOWEST_TRUMP_P:
            snprintf(out, outlen, "You have lowest trump (%s). Your turn to attack!", c_str(a[0], lang, c0, sizeof c0));
            break;
        case DK_ST_LOWEST_TRUMP_B:
            snprintf(out, outlen, "Bot has lowest trump (%s). Bot attacks!", c_str(a[0], lang, c0, sizeof c0)); break;
        case DK_ST_NO_TRUMPS: snprintf(out, outlen, "No trumps held. You attack first!"); break;
        case DK_ST_ATTACKED:
            snprintf(out, outlen, "%s attacked with %s.", you ? "You" : "Bot", c_str(a[1], lang, c0, sizeof c0)); break;
        case DK_ST_DEFENDED:
            snprintf(out, outlen, "%s defended %s with %s.", you ? "You" : "Bot", c_str(a[1], lang, c0, sizeof c0),
                     c_str(a[2], lang, c1, sizeof c1));
            break;
        case DK_ST_TAKE_DECLARED:
            snprintf(out, outlen, "%s gave up and will take cards. Attacker may toss more.", you ? "You" : "Bot"); break;
        case DK_ST_BITO:
            snprintf(out, outlen, "Bout cleared (Bito)! %s turn to attack.", you ? "Your" : "Bot's"); break;
        case DK_ST_TAKEN: snprintf(out, outlen, "Cards taken! %s attacks again.", you ? "You" : "Bot"); break;
        case DK_ST_WIN_PLAYER: snprintf(out, outlen, "YOU WIN! Bot is the Durak!"); break;
        case DK_ST_WIN_BOT: snprintf(out, outlen, "BOT WINS! You are the Durak!"); break;
        case DK_ST_WIN_DRAW: snprintf(out, outlen, "Game Draw! Both players ran out of cards."); break;
        default: break;
        }
    }
    return out;
}

/* ---------------------------------------------------------------- validation (save loader) */

int dk_validate(const dk_game *g)
{
    int seen[DK_NCARDS], i, p, total = 0;
    memset(seen, 0, sizeof seen);
#define DK_MARK(c) do { int c_ = (c); if (c_ < 0 || c_ >= DK_NCARDS || seen[c_]++) return 0; total++; } while (0)
    if (g->ndeck < 0 || g->ndeck > DK_NCARDS || g->ndiscard < 0 || g->ndiscard > DK_NCARDS) return 0;
    if (g->ntable < 0 || g->ntable > DK_MAXTABLE) return 0;
    for (p = 0; p < 2; p++) if (g->nhand[p] < 0 || g->nhand[p] > DK_NCARDS) return 0;
    for (i = 0; i < g->ndeck; i++) DK_MARK(g->deck[i]);
    for (i = 0; i < g->ndiscard; i++) DK_MARK(g->discard[i]);
    for (p = 0; p < 2; p++) for (i = 0; i < g->nhand[p]; i++) DK_MARK(g->hand[p][i]);
    for (i = 0; i < g->ntable; i++) {
        DK_MARK(g->tab_atk[i]);
        if (g->tab_def[i] != DK_NOCARD) DK_MARK(g->tab_def[i]);
    }
#undef DK_MARK
    if (total != DK_NCARDS) return 0;
    if (g->trump_card >= DK_NCARDS || g->trump_suit != DK_SUIT(g->trump_card)) return 0;
    if (g->ndeck > 0 && g->deck[0] != g->trump_card) return 0;
    if (!((g->attacker == 0 && g->defender == 1) || (g->attacker == 1 && g->defender == 0))) return 0;
    if (g->taking && g->ntable == 0) return 0;
    if (g->over != 0 && g->over != 1) return 0;
    if (g->over && !(g->winner == DK_WIN_DRAW || g->winner == DK_PLAYER || g->winner == DK_BOT)) return 0;
    if (!g->over && g->winner != DK_WIN_NONE) return 0;
    if (g->bout < 1 || g->bout > 100000) return 0;
    if (g->st_key < 0 || g->st_key >= DK_ST_COUNT) return 0;
    return 1;
}
