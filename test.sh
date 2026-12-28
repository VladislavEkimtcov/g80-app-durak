#!/usr/bin/env bash
# test.sh — host tests of the Durak app (spec 50 §2). Exit 0 = all pass.
#   ./test.sh                unit tests, save.txt vs durak.py, 10,000-game differential test, AI timings,
#                            headless screens (build/host/durak/screens/)
#   ./test.sh --quick        the same with a 500-game differential test
set -euo pipefail
D="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
B="$D/build/host/durak"
G80_FW_DIR="${G80_FW_DIR:-$HOME/Downloads/NaU/2017_G80_9_2_in_touch_USA_unpacked}"
export G80_FONT_DIR="${G80_FONT_DIR:-$G80_FW_DIR/rootfs/usr/share/fonts}"
QUICK=""; [ "${1:-}" = "--quick" ] && QUICK="--quick"
fail() { echo "FAIL: $*" >&2; exit 1; }

"$D/build.sh" host >/dev/null
echo "== unit tests";              "$B/test_durak"
echo "== save.txt vs durak.py";    python3 "$D/test_save.py" "$B/test_durak"
echo "== C selftest";              "$B/durakcli" selftest | tail -2
echo "== differential test";       python3 "$D/test_diff.py" $QUICK --cli "$B/durakcli"
echo "== AI timings (host, -O2)";  "$B/durakcli_O2" bench 1 10000

echo "== headless screens"
T="$B/screens"; rm -rf "$T"; mkdir -p "$T"
export G80_LOG_DIR="$T/log" G80_DURAK_IMPORT="$T/none"
run() {   # run <dir> <script> [env...]
    local dir="$1" script="$2"; shift 2
    mkdir -p "$dir" "$T/app_${dir##*/}"
    env G80_PARKED=1 G80_APP_DIR="$T/app_${dir##*/}" G80_HEADLESS="$dir" G80_SCRIPT="$script" G80_DATA_DIR="$T/save_${dir##*/}" "$@" "$B/durak" ||
        fail "app exit $? in $dir"
}

# 1. a fresh deal (seed 7: the bot attacks first), keys, menu, language, BACK on the menu
cat > "$T/s1.txt" <<'S'
shot 01_deal
expect-title Bot's turn
wait 800
expect-title Your turn
shot 02_bot_attacked
key jog press 2
shot 03_jog
key up press
shot 04_defended
wait 800
shot 05_bot_next
key down press
shot 06_take
wait 3000
key back press
shot 07_menu
key jog press 2
key push press
shot 08_menu_ru
key menu press
shot 09_table_ru
key menu press
shot 10_menu_key
key back press
shot 11_back_closes
key menu press
key left press
shot 12_left_closes
key menu press
tap 300 300
shot 13_tap_beside_closes
key menu press
tap 900 190
shot 14_tap_language
key menu press
key back press
key back press
S
run "$T/fresh" "$T/s1.txt" G80_DURAK_SEED=7 G80_DURAK_FRESH=1
grep -q '^back-handled' "$T/fresh/proto.txt" || fail "BACK on the table must be handled (menu)"
tail -1 "$T/fresh/proto.txt" | grep -q '^back-unhandled' || fail "BACK on the menu BACK opened must be back-unhandled"
[ "$(grep -c '^back-unhandled' "$T/fresh/proto.txt")" = 1 ] || fail "only BACK, BACK leaves: a menu opened with MENU is closed by BACK"
for s in 11_back_closes 12_left_closes 13_tap_beside_closes; do cmp -s "$T/fresh/09_table_ru.png" "$T/fresh/$s.png" || fail "$s: the menu is still there"; done
cmp -s "$T/fresh/10_menu_key.png" "$T/fresh/09_table_ru.png" && fail "MENU did not open the menu"
cmp -s "$T/fresh/14_tap_language.png" "$T/fresh/10_menu_key.png" && fail "a tap on Language did not change it"
grep -q '^title Ваш ход\|^title Ход бота' "$T/fresh/proto.txt" || fail "no Russian title"
for s in 01_deal 02_bot_attacked 03_jog 04_defended 06_take 07_menu 08_menu_ru 09_table_ru; do
    [ -s "$T/fresh/$s.png" ] || fail "missing screen $s"
done
cmp -s "$T/fresh/02_bot_attacked.png" "$T/fresh/03_jog.png" && fail "jog did not change the screen"
cmp -s "$T/fresh/07_menu.png" "$T/fresh/08_menu_ru.png" && fail "language toggle did not change the menu"

# 2. resume: the saved game comes back as it was (same state file after a no-op run)
cp "$T/save_fresh/game.txt" "$T/game_before.txt"
mkdir -p "$T/save_resume"; cp "$T/save_fresh/"* "$T/save_resume/"
printf 'shot 01_resumed\nquit\n' > "$T/s2.txt"
run "$T/resume" "$T/s2.txt" G80_DURAK_BOT_MS=100000
cmp -s "$T/game_before.txt" "$T/save_resume/game.txt" || fail "resume changed the saved game"

# 3. a whole game played by keys (UP = play / pass, DOWN = take, jog = next card) until it ends
{ for i in $(seq 1 400); do printf 'key up press\nwait 1500\nkey down press\nwait 1500\nkey jog press 1\n'; done
  echo "shot 01_game_over"; echo "key back press"; echo "shot 02_menu_record"; } > "$T/s3.txt"
run "$T/fullgame" "$T/s3.txt" G80_DURAK_SEED=11 G80_DURAK_FRESH=1
last=$(grep '^title' "$T/fullgame/proto.txt" | tail -1)
case "$last" in "title You won"|"title You lost"|"title Draw") ;; *) fail "game did not end: $last" ;; esac
total=$(awk -F= '{s+=$2} END {print s}' "$T/save_fullgame/save.txt")
[ "$total" = 1 ] || fail "record after one game: $(cat "$T/save_fullgame/save.txt")"
echo "full game by keys: $last; record $(tr '\n' ' ' < "$T/save_fullgame/save.txt")"

# 4. one-off import of a card save.txt, and no second import
printf 'draws=1\nlosses=2\nwins=3\n' > "$T/card_save.txt"
printf 'key back press\nshot 01_menu_imported\n' > "$T/s4.txt"
run "$T/import" "$T/s4.txt" G80_DURAK_IMPORT="$T/missing:$T/card_save.txt"
cmp -s "$T/card_save.txt" "$T/save_import/save.txt" || fail "import did not copy save.txt"
printf 'wins=99\n' > "$T/card_save.txt"
run "$T/import2" "$T/s4.txt" G80_DURAK_IMPORT="$T/card_save.txt" G80_DATA_DIR="$T/save_import"
grep -q '^wins=3$' "$T/save_import/save.txt" || fail "second import overwrote save.txt"

# 5. corrupt game.txt -> new game, no crash
mkdir -p "$T/save_corrupt"; printf 'durak-game=1\ntrump=XX\n' > "$T/save_corrupt/game.txt"
printf 'shot 01_new\nquit\n' > "$T/s5.txt"
run "$T/corrupt" "$T/s5.txt"
grep -q '^trump=' "$T/save_corrupt/game.txt" && ! grep -q 'trump=XX' "$T/save_corrupt/game.txt" ||
    fail "corrupt game.txt not replaced"

# 6. safety disclaimer (not in P, EN & RU, passenger ack deposit)
cat > "$T/s6.txt" <<'S'
shot 01_safety_en
lang ru
shot 02_safety_ru
tap 640 455
shot 03_after_ack_ru
key back press
key back press
S
run "$T/safety" "$T/s6.txt" G80_PARKED=0 G80_DURAK_SEED=7 G80_DURAK_FRESH=1
[ -f "$T/app_safety/passenger_ack.json" ] || fail "durak missing passenger_ack.json deposit"
cmp -s "$T/safety/01_safety_en.png" "$T/safety/02_safety_ru.png" && fail "RU language did not update safety screen"
cmp -s "$T/safety/02_safety_ru.png" "$T/safety/03_after_ack_ru.png" && fail "passenger tap did not dismiss durak safety screen"

echo "screens: $T"
echo "ALL DURAK TESTS PASSED"
