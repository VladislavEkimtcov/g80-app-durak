/* cards.c — card art (see cards.h). Geometry and colours follow games/durak/durak.py. */
#include "cards.h"

#include <math.h>
#include <string.h>

#include "durak_engine.h"
#include "g80app.h"

#define CARD_R 8.0

/* durak.py rounded_rect */
void cards_rrect(cairo_t *cr, double x, double y, double w, double h, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI / 2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(cr);
}

/* durak.py draw_suit_path: shapes on a 20-unit grid, scaled to size */
void cards_suit(cairo_t *cr, int suit, double cx, double cy, double size)
{
    double s = size / 20.0;
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_scale(cr, s, s);
    cairo_new_path(cr);
    switch (suit) {
    case DK_D:
        cairo_move_to(cr, 0, -10);
        cairo_line_to(cr, 7.5, 0);
        cairo_line_to(cr, 0, 10);
        cairo_line_to(cr, -7.5, 0);
        cairo_close_path(cr);
        cairo_fill(cr);
        break;
    case DK_H:
        cairo_move_to(cr, 0, 8);
        cairo_curve_to(cr, -1, 6, -9, 0, -9, -4.5);
        cairo_curve_to(cr, -9, -8.5, -4.5, -9.5, 0, -5);
        cairo_curve_to(cr, 4.5, -9.5, 9, -8.5, 9, -4.5);
        cairo_curve_to(cr, 9, 0, 1, 6, 0, 8);
        cairo_close_path(cr);
        cairo_fill(cr);
        break;
    case DK_S:
        cairo_move_to(cr, 0, -9);
        cairo_curve_to(cr, 1, -7, 9, -1, 9, 3.5);
        cairo_curve_to(cr, 9, 7.5, 4.5, 8.5, 2, 6);
        cairo_line_to(cr, 2, 9);
        cairo_line_to(cr, 4, 10);
        cairo_line_to(cr, -4, 10);
        cairo_line_to(cr, -2, 9);
        cairo_line_to(cr, -2, 6);
        cairo_curve_to(cr, -4.5, 8.5, -9, 7.5, -9, 3.5);
        cairo_curve_to(cr, -9, -1, -1, -7, 0, -9);
        cairo_close_path(cr);
        cairo_fill(cr);
        break;
    case DK_C:
        cairo_arc(cr, 0, -4, 4.2, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_arc(cr, -4.5, 3, 4.2, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_arc(cr, 4.5, 3, 4.2, 0, 2 * M_PI);
        cairo_fill(cr);
        cairo_new_path(cr);
        cairo_move_to(cr, -1.5, 2);
        cairo_line_to(cr, 1.5, 2);
        cairo_line_to(cr, 3.5, 10);
        cairo_line_to(cr, -3.5, 10);
        cairo_close_path(cr);
        cairo_fill(cr);
        break;
    default:
        break;
    }
    cairo_restore(cr);
}

/* durak.py draw_card_face (blank + border + corners + centre suit) */
void cards_face(cairo_t *cr, int card, double x, double y, double w, double h, int flags, int horizontal,
                const char *lang)
{
    double rw, rh, corner_font, small_suit;
    const char *rank;
    cairo_pattern_t *pat;

    cairo_save(cr);
    if (horizontal) {
        cairo_translate(cr, x + h, y);
        cairo_rotate(cr, M_PI / 2);
        rw = h; rh = w;
    } else {
        cairo_translate(cr, x, y);
        rw = w; rh = h;
    }

    /* shadow + ivory body */
    cairo_save(cr);
    cairo_translate(cr, 3, 4);
    cards_rrect(cr, 0, 0, rw, rh, CARD_R);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.45);
    cairo_fill(cr);
    cairo_restore(cr);
    cards_rrect(cr, 0, 0, rw, rh, CARD_R);
    pat = cairo_pattern_create_linear(0, 0, rw, rh);
    cairo_pattern_add_color_stop_rgb(pat, 0.0, 0.99, 0.99, 0.98);
    cairo_pattern_add_color_stop_rgb(pat, 1.0, 0.94, 0.94, 0.92);
    cairo_set_source(cr, pat);
    cairo_fill(cr);
    cairo_pattern_destroy(pat);

    /* border */
    cards_rrect(cr, 0, 0, rw, rh, CARD_R);
    if (flags & CARD_FACE_SELECTED) { cairo_set_source_rgb(cr, 0.98, 0.82, 0.25); cairo_set_line_width(cr, 5.0); }
    else if (flags & CARD_FACE_TRUMP) { cairo_set_source_rgb(cr, 0.85, 0.65, 0.20); cairo_set_line_width(cr, 3.0); }
    else if (flags & CARD_FACE_PLAYABLE) { cairo_set_source_rgb(cr, 0.3, 0.7, 0.9); cairo_set_line_width(cr, 3.0); }
    else { cairo_set_source_rgb(cr, 0.3, 0.32, 0.35); cairo_set_line_width(cr, 1.0); }
    cairo_stroke(cr);

    /* ink */
    if (dk_is_red(card)) cairo_set_source_rgb(cr, 0.85, 0.12, 0.12);
    else cairo_set_source_rgb(cr, 0.10, 0.12, 0.15);

    rank = dk_rank_display(card, lang);
    corner_font = rw >= 100 ? 26 : 20;
    small_suit = rw >= 100 ? 18 : 14;
    g80_font_use(cr, G80_FONT_BOLD, DK_RANKI(card) == 4 ? corner_font - 3 : corner_font);
    cairo_move_to(cr, 7, corner_font + 3);
    cairo_show_text(cr, rank);
    cards_suit(cr, DK_SUIT(card), 18, corner_font + 18, small_suit);

    cards_suit(cr, DK_SUIT(card), rw / 2.0, rh / 2.0, rw >= 100 ? 48 : 38);

    cairo_save(cr);
    cairo_translate(cr, rw, rh);
    cairo_rotate(cr, M_PI);
    cairo_move_to(cr, 7, corner_font + 3);
    cairo_show_text(cr, rank);
    cards_suit(cr, DK_SUIT(card), 18, corner_font + 18, small_suit);
    cairo_restore(cr);

    cairo_restore(cr);
}

/* durak.py _create_card_back / draw_card_back */
void cards_back(cairo_t *cr, double x, double y, double w, double h)
{
    cairo_pattern_t *pat;
    cairo_save(cr);
    cairo_translate(cr, x, y);

    cairo_save(cr);
    cairo_translate(cr, 2, 3);
    cards_rrect(cr, 0, 0, w, h, CARD_R);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.45);
    cairo_fill(cr);
    cairo_restore(cr);

    cards_rrect(cr, 0, 0, w, h, CARD_R);
    cairo_set_source_rgb(cr, 0.95, 0.95, 0.95);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.4, 0.4, 0.4);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    cards_rrect(cr, 4, 4, w - 8, h - 8, 4);
    pat = cairo_pattern_create_linear(0, 0, w, h);
    cairo_pattern_add_color_stop_rgb(pat, 0.0, 0.12, 0.20, 0.42);
    cairo_pattern_add_color_stop_rgb(pat, 1.0, 0.08, 0.12, 0.28);
    cairo_set_source(cr, pat);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(pat);
    cairo_set_source_rgba(cr, 0.9, 0.75, 0.35, 0.7);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);

    cairo_set_source_rgba(cr, 0.9, 0.75, 0.35, 0.85);
    cards_suit(cr, DK_S, w / 2.0, h / 2.0, fmin(24, w * 0.35));
    cairo_restore(cr);
}
