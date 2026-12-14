/* test_durak.c — host unit tests of durak_engine.c and durak_save.c (run by apps/durak/test.sh).
 *
 *   test_durak                 run all unit tests (exit 0 = pass)
 *   test_durak stats <file>    print dk_stats_parse(file) as "wins losses draws" (starting from 0 0 0),
 *                              then the dk_stats_format text; used by test_save.py against durak.py
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include "durak_engine.h"
#include "durak_save.h"
#include "g80app.h"

static int fails, checks;
#define T(cond) do { checks++; if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static int C(const char *s) { return dk_card_from_str(s); }

/* a hand-built position: table, hands, deck chosen by the test */
static void setup(dk_game *g, const char *p, const char *b, int attacker)
{
    char buf[256], *tok;
    int seen[36] = { 0 }, i;
    memset(g, 0, sizeof *g);
    g->trump_card = (uint8_t)C("6C");
    g->trump_suit = DK_C;
    g->attacker = attacker; g->defender = 1 - attacker;
    g->winner = DK_WIN_NONE; g->bout = 1;
    snprintf(buf, sizeof buf, "%s", p);
    for (tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) { int c = C(tok); g->hand[0][g->nhand[0]++] = (uint8_t)c; seen[c] = 1; }
    snprintf(buf, sizeof buf, "%s", b);
    for (tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) { int c = C(tok); g->hand[1][g->nhand[1]++] = (uint8_t)c; seen[c] = 1; }
    g->deck[g->ndeck++] = g->trump_card; seen[g->trump_card] = 1;
    for (i = 0; i < 36; i++) if (!seen[i]) g->discard[g->ndiscard++] = (uint8_t)i;
}

static void test_cards(void)
{
    char b[4];
    int i;
    for (i = 0; i < 36; i++) T(dk_card_from_str(dk_card_str(i, b)) == i);
    T(C("10H") == DK_CARD(DK_H, 4));
    T(C("1H") < 0 && C("10X") < 0 && C("") < 0 && C("AHH") < 0 && C(NULL) < 0);
    T(strcmp(dk_rank_display(C("QS"), "ru"), "Д") == 0 && strcmp(dk_rank_display(C("QS"), "en"), "Q") == 0);
    T(strcmp(dk_rank_display(C("10S"), "ru"), "10") == 0);
    T(dk_beats(C("6C"), C("AS"), DK_C) && !dk_beats(C("AS"), C("6C"), DK_C) && !dk_beats(C("AH"), C("6S"), DK_C));
}

static void test_rules(void)
{
    dk_game g;
    dk_move m;
    setup(&g, "6S,7S,6H", "8S,9H", DK_PLAYER);
    T(dk_active_player(&g) == DK_PLAYER);
    T(dk_can_attack(&g, DK_PLAYER, C("7S")));
    T(!dk_can_attack(&g, DK_BOT, C("8S")));
    T(!dk_can_attack(&g, DK_PLAYER, C("8S")));            /* not in hand */
    T(dk_attack(&g, DK_PLAYER, C("6S")));
    T(dk_active_player(&g) == DK_BOT);
    T(dk_can_attack(&g, DK_PLAYER, C("6H")));             /* same rank */
    T(!dk_can_attack(&g, DK_PLAYER, C("7S")));            /* rank not on table */
    T(dk_attack(&g, DK_PLAYER, C("6H")));
    T(dk_undefended_count(&g) == 2);
    T(!dk_can_attack(&g, DK_PLAYER, C("7S")));            /* undefended >= defender hand (2) */
    T(!dk_defend(&g, DK_BOT, C("8S"), 1));                /* 8S does not beat 6H */
    T(dk_defend(&g, DK_BOT, C("9H"), 1));
    T(g.tab_def[1] == C("9H") && g.st_key == DK_ST_DEFENDED);
    T(!dk_pass_turn(&g, DK_PLAYER));                      /* 6S undefended */
    m = dk_ai_decide(&g, DK_BOT);
    T(m.kind == DK_MV_DEFEND && m.card == C("8S") && m.pair == 0);
    T(dk_apply(&g, DK_BOT, m));
    T(dk_pass_turn(&g, DK_PLAYER));                       /* bito; deck had 1 card */
    T(g.ntable == 0 && g.ndeck == 0);
    /* attacker P drew the trump (6C) -> P has 7S,6C; bot has 0 cards -> bot wins */
    T(g.over && g.winner == DK_BOT && g.st_key == DK_ST_WIN_BOT);
    T(dk_active_player(&g) == -1);
    T(dk_ai_decide(&g, DK_BOT).kind == DK_MV_WAIT);

    /* take: attacker may toss to the limit of 6; then conclude_take */
    setup(&g, "6S,6H,6D,7S,7H,7D", "AS,KH", DK_PLAYER);
    T(dk_attack(&g, DK_PLAYER, C("6S")));
    T(dk_take(&g, DK_BOT) && g.taking && !dk_take(&g, DK_BOT));
    T(!dk_defend(&g, DK_BOT, C("AS"), -1));
    T(dk_attack(&g, DK_PLAYER, C("6H")) && dk_attack(&g, DK_PLAYER, C("6D")));  /* beyond hand size while taking */
    T(!dk_can_attack(&g, DK_PLAYER, C("7S")));
    T(dk_pass_turn(&g, DK_PLAYER));
    T(g.nhand[DK_BOT] == 5 && g.attacker == DK_PLAYER && g.st_key == DK_ST_TAKEN);
}

/* every state of many AI games survives format -> parse unchanged; corrupt files are refused */
static void test_game_file(void)
{
    int seed, roundtrips = 0;
    for (seed = 1; seed <= 300; seed++) {
        dk_game g, h;
        int moves = 0;
        memset(&g, 0, sizeof g);
        dk_game_init(&g, 1, seed);
        while (moves++ < 500) {
            char buf[2048];
            int sel = -1;
            size_t n = dk_game_format(&g, 1, buf, sizeof buf);
            memset(&h, 0, sizeof h);
            T(n > 0);
            T(dk_game_parse(&h, &sel, buf, n) == 0);
            {   /* the parsed state formats to the same text and plays on identically */
                char buf2[2048];
                size_t n2 = dk_game_format(&h, sel, buf2, sizeof buf2);
                dk_move m1 = dk_ai_decide(&g, dk_active_player(&g)), m2 = dk_ai_decide(&h, dk_active_player(&h));
                char s1[256], s2[256];
                T(sel == (g.nhand[0] > 1 ? 1 : 0));
                if (sel == 1) {
                    T(n2 == n && memcmp(buf, buf2, n) == 0);
                    if (!(n2 == n && memcmp(buf, buf2, n) == 0) && fails < 3)
                        fprintf(stderr, "--- written\n%.*s--- reformatted\n%.*s", (int)n, buf, (int)n2, buf2);
                }
                T(m1.kind == m2.kind && m1.card == m2.card && m1.pair == m2.pair);
                T(strcmp(dk_format_status(&g, "ru", s1, sizeof s1), dk_format_status(&h, "ru", s2, sizeof s2)) == 0);
            }
            T(dk_validate(&g));
            roundtrips++;
            if (g.over) break;
            T(dk_apply(&g, dk_active_player(&g), dk_ai_decide(&g, dk_active_player(&g))));
        }
    }
    printf("game.txt round trips: %d\n", roundtrips);
    {
        dk_game g, h;
        char buf[2048], bad[2048];
        int sel;
        size_t n, i;
        memset(&g, 0, sizeof g);
        dk_game_init(&g, 1, 5);
        n = dk_game_format(&g, 0, buf, sizeof buf);
        for (i = 1; i < n - 1; i++) {                       /* every truncation is refused or still valid */
            memset(&h, 0, sizeof h);
            if (dk_game_parse(&h, &sel, buf, i) == 0) T(dk_validate(&h));
        }
        memcpy(bad, buf, n);                                  /* duplicate card */
        { char *p = strstr(bad, "p="); p[2] = 'A'; p[3] = 'S'; }
        memset(&h, 0, sizeof h);
        T(dk_game_parse(&h, &sel, bad, n) != 0 || dk_validate(&h));
        T(dk_game_parse(&h, &sel, "durak-game=2\n", 13) != 0);
        T(dk_game_parse(&h, &sel, "", 0) != 0);
        T(dk_game_parse(&h, &sel, "garbage\n", 8) != 0);
        for (i = 0; i < 2000; i++) {                          /* random byte flips never crash */
            size_t k = (size_t)rand() % n;
            memcpy(bad, buf, n);
            bad[k] = (char)(rand() & 0xff);
            memset(&h, 0, sizeof h);
            if (dk_game_parse(&h, &sel, bad, n) == 0) T(dk_validate(&h) && sel >= 0 && sel <= 35);
        }
    }
}

static void test_import(void)
{
    char dir[] = "/tmp/durak_test_XXXXXX", dest[256], src[256], cands[4][256];
    size_t len;
    char *buf;
    FILE *f;
    if (!mkdtemp(dir)) { T(0); return; }
    snprintf(dest, sizeof dest, "%s/save.txt", dir);
    snprintf(src, sizeof src, "%s/card_save.txt", dir);
    snprintf(cands[0], 256, "%s/missing.txt", dir);
    snprintf(cands[1], 256, "%s", src);
    T(dk_import_save(dest, cands, 2) == 0);                    /* nothing to import */
    f = fopen(src, "w"); fputs("draws=1\nlosses=2\nwins=3\n", f); fclose(f);
    T(dk_import_save(dest, cands, 2) == 1);
    buf = g80_read_file(dest, 4096, &len);
    T(buf && strcmp(buf, "draws=1\nlosses=2\nwins=3\n") == 0);
    free(buf);
    f = fopen(src, "w"); fputs("wins=99\n", f); fclose(f);
    T(dk_import_save(dest, cands, 2) == 0);                    /* one-off: dest exists */
    unlink(dest); unlink(src); rmdir(dir);
    setenv("G80_DURAK_IMPORT", "/a/b:/c/d", 1);
    T(dk_import_candidates(cands, 4) == 2 && strcmp(cands[1], "/c/d") == 0);
    unsetenv("G80_DURAK_IMPORT");
    T(dk_import_candidates(cands, 4) >= 2 && strcmp(cands[0], "/navi/g80game/save.txt") == 0);
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "stats") == 0) {
        dk_stats st = { 0, 0, 0 };
        size_t len = 0;
        char out[128];
        char *buf = g80_read_file(argv[2], 65536, &len);
        if (buf) { dk_stats_parse(&st, buf, len); free(buf); }
        printf("%ld %ld %ld\n", st.wins, st.losses, st.draws);
        dk_stats_format(&st, out, sizeof out);
        fputs(out, stdout);
        return 0;
    }
    test_cards();
    test_rules();
    test_game_file();
    test_import();
    printf("unit tests: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
