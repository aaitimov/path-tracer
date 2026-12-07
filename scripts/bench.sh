#!/usr/bin/env bash
# Repeatable render benchmark: fixed scene, size, samples and seed, several runs.
# Prints the wall time of each run, the best time, and a checksum of the image. With the same seed the
# checksum must not change when a performance change is correct; if it does, say so in the PR.
#
# Usage: scripts/bench.sh [path-to-path-tracer] [runs]
# Run on an otherwise idle machine; the numbers are only comparable on the same machine.
set -euo pipefail

BIN="${1:-build/path-tracer}"
RUNS="${2:-5}"
SAMPLES="${PT_BENCH_SAMPLES:-16}"
SIZE="${PT_BENCH_SIZE:-256}"
SEED=1

OUT="$(mktemp -d)/bench.bmp"
TIMEFORMAT=%R
best=""
for i in $(seq "$RUNS"); do
	t=$( { time "$BIN" -s "$SAMPLES" --width "$SIZE" --height "$SIZE" --seed "$SEED" -o "$OUT" >/dev/null; } 2>&1 )
	echo "run $i: ${t}s"
	if [ -z "$best" ] || [ "$(echo "$t < $best" | bc -l)" = 1 ]; then best="$t"; fi
done

pixels_samples=$(echo "$SIZE * $SIZE * $SAMPLES" | bc)
echo "best: ${best}s  (${SIZE}x${SIZE}, ${SAMPLES} spp, seed ${SEED})"
echo "samples per second: $(echo "scale=0; $pixels_samples / $best" | bc)"
echo "image checksum: $(shasum -a 256 "$OUT" | cut -d' ' -f1)"
