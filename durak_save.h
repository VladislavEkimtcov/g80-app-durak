/* durak_save.h — persistence of the Durak app.
 *
 * save/save.txt : the player record, byte-for-byte the format of games/durak/durak.py (save_stats /
 *                 load_stats): "draws=<n>\nlosses=<n>\nwins=<n>\n" (keys sorted), read line by line,
 *                 "key=value" with surrounding blanks stripped, unknown keys ignored, the first bad
 *                 number stops reading (earlier values stay), as the Python try/except does.
 * save/game.txt : the game in progress (new in the C app; durak.py kept none), see dk_game_format.
 */
#ifndef DURAK_SAVE_H
#define DURAK_SAVE_H

#include <stddef.h>
#include "durak_engine.h"

typedef struct dk_stats { long wins, losses, draws; } dk_stats;

/* load_stats on a buffer: updates only the keys found (st keeps its other values). */
void   dk_stats_parse(dk_stats *st, const char *buf, size_t len);
/* save_stats text into out; returns its length (0 if out is too small). */
size_t dk_stats_format(const dk_stats *st, char *out, size_t outlen);

/* Game state as text lines "key=value": version, trump, deck (bottom..top), discard, p, b, table
 * (atk/def pairs), attacker, taking, over, winner, bout, status (key n a0 a1 a2), sel. */
size_t dk_game_format(const dk_game *g, int sel, char *out, size_t outlen);
/* Parse and validate (dk_validate); 0 on success (g and *sel filled, g->rng untouched), -1 if invalid. */
int    dk_game_parse(dk_game *g, int *sel, const char *buf, size_t len);

/* One-off import: first existing card save among the candidates (NULL-terminated list) -> copied to
 * dest atomically if dest does not exist. Returns 1 if copied, 0 if nothing to do, -1 on error.
 * dk_import_candidates fills the paths durak.py used on an SD card / USB stick / launcher card:
 * /navi/g80game/save.txt, /media/<x>/g80game/save.txt, /media/<x>/cards/durak/g80game/save.txt (and the
 * same under /navi/cards/durak). $G80_DURAK_IMPORT (colon-separated) replaces the list (tests). */
int    dk_import_candidates(char paths[][256], int max);
int    dk_import_save(const char *dest, char paths[][256], int n);

#endif
