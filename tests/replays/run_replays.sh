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
	if [ $? -eq 0 ]; then echo "ok    $name"; else failed=$((failed + 1)); echo "FAIL  $name: $(echo "$out" | grep -m1 'Replay:')"; fi
done
echo "$((count - failed)) of $count races match ($(( $(date +%s) - start )) s)"
[ $failed -eq 0 ]
