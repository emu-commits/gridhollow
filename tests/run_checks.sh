#!/bin/sh
# Run the native check groups side by side. Usage: run_checks.sh dir wad
# Copyright (C) 2026 Gridhollow contributors. GPL-2.0-or-later, see LICENSE.
DIR="$1"; WAD="$2"; fail=0; pids=""
for g in rules save levels monsters small; do
  "$DIR/check" "$WAD" $g > "$DIR/check-$g.txt" 2>&1 &
  pids="$pids $g:$!"
done
for p in $pids; do
  g="${p%%:*}"
  if ! wait "${p##*:}"; then fail=1; echo "== $g: FAILED"; else echo "== $g"; fi
  grep -E "^(ok  |FAIL|[0-9]+ ok)" "$DIR/check-$g.txt" || tail -5 "$DIR/check-$g.txt"
done
exit $fail
