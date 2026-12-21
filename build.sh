#!/usr/bin/env bash
# build.sh — Durak app (spec 50 §2).
#   ./build.sh               target: build/durak/{app.json,bin/durak,data/icon.png} (i686, xlink + symcheck)
#                                    + build/durak_tools/durakcli (target engine CLI for timing on the unit)
#   ./build.sh host          host:   build/host/durak/{durak,durakcli,test_durak} (ASan/UBSan)
set -euo pipefail
D="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
G80_PLATFORM="${G80_PLATFORM:-$D/../g80-platform}"
G80_SAFETY="${G80_SAFETY:-$D/../g80-safety}"
# shellcheck source=../g80-platform/tools/toolchain.sh
source "$G80_PLATFORM/tools/toolchain.sh"
SDK="$G80_PLATFORM/sdk/c"
APP_SRCS=(durakapp cards durak_engine durak_save)
what="${1:-target}"

build_target() {
    local out="$D/build/durak" tools="$D/build/durak_tools" objs=() s
    [ -f "$G80_PLATFORM/build/sdk/libg80app.a" ] || "$G80_PLATFORM/build.sh"
    [ -f "$G80_SAFETY/build/target/libg80safety.a" ] || "$G80_SAFETY/build.sh" target
    mkdir -p "$out/obj" "$out/bin" "$out/data" "$tools"
    for s in "${APP_SRCS[@]}" durakcli; do
        xcc -c "$D/$s.c" -I"$D" $("$SDK/flags.sh" target-cflags) $("$G80_SAFETY/flags.sh" target-cflags) -o "$out/obj/$s.o"
    done
    for s in "${APP_SRCS[@]}"; do objs+=("$out/obj/$s.o"); done
    # shellcheck disable=SC2046
    xlink "$out/bin/durak.tmp" "${objs[@]}" "$("$G80_SAFETY/flags.sh" target-lib)" "$("$SDK/flags.sh" target-lib)" -- $("$SDK/flags.sh" target-xlibs)
    mv -f "$out/bin/durak.tmp" "$out/bin/durak"
    xlink "$tools/durakcli.tmp" "$out/obj/durakcli.o" "$out/obj/durak_engine.o" "$("$SDK/flags.sh" target-lib)" -- m rt
    mv -f "$tools/durakcli.tmp" "$tools/durakcli"
    rm -rf "$out/obj"
    cp "$D/app.json" "$out/app.json"
    python3 "$D/make_icon.py" "$out/data/icon.png"
    echo "NEEDED: $(elf_needed "$out/bin/durak" | tr '\n' ' ')"
    echo "target: $out/bin/durak ($(wc -c < "$out/bin/durak") bytes), $tools/durakcli"
}

build_host() {
    local out="$D/build/host/durak" srcs=() s
    [ -f "$G80_PLATFORM/build/host/sdk/libg80app.a" ] || "$G80_PLATFORM/build.sh"
    [ -f "$G80_SAFETY/build/host/libg80safety.a" ] || "$G80_SAFETY/build.sh" host
    mkdir -p "$out"
    for s in "${APP_SRCS[@]}"; do srcs+=("$D/$s.c"); done
    # shellcheck disable=SC2046
    hcc -I"$D" -o "$out/durak" "${srcs[@]}" "$("$G80_SAFETY/flags.sh" host-lib)" \
        $("$G80_SAFETY/flags.sh" host-cflags) $("$SDK/flags.sh" host-cflags) $("$SDK/flags.sh" host-libs)
    hcc -I"$D" -I"$SDK" -o "$out/durakcli" "$D/durakcli.c" "$D/durak_engine.c" "$SDK/g80_rng.c"
    # shellcheck disable=SC2046
    hcc -I"$D" -o "$out/test_durak" "$D/test_durak.c" "$D/durak_engine.c" "$D/durak_save.c" \
        $("$SDK/flags.sh" host-cflags) $("$SDK/flags.sh" host-libs)
    # optimised (no sanitizers) CLI for AI timings
    clang -std=gnu99 -O2 -ffp-contract=off -I"$D" -I"$SDK" -o "$out/durakcli_O2" "$D/durakcli.c" \
        "$D/durak_engine.c" "$SDK/g80_rng.c"
    echo "host: $out/{durak,durakcli,durakcli_O2,test_durak}"
}

case "$what" in
    target) build_target ;;
    host) build_host ;;
    all) build_host; build_target ;;
    *) echo "usage: build.sh [target|host|all]" >&2; exit 2 ;;
esac
