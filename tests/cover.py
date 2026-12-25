#!/usr/bin/env python3
"""Cover the wallpaper and change its scene many times, without touching the workspaces.  usage: tests/cover.py [CYCLES] [RAPID_CYCLES]

Runs build/src/boardmarkedd on the real compositor against a stand-in for the sockets of Hyprland. Prints the time from
the "visible" event to the first new frame, and the memory after many cycles. Exits 1 when a resume takes longer than
40 ms, when the compositor stops showing new frames, when memory or descriptors grow, or when the daemon dies.
"""
import fcntl, json, os, random, re, socket, statistics, subprocess, sys, tempfile, threading, time

CYCLES = int(sys.argv[1]) if len(sys.argv) > 1 else 40
RAPID = int(sys.argv[2]) if len(sys.argv) > 2 else 200
wayland = os.path.join(os.environ["XDG_RUNTIME_DIR"], os.environ.get("WAYLAND_DISPLAY", "wayland-0"))
random.seed(1)
windows = 1
outputs = set()
DAY = 86400 * 10**6
frames, shown = [], []                # times of attached images and of frame callbacks, us since midnight UTC as in the log


def clock():
    return time.time_ns() // 1000 % DAY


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
            (frames if "attach" in m[5] else shown).append(((int(m[1]) * 60 + int(m[2])) * 60 + int(m[3])) * 10**6 + int(m[4]))


def show(n):
    global windows
    windows = n
    at = clock()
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


with tempfile.TemporaryDirectory(dir="/var/tmp") as d, open("/var/tmp/anim-wallpaper/gpu.lock", "w") as lock:
    fcntl.flock(lock, fcntl.LOCK_EX)  # do not disturb a measurement of another worktree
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
    p = subprocess.Popen(["build/src/boardmarkedd"], stderr=subprocess.PIPE, text=True, errors="replace",
                         env=os.environ | {"XDG_RUNTIME_DIR": d, "XDG_CONFIG_HOME": d, "WAYLAND_DISPLAY": wayland, "WAYLAND_DEBUG": "1"})
    threading.Thread(target=read_log, args=(p.stderr,), daemon=True).start()
    try:
        events, _ = ev.accept()
        time.sleep(1.5)
        ms = []
        for i in range(CYCLES):
            n = len(frames)
            at = show(0)
            ms.append((wait_for(frames, n, "no frame after the visible event") - at) % DAY / 1000)
            wait_for(shown, len(shown) + 1, "the compositor does not show the frames")
            time.sleep(random.uniform(0.02, 0.2))
            drawing = memory() if i == CYCLES - 1 else None
            show(1)
            time.sleep(random.uniform(0.02, 0.5))
            n = len(frames)
            time.sleep(0.05)
            if len(frames) > n:
                sys.exit("a frame while covered")
        print(f"resume ms over {CYCLES} cycles: p50 {statistics.median(ms):.1f}  max {max(ms):.1f}")
        covered = [memory()]
        for _ in range(3):            # the driver fills its caches in the first part, a leak grows in every part
            for i in range(RAPID):
                show(i % 2)
                time.sleep(random.uniform(0, 0.04))
            show(0)
            wait_for(shown, len(shown) + 2, "the compositor does not show the frames")
            for i in range(RAPID):
                next_scene()
                time.sleep(random.choice((0, 0, 0.01, 0.05)))
            wait_for(shown, len(shown) + 2, "the compositor does not show the frames after a change of the scene")
            show(1)
            time.sleep(1)
            covered.append(memory())
        print(f"VRAM MiB, anonymous MB, fds: drawing {drawing}  covered {covered[0]}  "
              f"after each {RAPID} rapid changes of both {covered[1:]}")
        a, b = covered[-2:]
        sys.exit(max(ms) > 40 or b[0] > covered[0][0] or b[1] > a[1] + 2 or b[2] > a[2])
    finally:
        p.kill()
