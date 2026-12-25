#!/bin/bash
# Offscreen GPU and CPU time per frame, under the same lock as live.sh.  usage: tests/bench.sh [ROUNDS]
exec 9> /var/tmp/anim-wallpaper/gpu.lock; flock 9
for ((i = 0; i < ${1:-3}; i++)); do ${BIN:-./terrain-waves} bench; done
