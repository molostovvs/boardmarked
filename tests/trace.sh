#!/bin/bash
out=$(realpath -m "${1:?usage: tests/trace.sh OUT_DIR [NGFX_OPTION...]   (BIN=build/src/boardmarkedd, GPU_LOCK=FILE)}"); shift
mkdir -p "$out/own/boardmarked"; printf 'pause = "never"\n' > "$out/own/boardmarked/config.toml"
exec 9> "${GPU_LOCK:-/dev/null}"; [ -z "$GPU_LOCK" ] || flock 9
let_nsight_attach="VK_LOADER_LAYERS_ALLOW=VK_LAYER_NV_*"
timeout 150 ngfx --activity "GPU Trace Profiler" --exe "$(realpath "${BIN:-build/src/boardmarkedd}")" --dir "$PWD" \
    --env "XDG_CONFIG_HOME=$out/own;BOARDMARKED_DATA=$BOARDMARKED_DATA;$let_nsight_attach;" --start-after-frames 90 --limit-to-frames 5 --max-duration-ms 1000 --no-timeout --auto-export \
    --output-dir "$out" --architecture "Ampere GA10x" --metric-set-name "Top-Level Triage" --set-gpu-clocks base "$@" > "$out/ngfx.log" 2>&1
[ -s "$out/BASE/D3DPERF_EVENTS.xls" ] || { tail -20 "$out/ngfx.log"; exit 1; }
column -t -s $'\t' "$out/BASE/D3DPERF_EVENTS.xls"
