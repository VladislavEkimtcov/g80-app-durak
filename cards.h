/* cards.h — card art for the Durak app (cairo), redrawn after games/durak/durak.py (draw_suit_path,
 * draw_card_face, draw_card_back): ivory rounded cards with a drop shadow, red/black ink, rank + suit in
 * the top-left corner and inverted bottom-right, a large suit in the centre; navy card back with a gold
 * inner border and a spade emblem. */
#ifndef DURAK_CARDS_H
#define DURAK_CARDS_H

#include <cairo/cairo.h>

#define CARD_FACE_SELECTED 1
#define CARD_FACE_PLAYABLE 2
#define CARD_FACE_TRUMP    4

/* Vector suit symbol (suit index S H D C as durak_engine.h) centred at cx,cy; size = height in px.
 * Uses the current cairo source colour. */
void cards_suit(cairo_t *cr, int suit, double cx, double cy, double size);
/* Card face of card (0..35) with its top-left at x,y and size w x h. horizontal: rotated 90 degrees,
 * occupying h x w (the trump card under the deck). flags: CARD_FACE_*. lang: "en"/"ru" (rank letters). */
void cards_face(cairo_t *cr, int card, double x, double y, double w, double h, int flags, int horizontal,
                const char *lang);
/* Card back with shadow at x,y, size w x h. */
void cards_back(cairo_t *cr, double x, double y, double w, double h);
/* Rounded rectangle path (durak.py rounded_rect). */
void cards_rrect(cairo_t *cr, double x, double y, double w, double h, double r);

#endif
