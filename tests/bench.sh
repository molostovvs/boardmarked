#!/bin/bash
usage="usage: tests/bench.sh [SCENE] [ROUNDS]   (GPU time of a frame at 3440x1440; BIN=build/src/boardmarkedd, GPU_LOCK=FILE)"
[[ $1 == -* ]] && { echo "$usage"; exit 2; }
exec 9> "${GPU_LOCK:-/dev/null}"; [ -z "$GPU_LOCK" ] || flock 9
for ((i = 0; i < ${2:-3}; i++)); do "${BIN:-build/src/boardmarkedd}" check "${1:-terrain}"; done
