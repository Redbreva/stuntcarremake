#!/bin/bash
# Replay every reference race headless and compare with its checksums.
# Usage: run_replays.sh <game binary>
set -u
bin="${1:?usage: run_replays.sh <game binary>}"
here="$(cd "$(dirname "$0")" && pwd)"
wrap=()
if [ "$(uname)" = Linux ] && [ -z "${DISPLAY:-}" ]; then wrap=(xvfb-run -a -s "-screen 0 1280x800x24"); fi
failed=0; count=0; start=$(date +%s)
for rec in "$here"/*.scr; do
	name="$(basename "$rec" .scr)"; count=$((count + 1))
	out="$(${wrap[@]+"${wrap[@]}"} "$bin" --replay "$rec" --headless --expect "$here/$name.sum" 2>&1)"
	if [ $? -eq 0 ]; then echo "ok    $name"; continue; fi
	failed=$((failed + 1))
	why="$(echo "$out" | grep -m1 'Replay:')"
	echo "FAIL  $name: $why"
	# No Replay: line means the game stopped before the replay began: show what it said
	if [ -z "$why" ]; then echo "$out" | tail -n 5 | sed 's/^/      /'; fi
done
echo "$((count - failed)) of $count races match ($(( $(date +%s) - start )) s)"
[ $failed -eq 0 ]
