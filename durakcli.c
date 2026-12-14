/* durakcli.c — command-line driver of the C Durak engine, for the differential test and benchmarks.
 *
 *   durakcli trace <first_seed> <count>   AI-vs-AI games as selftest() plays them; one text trace per game
 *                                         (format below, produced identically by apps/durak/test_diff.py)
 *   durakcli selftest                     the scenarios of durak_engine.selftest() in C
 *   durakcli bench <first_seed> <count>   AI decide_move timings (mean / max / p99 in microseconds)
 *
 * Trace format (one game):
 *   G <seed>
 *   I trump=<card> att=<0|1> P=<hand> B=<hand> K=<deck bottom..top>
 *   S <status en>|<status ru>
 *   then per move:
 *   M <n> <who> <attack|defend|take|pass|wait> <card|-> <pair|-> <ok 0|1>
 *   X P=<hand> B=<hand> T=<atk/def,...> d=<deck> x=<discard> a=<attacker> t=<taking> b=<bout>
 *   S <status en>|<status ru>
 *   E over=<0|1> winner=<w|None> moves=<n> bout=<b>
 * A move the engine refuses (ok 0) or a 'wait' ends the game's trace (selftest() would assert there).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "durak_engine.h"

#define MAX_MOVES 500

static const char *const KIND[] = { "wait", "attack", "defend", "take", "pass" };

/* append the space-free card list "6S,7H" (or "-" when empty) */
static void cards_str(const uint8_t *c, int n, char *out, size_t outlen)
{
    size_t used = 0;
    int i;
    char b[4];
    out[0] = 0;
    if (n == 0) { snprintf(out, outlen, "-"); return; }
    for (i = 0; i < n && used + 5 < outlen; i++)
        used += (size_t)snprintf(out + used, outlen - used, "%s%s", i ? "," : "", dk_card_str(c[i], b));
}

static void print_status(const dk_game *g)
{
    char en[256], ru[256];
    printf("S %s|%s\n", dk_format_status(g, "en", en, sizeof en), dk_format_status(g, "ru", ru, sizeof ru));
}

static void print_state(const dk_game *g)
{
    char p[200], b[200], t[200], c1[4], c2[4];
    size_t used = 0;
    int i;
    cards_str(g->hand[0], g->nhand[0], p, sizeof p);
    cards_str(g->hand[1], g->nhand[1], b, sizeof b);
    t[0] = 0;
    if (g->ntable == 0) snprintf(t, sizeof t, "-");
    for (i = 0; i < g->ntable; i++)
        used += (size_t)snprintf(t + used, sizeof t - used, "%s%s/%s", i ? "," : "", dk_card_str(g->tab_atk[i], c1),
                                 g->tab_def[i] == DK_NOCARD ? "-" : dk_card_str(g->tab_def[i], c2));
    printf("X P=%s B=%s T=%s d=%d x=%d a=%d t=%d b=%d\n", p, b, t, g->ndeck, g->ndiscard, g->attacker, g->taking,
           g->bout);
}

/* play one game like selftest(): both seats DurakAI; returns winner (or DK_WIN_NONE) */
static int play(long long seed, int trace, int *moves_out)
{
    dk_game g;
    char p[200], b[200], k[200], c[4];
    int moves = 0;
    memset(&g, 0, sizeof g);
    dk_game_init(&g, 1, seed);
    if (trace) {
        cards_str(g.hand[0], g.nhand[0], p, sizeof p);
        cards_str(g.hand[1], g.nhand[1], b, sizeof b);
        cards_str(g.deck, g.ndeck, k, sizeof k);
        printf("G %lld\nI trump=%s att=%d P=%s B=%s K=%s\n", seed, dk_card_str(g.trump_card, c), g.attacker, p, b, k);
        print_status(&g);
    }
    while (!g.over && moves < MAX_MOVES) {
        int act, ok;
        dk_move m;
        moves++;
        act = dk_active_player(&g);
        m = dk_ai_decide(&g, act);
        ok = dk_apply(&g, act, m);
        if (trace) {
            char pair[12];
            if (m.kind == DK_MV_DEFEND) snprintf(pair, sizeof pair, "%d", m.pair); else strcpy(pair, "-");
            printf("M %d %d %s %s %s %d\n", moves, act, KIND[m.kind],
                   (m.kind == DK_MV_ATTACK || m.kind == DK_MV_DEFEND) ? dk_card_str(m.card, c) : "-", pair, ok);
            print_state(&g);
            print_status(&g);
        }
        if (!ok) break;
    }
    if (trace) {
        if (g.winner == DK_WIN_NONE) printf("E over=%d winner=None moves=%d bout=%d\n", g.over, moves, g.bout);
        else printf("E over=%d winner=%d moves=%d bout=%d\n", g.over, g.winner, moves, g.bout);
    }
    if (moves_out) *moves_out = moves;
    return g.over ? g.winner : DK_WIN_NONE;
}

#define CHECK(cond, msg) do { if (!(cond)) { fprintf(stderr, "selftest FAILED: %s\n", msg); return 1; } } while (0)

/* durak_engine.selftest() in C (deck, beats, seed-42 init, 20 AI games with seeds 100..119) */
static int selftest(void)
{
    dk_game g;
    int seen[DK_NCARDS] = { 0 }, i, w, p0 = 0, p1 = 0, dr = 0, moves;
    int c6s = DK_CARD(DK_S, 0), c7s = DK_CARD(DK_S, 1), c6h = DK_CARD(DK_H, 0), cAh = DK_CARD(DK_H, 8);
    printf("Running Durak engine selftest...\n");
    memset(&g, 0, sizeof g);
    g80_rng_seed(&g.rng, (int64_t)time(NULL));
    dk_game_init(&g, 0, 0);
    for (i = 0; i < g.ndeck; i++) seen[g.deck[i]]++;
    for (i = 0; i < 6; i++) { seen[g.hand[0][i]]++; seen[g.hand[1][i]]++; }
    for (i = 0; i < DK_NCARDS; i++) CHECK(seen[i] == 1, "Cards must be unique");

    CHECK(dk_beats(c7s, c6s, DK_C), "7S beats 6S");
    CHECK(!dk_beats(c6s, c7s, DK_C), "6S does not beat 7S");
    CHECK(!dk_beats(c6h, c6s, DK_C), "6H does not beat 6S");
    CHECK(dk_beats(c6h, c7s, DK_H), "6H (trump) beats 7S");
    CHECK(!dk_beats(c7s, c6h, DK_H), "7S does not beat 6H (trump)");
    CHECK(dk_beats(cAh, c6h, DK_H), "AH beats 6H");

    dk_game_init(&g, 1, 42);
    CHECK(g.nhand[0] == 6 && g.nhand[1] == 6 && g.ndeck == 24, "seed 42 deal");
    CHECK(g.trump_suit >= 0 && g.trump_suit < 4, "trump suit");
    CHECK(dk_validate(&g), "seed 42 state validates");

    printf("Simulating 20 complete AI vs AI games...\n");
    for (i = 0; i < 20; i++) {
        w = play(100 + i, 0, &moves);
        CHECK(w != DK_WIN_NONE, "game should conclude within 500 moves");
        if (w == DK_PLAYER) p0++; else if (w == DK_BOT) p1++; else dr++;
    }
    printf("Simulated 20 games: P0 wins=%d, P1 wins=%d, Draws=%d\n", p0, p1, dr);
    printf("Durak engine selftest PASSED!\n");
    return 0;
}

static double now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1e6 + ts.tv_nsec / 1e3;
}

/* AI timing over many games: every decide_move call is timed separately */
static int bench(long long first, int count)
{
    static double t[2000000];
    long n = 0, i;
    double sum = 0, mx = 0, t0 = now_us(), p99;
    int gi;
    for (gi = 0; gi < count; gi++) {
        dk_game g;
        int moves = 0;
        memset(&g, 0, sizeof g);
        dk_game_init(&g, 1, first + gi);
        while (!g.over && moves < MAX_MOVES) {
            int act = dk_active_player(&g);
            double a = now_us(), d;
            dk_move m = dk_ai_decide(&g, act);
            d = now_us() - a;
            if (n < (long)(sizeof t / sizeof t[0])) t[n++] = d;
            sum += d;
            if (d > mx) mx = d;
            moves++;
            if (!dk_apply(&g, act, m)) break;
        }
    }
    {   /* p99 by counting (no sort needed: histogram in 0.1 us steps up to 1 ms) */
        static long hist[10001];
        long acc = 0, target = n - n / 100;
        for (i = 0; i < n; i++) { long b = (long)(t[i] * 10); hist[b > 10000 ? 10000 : b]++; }
        p99 = 0;
        for (i = 0; i <= 10000; i++) { acc += hist[i]; if (acc >= target) { p99 = i / 10.0; break; } }
    }
    printf("bench: games=%d decisions=%ld mean=%.3f us p99=%.1f us max=%.1f us total=%.1f ms\n", count, n,
           n ? sum / n : 0, p99, mx, (now_us() - t0) / 1000.0);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "selftest") == 0) return selftest();
    if (argc >= 4 && strcmp(argv[1], "trace") == 0) {
        long long first = atoll(argv[2]);
        int count = atoi(argv[3]), i;
        for (i = 0; i < count; i++) play(first + i, 1, NULL);
        return fflush(stdout) == 0 ? 0 : 1;
    }
    if (argc >= 4 && strcmp(argv[1], "bench") == 0) return bench(atoll(argv[2]), atoi(argv[3]));
    fprintf(stderr, "usage: durakcli selftest | trace <first_seed> <count> | bench <first_seed> <count>\n");
    return 2;
}
