/* durakapp.c — Durak against the bot, an app of the "Apps" launcher (libg80app, spec 50).
 *
 * Port of games/durak/durak.py to the 1280x627 content area: opponent stack (top left), deck + trump
 * (top right), attack/defence banner and status line (top centre), the bout table, the player's hand,
 * TAKE (bottom left) and PASS / DONE (bottom right), a pause menu (record, resume, new game, language,
 * quit). Rules and bot: durak_engine.c (move-for-move identical to durak_engine.py).
 *
 * Controls (durak.py header plan, now with the UISM keys):
 *   jog spin / LEFT / RIGHT  select a card in the hand        push  play the selected card
 *   UP    play the selected card, or end the turn (pass / done) when it cannot be played
 *   DOWN  take the cards                                       BACK / MENU  open the menu
 *   in the menu: spin / UP / DOWN move the focus, push activates, BACK closes the app (back-unhandled)
 *   touch: tap a card = select, tap the selected card or the table = play (or pass), drag along the hand
 *   = select; the corner buttons; the MENU button.
 *
 * Deviations from durak.py (reported in the agent report): the bot plays every move it has, 0.7 s apart
 * (durak.py's step_bot made only one, which stalled the game when the bot had to toss in or attack again);
 * a game ended by the player's own move is counted in the record too; the game in progress is saved in
 * save/game.txt and resumed.
 *
 * Environment (besides the SDK's): G80_DURAK_SEED = fixed deal seed (tests), G80_DURAK_BOT_MS = bot delay.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <unistd.h>

#include "g80app.h"
#include "g80_safety.h"
#include "durak_engine.h"
#include "durak_save.h"
#include "cards.h"

/* ---------------------------------------------------------------- layout (content area 1280x627) */
#define W 1280
#define H 627
#define HAND_CW 112
#define HAND_CH 162
#define HAND_Y 452          /* top of an unselected hand card */
#define HAND_LIFT 26
#define HAND_X0 240         /* hand spans 240..1040 */
#define HAND_W 800
#define TABLE_CW 98
#define TABLE_CH 142
#define TABLE_X0 240
#define TABLE_COL 138
#define TABLE_ATK_Y 134
#define TABLE_DEF_Y 192
#define ARENA_X 226
#define ARENA_Y 120
#define ARENA_W 828
#define ARENA_H 300
#define BTN_Y 400
#define BTN_W 200
#define BTN_H 211
#define TAKE_X 16
#define PASS_X 1064
#define MENU_X 214
#define MENU_Y 8
#define MENU_W 150
#define MENU_H 100
#define BANNER_X 384
#define BANNER_Y 10
#define BANNER_W 512
#define BANNER_H 56
/* pause menu */
#define MOD_X 360
#define MOD_Y 20
#define MOD_W 560
#define MOD_H 590
#define MOD_BTN_X (MOD_X + 50)
#define MOD_BTN_W (MOD_W - 100)
#define MOD_BTN_H 96
#define MOD_BTN_Y0 (MOD_Y + 158)
#define MOD_BTN_GAP 10

/* ---------------------------------------------------------------- strings (durak.py STRINGS + titles) */
enum {
    S_CPU, S_ATTACKING, S_DEFENDING, S_TAKING, S_TABLE_READY, S_WAITING_BOT, S_PASS_DONE, S_PASS_SUB,
    S_TAKE_CARDS, S_TAKE_SUB, S_MENU_BTN, S_MENU_TITLE, S_RESUME, S_NEW_GAME, S_QUIT, S_RECORD, S_WINS,
    S_LOSSES, S_WIN_RATE, S_LANG_LABEL, S_GAME_WIN, S_GAME_LOSS, S_GAME_DRAW, S_T_YOUR, S_T_BOT, S_T_WON,
    S_T_LOST, S_T_DRAW, S_COUNT
};
static const char *const STR_EN[S_COUNT] = {
    "CPU", "ATTACKING", "DEFENDING", "TAKING CARDS", "Your turn \xe2\x80\x94 Select a card and press UP (or tap table)",
    "Bot is thinking...", "PASS / DONE", "End Turn (UP)", "TAKE CARDS", "Pick Up (DOWN)", "MENU", "PAUSE & MENU",
    "RESUME GAME", "NEW GAME", "QUIT TO CAR", "PLAYER RECORD", "Wins: %ld", "Losses: %ld", "Win Rate: %ld%%",
    "Language: ENGLISH", "VICTORY! You won the game!", "DEFEAT! Bot won the game.", "DRAW! Game over.",
    "Your turn", "Bot's turn", "You won", "You lost", "Draw",
};
static const char *const STR_RU[S_COUNT] = {
    "БОТ", "АТАКУЕТЕ", "ЗАЩИТА", "БЕРЁТ КАРТЫ", "Ваш ход — Выберите карту и ВВЕРХ", "Бот думает...",
    "БИТО / ПАС", "Завершить (ВВЕРХ)", "ВЗЯТЬ", "Забрать (ВНИЗ)", "МЕНЮ", "ПАУЗА И МЕНЮ", "ПРОДОЛЖИТЬ",
    "НОВАЯ ИГРА", "ВЫХОД В МЕНЮ", "СТАТИСТИКА", "Победы: %ld", "Поражения: %ld", "Победы: %ld%%",
    "Язык: РУССКИЙ", "ПОБЕДА! Вы выиграли!", "ПОРАЖЕНИЕ! Бот выиграл.", "НИЧЬЯ! Игра окончена.",
    "Ваш ход", "Ход бота", "Вы выиграли", "Вы проиграли", "Ничья",
};

typedef struct durak_app {
    g80_app *a;
    dk_game g;
    dk_stats stats;
    int sel;                  /* selected card index in the player's hand */
    int menu;                 /* pause menu open */
    int menu_focus;           /* 0 resume, 1 new game, 2 language, 3 quit */
    char lang[4];             /* "en" / "ru" */
    int bot_timer;            /* pending bot move timer id, 0 = none */
    unsigned bot_ms;
    int counted;              /* this game's result is already in the record */
    int ptr_down, dragged;
    g80_safety safety;
    char title[64];
} durak_app;

static const char *S(const durak_app *d, int id) { return strcmp(d->lang, "ru") == 0 ? STR_RU[id] : STR_EN[id]; }

static g80_safety_style durak_safety_style(const durak_app *d)
{
    g80_safety_style st = g80_safety_style_dark();
    /* Match Durak's green felt + warm gold trim aesthetic */
    st.scrim       = 0x051009e2u;
    st.card_bg     = 0x0c2114ffu;
    st.card_border = 0xe6bf59d8u;
    st.badge_bg    = 0x33270bffu;
    st.badge_text  = 0xffd166ffu;
    st.accent      = 0xf5b841ffu;
    st.title_col   = 0xfff8e7ffu;
    st.body_col    = 0xd8e5dbffu;
    st.hint_col    = 0x9bb3a1ffu;
    st.btn_fill    = 0x1e7d38ffu;
    st.btn_pressed = 0x145726ffu;
    st.btn_text    = 0xffffffffu;
    st.btn_focus   = 0xffd166ffu;
    if (strcmp(d->lang, "ru") == 0) {
        st.badge_not_parked = "НЕ В РЕЖИМЕ P";
        st.badge_unknown    = "СТАТУС ПАРКОВКИ НЕИЗВЕСТЕН";
        st.title            = "Предупреждение";
        st.body             = "Не используйте игру за рулём, пока автомобиль не в режиме Park (P). "
                              "Переведите коробку в P или подтвердите, что вы пассажир.";
        st.btn_label        = "Я пассажир";
        st.hint             = "PUSH или касание — продолжить   \xc2\xb7   BACK — выход";
    }
    return st;
}

/* ---------------------------------------------------------------- persistence */

/* Write save/save.txt (durak.py format) atomically. */
static void save_stats(durak_app *d)
{
    char path[512], buf[128];
    size_t n = dk_stats_format(&d->stats, buf, sizeof buf);
    if (n && g80_save_path(d->a, "save.txt", path, sizeof path)) g80_write_atomic(path, buf, n);
}

/* Write save/game.txt (the game in progress) atomically. */
static void save_game(durak_app *d)
{
    char path[512], buf[2048];
    size_t n = dk_game_format(&d->g, d->sel, buf, sizeof buf);
    if (n && g80_save_path(d->a, "game.txt", path, sizeof path)) g80_write_atomic(path, buf, n);
}

/* Import a card save once, load the record and the game in progress (or deal a new game). */
static void load_all(durak_app *d)
{
    char path[512], cands[24][256];
    size_t len;
    char *buf;
    int n;
    if (g80_save_path(d->a, "save.txt", path, sizeof path)) {
        n = dk_import_candidates(cands, 24);
        dk_import_save(path, cands, n);
        buf = g80_read_file(path, 4096, &len);
        if (buf) { dk_stats_parse(&d->stats, buf, len); free(buf); }
    }
    if (g80_save_path(d->a, "game.txt", path, sizeof path)) {
        buf = g80_read_file(path, 8192, &len);
        if (buf) {
            if (dk_game_parse(&d->g, &d->sel, buf, len) == 0) {
                d->counted = d->g.over;   /* a finished game was counted when it ended */
                free(buf);
                g80_log("durak: resumed game (bout %d, deck %d)", d->g.bout, d->g.ndeck);
                return;
            }
            g80_log("durak: game.txt invalid, new game");
            free(buf);
        }
    }
    dk_game_init(&d->g, 0, 0);
    d->sel = 0;
}

/* ---------------------------------------------------------------- game flow */

static void update_title(durak_app *d)
{
    const char *t;
    if (d->g.over) t = S(d, d->g.winner == DK_PLAYER ? S_T_WON : d->g.winner == DK_BOT ? S_T_LOST : S_T_DRAW);
    else t = S(d, dk_active_player(&d->g) == DK_PLAYER ? S_T_YOUR : S_T_BOT);
    if (strcmp(t, d->title) != 0) {
        snprintf(d->title, sizeof d->title, "%s", t);
        g80_set_title(d->a, t);
    }
}

/* After any move: count a finished game once, save, keep sel in range, retitle, redraw. */
static void after_move(durak_app *d)
{
    int n = d->g.nhand[DK_PLAYER];
    if (d->sel >= n) d->sel = n > 0 ? n - 1 : 0;
    if (d->g.over && !d->counted) {
        d->counted = 1;
        if (d->g.winner == DK_PLAYER) d->stats.wins++;
        else if (d->g.winner == DK_BOT) d->stats.losses++;
        else d->stats.draws++;
        save_stats(d);
    }
    save_game(d);
    update_title(d);
    g80_redraw(d->a);
}

static void schedule_bot(durak_app *d);

/* One bot move (check_bot_turn / step_bot); schedules the next one if the bot is still to act. */
static void bot_fire(g80_app *a, void *ud)
{
    durak_app *d = ud;
    (void)a;
    d->bot_timer = 0;
    if (d->g.over || dk_active_player(&d->g) != DK_BOT) return;
    if (!dk_apply(&d->g, DK_BOT, dk_ai_decide(&d->g, DK_BOT))) {
        g80_log("durak: bot move refused (should not happen)");
        return;
    }
    after_move(d);
    schedule_bot(d);
}

static void schedule_bot(durak_app *d)
{
    if (d->bot_timer || d->g.over || dk_active_player(&d->g) != DK_BOT) return;
    d->bot_timer = g80_timer_add(d->a, d->bot_ms, 0, 0, bot_fire, d);
}

static void player_moved(durak_app *d)
{
    after_move(d);
    schedule_bot(d);
}

/* play_selected_card(): 1 if a card was played */
static int play_selected(durak_app *d)
{
    dk_game *g = &d->g;
    int card;
    if (g->nhand[DK_PLAYER] == 0 || d->sel >= g->nhand[DK_PLAYER]) return 0;
    card = g->hand[DK_PLAYER][d->sel];
    if (dk_active_player(g) != DK_PLAYER) return 0;
    if (g->attacker == DK_PLAYER) {
        if (dk_can_attack(g, DK_PLAYER, card) && dk_attack(g, DK_PLAYER, card)) { player_moved(d); return 1; }
    } else if (g->defender == DK_PLAYER) {
        if (dk_can_defend(g, DK_PLAYER, card, -1) && dk_defend(g, DK_PLAYER, card, -1)) { player_moved(d); return 1; }
    }
    return 0;
}

/* do_pass() */
static void do_pass(durak_app *d)
{
    dk_game *g = &d->g;
    if (g->over || g->attacker != DK_PLAYER) return;
    if (g->taking || dk_undefended_count(g) == 0) {
        if (dk_pass_turn(g, DK_PLAYER)) { d->sel = 0; player_moved(d); }
    }
}

/* do_take() */
static void do_take(durak_app *d)
{
    dk_game *g = &d->g;
    if (g->over) return;
    if (g->defender == DK_PLAYER && !g->taking && g->ntable > 0) {
        if (dk_take(g, DK_PLAYER)) player_moved(d);
    }
}

/* do_up_action(): play the selected card, else pass / done */
static void do_up(durak_app *d)
{
    if (d->g.over) return;
    if (!play_selected(d)) do_pass(d);
}

static void new_game(durak_app *d)
{
    if (d->bot_timer) { g80_timer_cancel(d->a, d->bot_timer); d->bot_timer = 0; }
    dk_start_game(&d->g);
    d->sel = 0;
    d->menu = 0;
    d->counted = 0;
    after_move(d);
    schedule_bot(d);
}

static void select_card(durak_app *d, int delta)
{
    int n = d->g.nhand[DK_PLAYER];
    if (n <= 0) return;
    d->sel = ((d->sel + delta) % n + n) % n;
    g80_redraw(d->a);
}

static void toggle_lang(durak_app *d)
{
    snprintf(d->lang, sizeof d->lang, "%s", strcmp(d->lang, "ru") == 0 ? "en" : "ru");
    g80_safety_style st = durak_safety_style(d);
    g80_safety_set_style(&d->safety, &st);
    d->title[0] = 0;
    update_title(d);
    g80_redraw(d->a);
}

static void quit_app(durak_app *d)
{
    save_stats(d);
    save_game(d);
    g80_quit(d->a);
}

static void menu_activate(durak_app *d, int i)
{
    switch (i) {
    case 0: d->menu = 0; g80_redraw(d->a); break;
    case 1: new_game(d); break;
    case 2: toggle_lang(d); break;
    case 3: quit_app(d); break;
    default: break;
    }
}

/* ---------------------------------------------------------------- hand geometry (durak.py on_click) */

static void hand_geom(int n, double *start_x, double *spacing)
{
    double hand_w = n * (HAND_CW + 18) < HAND_W ? n * (HAND_CW + 18) : HAND_W;
    *start_x = HAND_X0 + (HAND_W - hand_w) / 2.0;
    *spacing = n > 1 ? (hand_w - HAND_CW) / (n - 1) : 0;
}

/* index of the topmost hand card under x (scan right to left), -1 if none */
static int hand_hit(const durak_app *d, int x, int y)
{
    int n = d->g.nhand[DK_PLAYER], i;
    double sx, sp;
    if (n == 0 || y < BTN_Y || y > H || x < 220 || x > 1060) return -1;
    hand_geom(n, &sx, &sp);
    for (i = n - 1; i >= 0; i--) {
        double cx = sx + i * sp;
        if (cx <= x && x <= cx + HAND_CW) return i;
    }
    return -1;
}

static int in_rect(int x, int y, double rx, double ry, double rw, double rh)
{
    return x >= rx && x <= rx + rw && y >= ry && y <= ry + rh;
}

/* ---------------------------------------------------------------- input callbacks */

static void on_key(g80_app *a, g80_key key, g80_keystate st, int n, void *ud)
{
    durak_app *d = ud;
    if (g80_safety_on_key(&d->safety, key, st, n)) {
        if (!g80_safety_is_blocking(&d->safety)) schedule_bot(d);
        return;
    }
    if (st != G80_PRESS) {
        if (key == G80_KEY_BACK) { /* nothing: BACK is answered on press */ }
        return;
    }
    if (d->menu) {
        switch (key) {
        case G80_KEY_JOG: case G80_KEY_TUNE:
            d->menu_focus = ((d->menu_focus + n) % 4 + 4) % 4; g80_redraw(a); break;
        case G80_KEY_UP: case G80_KEY_LEFT: d->menu_focus = (d->menu_focus + 3) % 4; g80_redraw(a); break;
        case G80_KEY_DOWN: case G80_KEY_RIGHT: d->menu_focus = (d->menu_focus + 1) % 4; g80_redraw(a); break;
        case G80_KEY_PUSH: case G80_KEY_TUNE_PUSH: menu_activate(d, d->menu_focus); break;
        case G80_KEY_MENU: d->menu = 0; g80_redraw(a); break;
        case G80_KEY_BACK: save_stats(d); save_game(d); g80_back_unhandled(a); break;
        default: break;
        }
        return;
    }
    switch (key) {
    case G80_KEY_JOG: case G80_KEY_TUNE: select_card(d, n); break;
    case G80_KEY_LEFT: case G80_KEY_UL: case G80_KEY_DL: select_card(d, -1); break;
    case G80_KEY_RIGHT: case G80_KEY_UR: case G80_KEY_DR: select_card(d, 1); break;
    case G80_KEY_PUSH: case G80_KEY_TUNE_PUSH: play_selected(d); break;
    case G80_KEY_UP: do_up(d); break;
    case G80_KEY_DOWN: do_take(d); break;
    case G80_KEY_BACK: case G80_KEY_MENU: d->menu = 1; d->menu_focus = 0; g80_redraw(a); break;
    default: break;
    }
}

/* drag along the hand selects (durak.py on_motion) */
static void on_pointer(g80_app *a, g80_ptr kind, int x, int y, void *ud)
{
    durak_app *d = ud;
    int i;
    if (g80_safety_on_pointer(&d->safety, kind, x, y)) return;
    if (kind == G80_PTR_DOWN) { d->ptr_down = 1; d->dragged = 0; return; }
    if (kind == G80_PTR_UP) { d->ptr_down = 0; return; }
    if (!d->ptr_down || d->menu) return;
    i = hand_hit(d, x, y);
    if (i >= 0 && i != d->sel) { d->sel = i; d->dragged = 1; g80_redraw(a); }
}

static void on_tap(g80_app *a, int x, int y, void *ud)
{
    durak_app *d = ud;
    int i;
    if (g80_safety_on_tap(&d->safety, x, y)) {
        if (!g80_safety_is_blocking(&d->safety)) schedule_bot(d);
        return;
    }
    if (d->menu) {
        if (in_rect(x, y, MOD_X, MOD_Y, MOD_W, MOD_H)) {
            for (i = 0; i < 4; i++)
                if (in_rect(x, y, MOD_BTN_X, MOD_BTN_Y0 + i * (MOD_BTN_H + MOD_BTN_GAP), MOD_BTN_W, MOD_BTN_H)) {
                    d->menu_focus = i;
                    menu_activate(d, i);
                    return;
                }
        } else {
            d->menu = 0;
            g80_redraw(a);
        }
        return;
    }
    if (in_rect(x, y, MENU_X, MENU_Y, MENU_W, MENU_H)) { d->menu = 1; d->menu_focus = 0; g80_redraw(a); return; }
    if (in_rect(x, y, TAKE_X, BTN_Y, BTN_W, BTN_H)) { do_take(d); return; }
    if (in_rect(x, y, PASS_X, BTN_Y, BTN_W, BTN_H)) { do_pass(d); return; }
    if (x >= 220 && x <= 1060 && y >= ARENA_Y && y < BTN_Y) { do_up(d); return; }
    i = hand_hit(d, x, y);
    if (i >= 0) {
        if (i == d->sel && !d->dragged) play_selected(d);
        else { d->sel = i; g80_redraw(a); }
    }
    d->dragged = 0;
}

/* ---------------------------------------------------------------- drawing */

/* Width of text in which the four suit symbols are drawn as vector shapes (HDR/HDB lack U+2666). */
static int suit_at(const char *s)
{
    if ((unsigned char)s[0] == 0xe2 && (unsigned char)s[1] == 0x99) {
        switch ((unsigned char)s[2]) {
        case 0xa0: return DK_S;
        case 0xa5: return DK_H;
        case 0xa6: return DK_D;
        case 0xa3: return DK_C;
        default: break;
        }
    }
    return -1;
}

/* Draw (do_draw) or measure a text line with inline suit symbols; returns the width. */
static double suit_text(cairo_t *cr, g80_font f, double px, double x, double y, const char *s, int do_draw)
{
    char seg[512];
    double w = 0, r, g, b, al;
    cairo_pattern_t *src = cairo_get_source(cr);
    cairo_pattern_get_rgba(src, &r, &g, &b, &al);
    g80_font_use(cr, f, px);
    while (*s) {
        size_t n = 0;
        cairo_text_extents_t te;
        while (s[n] && suit_at(s + n) < 0 && n < sizeof seg - 1) n++;
        if (n) {
            memcpy(seg, s, n); seg[n] = 0;
            cairo_text_extents(cr, seg, &te);
            if (do_draw) { cairo_move_to(cr, x + w, y); cairo_show_text(cr, seg); }
            w += te.x_advance;
            s += n;
        }
        if (*s && suit_at(s) >= 0) {
            int su = suit_at(s);
            double sz = px * 0.78;
            if (do_draw) {
                if (su == DK_H || su == DK_D) cairo_set_source_rgb(cr, 0.95, 0.35, 0.35);
                cards_suit(cr, su, x + w + sz * 0.45, y - px * 0.36, sz);
                cairo_set_source_rgba(cr, r, g, b, al);
            }
            w += sz * 0.95;
            s += 3;
        }
    }
    return w;
}

/* Text centred in [x, x+w] at baseline y, shrunk (down to min_px) to fit. */
static void text_center(cairo_t *cr, g80_font f, double px, double min_px, double x, double w, double y,
                        const char *s)
{
    double tw = suit_text(cr, f, px, 0, 0, s, 0);
    while (tw > w && px > min_px) { px -= 1; tw = suit_text(cr, f, px, 0, 0, s, 0); }
    suit_text(cr, f, px, x + (w - tw) / 2.0, y, s, 1);
}

static void draw_felt(cairo_t *cr)
{
    cairo_pattern_t *pat = cairo_pattern_create_linear(0, 0, 0, H);
    cairo_pattern_add_color_stop_rgb(pat, 0.0, 0.08, 0.22, 0.14);
    cairo_pattern_add_color_stop_rgb(pat, 0.5, 0.05, 0.16, 0.10);
    cairo_pattern_add_color_stop_rgb(pat, 1.0, 0.03, 0.11, 0.07);
    cairo_set_source(cr, pat);
    cairo_rectangle(cr, 0, 0, W, H);
    cairo_fill(cr);
    cairo_pattern_destroy(pat);

    cairo_set_source_rgba(cr, 0.9, 0.75, 0.35, 0.35);
    cairo_set_line_width(cr, 2.5);
    cards_rrect(cr, 4, 4, W - 8, H - 8, 16);
    cairo_stroke(cr);

    cards_rrect(cr, ARENA_X, ARENA_Y, ARENA_W, ARENA_H, 14);
    cairo_set_source_rgba(cr, 0.01, 0.04, 0.02, 0.50);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.2, 0.5, 0.3, 0.35);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);
}

/* top left: opponent stack + "CPU" + "6×" */
static void draw_cpu_stack(durak_app *d, cairo_t *cr)
{
    int n = d->g.nhand[DK_BOT], i, stack = n > 0 ? (n < 3 ? n : 3) : 0;
    char buf[32];
    for (i = 0; i < stack; i++) cards_back(cr, 22 + i * 5, 14 + i * 4, 56, 78);
    cairo_set_source_rgb(cr, 0.85, 0.85, 0.85);
    suit_text(cr, G80_FONT_BOLD, 22, 100, 40, S(d, S_CPU), 1);
    snprintf(buf, sizeof buf, "%d\xc3\x97", n);
    cairo_set_source_rgb(cr, 1.0, 0.90, 0.35);
    suit_text(cr, G80_FONT_BOLD, 38, 100, 86, buf, 1);
}

/* top right: trump card under the deck, count, big trump suit */
static void draw_deck(durak_app *d, cairo_t *cr)
{
    const dk_game *g = &d->g;
    int dx = 1026, dy = 14, dw = 56, dh = 78, i;
    char buf[16];
    if (g->ndeck > 0) {
        cards_face(cr, g->trump_card, dx + 36, dy + 10, dh, dw, 0, 1, d->lang);
        if (g->ndeck > 1) {
            int k = g->ndeck / 6 < 3 ? g->ndeck / 6 : 3;
            if (k < 1) k = 1;
            for (i = 0; i < k; i++) cards_back(cr, dx - i * 3, dy - i * 2 + 4, dw, dh);
        }
    } else {
        double dash[2] = { 4.0, 4.0 };
        cards_rrect(cr, dx, dy, dw, dh, 8);
        cairo_set_source_rgba(cr, 0.4, 0.4, 0.4, 0.25);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.9, 0.75, 0.35, 0.6);
        cairo_set_dash(cr, dash, 2, 0);
        cairo_set_line_width(cr, 1.5);
        cairo_stroke(cr);
        cairo_set_dash(cr, NULL, 0, 0);
    }
    snprintf(buf, sizeof buf, "%d", g->ndeck);
    cairo_set_source_rgb(cr, 1, 1, 1);
    suit_text(cr, G80_FONT_BOLD, 34, 1150, dy + 52, buf, 1);
    if (dk_is_red(g->trump_card)) cairo_set_source_rgb(cr, 0.90, 0.15, 0.15);
    else cairo_set_source_rgb(cr, 0.12, 0.14, 0.18);
    /* light disc behind a black emblem so it stays visible on the dark felt */
    if (!dk_is_red(g->trump_card)) {
        cairo_save(cr);
        cairo_set_source_rgba(cr, 0.95, 0.95, 0.92, 0.85);
        cairo_arc(cr, 1230, dy + 40, 30, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_restore(cr);
    }
    cards_suit(cr, g->trump_suit, 1230, dy + 40, 44);
}

static void triangle(cairo_t *cr, double cx, double cy, double s, int up)
{
    cairo_move_to(cr, cx - s, up ? cy + s * 0.6 : cy - s * 0.6);
    cairo_line_to(cr, cx + s, up ? cy + s * 0.6 : cy - s * 0.6);
    cairo_line_to(cr, cx, up ? cy - s * 0.8 : cy + s * 0.8);
    cairo_close_path(cr);
    cairo_fill(cr);
}

/* menu button and the attack / defence banner, then the status line */
static void draw_header(durak_app *d, cairo_t *cr)
{
    const dk_game *g = &d->g;
    const char *txt;
    char status[256];
    double tw;
    int i, arrows = 0, up = 0;

    /* MENU button with a drawn hamburger icon */
    cards_rrect(cr, MENU_X, MENU_Y, MENU_W, MENU_H, 12);
    cairo_set_source_rgba(cr, 0.04, 0.10, 0.08, 0.85);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.9, 0.75, 0.35, 0.6);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, 1.0, 0.95, 0.85);
    for (i = 0; i < 3; i++) { cairo_rectangle(cr, MENU_X + 55, MENU_Y + 20 + i * 11, 40, 5); }
    cairo_fill(cr);
    text_center(cr, G80_FONT_BOLD, 24, 16, MENU_X, MENU_W, MENU_Y + 86, S(d, S_MENU_BTN));

    cards_rrect(cr, BANNER_X, BANNER_Y, BANNER_W, BANNER_H, 10);
    if (g->over) {
        if (g->winner == DK_PLAYER) {
            cairo_set_source_rgba(cr, 0.10, 0.55, 0.20, 0.90); cairo_fill_preserve(cr);
            cairo_set_source_rgb(cr, 0.4, 0.95, 0.4); txt = S(d, S_GAME_WIN);
        } else if (g->winner == DK_BOT) {
            cairo_set_source_rgba(cr, 0.65, 0.12, 0.12, 0.90); cairo_fill_preserve(cr);
            cairo_set_source_rgb(cr, 0.95, 0.4, 0.4); txt = S(d, S_GAME_LOSS);
        } else {
            cairo_set_source_rgba(cr, 0.45, 0.45, 0.10, 0.90); cairo_fill_preserve(cr);
            cairo_set_source_rgb(cr, 0.95, 0.95, 0.4); txt = S(d, S_GAME_DRAW);
        }
        cairo_set_line_width(cr, 2.0);
        cairo_stroke(cr);
        cairo_set_source_rgb(cr, 1, 1, 1);
    } else if (g->attacker == DK_PLAYER) {
        cairo_set_source_rgba(cr, 0.08, 0.45, 0.18, 0.90); cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.25, 0.85, 0.40, 0.95); cairo_set_line_width(cr, 2.5); cairo_stroke(cr);
        cairo_set_source_rgb(cr, 0.95, 1.0, 0.95);
        txt = S(d, S_ATTACKING); arrows = 1; up = 1;
    } else {
        cairo_set_source_rgba(cr, 0.60, 0.12, 0.12, 0.90); cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, 0.95, 0.30, 0.30, 0.95); cairo_set_line_width(cr, 2.5); cairo_stroke(cr);
        cairo_set_source_rgb(cr, 1.0, 0.95, 0.95);
        txt = S(d, g->taking ? S_TAKING : S_DEFENDING); arrows = 1; up = 0;
    }
    {
        double px = 30;
        tw = suit_text(cr, G80_FONT_BOLD, px, 0, 0, txt, 0);
        while (tw > BANNER_W - 100 && px > 18) { px -= 1; tw = suit_text(cr, G80_FONT_BOLD, px, 0, 0, txt, 0); }
        suit_text(cr, G80_FONT_BOLD, px, BANNER_X + (BANNER_W - tw) / 2.0, BANNER_Y + 38, txt, 1);
        if (arrows) {
            triangle(cr, BANNER_X + (BANNER_W - tw) / 2.0 - 26, BANNER_Y + BANNER_H / 2.0, 10, up);
            triangle(cr, BANNER_X + (BANNER_W + tw) / 2.0 + 26, BANNER_Y + BANNER_H / 2.0, 10, up);
        }
    }

    dk_format_status(g, d->lang, status, sizeof status);
    cairo_set_source_rgb(cr, 1.0, 0.97, 0.88);
    text_center(cr, G80_FONT_REGULAR, 28, 18, 380, 640, 106, status);
}

static void draw_table(durak_app *d, cairo_t *cr)
{
    const dk_game *g = &d->g;
    int i;
    if (g->ntable == 0) {
        const char *msg = S(d, g->over ? S_GAME_DRAW : g->attacker == DK_PLAYER ? S_TABLE_READY : S_WAITING_BOT);
        if (g->over) msg = S(d, g->winner == DK_PLAYER ? S_GAME_WIN : g->winner == DK_BOT ? S_GAME_LOSS : S_GAME_DRAW);
        cairo_set_source_rgba(cr, 0.7, 0.85, 0.75, 0.7);
        text_center(cr, G80_FONT_REGULAR, 30, 20, ARENA_X + 10, ARENA_W - 20, ARENA_Y + ARENA_H / 2.0 + 10, msg);
        return;
    }
    for (i = 0; i < g->ntable; i++) {
        double cx = TABLE_X0 + i * TABLE_COL;
        cards_face(cr, g->tab_atk[i], cx, TABLE_ATK_Y, TABLE_CW, TABLE_CH, 0, 0, d->lang);
        if (g->tab_def[i] != DK_NOCARD) {
            cards_face(cr, g->tab_def[i], cx + 18, TABLE_DEF_Y, TABLE_CW, TABLE_CH, 0, 0, d->lang);
        } else {
            double dash[2] = { 5.0, 4.0 };
            cards_rrect(cr, cx + 18, TABLE_DEF_Y, TABLE_CW, TABLE_CH, 8);
            cairo_set_source_rgba(cr, 0.10, 0.15, 0.12, 0.65);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 0.9, 0.7, 0.2, 0.8);
            cairo_set_line_width(cr, 2.0);
            cairo_set_dash(cr, dash, 2, 0);
            cairo_stroke(cr);
            cairo_set_dash(cr, NULL, 0, 0);
            cairo_set_source_rgb(cr, 0.9, 0.75, 0.3);
            text_center(cr, G80_FONT_BOLD, 16, 11, cx + 18, TABLE_CW, TABLE_DEF_Y + TABLE_CH - 18,
                        S(d, g->taking ? S_TAKING : S_DEFENDING));
        }
    }
}

static void draw_hand(durak_app *d, cairo_t *cr)
{
    const dk_game *g = &d->g;
    int n = g->nhand[DK_PLAYER], i, mine = dk_active_player(g) == DK_PLAYER;
    double sx, sp;
    if (n == 0) return;
    hand_geom(n, &sx, &sp);
    for (i = 0; i < n; i++) {
        int c = g->hand[DK_PLAYER][i], flags = 0;
        int selected = i == d->sel && !d->menu;
        if (mine) {
            if (g->attacker == DK_PLAYER) { if (dk_can_attack(g, DK_PLAYER, c)) flags |= CARD_FACE_PLAYABLE; }
            else if (dk_can_defend(g, DK_PLAYER, c, -1)) flags |= CARD_FACE_PLAYABLE;
        }
        if (DK_SUIT(c) == g->trump_suit) flags |= CARD_FACE_TRUMP;
        if (selected) flags |= CARD_FACE_SELECTED;
        cards_face(cr, c, sx + i * sp, HAND_Y - (selected ? HAND_LIFT : 0), HAND_CW, HAND_CH, flags, 0, d->lang);
    }
}

static void corner_button(cairo_t *cr, double x, int on, double r1, double g1, double b1, double r0, double g0,
                          double b0, const char *label, const char *sub)
{
    cards_rrect(cr, x, BTN_Y, BTN_W, BTN_H, 14);
    if (on) cairo_set_source_rgba(cr, r1, g1, b1, 0.95); else cairo_set_source_rgba(cr, r0, g0, b0, 0.55);
    cairo_fill_preserve(cr);
    if (on) cairo_set_source_rgb(cr, 0.95, 0.95, 0.95); else cairo_set_source_rgba(cr, 0.7, 0.7, 0.7, 0.3);
    cairo_set_line_width(cr, on ? 3.0 : 1.0);
    cairo_stroke(cr);
    if (on) cairo_set_source_rgb(cr, 1, 1, 1); else cairo_set_source_rgba(cr, 1, 1, 1, 0.4);
    text_center(cr, G80_FONT_BOLD, 30, 18, x + 8, BTN_W - 16, BTN_Y + 100, label);
    if (on) cairo_set_source_rgb(cr, 1.0, 0.95, 0.85); else cairo_set_source_rgba(cr, 0.8, 0.8, 0.8, 0.35);
    text_center(cr, G80_FONT_REGULAR, 21, 14, x + 8, BTN_W - 16, BTN_Y + 145, sub);
}

static void draw_buttons(durak_app *d, cairo_t *cr)
{
    const dk_game *g = &d->g;
    int can_take = !g->over && g->defender == DK_PLAYER && !g->taking && g->ntable > 0;
    int can_pass = !g->over && g->attacker == DK_PLAYER && (g->taking || (g->ntable > 0 && dk_undefended_count(g) == 0));
    corner_button(cr, TAKE_X, can_take, 0.85, 0.35, 0.12, 0.24, 0.18, 0.15, S(d, S_TAKE_CARDS), S(d, S_TAKE_SUB));
    corner_button(cr, PASS_X, can_pass, 0.12, 0.65, 0.25, 0.15, 0.25, 0.18, S(d, S_PASS_DONE), S(d, S_PASS_SUB));
}

static void draw_menu(durak_app *d, cairo_t *cr)
{
    static const double fill[4][3] = { { 0.12, 0.50, 0.22 }, { 0.18, 0.35, 0.65 }, { 0.25, 0.25, 0.35 },
                                       { 0.65, 0.15, 0.15 } };
    static const double edge[4][3] = { { 0.4, 0.9, 0.5 }, { 0.4, 0.65, 0.95 }, { 0.7, 0.7, 0.85 }, { 0.95, 0.4, 0.4 } };
    const int labels[4] = { S_RESUME, S_NEW_GAME, S_LANG_LABEL, S_QUIT };
    long total = d->stats.wins + d->stats.losses + d->stats.draws;
    long rate = total > 0 ? (long)floor(d->stats.wins * 100.0 / total + 0.5) : 0;
    char a[64], b[64], c[64], line[256];
    int i;

    cairo_set_source_rgba(cr, 0, 0, 0, 0.82);
    cairo_rectangle(cr, 0, 0, W, H);
    cairo_fill(cr);
    cards_rrect(cr, MOD_X, MOD_Y, MOD_W, MOD_H, 16);
    cairo_set_source_rgba(cr, 0.05, 0.12, 0.08, 0.98);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.9, 0.75, 0.35, 0.85);
    cairo_set_line_width(cr, 2.5);
    cairo_stroke(cr);

    cairo_set_source_rgb(cr, 1.0, 0.85, 0.35);
    text_center(cr, G80_FONT_BOLD, 34, 20, MOD_X, MOD_W, MOD_Y + 48, S(d, S_MENU_TITLE));

    cards_rrect(cr, MOD_X + 30, MOD_Y + 64, MOD_W - 60, 80, 10);
    cairo_set_source_rgba(cr, 0.02, 0.05, 0.03, 0.75);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.9, 0.75, 0.35, 0.4);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, 0.9, 0.75, 0.35);
    text_center(cr, G80_FONT_BOLD, 20, 14, MOD_X, MOD_W, MOD_Y + 94, S(d, S_RECORD));
    snprintf(a, sizeof a, S(d, S_WINS), d->stats.wins);
    snprintf(b, sizeof b, S(d, S_LOSSES), d->stats.losses);
    snprintf(c, sizeof c, S(d, S_WIN_RATE), rate);
    snprintf(line, sizeof line, "%s   |   %s   |   %s", a, b, c);
    cairo_set_source_rgb(cr, 0.95, 0.95, 0.95);
    text_center(cr, G80_FONT_REGULAR, 26, 16, MOD_X + 36, MOD_W - 72, MOD_Y + 130, line);

    for (i = 0; i < 4; i++) {
        double y = MOD_BTN_Y0 + i * (MOD_BTN_H + MOD_BTN_GAP);
        cards_rrect(cr, MOD_BTN_X, y, MOD_BTN_W, MOD_BTN_H, 12);
        cairo_set_source_rgba(cr, fill[i][0], fill[i][1], fill[i][2], 0.90);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, edge[i][0], edge[i][1], edge[i][2], 0.8);
        cairo_set_line_width(cr, 2.0);
        cairo_stroke(cr);
        cairo_set_source_rgb(cr, 1, 1, 1);
        text_center(cr, G80_FONT_BOLD, 32, 18, MOD_BTN_X + 10, MOD_BTN_W - 20, y + MOD_BTN_H / 2.0 + 11,
                    S(d, labels[i]));
        if (i == d->menu_focus) g80_focus_ring(cr, MOD_BTN_X, y, MOD_BTN_W, MOD_BTN_H, 12);
    }
}

static void on_draw(g80_app *a, cairo_t *cr, void *ud)
{
    durak_app *d = ud;
    (void)a;
    draw_felt(cr);
    draw_cpu_stack(d, cr);
    draw_deck(d, cr);
    draw_header(d, cr);
    draw_table(d, cr);
    draw_hand(d, cr);
    draw_buttons(d, cr);
    if (d->menu) draw_menu(d, cr);
    g80_safety_draw(&d->safety, cr);
}

/* ---------------------------------------------------------------- lifecycle */

static void on_parked(g80_app *a, int parked, void *ud)
{
    durak_app *d = ud;
    g80_safety_on_parked(&d->safety, parked);
    if (g80_safety_is_blocking(&d->safety)) {
        if (d->bot_timer) { g80_timer_cancel(a, d->bot_timer); d->bot_timer = 0; }
    } else {
        schedule_bot(d);
    }
}

static void on_fg(g80_app *a, void *ud)
{
    durak_app *d = ud;
    if (!g80_safety_is_blocking(&d->safety)) schedule_bot(d);
    g80_redraw(a);
}
static void on_bg(g80_app *a, void *ud)
{
    durak_app *d = ud;
    if (d->bot_timer) { g80_timer_cancel(a, d->bot_timer); d->bot_timer = 0; }
    save_game(d);
}
static void on_quit(g80_app *a, void *ud) { durak_app *d = ud; (void)a; save_stats(d); save_game(d); }
static void on_lang(g80_app *a, const char *lang, void *ud)
{
    durak_app *d = ud;
    snprintf(d->lang, sizeof d->lang, "%s", lang && strcmp(lang, "ru") == 0 ? "ru" : "en");
    g80_safety_style st = durak_safety_style(d);
    g80_safety_set_style(&d->safety, &st);
    d->title[0] = 0;
    update_title(d);
    g80_redraw(a);
}

int main(int argc, char **argv)
{
    static durak_app d;
    g80_callbacks cb;
    const char *s;
    struct timespec ts;

    d.a = g80_init(&argc, argv, "durak");
    if (!d.a) return 1;
    snprintf(d.lang, sizeof d.lang, "%s", strcmp(g80_lang(d.a), "ru") == 0 ? "ru" : "en");
    {
        g80_safety_style st = durak_safety_style(&d);
        g80_safety_init(&d.safety, d.a, "durak", &st);
    }
    s = getenv("G80_DURAK_BOT_MS");
    d.bot_ms = s && *s ? (unsigned)atoi(s) : 700;
    if (d.bot_ms > 10000) d.bot_ms = 10000;

    s = getenv("G80_DURAK_SEED");
    if (s && *s) {
        g80_rng_seed(&d.g.rng, atoll(s));
    } else {
        clock_gettime(CLOCK_REALTIME, &ts);
        g80_rng_seed(&d.g.rng, (int64_t)ts.tv_sec * 1000003 + ts.tv_nsec / 1000 + getpid());
    }
    load_all(&d);
    if (s && *s && getenv("G80_DURAK_FRESH")) { dk_game_init(&d.g, 1, atoll(s)); d.sel = 0; }
    update_title(&d);
    if (!g80_safety_is_blocking(&d.safety)) schedule_bot(&d);

    memset(&cb, 0, sizeof cb);
    cb.on_draw = on_draw;
    cb.on_key = on_key;
    cb.on_pointer = on_pointer;
    cb.on_tap = on_tap;
    cb.on_fg = on_fg;
    cb.on_bg = on_bg;
    cb.on_quit = on_quit;
    cb.on_lang = on_lang;
    cb.on_parked = on_parked;
    return g80_run(d.a, &cb, &d);
}
