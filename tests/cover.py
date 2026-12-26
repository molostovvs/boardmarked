#!/usr/bin/env python3
import argparse, fcntl, json, os, random, re, socket, statistics, subprocess, sys, tempfile, threading, time

parser = argparse.ArgumentParser(description="Covers the wallpaper on the real compositor and changes its scene, many times, without touching the workspaces.",
                                 epilog="BIN names the daemon, GPU_LOCK a file to lock while the test runs.")
parser.add_argument("cycles", type=int, nargs="?", default=40)
parser.add_argument("rapid_cycles", type=int, nargs="?", default=200)
arguments = parser.parse_args()
CYCLES, RAPID = arguments.cycles, arguments.rapid_cycles
LONGEST_RESUME_MS = 40
LARGEST_GROWTH_MB = 2
FILLS_THE_CACHES_OF_THE_DRIVER, *SHOWS_A_LEAK = range(3)
wayland = os.path.join(os.environ["XDG_RUNTIME_DIR"], os.environ.get("WAYLAND_DISPLAY", "wayland-0"))
random.seed(1)
windows = 1
outputs = set()
DAY_US = 86400 * 10**6
attached_us, shown_us = [], []


def us_since_midnight_as_in_the_log():
    return time.time_ns() // 1000 % DAY_US


def serve(s):
    while True:
        c, _ = s.accept()
        c.recv(100)
        space = {"id": 1, "name": "1"}
        monitors = [{"name": o, "activeWorkspace": space, "specialWorkspace": {"name": ""}} for o in outputs]
        c.sendall(f"{json.dumps(monitors)}\n\n\n{json.dumps([space | {'windows': windows, 'hasfullscreen': False}])}".encode())
        c.close()


def read_log(pipe):
    for line in pipe:
        m = re.search(r"\[(\d+):(\d+):(\d+)\.(\d{6})\].*(wl_surface[#@]\d+\.attach\(wl|Default Queue. wl_callback[#@]\d+\.done|wl_output[#@]\d+\.name\(\"(.*)\")", line)
        if m and m[6]:
            outputs.add(m[6])
        elif m:
            (attached_us if "attach" in m[5] else shown_us).append(((int(m[1]) * 60 + int(m[2])) * 60 + int(m[3])) * 10**6 + int(m[4]))


def show(n):
    global windows
    windows = n
    at = us_since_midnight_as_in_the_log()
    events.sendall(b"workspace>>1\n")
    return at


def wait_for(times, n, what):
    end = time.time() + 3
    while len(times) <= n:
        if p.poll() is not None or time.time() > end:
            sys.exit(f"{what}, exit code {p.poll()}")
        time.sleep(0.001)
    return times[n]


def next_scene():
    with socket.socket(socket.AF_UNIX) as s:
        s.connect(f"{d}/boardmarked.sock")
        s.sendall(b"next\n")
        return s.recv(4096)


def memory():
    out = subprocess.run(["nvidia-smi"], capture_output=True, text=True).stdout
    vram = next((int(l.split()[-2][:-3]) for l in out.splitlines() if f" {p.pid} " in l), 0)
    anon = int(re.search(r"RssAnon:\s+(\d+)", open(f"/proc/{p.pid}/status").read())[1]) // 1024
    return vram, anon, len(os.listdir(f"/proc/{p.pid}/fd"))


with tempfile.TemporaryDirectory(dir="/var/tmp") as d, open(os.environ.get("GPU_LOCK", f"{d}/lock"), "w") as lock:
    fcntl.flock(lock, fcntl.LOCK_EX)
    hypr = f"{d}/hypr/x"
    os.makedirs(hypr)
    real = socket.socket(socket.AF_UNIX)
    real.connect(wayland)
    peer = int.from_bytes(real.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12)[:4], "little")
    real.close()
    open(f"{hypr}/hyprland.lock", "w").write(f"{peer}\n")
    ask, ev = socket.socket(socket.AF_UNIX), socket.socket(socket.AF_UNIX)
    ask.bind(f"{hypr}/.socket.sock"); ask.listen()
    ev.bind(f"{hypr}/.socket2.sock"); ev.listen()
    threading.Thread(target=serve, args=(ask,), daemon=True).start()
    os.mkdir(f"{d}/boardmarked")
    open(f"{d}/boardmarked/config.toml", "w").write('scene = ["terrain", "terrain"]\nevery = "0"\n')
    p = subprocess.Popen([os.environ.get("BIN", "build/src/boardmarkedd")], stderr=subprocess.PIPE, text=True, errors="replace",
                         env=os.environ | {"XDG_RUNTIME_DIR": d, "XDG_CONFIG_HOME": d, "WAYLAND_DISPLAY": wayland, "WAYLAND_DEBUG": "1"})
    threading.Thread(target=read_log, args=(p.stderr,), daemon=True).start()
    try:
        events, _ = ev.accept()
        time.sleep(1.5)
        ms = []
        for i in range(CYCLES):
            n = len(attached_us)
            at = show(0)
            ms.append((wait_for(attached_us, n, "no frame after the visible event") - at) % DAY_US / 1000)
            wait_for(shown_us, len(shown_us) + 1, "the compositor does not show the frames")
            time.sleep(random.uniform(0.02, 0.2))
            drawing = memory() if i == CYCLES - 1 else None
            show(1)
            time.sleep(random.uniform(0.02, 0.5))
            n = len(attached_us)
            time.sleep(0.05)
            if len(attached_us) > n:
                sys.exit("a frame while covered")
        print(f"resume ms over {CYCLES} cycles: p50 {statistics.median(ms):.1f}  max {max(ms):.1f}")
        covered = [memory()]
        for _ in (FILLS_THE_CACHES_OF_THE_DRIVER, *SHOWS_A_LEAK):
            for i in range(RAPID):
                show(i % 2)
                time.sleep(random.uniform(0, 0.04))
            show(0)
            wait_for(shown_us, len(shown_us) + 2, "the compositor does not show the frames")
            for i in range(RAPID):
                next_scene()
                time.sleep(random.uniform(0, 0.05))
            wait_for(shown_us, len(shown_us) + 2, "the compositor does not show the frames after a change of the scene")
            show(1)
            time.sleep(1)
            covered.append(memory())
        print(f"VRAM MiB, anonymous MB, fds: drawing {drawing}  covered {covered[0]}  "
              f"after each {RAPID} rapid changes of both {covered[1:]}")
        first, *_, before_last, last = covered
        slow = max(ms) > LONGEST_RESUME_MS
        grows = last[0] > first[0] or last[1] > before_last[1] + LARGEST_GROWTH_MB or last[2] > before_last[2]
        sys.exit("a resume takes too long" if slow else "memory or descriptors grow" if grows else 0)
    finally:
        p.kill()
