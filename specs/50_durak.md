# Spec 50: Durak in C (`apps/durak/`)

Owner: durak agent. Read `00_common.md`, `20_sdk.md`, `apps/sdk/g80app.h`, and all of
`games/durak/durak_engine.py` (rules, `DurakGame`, `DurakAI`) and `games/durak/durak.py` (the PyGTK UI, its
header comment with the control plan, `save.txt`), plus the screenshots in `games/durak/screenshots/`.
The Python code is the **oracle** (do not edit `games/durak/`); the C port must match it move for move.

## 1. Deliverables, in priority order

1. `durak_engine.[ch]` (host + target): cards, deck, `DurakGame` (deal with `random.seed(seed)` semantics →
   `apps/sdk/g80_rng`, bit-exact; trump, attack/defend/take/pass, bito, refill order, game over),
   `DurakAI` (attack and defence heuristics, identical choices incl. tie order), status messages (keys and
   arguments as `set_status`).
2. **Differential test** `apps/durak/test_diff.py` (host Python 3) + C CLI `apps/durak/durakcli.c`: 10,000
   seeded AI-vs-AI games (both seats played by `DurakAI`, as `selftest()` in the Python file does for its
   matches). For every game: the deal, every move (who, what, which card / pair), and the winner must match.
   Print games, moves compared, mismatches (must be 0), first mismatch in detail. Also run the Python
   `selftest()` scenarios against the C engine where they apply.
   Note: the Python engine calls the **module-level** `random` (global instance seeded by `random.seed`), so
   any `random.*` call anywhere in the engine/AI advances the same stream: mirror the call order exactly.
3. **The app** `apps/durak/durakapp.c` with the SDK: table, hands, trump, deck count, discard, status line,
   buttons (Take / Done-Bito / New game), EN/RU toggle with the same strings (`HDR.ttf` covers Cyrillic),
   card faces drawn with cairo in the look of the screenshots (rounded white cards, red/black suit symbols,
   rank in the corners; card back pattern). Touch as in `durak.py` (tap/drag-select a card, tap the table to
   play). Jog (now real UISM keys): spin = select card in hand, `push` = play the selected card, `up` = send
   card / accept turn end (the plan in `durak.py`'s header), `down` = take, MENU or BACK = the side
   menu (1.2.0; g80-platform spec 20 §7.1): Resume, New Game, Language, Quit, the player's record under them. MENU, LEFT, BACK or a tap
   beside it close it; only after a BACK that opened it does BACK leave (`g80_back_unhandled`), so BACK twice always gets out.
   `g80_set_title`: "Your turn" / "Bot's turn" / "You won" / "You lost".
4. Save/resume: keep the `save.txt` format of `durak.py` exactly (read and write), in `save/save.txt`
   (atomic writes). One-off import: if `save/save.txt` is missing and a card save exists at the path
   `durak.py` used on the SD card, copy it.

## 2. Files and build

```
apps/durak/durak_engine.[ch]  durakcli.c  durakapp.c  (+ cards.c for drawing if you like)
apps/durak/app.json      {"id":"durak","name":"Durak","exec":"bin/durak","icon":"data/icon.png",
                          "protocol":"g80app/1","min_free_mb":16,"order":20,"lang":["en","ru"]}
apps/durak/make_icon.py  data/icon.png 140x140 (two fanned cards, white line art, transparent)
apps/durak/build.sh      -> apps/build/durak/ (app.json, bin/durak target, data/icon.png)
apps/durak/test.sh       host: unit tests, diff test (10,000 games; a --quick 500 mode), headless screens
```

AI speed target: a move < 20 ms on the car (record host timings).
