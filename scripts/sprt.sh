#!/usr/bin/env bash
# SPRT test: does <new> play stronger than <old>?
#
# Usage:
#   scripts/sprt.sh <new-ref> <old-ref> [tc]
#
#   <new-ref>, <old-ref>  any git ref (commit hash, branch, HEAD~1, ...),
#                         "." for the current working tree (uncommitted changes),
#                         or a path to an already-built engine binary (e.g. sprt/engines/pvs)
#   [tc]                  time control, default 10+0.1 (10s + 0.1s increment)
#
# Examples:
#   scripts/sprt.sh . HEAD            # test uncommitted changes against last commit
#   scripts/sprt.sh HEAD HEAD~1       # test the last commit
#   scripts/sprt.sh sprt/engines/pvs sprt/engines/pseudo   # compare two saved builds
#
# Result:
#   H1 accepted -> <new> is stronger (gain of at least ELO0, likely around ELO1): keep it
#   H0 accepted -> <new> is not an improvement of ELO1 or more: drop it / rethink
#
# Overridable via environment variables:
#   FASTCHESS, BOOK, CONCURRENCY, ELO0, ELO1, ROUNDS

set -euo pipefail

FASTCHESS="${FASTCHESS:-$HOME/dev/tools/fastchess/fastchess}"
BOOK="${BOOK:-$HOME/dev/tools/books/UHO_Lichess_4852_v1.epd}"
CONCURRENCY="${CONCURRENCY:-$(($(nproc) - 2))}"
ELO0="${ELO0:-0}"
ELO1="${ELO1:-5}"
ROUNDS="${ROUNDS:-50000}"  # max game pairs; SPRT normally stops much earlier

if [ $# -lt 2 ]; then
    sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'
    exit 1
fi

NEW_REF="$1"
OLD_REF="$2"
TC="${3:-10+0.1}"

REPO="$(git -C "$(dirname "$0")" rev-parse --show-toplevel)"
OUT="$REPO/sprt"
mkdir -p "$OUT/engines"

[ -x "$FASTCHESS" ] || { echo "fastchess not found at $FASTCHESS (set FASTCHESS=...)"; exit 1; }
[ -f "$BOOK" ] || { echo "opening book not found at $BOOK (set BOOK=...)"; exit 1; }

# build <ref> and copy the binary to sprt/engines/<name>
build() {
    local ref="$1" name="$2"

    if [ -f "$ref" ] && [ -x "$ref" ]; then
        echo "using prebuilt binary $ref -> $name"
        [ "$(realpath "$ref")" = "$(realpath -m "$OUT/engines/$name")" ] || cp "$ref" "$OUT/engines/$name"
        return
    fi

    if [ "$ref" = "." ]; then
        echo "building working tree -> $name"
        make -C "$REPO" -s >/dev/null
        cp "$REPO/viaje_engine" "$OUT/engines/$name"
        return
    fi

    local sha
    sha="$(git -C "$REPO" rev-parse --short "$ref")"
    echo "building $ref ($sha) -> $name"

    local tmp
    tmp="$(mktemp -d)"
    git -C "$REPO" worktree add -q --detach "$tmp" "$sha"
    make -C "$tmp" -s >/dev/null
    cp "$tmp/viaje_engine" "$OUT/engines/$name"
    git -C "$REPO" worktree remove --force "$tmp"
}

label() {
    if [ -f "$1" ] && [ -x "$1" ]; then basename "$1"
    elif [ "$1" = "." ]; then echo "worktree"
    else git -C "$REPO" rev-parse --short "$1"; fi
}

NEW_NAME="new-$(label "$NEW_REF")"
OLD_NAME="old-$(label "$OLD_REF")"

build "$NEW_REF" "$NEW_NAME"
build "$OLD_REF" "$OLD_NAME"

STAMP="$(date +%Y%m%d-%H%M%S)"
PGN="$OUT/$STAMP-$NEW_NAME-vs-$OLD_NAME.pgn"
LOG="$OUT/$STAMP-$NEW_NAME-vs-$OLD_NAME.log"

echo "SPRT [$ELO0, $ELO1]  tc=$TC  concurrency=$CONCURRENCY"
echo "games: $PGN"
echo "log:   $LOG"
echo

# run from sprt/ so fastchess's state file (config.json) stays out of the repo
cd "$OUT"
"$FASTCHESS" \
    -engine cmd="$OUT/engines/$NEW_NAME" name="$NEW_NAME" \
    -engine cmd="$OUT/engines/$OLD_NAME" name="$OLD_NAME" \
    -each proto=uci tc="$TC" \
    -openings file="$BOOK" format=epd order=random \
    -repeat -games 2 -rounds "$ROUNDS" \
    -concurrency "$CONCURRENCY" \
    -sprt elo0="$ELO0" elo1="$ELO1" alpha=0.05 beta=0.05 model=normalized \
    -draw movenumber=40 movecount=8 score=10 \
    -resign movecount=3 score=600 \
    -recover \
    -ratinginterval 20 \
    -pgnout file="$PGN" \
    2>&1 | tee "$LOG"
