#!/bin/bash
usage="usage: tests/live.sh [ROUNDS] [draw|covered]   (BIN=build/src/boardmarkedd, FPS=30, SECS=12, QUIET=24, GPU_LOCK=FILE)"
[[ $1 == -* ]] && { echo "$usage"; exit 2; }
exec 9> "${GPU_LOCK:-/dev/null}"; [ -z "$GPU_LOCK" ] || flock 9
BIN=${BIN:-build/src/boardmarkedd}; FPS=${FPS:-30}; SECS=${SECS:-12}; MODE=${2:-draw}
own=$(mktemp -d -p /var/tmp); trap 'rm -r "$own"' EXIT
mkdir "$own/boardmarked"; ln -s "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" "$XDG_RUNTIME_DIR/hypr" "$own/"
[ $MODE = draw ] && pause=never || pause=covered
printf 'fps = %s\npause = "%s"\n' $FPS $pause > "$own/boardmarked/config.toml"
hypr=$(pgrep -x Hyprland | head -1)
cpu_us() { cat /proc/$1/task/*/schedstat 2>/dev/null | awk '{s+=$1}END{printf "%.0f",s/1000}'; }
switches() { cat /proc/$1/task/*/status | awk '/ctxt/{s+=$2}END{print s}'; }
sample() {
    local h0 h1 f; f=$(mktemp -p /var/tmp); h0=$(cpu_us $hypr)
    nvidia-smi --query-gpu=power.draw,utilization.gpu,clocks.gr,clocks.mem --format=csv,noheader,nounits -lms 200 > $f & local s=$!
    sleep $SECS; kill $s; wait $s 2>/dev/null; h1=$(cpu_us $hypr)
    read -r WATTS UTIL_PERCENT GFX_MHZ MEM_MHZ < <(awk -F, '{a+=$1;b+=$2;c+=$3;d+=$4}END{printf "%.1f %.0f %.0f %.0f\n",a/NR,b/NR,c/NR,d/NR}' $f); rm $f
    HYPRLAND_CPU_PERCENT=$(bc -l <<< "scale=2;($h1-$h0)/$SECS/10000")
}
quiet() { (( $(bc -l <<< "$WATTS < ${QUIET:-24}") )); }
ok=0
for ((try = 0; ok < ${1:-3} && try < 5 * ${1:-3}; try++)); do
    sleep 6; sample; w0=$WATTS; h0_=$HYPRLAND_CPU_PERCENT
    quiet || { echo "baseline $WATTS W: the desktop is busy, retrying"; sleep 10; continue; }
    XDG_CONFIG_HOME=$own XDG_RUNTIME_DIR=$own $BIN 2> /dev/null & p=$!
    sleep 4; c0=$(cpu_us $p); s0=$(switches $p); sample
    cpu=$(bc -l <<< "scale=3;($(cpu_us $p)-$c0)/$SECS/10000")
    mem=$(awk '/^(Rss|Pss|Pss_Anon|Private_Dirty):/{printf "%s%.1f ",$1,$2/1024}' /proc/$p/smaps_rollup)
    vram=$(nvidia-smi | awk -v p=$p '$0~" "p" "{print $(NF-1)}')
    wk=$((($(switches $p) - s0) / SECS)); w=$WATTS; u=$UTIL_PERCENT; gc=$GFX_MHZ; mc=$MEM_MHZ; hc=$HYPRLAND_CPU_PERCENT
    kill $p; wait $p; sleep 6; sample
    quiet || { echo "baseline after the run $WATTS W: the desktop is busy, retrying"; continue; }
    ok=$((ok + 1))
    printf '%s: %s W (baseline %s / %s, extra %+.1f)  util %s%%  gfx %s MHz  mem %s MHz  own CPU %s%%  Hyprland CPU %+.2f%%  wakeups/s %d  MB: %s VRAM %s\n' \
        $MODE $w $w0 $WATTS "$(bc -l <<< "$w-($w0+$WATTS)/2")" $u $gc $mc $cpu "$(bc -l <<< "$hc-($h0_+$HYPRLAND_CPU_PERCENT)/2")" $wk "$mem" $vram
done
[ $ok -gt 0 ]
