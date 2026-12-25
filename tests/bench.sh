#!/bin/bash
# GPU time per frame of a scene at 3440x1440, under the same lock as live.sh.  usage: tests/bench.sh [SCENE] [ROUNDS]
exec 9> /var/tmp/anim-wallpaper/gpu.lock; flock 9
for ((i = 0; i < ${2:-3}; i++)); do ${BIN:-build/src/boardmarkedd} check "${1:-terrain}"; done
