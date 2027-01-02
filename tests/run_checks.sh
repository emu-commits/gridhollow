#!/bin/sh
# Run the native check groups side by side. Usage: run_checks.sh dir wad
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
DIR="$1"; WAD="$2"; fail=0; pids=""
for g in rules save look scene arms heights cave builds live livewalk levels monsters small floors open opensmall views views2 ship vault fall dawn last lastturns moon1 moon2 moon3 moon4 moon5 moon6; do
  "$DIR/check" "$WAD" $g > "$DIR/check-$g.txt" 2>&1 &
  pids="$pids $g:$!"
done
# Whole runs by the test player: fails if one gets stuck or never ends.
"$DIR/play" "$WAD" 0 1 20 > "$DIR/check-play0.txt" 2>&1 &
pids="$pids play0:$!"
"$DIR/play" "$WAD" 1 1 40 > "$DIR/check-play1.txt" 2>&1 &
pids="$pids play1:$!"
"$DIR/play" "$WAD" 2 1 20 > "$DIR/check-play2.txt" 2>&1 &
pids="$pids play2:$!"
# The same at full speed; only getting stuck fails.
"$DIR/play" "$WAD" 16 1 20 > "$DIR/check-play16.txt" 2>&1 &
pids="$pids play16:$!"
"$DIR/play" "$WAD" 17 1 24 > "$DIR/check-play17.txt" 2>&1 &
pids="$pids play17:$!"
"$DIR/play" "$WAD" 18 1 20 > "$DIR/check-play18.txt" 2>&1 &
pids="$pids play18:$!"
# Ochre Wake to its end, over all seven moons.
"$DIR/play" "$WAD" 18 101 8 0 0 7 > "$DIR/check-play7.txt" 2>&1 &
pids="$pids play7:$!"
for p in $pids; do
  g="${p%%:*}"
  if ! wait "${p##*:}"; then fail=1; echo "== $g: FAILED"; else echo "== $g"; fi
  grep -E "^(ok  |FAIL|[0-9]+ ok|RESULT|seed)" "$DIR/check-$g.txt" || tail -5 "$DIR/check-$g.txt"
done
exit $fail
