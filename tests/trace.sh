#!/bin/bash
# Nsight GPU Trace: hardware counters per pass at locked base clocks, for this process only.
# usage: tests/trace.sh OUT_DIR [extra ngfx options, e.g. --multi-pass-metrics]
# Nsight attaches with an implicit layer; the program turns those off, unless VK_LOADER_LAYERS_ALLOW names them.
# Passes are the vk_label() groups; summarize.py --group matches them.
out=$(realpath -m "${1:?usage: tests/trace.sh OUT_DIR}"); shift
mkdir -p "$out/own/boardmarked"; printf 'pause = "never"\n' > "$out/own/boardmarked/config.toml"; exec 9> /var/tmp/anim-wallpaper/gpu.lock; flock 9
timeout 150 ngfx --activity "GPU Trace Profiler" --exe "$(realpath "${BIN:-build/src/boardmarkedd}")" --dir "$PWD" \
    --env "XDG_CONFIG_HOME=$out/own;BOARDMARKED_DATA=$BOARDMARKED_DATA;VK_LOADER_LAYERS_ALLOW=VK_LAYER_NV_*;" --start-after-frames 90 --limit-to-frames 5 --max-duration-ms 1000 --no-timeout --auto-export \
    --output-dir "$out" --architecture "Ampere GA10x" --metric-set-name "Top-Level Triage" --set-gpu-clocks base "$@" > "$out/ngfx.log" 2>&1
[ -s "$out/BASE/D3DPERF_EVENTS.xls" ] || { tail -20 "$out/ngfx.log"; exit 1; }
column -t -s $'\t' "$out/BASE/D3DPERF_EVENTS.xls"
python3 -I ~/source/projects/redline/.agents/skills/gpu-profiling/scripts/summarize.py "$out" --group "${GROUP:-.}" 2> /dev/null
