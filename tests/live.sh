#!/bin/bash
# Cost of the wallpaper on the live desktop, next to a baseline taken just before each run.
# usage: tests/live.sh [ROUNDS] [draw|covered]   (BIN=./terrain-waves, FPS=30, SECS=12)
# Holds the GPU lock: only one measurement on this machine at a time.
exec 9> /var/tmp/anim-wallpaper/gpu.lock; flock 9
BIN=${BIN:-./terrain-waves}; FPS=${FPS:-30}; SECS=${SECS:-12}; MODE=${2:-draw}
hypr=$(pgrep -x Hyprland | head -1)
busy() { cat /proc/$1/task/*/schedstat 2>/dev/null | awk '{s+=$1}END{printf "%.0f",s/1000}'; }  # us on CPU
switches() { cat /proc/$1/task/*/status | awk '/ctxt/{s+=$2}END{print s}'; }
sample() {  # sets W U GC MC HC (Hyprland CPU %)
    local h0 h1 f; f=$(mktemp -p /var/tmp); h0=$(busy $hypr)
    nvidia-smi --query-gpu=power.draw,utilization.gpu,clocks.gr,clocks.mem --format=csv,noheader,nounits -lms 200 > $f & local s=$!
    sleep $SECS; kill $s; wait $s 2>/dev/null; h1=$(busy $hypr)
    read -r W U GC MC < <(awk -F, '{a+=$1;b+=$2;c+=$3;d+=$4}END{printf "%.1f %.0f %.0f %.0f\n",a/NR,b/NR,c/NR,d/NR}' $f); rm $f
    HC=$(bc -l <<< "scale=2;($h1-$h0)/$SECS/10000")
}
for ((i = 0; i < ${1:-3}; i++)); do
    sleep 6; sample; w0=$W; h=$HC
    printf 'baseline  %5s W  util %2s%%  gfx %4s MHz  mem %4s MHz  Hyprland CPU %s%%\n' $W $U $GC $MC $HC
    if [ $MODE = draw ]; then export NO_PAUSE=1; else unset NO_PAUSE; fi
    $BIN run $FPS $((SECS + 6)) 2> /dev/null & p=$!
    sleep 4; c0=$(busy $p); s0=$(switches $p); sample
    cpu=$(bc -l <<< "scale=3;($(busy $p)-$c0)/$SECS/10000")
    mem=$(awk '/^(Rss|Pss|Pss_Anon|Private_Dirty):/{printf "%s%.1f ",$1,$2/1024}' /proc/$p/smaps_rollup)
    vram=$(nvidia-smi | awk -v p=$p '$0~" "p" "{print $(NF-1)}')
    printf '%-9s %5s W (%+.1f)  util %2s%%  gfx %4s MHz  mem %4s MHz  Hyprland CPU %s%% (%+.2f)  own CPU %s%%  wakeups/s %d  MB: %s VRAM %s\n' \
        $MODE $W $(bc -l <<< "$W-$w0") $U $GC $MC $HC $(bc -l <<< "$HC-$h") $cpu $((($(switches $p) - s0) / SECS)) "$mem" $vram
    wait $p
done
