/* durak_save.c — save.txt (durak.py format) and game.txt. See durak_save.h. */
#include "durak_save.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "g80app.h"

/* copy [s, e) stripped of Python-whitespace into out (bounded) */
static void strip_copy(const char *s, const char *e, char *out, size_t outlen)
{
    size_t n;
    while (s < e && isspace((unsigned char)*s)) s++;
    while (e > s && isspace((unsigned char)e[-1])) e--;
    n = (size_t)(e - s);
    if (n >= outlen) n = outlen - 1;
    memcpy(out, s, n);
    out[n] = 0;
}

/* Python int(str) for the forms the car's Python 2.6 accepts: [+-]?digits. Empty -> 0 ("or 0").
 * Returns 0 on success, -1 where Python would raise (or the value exceeds 12 digits). */
static int py_int(const char *s, long *out)
{
    int neg = 0;
    size_t nd = 0;
    long v = 0;
    if (!*s) { *out = 0; return 0; }
    if (*s == '+' || *s == '-') neg = *s++ == '-';
    if (!*s) return -1;
    for (; *s; s++, nd++) {
        if (!isdigit((unsigned char)*s) || nd >= 12) return -1;
        v = v * 10 + (*s - '0');
    }
    *out = neg ? -v : v;
    return 0;
}

/* load_stats: for line in f: parts = line.strip().split('='); if len(parts) == 2: ... */
void dk_stats_parse(dk_stats *st, const char *buf, size_t len)
{
    const char *p = buf, *end = buf + len;
    while (p < end) {
        const char *nl = memchr(p, '\n', (size_t)(end - p)), *le = nl ? nl : end, *eq, *q;
        char line[256], k[128], v[128];
        int neq = 0;
        long val;
        strip_copy(p, le, line, sizeof line);
        p = nl ? nl + 1 : end;
        for (q = line; *q; q++) if (*q == '=') neq++;
        if (neq != 1) continue;
        eq = strchr(line, '=');
        strip_copy(line, eq, k, sizeof k);
        strip_copy(eq + 1, line + strlen(line), v, sizeof v);
        if (py_int(v, &val) != 0) return;   /* the exception ends the loop */
        if (strcmp(k, "wins") == 0) st->wins = val;
        else if (strcmp(k, "losses") == 0) st->losses = val;
        else if (strcmp(k, "draws") == 0) st->draws = val;
    }
}

/* save_stats: sorted keys, "%s=%d\n" */
size_t dk_stats_format(const dk_stats *st, char *out, size_t outlen)
{
    int n = snprintf(out, outlen, "draws=%ld\nlosses=%ld\nwins=%ld\n", st->draws, st->losses, st->wins);
    return (n < 0 || (size_t)n >= outlen) ? 0 : (size_t)n;
}

/* ---------------------------------------------------------------- game.txt */

static size_t put_cards(char *out, size_t outlen, size_t used, const char *key, const uint8_t *c, int n)
{
    int i;
    char b[4];
    used += (size_t)snprintf(out + used, used < outlen ? outlen - used : 0, "%s=", key);
    for (i = 0; i < n && used < outlen; i++)
        used += (size_t)snprintf(out + used, outlen - used, "%s%s", i ? "," : "", dk_card_str(c[i], b));
    if (used < outlen) used += (size_t)snprintf(out + used, outlen - used, "\n");
    return used;
}

size_t dk_game_format(const dk_game *g, int sel, char *out, size_t outlen)
{
    size_t used = 0;
    int i;
    char b1[4], b2[4];
    used += (size_t)snprintf(out, outlen, "durak-game=1\ntrump=%s\n", dk_card_str(g->trump_card, b1));
    used = put_cards(out, outlen, used, "deck", g->deck, g->ndeck);
    used = put_cards(out, outlen, used, "discard", g->discard, g->ndiscard);
    used = put_cards(out, outlen, used, "p", g->hand[0], g->nhand[0]);
    used = put_cards(out, outlen, used, "b", g->hand[1], g->nhand[1]);
    if (used < outlen) used += (size_t)snprintf(out + used, outlen - used, "table=");
    for (i = 0; i < g->ntable && used < outlen; i++)
        used += (size_t)snprintf(out + used, outlen - used, "%s%s/%s", i ? "," : "", dk_card_str(g->tab_atk[i], b1),
                                 g->tab_def[i] == DK_NOCARD ? "-" : dk_card_str(g->tab_def[i], b2));
    if (used < outlen)
        used += (size_t)snprintf(out + used, outlen - used,
                                 "\nattacker=%d\ntaking=%d\nover=%d\nwinner=%d\nbout=%d\nstatus=%d %d %d %d %d\nsel=%d\n",
                                 g->attacker, g->taking, g->over, g->winner, g->bout, g->st_key, g->st_n, g->st_a[0],
                                 g->st_a[1], g->st_a[2], sel);
    return used < outlen ? used : 0;
}

/* "6S,10H" -> cards; -1 on a bad card or too many */
static int parse_cards(const char *s, uint8_t *c, int max)
{
    int n = 0;
    char tok[8];
    while (*s) {
        const char *e = strchr(s, ',');
        size_t l = e ? (size_t)(e - s) : strlen(s);
        int card;
        if (l == 0 || l >= sizeof tok || n >= max) return -1;
        memcpy(tok, s, l); tok[l] = 0;
        card = dk_card_from_str(tok);
        if (card < 0) return -1;
        c[n++] = (uint8_t)card;
        s += l;
        if (*s == ',') s++;
    }
    return n;
}

static int parse_int(const char *s, int lo, int hi, int *out)
{
    char *e;
    long v = strtol(s, &e, 10);
    if (e == s || *e || v < lo || v > hi) return -1;
    *out = (int)v;
    return 0;
}

int dk_game_parse(dk_game *g, int *sel, const char *buf, size_t len)
{
    dk_game t;
    const char *p = buf, *end = buf + len;
    int have = 0, ver = 0, s = 0;
    memset(&t, 0, sizeof t);
    t.trump_card = DK_NOCARD;
    while (p < end) {
        const char *nl = memchr(p, '\n', (size_t)(end - p)), *le = nl ? nl : end;
        char line[512], *v;
        const char *ls = p;
        size_t n = (size_t)(le - p);
        p = nl ? nl + 1 : end;
        if (n == 0) continue;
        if (n >= sizeof line) return -1;
        memcpy(line, ls, n);
        line[n] = 0;
        v = strchr(line, '=');
        if (!v) return -1;
        *v++ = 0;
        if (strcmp(line, "durak-game") == 0) { if (parse_int(v, 1, 1, &ver)) return -1; have |= 1; }
        else if (strcmp(line, "trump") == 0) {
            int c = dk_card_from_str(v);
            if (c < 0) return -1;
            t.trump_card = (uint8_t)c; t.trump_suit = DK_SUIT(c); have |= 2;
        }
        else if (strcmp(line, "deck") == 0) { if ((t.ndeck = parse_cards(v, t.deck, DK_NCARDS)) < 0) return -1; have |= 4; }
        else if (strcmp(line, "discard") == 0) { if ((t.ndiscard = parse_cards(v, t.discard, DK_NCARDS)) < 0) return -1; }
        else if (strcmp(line, "p") == 0) { if ((t.nhand[0] = parse_cards(v, t.hand[0], DK_NCARDS)) < 0) return -1; have |= 8; }
        else if (strcmp(line, "b") == 0) { if ((t.nhand[1] = parse_cards(v, t.hand[1], DK_NCARDS)) < 0) return -1; have |= 16; }
        else if (strcmp(line, "table") == 0) {
            char *q = v;
            while (*q) {
                char *c = strchr(q, ','), *sl;
                int a, d;
                if (c) *c = 0;
                sl = strchr(q, '/');
                if (!sl || t.ntable >= DK_MAXTABLE) return -1;
                *sl = 0;
                a = dk_card_from_str(q);
                d = strcmp(sl + 1, "-") == 0 ? DK_NOCARD : dk_card_from_str(sl + 1);
                if (a < 0 || d < 0) return -1;
                t.tab_atk[t.ntable] = (uint8_t)a; t.tab_def[t.ntable] = (uint8_t)d; t.ntable++;
                if (!c) break;
                q = c + 1;
            }
        }
        else if (strcmp(line, "attacker") == 0) {
            if (parse_int(v, 0, 1, &t.attacker)) return -1;
            t.defender = 1 - t.attacker; have |= 32;
        }
        else if (strcmp(line, "taking") == 0) { if (parse_int(v, 0, 1, &t.taking)) return -1; }
        else if (strcmp(line, "over") == 0) { if (parse_int(v, 0, 1, &t.over)) return -1; }
        else if (strcmp(line, "winner") == 0) { if (parse_int(v, -2, 1, &t.winner)) return -1; have |= 64; }
        else if (strcmp(line, "bout") == 0) { if (parse_int(v, 1, 100000, &t.bout)) return -1; }
        else if (strcmp(line, "status") == 0) {
            int k, nn, a0, a1, a2;
            char extra;
            if (sscanf(v, "%d %d %d %d %d%c", &k, &nn, &a0, &a1, &a2, &extra) != 5) return -1;
            if (k < 0 || k >= DK_ST_COUNT || nn < 0 || nn > 3) return -1;
            if (a0 < -1 || a0 > 35 || a1 < -1 || a1 > 35 || a2 < -1 || a2 > 35) return -1;
            t.st_key = k; t.st_n = nn; t.st_a[0] = a0; t.st_a[1] = a1; t.st_a[2] = a2;
        }
        else if (strcmp(line, "sel") == 0) { if (parse_int(v, 0, 35, &s)) return -1; }
        /* unknown keys: ignored (newer writer) */
    }
    if (have != 127 || ver != 1 || !dk_validate(&t)) return -1;
    t.rng = g->rng;
    *g = t;
    *sel = s < g->nhand[DK_PLAYER] ? s : 0;
    return 0;
}

/* ---------------------------------------------------------------- one-off import */

static void add(char paths[][256], int *n, int max, const char *a, const char *b)
{
    if (*n < max) snprintf(paths[(*n)++], 256, "%s%s", a, b);
}

int dk_import_candidates(char paths[][256], int max)
{
    int n = 0;
    const char *env = getenv("G80_DURAK_IMPORT");
    DIR *d;
    struct dirent *e;
    if (env) {
        const char *s = env;
        while (*s && n < max) {
            const char *c = strchr(s, ':');
            size_t l = c ? (size_t)(c - s) : strlen(s);
            if (l > 0 && l < 256) { memcpy(paths[n], s, l); paths[n][l] = 0; n++; }
            s += l;
            if (*s == ':') s++;
        }
        return n;
    }
    add(paths, &n, max, "/navi", "/g80game/save.txt");
    add(paths, &n, max, "/navi", "/cards/durak/g80game/save.txt");
    d = opendir("/media");
    if (d) {
        while ((e = readdir(d)) != NULL && n + 2 <= max) {
            char base[200];
            if (e->d_name[0] == '.' || strlen(e->d_name) > 150) continue;
            snprintf(base, sizeof base, "/media/%s", e->d_name);
            add(paths, &n, max, base, "/g80game/save.txt");
            add(paths, &n, max, base, "/cards/durak/g80game/save.txt");
        }
        closedir(d);
    }
    return n;
}

int dk_import_save(const char *dest, char paths[][256], int n)
{
    struct stat sb;
    int i;
    if (stat(dest, &sb) == 0) return 0;
    for (i = 0; i < n; i++) {
        size_t len = 0;
        char *buf;
        if (stat(paths[i], &sb) != 0 || !S_ISREG(sb.st_mode)) continue;
        buf = g80_read_file(paths[i], 4096, &len);
        if (!buf) continue;
        if (g80_write_atomic(dest, buf, len) != 0) { free(buf); return -1; }
        g80_log("durak: imported %s -> %s (%zu bytes)", paths[i], dest, len);
        free(buf);
        return 1;
    }
    return 0;
}
